// BetterPhoenix.exe : trouve les adresses dans le Discord installe, puis charge betterphoenix.dll dedans.
//   BetterPhoenix.exe                     installe dans le Discord ouvert (ou attend qu'il s'ouvre)
//   BetterPhoenix.exe --watch             reste ouvert et reinstalle a chaque demarrage de Discord
//   BetterPhoenix.exe --check [chemin]    teste seulement si cette version de Discord est prise en charge
#include "../common/locate.hpp"
#include <cstdio>
#include <filesystem>
#include <string>
#include <windows.h>

namespace fs = std::filesystem;
namespace
{
    fs::path g_dir;

    struct Target
    {
        HWND window = nullptr;
        DWORD pid = 0;
        fs::path exe;
    };
    BOOL CALLBACK visit(HWND w, LPARAM lp)
    {
        wchar_t c[64] = L"", p[1024];
        if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER) || !GetClassNameW(w, c, 64) || wcscmp(c, L"Zed::Window"))
            return TRUE;
        WINDOWPLACEMENT wp{};
        wp.length = sizeof wp;
        GetWindowPlacement(w, &wp);
        RECT r = wp.rcNormalPosition;
        if (r.right - r.left < 400 || r.bottom - r.top < 300)
            return TRUE;
        DWORD pid = 0, n = 1024;
        GetWindowThreadProcessId(w, &pid);
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h)
            return TRUE;
        BOOL ok = QueryFullProcessImageNameW(h, 0, p, &n);
        CloseHandle(h);
        if (!ok)
            return TRUE;
        std::wstring low = p;
        _wcslwr(low.data());
        if (low.find(L"\\phoenix-") == std::wstring::npos || low.find(L"\\discord.exe") == std::wstring::npos)
            return TRUE; // l'editeur Zed utilise la meme classe de fenetre
        *(Target *)lp = {w, pid, p};
        return FALSE;
    }
    Target find()
    {
        Target t;
        EnumWindows(visit, (LPARAM)&t);
        return t;
    }
    fs::path installed()
    {
        wchar_t p[MAX_PATH] = L"";
        GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH);
        fs::path best;
        fs::file_time_type when{};
        std::error_code ec;
        for (fs::directory_iterator it(fs::path(p) / L"Discord", ec), end; !ec && it != end; it.increment(ec))
        {
            fs::path e = it->path() / L"Discord.exe";
            if (it->path().filename().wstring().rfind(L"phoenix-", 0) == 0 && fs::exists(e, ec) &&
                (best.empty() || fs::last_write_time(e, ec) > when))
                best = e, when = fs::last_write_time(e, ec);
        }
        return best;
    }

    // faux si le fichier manque, est abime ou vient d'une ancienne version de BetterPhoenix
    bool cached(const fs::path &p, uint32_t ts, uint32_t is)
    {
        std::string s;
        char b[4096];
        if (FILE *f = _wfopen(p.c_str(), L"rb"))
        {
            for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;)
                s.append(b, n);
            fclose(f);
        }
        bp::Offsets o;
        return bp::from_text(s, o) && o.timestamp == ts && o.image_size == is;
    }

    // cherche les adresses et les garde dans offsets\ : une seule analyse par version de Discord
    bool locate(const fs::path &exe, bool force)
    {
        HANDLE f = CreateFileW(exe.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        LARGE_INTEGER size{};
        HANDLE m = f != INVALID_HANDLE_VALUE && GetFileSizeEx(f, &size) ? CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr) : nullptr;
        auto p = m ? (const uint8_t *)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : nullptr;
        bool ok = false;
        if (!p || size.QuadPart < 4096)
            printf("Impossible de lire %ls (erreur %lu)\n", exe.c_str(), GetLastError());
        else
        {
            uint32_t pe = *(const uint32_t *)(p + 0x3c), ts = 0, is = 0;
            if (pe < 4000)
                ts = *(const uint32_t *)(p + pe + 8), is = *(const uint32_t *)(p + pe + 80);
            wchar_t name[64];
            swprintf(name, 64, L"%08x-%08x.txt", ts, is);
            fs::path out = g_dir / L"offsets" / name;
            std::error_code ec;
            if (!force && cached(out, ts, is))
                ok = true;
            else
            {
                bp::Offsets o;
                bp::Locator l(p, (size_t)size.QuadPart);
                fs::create_directories(out.parent_path(), ec);
                if (!l.run(o))
                    printf("Version de Discord pas encore prise en charge.\n  Bloque sur : %s\n", l.error().c_str());
                else if (FILE *w = _wfopen(out.c_str(), L"wb"))
                {
                    std::string s = bp::to_text(o);
                    ok = fwrite(s.data(), 1, s.size(), w) == s.size();
                    fclose(w);
                    printf("Adresses trouvees : %ls\n", name);
                    if (!l.page_error().empty())
                        printf("No settings tab for this version: %s\n", l.page_error().c_str());
                }
            }
        }
        if (p)
            UnmapViewOfFile(p);
        if (m)
            CloseHandle(m);
        if (f != INVALID_HANDLE_VALUE)
            CloseHandle(f);
        return ok;
    }

    bool already(DWORD pid)
    {
        wchar_t n[64];
        swprintf(n, 64, L"Local\\BetterPhoenix_%lu", pid);
        HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, n);
        if (m)
            CloseHandle(m);
        return m != nullptr;
    }
    bool install(const Target &t)
    {
        if (already(t.pid))
            return puts("Deja installe dans ce Discord."), true;
        if (!locate(t.exe, false))
            return false;
        static HMODULE dll = LoadLibraryW((g_dir / L"betterphoenix.dll").c_str());
        HOOKPROC f = dll ? (HOOKPROC)(void *)GetProcAddress(dll, "bp_hook") : nullptr;
        if (!f)
            return printf("betterphoenix.dll introuvable a cote de BetterPhoenix.exe (erreur %lu)\n", GetLastError()), false;
        HANDLE ev[2] = {CreateEventW(nullptr, TRUE, FALSE, L"Local\\BetterPhoenix_ok"),
                        CreateEventW(nullptr, TRUE, FALSE, L"Local\\BetterPhoenix_ko")};
        ResetEvent(ev[0]);
        ResetEvent(ev[1]);
        HHOOK h = SetWindowsHookExW(WH_GETMESSAGE, f, dll, GetWindowThreadProcessId(t.window, nullptr));
        if (!h)
            return printf("Windows refuse le chargement (erreur %lu)\n", GetLastError()), false;
        DWORD r = WAIT_TIMEOUT;
        for (int i = 0; i < 300 && r == WAIT_TIMEOUT && IsWindow(t.window); i++) // 30 s : laisser les mods se charger
        {
            PostMessageW(t.window, WM_NULL, 0, 0);
            r = WaitForMultipleObjects(2, ev, FALSE, 100);
        }
        UnhookWindowsHookEx(h);
        CloseHandle(ev[0]);
        CloseHandle(ev[1]);
        if (r == WAIT_OBJECT_0)
            puts("BetterPhoenix est installe. Les boutons des mods sont tout en bas de la barre des serveurs.");
        else
            puts("Installation impossible, Discord n'a pas ete modifie. La raison est dans betterphoenix.log.");
        return r == WAIT_OBJECT_0;
    }
} // namespace

int wmain(int argc, wchar_t **argv)
{
    SetConsoleOutputCP(CP_UTF8);
    setvbuf(stdout, nullptr, _IONBF, 0);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    g_dir = fs::path(self).parent_path();
    std::wstring mode = argc > 1 ? argv[1] : L"";
    int code = 0;
    if (mode == L"--check")
    {
        fs::path exe = argc > 2 ? fs::path(argv[2]) : installed();
        printf("Analyse de %ls\n", exe.c_str());
        code = locate(exe, true) ? 0 : 1;
        if (!code)
            puts("Cette version est prise en charge.");
        return code;
    }
    Target t = find();
    if (!t.window)
        puts("En attente de Discord...");
    if (mode == L"--watch")
        for (DWORD done = 0;; Sleep(2000))
        {
            t = find();
            if (t.window && t.pid != done)
            {
                Sleep(3000); // laisser Discord finir de demarrer
                install(t);
                done = t.pid;
            }
        }
    while (!t.window)
    {
        Sleep(1000);
        t = find();
    }
    code = install(t) ? 0 : 1;
    puts("\nEntree pour fermer.");
    getchar();
    return code;
}
