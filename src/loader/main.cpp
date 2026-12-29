// BetterPhoenix.exe : trouve les adresses dans le Discord installe, puis charge betterphoenix.dll dedans.
//   BetterPhoenix.exe                     installe dans le Discord ouvert (ou attend qu'il s'ouvre)
//   BetterPhoenix.exe --watch             reste ouvert et reinstalle a chaque demarrage de Discord
//   BetterPhoenix.exe --check [chemin]    teste seulement si cette version de Discord est prise en charge
//   BetterPhoenix.exe --theme <link|file> copies a BetterDiscord theme into themes\, with the files it imports
//                                         and its background picture
#include "../common/import.hpp"
#include "../common/locate.hpp"
#include "../common/theme_edit.hpp"
#include <cstdio>
#include <filesystem>
#include <string>
#include <windows.h>
#include <winhttp.h>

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
                    if (!l.theme_error().empty())
                        printf("No themes for this version: %s\n", l.theme_error().c_str());
                    if (!l.button_error().empty())
                        printf("No buttons in the settings tabs for this version: %s\n", l.button_error().c_str());
                    if (!l.activity_error().empty())
                        printf("Activity setting not available for this version: %s\n", l.activity_error().c_str());
                    if (!l.account_error().empty())
                        printf("No buttons next to the microphone for this version: %s\n", l.account_error().c_str());
                    if (!l.typing_error().empty())
                        printf("Typing notices cannot be hidden in this version: %s\n", l.typing_error().c_str());
                    if (!l.reading_error().empty())
                        printf("Servers cannot be marked as read by mods in this version: %s\n", l.reading_error().c_str());
                    if (!l.top_error().empty())
                        printf("No small buttons above the server list for this version: %s\n", l.top_error().c_str());
                    if (!l.panel_error().empty())
                        printf("No lines above the microphone for this version: %s\n", l.panel_error().c_str());
                    if (!l.menu_error().empty())
                        printf("No permissions in the menu of a member for this version: %s\n", l.menu_error().c_str());
                    if (!l.channel_menu_error().empty())
                        printf("No permissions in the menu of a channel for this version: %s\n", l.channel_menu_error().c_str());
                    if (!l.split_error().empty())
                        printf("Long messages cannot be split in this version: %s\n", l.split_error().c_str());
                    if (!l.details_error().empty())
                        printf("No server details for mods in this version: %s\n", l.details_error().c_str());
                    if (!l.glass_error().empty())
                        printf("No picture behind Discord for this version: %s\n", l.glass_error().c_str());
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

    std::string utf8(const std::wstring &w)
    {
        std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0);
        WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr);
        return s;
    }
    // https only, redirections included; nothing about the user or this program is sent
    bool download(const std::string &url, std::string &out, size_t limit = bp::kMaxThemeFile)
    {
        printf("Downloading %s\n", url.c_str());
        std::wstring u((size_t)MultiByteToWideChar(CP_UTF8, 0, url.data(), (int)url.size(), nullptr, 0), 0), host(256, 0);
        MultiByteToWideChar(CP_UTF8, 0, url.data(), (int)url.size(), u.data(), (int)u.size());
        URL_COMPONENTS c{};
        c.dwStructSize = sizeof c, c.lpszHostName = host.data(), c.dwHostNameLength = 256, c.dwUrlPathLength = c.dwExtraInfoLength = (DWORD)-1;
        HINTERNET s = nullptr, h = nullptr, r = nullptr;
        DWORD status = 0, n = sizeof status, only = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
        bool ok = WinHttpCrackUrl(u.c_str(), 0, 0, &c) && c.nScheme == INTERNET_SCHEME_HTTPS &&
                  (s = WinHttpOpen(L"Mozilla/5.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)) &&
                  WinHttpSetTimeouts(s, 10000, 10000, 10000, 15000) &&
                  WinHttpSetOption(s, WINHTTP_OPTION_REDIRECT_POLICY, &only, sizeof only) &&
                  (h = WinHttpConnect(s, host.c_str(), c.nPort, 0)) &&
                  (r = WinHttpOpenRequest(h, L"GET", c.lpszUrlPath, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)) &&
                  WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr) &&
                  WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &n, nullptr) && status == 200;
        char b[8192];
        bool large = false;
        while (ok && (ok = WinHttpReadData(r, b, sizeof b, &n)) && n)
            if (out.append(b, n).size() > limit)
                ok = false, large = true;
        if (const DWORD e = GetLastError(); !ok) // the Themes tab shows this line to the user
        {
            if (large)
                puts("  the file is too large.");
            else if (status == 404 || status == 410)
                puts("  there is no file at this address. Check the link.");
            else if (status && status != 200)
                printf("  the site refused the download (HTTP %lu).\n", status);
            else if (e == ERROR_WINHTTP_TIMEOUT)
                puts("  the site took too long to answer. Try again.");
            else if (e == ERROR_WINHTTP_NAME_NOT_RESOLVED || e == ERROR_WINHTTP_CANNOT_CONNECT)
                puts("  cannot reach this site. Check the link and your connection.");
            else
                printf("  the download failed (error %lu). Try again.\n", e);
        }
        for (HINTERNET x : {r, h, s})
            if (x)
                WinHttpCloseHandle(x);
        return ok;
    }
    // written next to its final place, then renamed: Discord never reads half a file
    bool save(const fs::path &to, const std::string &s)
    {
        const fs::path tmp = fs::path(to) += L".tmp";
        std::error_code ec;
        fs::create_directories(to.parent_path(), ec);
        FILE *f = _wfopen(tmp.c_str(), L"wb");
        bool ok = f && fwrite(s.data(), 1, s.size(), f) == s.size();
        ok = f && !fclose(f) && ok;
        return (ok && MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) || (printf("Cannot write %ls\n", to.c_str()), false);
    }
    bool read(const fs::path &p, std::string &s)
    {
        FILE *f = _wfopen(p.c_str(), L"rb");
        if (!f)
            return false;
        char b[8192];
        for (size_t n; s.size() <= bp::kMaxThemeFile && (n = fread(b, 1, sizeof b, f)) > 0;)
            s.append(b, n);
        fclose(f);
        return true;
    }
    bool import_theme(const std::wstring &from)
    {
        const std::string name = utf8(from), url = bp::raw_url(name);
        std::string css;
        if (bp::https(url))
        {
            if (!download(url, css))
                return false;
        }
        else if (!read(from, css))
            return printf("Neither an https link nor a file: %s\n", name.c_str()), false;
        const size_t first = css.find_first_not_of(" \t\r\n\xef\xbb\xbf");
        if (first == css.npos || css[first] == '<' || css.find('{') == css.npos || css.size() > bp::kMaxThemeFile)
            return puts("This is not a CSS file. On GitHub, use the link of the \"Raw\" button."), false;
        css = bp::inline_imports(css, url, [](const std::string &u, std::string &s) { return download(u, s); });
        const fs::path dir = g_dir / L"themes";
        fs::path to = dir / bp::theme_file_name(url);
        // A new version of a theme replaces it, and keeps what the user changed with the editor. Another theme never does.
        bp::ThemeEdit edit;
        std::error_code ec;
        for (int i = 2;; i++)
        {
            std::string old;
            fs::path now = to;
            if (!fs::exists(now, ec) && !fs::exists(now = dir / (L"_" + to.filename().wstring()), ec))
                break;
            if (read(now, old) && bp::theme_title(old) == bp::theme_title(css))
            {
                edit = bp::read_edit(old);
                break;
            }
            const std::string name = bp::theme_file_name(url);
            to = dir / (name.substr(0, name.size() - 4) + "-" + std::to_string(i) + ".css");
        }
        int pictures = 0;
        css = bp::inline_pictures(css, bp::https(url) ? url : "", [&](const std::string &u, std::string &file)
        {
            std::string s;
            if (!download(u, s, bp::kMaxPictureFile))
                return false;
            const std::string type = bp::picture_type(s);
            if (type.empty())
                return puts("  this is not a picture"), false;
            file = to.stem().string() + (pictures ? "-" + std::to_string(pictures + 1) : "") + type;
            pictures++;
            return save(dir / file, s);
        });
        if (!edit.empty())
            css = bp::write_edit(css, edit, edit.picture.empty() ? pictures > 0 : edit.picture != "none");
        if (css.size() > bp::kMaxThemeFile)
            return puts("Too large: 4 MB at most."), false;
        if (!save(to, css))
            return false;
        printf("Theme installed: %s\nDelete this file, or put \"_\" in front of its name, to disable it.\n", utf8(to.wstring()).c_str()); // read by manager.cpp
        return true;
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
    if (mode == L"--theme")
        return argc == 3 && import_theme(argv[2]) ? 0 : (argc == 3 ? 1 : (puts("BetterPhoenix.exe --theme <https link or .css file>"), 2));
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
