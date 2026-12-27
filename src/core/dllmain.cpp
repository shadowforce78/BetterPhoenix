// betterphoenix.dll : point d'entree dans Discord.
//
// BetterPhoenix.exe pose un hook WH_GETMESSAGE sur le thread d'interface de Discord, puis lui envoie des WM_NULL.
//   1er message  : on lance le thread des mods (chargement du JavaScript).
//   mods charges : au message suivant, on applique les patchs. On est alors sur le thread d'interface, entre deux
//                  messages : rien n'est en train d'etre dessine.
// Aucun fichier de Discord n'est modifie. Le redemarrer enleve tout.
#include "effects.hpp"
#include "glass.hpp"
#include "host.hpp"
#include "page.hpp"
#include "theme.hpp"
#include "ui.hpp"
#include <algorithm>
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
HWND g_discord, g_messages; // Discord's window, and ours: it receives messages on the same thread
bool g_themes;
std::string g_applied; // result of the last theme_refresh, interface thread writes it under g_tabs
std::mutex g_tabs;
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
    hooks.themes = g_themes;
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

std::string folder(const wchar_t *name)
{
    auto s = (g_dir / name).u8string();
    return {s.begin(), s.end()};
}

// content of the Themes tab
std::vector<PageLine> about_themes(const std::vector<ThemeInfo> &themes, const std::string &reloaded)
{
    const size_t active = (size_t)std::count_if(themes.begin(), themes.end(), [](const ThemeInfo &t) { return t.enabled; });
    std::vector<PageLine> v{{bp::kTextHeading, "Themes (" + std::to_string(active) + " active)"}};
    if (!g_themes)
    {
        v.push_back({bp::kTextBody, "Not available for this version of Discord, see betterphoenix.log."});
        return v;
    }
    v.push_back({bp::kTextBody, "Hot reload is on: add, edit, rename or delete a .css file and Discord follows."});
    v.push_back({bp::kTextSmall, "Folder: " + folder(L"themes")});
    if (!reloaded.empty())
        v.push_back({bp::kTextSmall, "Last reload at " + reloaded + (g_applied.empty() ? ", waiting for Discord." : ", " + g_applied + ".")});
    if (themes.empty())
        v.push_back({bp::kTextBody, "No themes installed. Drop a BetterDiscord .theme.css file in the folder, or run: BetterPhoenix.exe --theme <link>"});
    for (auto &t : themes)
    {
        v.push_back({bp::kTextTitle, t.name + (t.version.empty() ? "" : " " + t.version) + (t.enabled ? "" : " (disabled)")});
        v.push_back({bp::kTextSmall, (t.author.empty() ? "" : "By " + t.author + ". ") + t.file +
                                         (t.enabled ? ": " + std::to_string(t.direct) + " colours set by name, " + std::to_string(t.mapped) + " deduced." +
                                                          (t.picture.empty() ? "" : " P" + t.picture.substr(1) + ".")
                                                    : ": remove the _ in front of its name to enable it.")});
    }
    if (!themes.empty())
    {
        v.push_back({bp::kTextSmall, "Put _ in front of the name of a file to disable it. If several are active, the last one in alphabetical order wins."});
        v.push_back({bp::kTextSmall, "Colours and background picture only: fonts and layout are ignored."});
    }
    return v;
}

// content of the main tab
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
    v.push_back({bp::kTextSmall, "Mods folder: " + folder(L"mods")});
    v.push_back({bp::kTextSmall, "github.com/shadowforce78/BetterPhoenix"});
    return v;
}

// The tabs show what three threads know: mods, themes, and Discord's own for the result of a refresh.
void show(const std::vector<ModInfo> *mods, const std::vector<ThemeInfo> *themes, const std::string *applied)
{
    static std::vector<ModInfo> all_mods;
    static std::vector<ThemeInfo> all_themes;
    static std::string reloaded;
    static const std::string version = discord_version();
    std::lock_guard l(g_tabs);
    if (mods)
        all_mods = *mods;
    if (themes)
    {
        SYSTEMTIME t;
        GetLocalTime(&t);
        char b[16];
        snprintf(b, sizeof b, "%02d:%02d:%02d", t.wHour, t.wMinute, t.wSecond);
        all_themes = *themes, reloaded = b, g_applied.clear();
    }
    if (applied)
        g_applied = *applied;
    auto lines = about(version, all_mods);
    const auto more = about_themes(all_themes, reloaded);
    if (page_has_themes())
        page_set(kTabThemes, more);
    else // a single tab for everything
        lines.insert(lines.end(), more.begin(), more.end());
    page_set(kTabMain, lines);
}

// Discord's thread, between two messages: the only place where its themes may be computed again
constexpr UINT kRefresh = WM_APP + 1;
LRESULT CALLBACK messages(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    static int tries;
    if (m == kRefresh || m == WM_TIMER)
    {
        if (m == kRefresh)
            tries = 0;
        std::string why = "not installed yet";
        // With a picture: transparent windows first, then translucent colours. Without: the other way round.
        const bool glass = g_state == kDone && glass_open((uint64_t)g_exe);
        if (g_state == kDone && theme_refresh(why, glass))
        {
            if (glass)
                why += ", with a picture";
            else
                glass_close((uint64_t)g_exe);
            KillTimer(w, 1);
            log_line("theme applied, " + why);
            show(nullptr, nullptr, &why);
            InvalidateRect(g_discord, nullptr, FALSE);
            return 0;
        }
        if (++tries == 40) // 10 seconds; it goes on, but the log must tell
            log_line("theme not applied yet: " + why);
        SetTimer(w, 1, 250, nullptr);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

// Hot reload: Windows tells when the folder changes. It is also read every second, in case the folder was replaced.
DWORD WINAPI themes_thread(void *)
{
    const std::filesystem::path dir = g_dir / L"themes";
    std::vector<ThemeInfo> found;
    HANDLE h = INVALID_HANDLE_VALUE;
    glass_start(g_o, g_discord, log_line, [] { PostMessageW(g_messages, kRefresh, 0, 0); });
    for (;;)
    {
        if (theme_scan(dir, found, log_line))
        {
            show(nullptr, &found, nullptr);
            glass_show(theme_picture());
            PostMessageW(g_messages, kRefresh, 0, 0);
        }
        if (h == INVALID_HANDLE_VALUE)
            h = FindFirstChangeNotificationW(dir.c_str(), FALSE,
                                             FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE);
        if (h == INVALID_HANDLE_VALUE)
            glass_wait(nullptr, 1000);
        else if (glass_wait(h, 1000) == WAIT_OBJECT_0)
        {
            Sleep(100); // editors save in several steps
            if (!FindNextChangeNotification(h))
                FindCloseChangeNotification(h), h = INVALID_HANDLE_VALUE;
        }
    }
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
            std::error_code ec;
            std::filesystem::create_directories(g_dir / L"themes", ec);
            std::string why;
            g_themes = g_messages && theme_init(g_o, (uint64_t)g_exe, g_cave, why);
            if (!g_themes)
                log_line("themes not available for this version of Discord" + (why.empty() ? "" : ": " + why));
            else if (HANDLE t = CreateThread(nullptr, 0, themes_thread, nullptr, 0, nullptr))
                CloseHandle(t);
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
    p.mods_changed = [](const std::vector<ModInfo> &mods) { show(&mods, nullptr, nullptr); };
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
        g_discord = w;
        WNDCLASSW c{};
        c.lpfnWndProc = messages, c.hInstance = g_self, c.lpszClassName = L"BetterPhoenixMessages";
        RegisterClassW(&c);
        g_messages = CreateWindowExW(0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, g_self, nullptr);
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
