// betterphoenix.dll : point d'entree dans Discord.
//
// BetterPhoenix.exe pose un hook WH_GETMESSAGE sur le thread d'interface de Discord, puis lui envoie des WM_NULL.
//   1er message  : on lance le thread des mods (chargement du JavaScript).
//   mods charges : au message suivant, on applique les patchs. On est alors sur le thread d'interface, entre deux
//                  messages : rien n'est en train d'etre dessine.
// Aucun fichier de Discord n'est modifie. Le redemarrer enleve tout.
#include "account.hpp"
#include "details.hpp"
#include "member.hpp"
#include "effects.hpp"
#include "glass.hpp"
#include "host.hpp"
#include "manager.hpp"
#include "media.hpp"
#include "page.hpp"
#include "split.hpp"
#include "theme.hpp"
#include "ui.hpp"
#include <atomic>
#include <algorithm>
#include <mutex>
#include <shellapi.h>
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
std::atomic<bool> g_gradient; // a gradient theme of Discord is active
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

// How this Windows writes numbers, dates and names of languages, for the tooltips of the servers.
std::string narrow(const wchar_t *s)
{
    char r[400] = "";
    return WideCharToMultiByte(CP_UTF8, 0, s, -1, r, sizeof r, nullptr, nullptr) ? r : "";
}
std::string write_number(uint64_t n)
{
    wchar_t mark[8] = L"";
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STHOUSAND, mark, 8);
    std::string s = std::to_string(n);
    for (size_t i = s.size(); i > 3; s.insert(i, narrow(mark)))
        i -= 3;
    return s;
}
std::string write_date(int64_t milliseconds)
{
    const uint64_t t = (uint64_t)(milliseconds + 11644473600000) * 10000; // since 1601, in units of 100 ns
    const FILETIME f{(DWORD)t, (DWORD)(t >> 32)};
    SYSTEMTIME utc, here;
    wchar_t s[100] = L"";
    if (!FileTimeToSystemTime(&f, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &here) ||
        !GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &here, nullptr, s, 100, nullptr))
        return {};
    return narrow(s);
}
std::string write_language(const std::string &code)
{
    const std::wstring name(code.begin(), code.end());
    wchar_t s[100] = L"";
    return IsValidLocaleName(name.c_str()) && GetLocaleInfoEx(name.c_str(), LOCALE_SLOCALIZEDDISPLAYNAME, s, 100) ? narrow(s) : code;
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
    hooks.account = g_themes ? account_hook() : 0;
    hooks.top = g_themes ? top_hook() : 0;
    hooks.tooltip = details_known();
    hooks.menu = member_hook(g_o, (uint64_t)g_exe);
    hooks.room = channel_hook();
    hooks.split = split_hook(g_o, (uint64_t)g_exe);
    hooks.paste = paste_hook();
    hooks.panel = g_themes ? panel_hook() : 0;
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
    if (!g_themes)
        return {{bp::kTextHeading, "Themes"}, {bp::kTextBody, "Not available for this version of Discord, see betterphoenix.log."}};
    return manager_page(themes, reloaded.empty() ? "" : "Last change at " + reloaded + (g_applied.empty() ? ", waiting for Discord." : ", " + g_applied + "."), g_gradient);
}

