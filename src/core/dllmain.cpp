// betterphoenix.dll : point d'entree dans Discord.
//
// BetterPhoenix.exe pose un hook WH_GETMESSAGE sur le thread d'interface de Discord, puis lui envoie des WM_NULL.
//   1er message  : on lance le thread des mods (chargement du JavaScript).
//   mods charges : au message suivant, on applique les patchs. On est alors sur le thread d'interface, entre deux
//                  messages : rien n'est en train d'etre dessine.
// Aucun fichier de Discord n'est modifie. Le redemarrer enleve tout.
#include "effects.hpp"
#include "host.hpp"
#include "page.hpp"
#include "ui.hpp"
#include <atomic>
#include <mutex>
#include <string>

#define BP_STR2(x) #x
#define BP_STR(x) BP_STR2(x)
#ifdef BP_VERSION // set by tools/build.py --package
#define BP_VERSION_TEXT BP_STR(BP_VERSION)
#else
#define BP_VERSION_TEXT "dev"
#endif

namespace
{
HMODULE g_self;
std::filesystem::path g_dir;
bp::Offsets g_o;
uint8_t *g_exe;
bp::Cave *g_cave;
uint8_t *g_stubs;
enum { kIdle, kLoading, kReady, kDone };
std::atomic<int> g_state{kIdle};

void log_line(const std::string &s)
{
    static std::mutex m;
    std::lock_guard l(m);
    if (FILE *f = _wfopen((g_dir / L"betterphoenix.log").c_str(), L"ab"))
    {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fprintf(f, "%02d:%02d:%02d %s\r\n", t.wHour, t.wMinute, t.wSecond, s.c_str());
        fclose(f);
    }
}
bool refuse(const std::string &why)
{
    log_line("installation refusee, Discord n'est pas modifie : " + why);
    return false;
}

bool load_offsets()
{
    auto nt = (const IMAGE_NT_HEADERS64 *)(g_exe + ((const IMAGE_DOS_HEADER *)g_exe)->e_lfanew);
    wchar_t name[64];
    swprintf(name, 64, L"%08lx-%08lx.txt", nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
    FILE *f = _wfopen((g_dir / L"offsets" / name).c_str(), L"rb");
    if (!f)
        return refuse("pas de fichier d'adresses pour cette version de Discord");
    std::string s;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;)
        s.append(b, n);
    fclose(f);
    if (!bp::from_text(s, g_o) || g_o.timestamp != nt->FileHeader.TimeDateStamp ||
        g_o.image_size != nt->OptionalHeader.SizeOfImage)
        return refuse("fichier d'adresses illisible");
    return true;
}

// memoire a moins de 2 Go de tout l'exe
uint8_t *alloc_near(size_t n)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity, base = (uintptr_t)g_exe, top = base + g_o.image_size;
    const uintptr_t low = top > 0x7fff0000u ? top - 0x7fff0000u : g;
    for (uintptr_t a = (base & ~(g - 1)) - g; a > low; a -= g)
    {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery((void *)a, &m, sizeof m))
            break;
        if (m.State == MEM_FREE)
        {
            if (void *p = VirtualAlloc((void *)a, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE))
                return (uint8_t *)p;
        }
        else if (uintptr_t r = (uintptr_t)m.AllocationBase & ~(g - 1); r && r < a)
            a = r;
    }
    return nullptr;
}

bool write_code(uint32_t rva, const uint8_t *bytes, size_t n)
{
    DWORD old, x;
    uint8_t *p = g_exe + rva;
    if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old))
        return false;
    memcpy(p, bytes, n);
    VirtualProtect(p, n, old, &x);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return true;
}

bool apply()
{
    if (!g_cave)
        return false;
    uint8_t stub[bp::kStubBytes], saved[bp::kMaxPatches][sizeof(bp::Patch::bytes)];
    bp::Patch p[bp::kMaxPatches];
    bp::Hooks hooks = ui_hooks();
    hooks.page = page_hook();
    const int count = bp::make_patches(g_o, (uint64_t)g_exe, (uint64_t)g_cave, (uint64_t)g_stubs, hooks, stub, p);
    for (int i = 0; i < count; i++) // tout verifier avant d'ecrire quoi que ce soit
        if (memcmp(g_exe + p[i].rva, p[i].expect, p[i].mask))
            return refuse("le code en memoire ne correspond pas (deja modifie ?)");
    DWORD old;
    memcpy(g_stubs, stub, sizeof stub);
    if (!VirtualProtect(g_stubs, 4096, PAGE_EXECUTE_READ, &old))
        return refuse("zone de code refusee");
    for (int i = 0; i < count; i++)
    {
        memcpy(saved[i], g_exe + p[i].rva, p[i].len);
        if (!write_code(p[i].rva, p[i].bytes, p[i].len))
        {
            while (i-- > 0)
                write_code(p[i].rva, saved[i], p[i].len);
            return refuse("ecriture refusee");
        }
    }
    log_line("installe dans Discord " + std::to_string(g_o.timestamp));
    return true;
}