// content of the Mods tab
std::vector<PageLine> about_mods(const std::vector<ModInfo> &mods, const std::string &problem)
{
    PageCard top;
    top.shape = PageCard::kBanner, top.title = "Mods", top.from = 0x4752c4, top.to = 0xa21caf;
    top.text = "Turn them on and off as you like. Changes apply right away, and are kept for next time.";
    const auto running = std::count_if(mods.begin(), mods.end(), [](auto &m) { return m.running; });
    top.pill = std::to_string(running) + " of " + std::to_string(mods.size()) + " running";
    std::vector<PageLine> v{{0, "", {}, top}};
    if (!problem.empty())
        v.push_back({bp::kTextBody, problem});
    if (page_has_buttons())
        v.push_back({0, "", {{"Open the folder", "mods-folder", ""}}});
    else
        v.push_back({bp::kTextSmall, "Put _ in front of the name of a folder to disable a mod. Folder: " + folder(L"mods")});
    if (mods.empty())
    {
        v.push_back({bp::kTextTitle, "No mods yet"});
        v.push_back({bp::kTextBody, "Each folder in the mods folder is a mod."});
    }
    // By name: a mod must not move when it is turned off, which renames its folder
    std::vector<const ModInfo *> list;
    for (auto &m : mods)
        list.push_back(&m);
    auto name = [](const ModInfo *m) { return m->name.empty() ? m->id : m->name; };
    std::stable_sort(list.begin(), list.end(), [&](auto *x, auto *y) { return _stricmp(name(x).c_str(), name(y).c_str()) < 0; });
    std::vector<uint8_t> taken;
    for (const ModInfo *m : list)
    {
        PageCard c = mod_card(m->id, name(m), taken);
        c.about = m->version.empty() ? "" : "v" + m->version;
        if (!m->author.empty())
            c.about += (c.about.empty() ? "by " : " by ") + m->author;
        c.text = m->running || !m->enabled ? m->description : "Stopped by an error: betterphoenix.log says which one.";
        c.state = m->running ? PageCard::kOn : m->enabled ? PageCard::kWrong : PageCard::kOff;
        c.pill = m->running ? "Running" : m->enabled ? "Error" : "Disabled";
        v.push_back({0, "", {{m->enabled ? "Disable" : "Enable", m->enabled ? "mod-off" : "mod-on", m->id, m->enabled ? PageButton::kSecondary : PageButton::kPrimary}}, c});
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
                            {bp::kTextBody, std::to_string(std::count_if(mods.begin(), mods.end(), [](auto &m) { return m.running; })) + " of " +
                                                std::to_string(mods.size()) + (mods.size() == 1 ? " mod" : " mods") + " running." +
                                                (page_has_mods() ? " See the Mods tab." : "")}};
    v.push_back({bp::kTextSmall, "github.com/shadowforce78/BetterPhoenix"});
    return v;
}

// The tabs show what three threads know: mods, themes, and Discord's own for the result of a refresh.
void show(const std::vector<ModInfo> *mods, const std::vector<ThemeInfo> *themes, const std::string *applied, const std::string *mods_problem = nullptr)
{
    static std::vector<ModInfo> all_mods;
    static std::string problem;
    static std::vector<ThemeInfo> all_themes;
    static std::string reloaded;
    static const std::string version = discord_version();
    std::lock_guard l(g_tabs);
    if (mods)
        all_mods = *mods;
    if (mods_problem)
        problem = *mods_problem;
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
    const auto list = about_mods(all_mods, problem);
    if (page_has_mods())
        page_set(kTabMods, list);
    else
        lines.insert(lines.end(), list.begin(), list.end());
    const auto more = about_themes(all_themes, reloaded);
    if (page_has_themes())
        page_set(kTabThemes, more);
    else // a single tab for everything
        lines.insert(lines.end(), more.begin(), more.end());
    page_set(kTabMain, lines);
}

// Discord's thread, between two messages: the only place where its themes may be computed again
constexpr UINT kRefresh = WM_APP + 1, kRedraw = WM_APP + 2; // kRedraw: only the content of our tabs changed
constexpr UINT kRedrawSoon = WM_APP + 3; // same, but many of these in a row make one: mods can send as many as they like
constexpr UINT kActivity = WM_APP + 4;   // wParam: 0 hide the activity, 1 share it, 2 start watching it

constexpr UINT kRead = WM_APP + 5;       // mark every server as read

// Discord may be busy right now: try for 3 seconds. Called by a timer, on Discord's thread.
void mark_read(HWND w, bool asked)
{
    static int tries;
    if (asked)
        tries = 0;
    const int count = g_state == kDone ? servers_read() : -1;
    if (count < 0 && ++tries < 30)
    {
        SetTimer(w, 5, 100, nullptr);
        return;
    }
    KillTimer(w, 5);
    log_line(count < 0 ? "servers: Discord did not let us mark them as read" : "servers marked as read, unread things: " + std::to_string(count));
    host_marked(count);
}