std::string discord_version()
{
    wchar_t p[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::string s = std::filesystem::path(p).parent_path().filename().string();
    return s.rfind("phoenix-", 0) == 0 ? s.substr(8) : s;
}

// content of the settings tab
std::vector<PageLine> about(const std::string &discord, const std::vector<ModInfo> &mods)
{
    char build[32];
    snprintf(build, sizeof build, "%08x-%08x", g_o.timestamp, g_o.image_size);
    std::vector<PageLine> v{{bp::kTextHeading, "BetterPhoenix " BP_VERSION_TEXT},
                            {bp::kTextBody, "Mod loader for Discord Phoenix. Not affiliated with Discord."},
                            {bp::kTextBody, "Discord " + discord + " (build " + build + ")"},
                            {bp::kTextHeading, "Mods (" + std::to_string(mods.size()) + ")"}};
    if (mods.empty())
        v.push_back({bp::kTextBody, "No mods installed."});
    for (auto &m : mods)
    {
        v.push_back({bp::kTextTitle, (m.name.empty() ? m.id : m.name) + (m.version.empty() ? "" : " " + m.version)});
        std::string by = m.author.empty() ? "" : "By " + m.author + ". ";
        v.push_back({bp::kTextSmall, by + (m.running ? "Running." : "Stopped, see betterphoenix.log.")});
    }
    auto dir = (g_dir / L"mods").u8string();
    v.push_back({bp::kTextSmall, "Mods folder: " + std::string(dir.begin(), dir.end())});
    v.push_back({bp::kTextSmall, "github.com/shadowforce78/BetterPhoenix"});
    return v;
}

DWORD WINAPI mods_thread(void *)
{
    if (load_offsets())
    {
        if (uint8_t *z = alloc_near(8192))
        {
            g_stubs = z;
            g_cave = (bp::Cave *)(z + 4096);
            ui_init(g_o, (uint64_t)g_exe, g_cave, host_click);
            if (!page_init(g_o, (uint64_t)g_exe, g_cave))
                log_line("settings tab not available for this version of Discord");
        }
        else
            refuse("pas de memoire libre pres de l'exe");
    }
    if (!g_cave)
    {
        g_state = kReady;
        return 0;
    }
    Platform p;
    p.log = log_line;
    p.add_button = [](const std::string &l, uint16_t i) { return ui_add(l.data(), l.size(), i); };
    p.update_button = [](uint32_t b, const std::string &l, uint16_t i) { return ui_update(b, l.data(), l.size(), i); };
    p.remove_button = ui_remove;
    p.rain = effects_rain;
    p.icons = g_o.icons;
    p.discord_version = discord_version();
    p.mods_changed = [version = p.discord_version](const std::vector<ModInfo> &mods) { page_set(about(version, mods)); };
    host_run(g_dir / L"mods", g_dir / L"data", std::move(p), [] { g_state = kReady; });
    return 0;
}

void signal(bool ok)
{
    if (HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, ok ? L"Local\\BetterPhoenix_ok" : L"Local\\BetterPhoenix_ko"))
    {
        SetEvent(e);
        CloseHandle(e);
    }
}

void step(HWND w)
{
    int s = g_state;
    if (s == kIdle)
    {
        wchar_t p[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, p, MAX_PATH);
        _wcslwr(p);
        g_state = kDone;
        if (!wcsstr(p, L"\\phoenix-") || !wcsstr(p, L"\\discord.exe"))
            return;
        HMODULE pin; // rester charge apres le retrait du hook
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void *)&step, &pin);
        swprintf(p, MAX_PATH, L"Local\\BetterPhoenix_%lu", GetCurrentProcessId());
        CreateMutexW(nullptr, FALSE, p); // dit au lanceur que ce Discord est deja modde
        GetModuleFileNameW(g_self, p, MAX_PATH);
        g_dir = std::filesystem::path(p).parent_path();
        _wremove((g_dir / L"betterphoenix.log").c_str());
        g_exe = (uint8_t *)GetModuleHandleW(nullptr);
        effects_start(w);
        g_state = kLoading;
        if (HANDLE t = CreateThread(nullptr, 0, mods_thread, nullptr, 0, nullptr))
            CloseHandle(t);
        else
            g_state = kReady;
    }
    else if (s == kReady)
    {
        g_state = kDone;
        signal(apply());
    }
}
} // namespace

extern "C" __declspec(dllexport) LRESULT CALLBACK bp_hook(int code, WPARAM wp, LPARAM lp)
{
    const MSG *m = (const MSG *)lp;
    wchar_t c[32];
    if (code >= 0 && g_state != kDone && m->message == WM_NULL && m->hwnd && GetClassNameW(m->hwnd, c, 32) &&
        !wcscmp(c, L"Zed::Window"))
        step(m->hwnd);
    return CallNextHookEx(nullptr, code, wp, lp);
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID)
{
    if (why == DLL_PROCESS_ATTACH)
    {
        g_self = h;
        DisableThreadLibraryCalls(h);
    }
    return TRUE;
}