// Follows the activity setting, and changes it when a mod asks. Called by a timer, on Discord's thread.
void watch_activity(HWND w, int wanted)
{
    static int pending = -1, last = -2, expected = -1;
    static ULONGLONG since, written;
    const ULONGLONG now = GetTickCount64();
    if (wanted >= 0)
        pending = wanted, since = now;
    if (g_state == kDone)
    {
        const int is = activity_read();
        if (pending >= 0 && is == pending)
            pending = -1;
        // one change per second: what a mod does must not become a flood of requests to Discord
        else if (pending >= 0 && is >= 0 && now - written >= 1000 && activity_write(pending == 1))
            expected = pending, pending = -1, written = now;
        if (expected >= 0 && is == expected)
            expected = -1;
        if (is >= 0 && is != last)
        {
            log_line(std::string("activity: ") + (is ? "shared" : "hidden"));
            host_activity(last = is);
        }
    }
    if (pending >= 0 && now - since > 10000)
        pending = -1, log_line("activity: Discord did not let us change the setting");
    if (expected >= 0 && now - written > 10000)
        expected = -1, log_line("activity: Discord did not keep the change");
    SetTimer(w, 4, pending >= 0 || expected >= 0 ? 100 : 1000, nullptr);
}

LRESULT CALLBACK messages(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    static int tries;
    static bool translucent, soon;
    if (m == kActivity || (m == WM_TIMER && wp == 4))
    {
        watch_activity(w, m == kActivity && wp < 2 ? (int)wp : -1);
        return 0;
    }
    if (m == kRead || (m == WM_TIMER && wp == 5))
    {
        mark_read(w, m == kRead);
        return 0;
    }
    if (m == kRedrawSoon)
    {
        if (!soon)
            soon = true, SetTimer(w, 2, 50, nullptr);
        return 0;
    }
    if (m == WM_TIMER && wp == 3) // the user may change Discord's theme at any time
    {
        if (const int now = theme_gradient(); now >= 0 && (now == 1) != g_gradient)
        {
            g_gradient = now == 1;
            show(nullptr, nullptr, nullptr);
        }
        return 0;
    }
    if (m == kRedraw || (m == WM_TIMER && wp == 2))
    {
        soon = false;
        std::string why;
        if (!g_themes) // nothing to compute again: the next frame reads the new content
        {
            KillTimer(w, 2), InvalidateRect(g_discord, nullptr, FALSE);
            return 0;
        }
        if (g_state == kDone && theme_refresh(why, translucent))
            KillTimer(w, 2), InvalidateRect(g_discord, nullptr, FALSE);
        else
            SetTimer(w, 2, 100, nullptr);
        return 0;
    }
    if (m == kRefresh || m == WM_TIMER)
    {
        if (m == kRefresh)
            tries = 0;
        std::string why = "not installed yet";
        // With a picture: transparent windows first, then translucent colours. Without: the other way round.
        const bool glass = g_state == kDone && glass_open((uint64_t)g_exe);
        if (g_state == kDone && theme_refresh(why, glass))
        {
            translucent = glass;
            if (glass)
                why += ", with a picture";
            else
                glass_close((uint64_t)g_exe);
            KillTimer(w, 1);
            log_line("theme applied, " + why);
            if (const int now = theme_gradient(); now >= 0)
                g_gradient = now == 1;
            SetTimer(w, 3, 1000, nullptr);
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

// A button of our tabs, on Discord's thread: only pass it on.
void clicked(const std::string &action, const std::string &argument)
{
    if (action == "mod-on" || action == "mod-off")
        host_enable(argument, action == "mod-on");
    else if (action == "mods-folder")
    {
        // opening a folder can take a while, and needs its own thread
        if (HANDLE t = CreateThread(nullptr, 0, [](void *) -> DWORD {
                if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
                {
                    ShellExecuteW(nullptr, L"open", (g_dir / L"mods").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    CoUninitialize();
                }
                return 0;
            }, nullptr, 0, nullptr))
            CloseHandle(t);
    }
    else
        manager_click(action, argument);
}

// Hot reload: Windows tells when the folder changes. It is also read every second, in case the folder was replaced.
DWORD WINAPI themes_thread(void *)
{
    const std::filesystem::path dir = g_dir / L"themes";
    std::vector<ThemeInfo> found;
    HANDLE h = INVALID_HANDLE_VALUE;
    glass_start(g_o, g_discord, log_line, [] { PostMessageW(g_messages, kRefresh, 0, 0); });
    manager_start(g_dir, g_discord, [] { show(nullptr, nullptr, nullptr), PostMessageW(g_messages, kRedraw, 0, 0); }, log_line);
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
            else if (!page_has_buttons())
                log_line("no buttons in the settings tabs for this version of Discord");
            else if (!page_has_mods())
                log_line("no Mods tab for this version of Discord: they are in the BetterPhoenix tab");
            page_on_click(clicked);
            std::error_code ec;
            std::filesystem::create_directories(g_dir / L"themes", ec);
            std::string why;
            g_themes = g_messages && theme_init(g_o, (uint64_t)g_exe, g_cave, why);
            if (!g_themes)
                log_line("themes not available for this version of Discord" + (why.empty() ? "" : ": " + why));
            else
                account_init(g_o, (uint64_t)g_exe, g_cave); // needs what the themes save while Discord draws
            details_init(g_o, (uint64_t)g_exe, g_cave, {write_number, write_date, write_language});
            if (!activity_known())
                log_line("activity setting not available for this version of Discord");
            if (!account_has_buttons())
                log_line("no buttons next to the microphone for this version of Discord: they go to the server list");
            if (!top_has_buttons())
                log_line("no small buttons above the server list for this version of Discord: they go to the bottom of the list");
            if (HANDLE t = g_themes ? CreateThread(nullptr, 0, themes_thread, nullptr, 0, nullptr) : nullptr)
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
    p.update_button = [](uint32_t b, const std::string &l, uint16_t i) { const bool ok = ui_update(b, l.data(), l.size(), i); return PostMessageW(g_messages, kRedrawSoon, 0, 0), ok; };
    p.remove_button = ui_remove;
    if (account_has_buttons() || top_has_buttons())
    {
        static const auto redraw = [] { PostMessageW(g_messages, kRedrawSoon, 0, 0); };
        account_on_click(host_click);
        if (account_has_buttons())
            p.add_account_button = [](const std::string &l, uint16_t i, bool d) { const uint32_t b = account_add(l, i, d); return redraw(), b; };
        if (top_has_buttons())
            p.add_top_button = [](const std::string &l, uint16_t i, bool d) { const uint32_t b = account_add(l, i, d, true); return redraw(), b; };
        p.update_account_button = [](uint32_t b, const std::string &l, uint16_t i, bool d) { const bool ok = account_update(b, l, i, d); return redraw(), ok; };
        p.remove_account_button = [](uint32_t b) { account_remove(b), redraw(); };
    }
    if (panels_known())
    {
        account_on_click(host_click);
        p.set_panel = [](uint32_t id, const Panel *panel) { id = panel_set(id, panel); return PostMessageW(g_messages, kRedrawSoon, 0, 0), id; };
    }
    else
        log_line("mods cannot add lines above the microphone in this version of Discord");
    p.watch_media = [] { media_start(host_players); };
    p.media_command = media_command;
    if (activity_known())
    {
        p.set_activity = [](bool shared) { PostMessageW(g_messages, kActivity, shared, 0); };
        PostMessageW(g_messages, kActivity, 2, 0);
    }
    if (servers_known())
        p.mark_read = [] { PostMessageW(g_messages, kRead, 0, 0); };
    else
        log_line("servers cannot be marked as read by mods in this version of Discord");
    if (g_o.typing_call) // one byte, read by Discord's code each time the text changes
        p.hide_typing = [](bool hidden) { __atomic_store_n(&g_cave->quiet, hidden, __ATOMIC_RELAXED); };
    else
        log_line("typing notices cannot be hidden in this version of Discord");
    if (details_known())
        p.set_details = details_set;
    else
        log_line("mods cannot add server details to tooltips in this version of Discord");
    if (g_o.menu_call)
        p.set_permissions = member_set;
    else
        log_line("mods cannot add to the menu of a member in this version of Discord");
    if (g_o.menu_call && !g_o.room_call)
        log_line("mods cannot add to the menu of a channel in this version of Discord");
    if (g_o.split_call)
        p.set_split = split_set;
    else
        log_line("long messages cannot be split in this version of Discord");
    p.rain = effects_rain;
    p.icons = g_o.icons;
    p.discord_version = discord_version();
    p.mods_changed = [](const std::vector<ModInfo> &mods) { show(&mods, nullptr, nullptr), PostMessageW(g_messages, kRedrawSoon, 0, 0); };
    p.mods_switched = [](const std::string &problem) { show(nullptr, nullptr, nullptr, &problem), PostMessageW(g_messages, kRedrawSoon, 0, 0); };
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
