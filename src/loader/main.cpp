// BetterPhoenix.exe: installs, updates and removes BetterPhoenix, and loads betterphoenix.dll in Discord.
//   BetterPhoenix.exe                     opens the window (window.cpp), which installs the newest release from GitHub. This file
//                                         is enough: the releases also have it alone, as BetterPhoenixSetup.exe
//   BetterPhoenix.exe --install           installs the files that are next to it. The window runs this from the downloaded release
//   BetterPhoenix.exe --watch             no window: puts the mods in Discord every time it starts. Windows runs this
//                                         with the session once BetterPhoenix is installed
//   BetterPhoenix.exe --dev               for tools/build.py --dev: puts the mods of this folder in Discord until it is restarted
//   BetterPhoenix.exe --check [path]      only tells whether this version of Discord is supported
//   BetterPhoenix.exe --theme <link|file> copies a BetterDiscord theme into themes\, with the files it imports
//                                         and its background picture
#include "../common/import.hpp"
#include "../common/locate.hpp"
#include "../common/release.hpp"
#include "../common/theme_edit.hpp"
#include "loader.hpp"
#include "setup.hpp"
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <string>
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>

namespace fs = std::filesystem;
namespace
{
    fs::path g_dir;
    std::string g_said; // the last line: the window and the notifications show it

    [[gnu::format(printf, 1, 2)]] void say(const char *format, ...)
    {
        char b[4096];
        va_list a;
        va_start(a, format);
        vsnprintf(b, sizeof b, format, a);
        va_end(a);
        puts(b);
        g_said = b;
        g_said.erase(0, g_said.find_first_not_of(" \n"));
    }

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
            return TRUE; // the Zed editor has the same window class
        *(Target *)lp = {w, pid, p};
        return FALSE;
    }
} // namespace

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

std::string utf8(const std::wstring &w)
{
    std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr);
    return s;
}
std::wstring wide(const std::string &s)
{
    std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size());
    return w;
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

namespace
{
    // false if the file is missing, damaged, or comes from an older BetterPhoenix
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

    // finds the addresses and keeps them in offsets\: one analysis for each version of Discord
    bool locate(const fs::path &exe, bool force)
    {
        HANDLE f = CreateFileW(exe.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        LARGE_INTEGER size{};
        HANDLE m = f != INVALID_HANDLE_VALUE && GetFileSizeEx(f, &size) ? CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr) : nullptr;
        auto p = m ? (const uint8_t *)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : nullptr;
        bool ok = false;
        if (!p || size.QuadPart < 4096)
            say("Cannot read %s (error %lu)", utf8(exe.wstring()).c_str(), GetLastError());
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
                    say("  Blocked on: %s", l.error().c_str()), say("This version of Discord is not supported yet.");
                else if (FILE *w = _wfopen(out.c_str(), L"wb"))
                {
                    std::string s = bp::to_text(o);
                    ok = fwrite(s.data(), 1, s.size(), w) == s.size();
                    fclose(w);
                    say("Addresses found: %ls", name);
                    if (!l.page_error().empty())
                        say("No settings tab for this version: %s", l.page_error().c_str());
                    if (!l.theme_error().empty())
                        say("No themes for this version: %s", l.theme_error().c_str());
                    if (!l.button_error().empty())
                        say("No buttons in the settings tabs for this version: %s", l.button_error().c_str());
                    if (!l.activity_error().empty())
                        say("Activity setting not available for this version: %s", l.activity_error().c_str());
                    if (!l.account_error().empty())
                        say("No buttons next to the microphone for this version: %s", l.account_error().c_str());
                    if (!l.typing_error().empty())
                        say("Typing notices cannot be hidden in this version: %s", l.typing_error().c_str());
                    if (!l.reading_error().empty())
                        say("Servers cannot be marked as read by mods in this version: %s", l.reading_error().c_str());
                    if (!l.top_error().empty())
                        say("No small buttons above the server list for this version: %s", l.top_error().c_str());
                    if (!l.panel_error().empty())
                        say("No lines above the microphone for this version: %s", l.panel_error().c_str());
                    if (!l.card_error().empty())
                        say("No cards in the settings tabs for this version: %s", l.card_error().c_str());
                    if (!l.menu_error().empty())
                        say("No permissions in the menu of a member for this version: %s", l.menu_error().c_str());
                    if (!l.channel_menu_error().empty())
                        say("No permissions in the menu of a channel for this version: %s", l.channel_menu_error().c_str());
                    if (!l.split_error().empty())
                        say("Long messages cannot be split in this version: %s", l.split_error().c_str());
                    if (!l.details_error().empty())
                        say("No server details for mods in this version: %s", l.details_error().c_str());
                    if (!l.glass_error().empty())
                        say("No picture behind Discord for this version: %s", l.glass_error().c_str());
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

    // https only, redirections included; nothing about the user or this program is sent
    bool download(const std::string &url, std::string &out, size_t limit = bp::kMaxThemeFile)
    {
        say("Downloading %s", url.c_str());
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
                say("  the file is too large.");
            else if (status == 404 || status == 410)
                say("  there is no file at this address. Check the link.");
            else if (status && status != 200)
                say("  the site refused the download (HTTP %lu).", status);
            else if (e == ERROR_WINHTTP_TIMEOUT)
                say("  the site took too long to answer. Try again.");
            else if (e == ERROR_WINHTTP_NAME_NOT_RESOLVED || e == ERROR_WINHTTP_CANNOT_CONNECT)
                say("  cannot reach this site. Check the link and your connection.");
            else
                say("  the download failed (error %lu). Try again.", e);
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
        return (ok && MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) || (say("Cannot write %s", utf8(to.wstring()).c_str()), false);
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
            return say("Neither an https link nor a file: %s", name.c_str()), false;
        const size_t first = css.find_first_not_of(" \t\r\n\xef\xbb\xbf");
        if (first == css.npos || css[first] == '<' || css.find('{') == css.npos || css.size() > bp::kMaxThemeFile)
            return say("This is not a CSS file. On GitHub, use the link of the \"Raw\" button."), false;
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
                return say("  this is not a picture"), false;
            file = to.stem().string() + (pictures ? "-" + std::to_string(pictures + 1) : "") + type;
            pictures++;
            return save(dir / file, s);
        });
        if (!edit.empty())
            css = bp::write_edit(css, edit, edit.picture.empty() ? pictures > 0 : edit.picture != "none");
        if (css.size() > bp::kMaxThemeFile)
            return say("Too large: 4 MB at most."), false;
        if (!save(to, css))
            return false;
        say("Theme installed: %s\nDelete this file, or put \"_\" in front of its name, to disable it.", utf8(to.wstring()).c_str()); // read by manager.cpp
        return true;
    }

    bool inject(const Target &t)
    {
        if (already(t.pid))
            return say("The mods are already in this Discord."), true;
        if (!locate(t.exe, false))
            return false;
        static HMODULE dll = LoadLibraryW((g_dir / L"betterphoenix.dll").c_str());
        HOOKPROC f = dll ? (HOOKPROC)(void *)GetProcAddress(dll, "bp_hook") : nullptr;
        if (!f)
            return say("Cannot load betterphoenix.dll next to BetterPhoenix.exe (error %lu)", GetLastError()), false;
        HANDLE ev[2] = {CreateEventW(nullptr, TRUE, FALSE, L"Local\\BetterPhoenix_ok"),
                        CreateEventW(nullptr, TRUE, FALSE, L"Local\\BetterPhoenix_ko")};
        ResetEvent(ev[0]);
        ResetEvent(ev[1]);
        HHOOK h = SetWindowsHookExW(WH_GETMESSAGE, f, dll, GetWindowThreadProcessId(t.window, nullptr));
        if (!h)
            return say("Windows refused to load the mods (error %lu)", GetLastError()), false;
        DWORD r = WAIT_TIMEOUT;
        for (int i = 0; i < 300 && r == WAIT_TIMEOUT && IsWindow(t.window); i++) // 30 s: the mods need time to load
        {
            PostMessageW(t.window, WM_NULL, 0, 0);
            r = WaitForMultipleObjects(2, ev, FALSE, 100);
        }
        UnhookWindowsHookEx(h);
        CloseHandle(ev[0]);
        CloseHandle(ev[1]);
        if (r == WAIT_OBJECT_0)
            say("The mods are in Discord.");
        else
            say("The mods could not start, Discord was not changed. The reason is in betterphoenix.log.");
        return r == WAIT_OBJECT_0;
    }

    // One balloon near the clock. Returns true if the watcher must stop.
    bool notify(const wchar_t *title, const std::string &text, HANDLE stop)
    {
        HWND w = CreateWindowExW(0, L"STATIC", L"BetterPhoenix", 0, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
        NOTIFYICONDATAW n{};
        n.cbSize = sizeof n, n.hWnd = w, n.uID = 1;
        n.uFlags = NIF_ICON | NIF_TIP | NIF_INFO;
        n.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        n.dwInfoFlags = NIIF_USER;
        wcsncpy(n.szTip, L"BetterPhoenix", 127), wcsncpy(n.szInfoTitle, title, 63), wcsncpy(n.szInfo, wide(text).c_str(), 255);
        const bool shown = Shell_NotifyIconW(NIM_ADD, &n);
        bool asked = false;
        for (const ULONGLONG end = GetTickCount64() + 15000; shown && !asked && GetTickCount64() < end;)
        {
            asked = MsgWaitForMultipleObjects(1, &stop, FALSE, 500, QS_ALLINPUT) == WAIT_OBJECT_0;
            for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);)
                DispatchMessageW(&m);
        }
        Shell_NotifyIconW(NIM_DELETE, &n);
        DestroyWindow(w);
        return asked;
    }
    int watch()
    {
        const setup::Places p = setup::places();
        setup::Watcher me(p);
        if (!me.alone())
            return say("BetterPhoenix is already waiting for Discord."), 0;
        setup::clean(p);
        // A mod that crashes Discord must not do it at every start: after two crashes in a row, the mods stay off
        HANDLE discord = nullptr;
        ULONGLONG since = 0;
        int crashes = 0;
        for (DWORD done = 0; WaitForSingleObject(me.stop(), 2000) != WAIT_OBJECT_0;)
        {
            if (DWORD code = 0; discord && WaitForSingleObject(discord, 0) == WAIT_OBJECT_0)
            {
                crashes = GetExitCodeProcess(discord, &code) && code && GetTickCount64() - since < 60000 ? crashes + 1 : 0;
                CloseHandle(discord), discord = nullptr;
                if (crashes == 2)
                    return notify(L"Mods are off", "Discord crashed twice right after they started. Disable your last mod or look for an update, then click Start in BetterPhoenix.", me.stop()), 0;
            }
            Target t = find();
            if (!t.window || t.pid == done)
                continue;
            if (WaitForSingleObject(me.stop(), 3000) == WAIT_OBJECT_0) // let Discord finish starting
                break;
            done = t.pid;
            if (discord)
                CloseHandle(discord);
            discord = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, t.pid), since = GetTickCount64();
            if (inject(t))
                continue;
            // said once for each version of Discord and of BetterPhoenix, not at every start
            const std::string now = utf8(t.exe.wstring()) + "\n" + kVersion + "\n" + g_said;
            const fs::path note = g_dir / L"offsets" / L"notified.txt";
            std::string before;
            if (IsWindow(t.window) && !(setup::read_file(note, before) && before == now) && setup::write_file(note, now) &&
                notify(L"Discord started without mods", g_said + " Open BetterPhoenix to look for an update.", me.stop()))
                break;
        }
        return 0;
    }
    // Only until Discord is restarted: the installed BetterPhoenix, if any, is paused so that it does not put its own mods back
    int dev()
    {
        const setup::Places p = setup::places();
        if (setup::watching(p))
        {
            if (!setup::stop_watcher(p))
                return say("The installed BetterPhoenix is busy. Try again in a moment."), 1;
            say("The installed BetterPhoenix is paused. To turn it back on, open it and click Start, or restart Windows.");
        }
        Target t = find();
        const bool wait = !t.window || already(t.pid);
        if (t.window && wait)
            say("This Discord already has mods: quit it completely and open it again. Waiting...");
        else if (wait)
            say("Waiting for Discord...");
        for (; !t.window || already(t.pid); t = find())
            Sleep(500);
        if (wait)
            Sleep(3000); // let Discord finish starting
        if (!inject(t))
            return 1;
        return say("Mods of %s: save a file and it reloads. Quit Discord and open it again to get it back without mods.", utf8((g_dir / L"mods").wstring()).c_str()), 0;
    }
    // A program with a window has no console: borrow the one it was started from, unless its output already goes somewhere
    void console()
    {
        SetConsoleOutputCP(CP_UTF8);
        if (!GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) && AttachConsole(ATTACH_PARENT_PROCESS))
        {
            SetConsoleOutputCP(CP_UTF8);
            if (freopen("CONOUT$", "w", stdout))
                puts("");
        }
        setvbuf(stdout, nullptr, _IONBF, 0);
    }
} // namespace

#define BP_STR2(x) #x
#define BP_STR(x) BP_STR2(x)
#ifdef BP_VERSION
const char *const kVersion = BP_STR(BP_VERSION);
#else
const char *const kVersion = "dev";
#endif

namespace
{
#ifdef BP_TEST
    constexpr const char *kFirst = "1.0.0-beta.1";
#else
    constexpr const char *kFirst = "1.0.0-beta.4"; // the older ones cannot install themselves
#endif
    bool newest(bp::Release &r, std::string &why)
    {
        std::string json;
        if (!download(std::string(bp::kReleases), json, 8 << 20))
            return why = "Cannot reach the releases on GitHub: " + g_said, false;
        r = bp::newest_release(json);
        return (!r.version.empty() && bp::compare_versions(kFirst, r.version) <= 0) || (why = "GitHub has no release to install yet. Try again later.", false);
    }
    bool newer(const bp::Release &r)
    {
        const std::string now = setup::installed_version(setup::places());
        return bp::is_version(now) && bp::compare_versions(now, r.version) < 0; // a "dev" build is never replaced
    }
} // namespace
bool check_update(std::string &version, std::string &why)
{
    bp::Release r;
    if (!newest(r, why))
        return false;
    version = newer(r) ? r.version : "";
    return true;
}
bool install_newest(std::string &version, std::string &why)
{
    bp::Release r;
    std::string zip, hash;
    if (!newest(r, why))
        return false;
    if (!download(r.hash, hash, 4096) || !download(r.zip, zip, 64 << 20))
        return why = "The download failed: " + g_said, false;
    if (hash = bp::read_hash(hash); hash.empty() || setup::sha256(zip) != hash)
        return why = "The downloaded file is damaged, nothing was changed. Try again in a few minutes.", false;
    const setup::Places p = setup::places();
    const bool first = setup::installed_version(p).empty();
    const fs::path folder = p.home / L"update";
    std::error_code ec;
    fs::remove_all(folder, ec);
    DWORD code = 1;
    const fs::path exe = folder / L"BetterPhoenix" / L"BetterPhoenix.exe"; // every release must keep this place, --install and --updated
    bool ok = setup::write_file(folder / L"update.zip", zip) && setup::unzip(folder / L"update.zip", folder) && fs::exists(exe, ec);
#ifdef BP_TEST
    fs::copy_file(_wgetenv(L"BP_TEST_NEXT"), exe, fs::copy_options::overwrite_existing, ec);
#endif
    if (!ok)
        why = "The files could not be extracted, nothing was changed. An antivirus may be blocking them.";
    else if (!setup::run(exe, L"--install", 120000, code) || code) // the new version knows how to install itself
        why = "Version " + r.version + " could not be installed. Close Discord and try again.", ok = false;
    if (ok && first)
        setup::bring_user_files(p, g_dir);
    fs::remove_all(folder, ec);
    fs::remove(p.home, ec); // only if it is empty: nothing was installed
    version = r.version;
    return ok;
}

int wmain(int argc, wchar_t **argv)
{
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    g_dir = fs::path(self).parent_path();
    const std::wstring mode = argc > 1 ? argv[1] : L"";
    if (mode.empty() || mode == L"--updated")
        return window_main(!mode.empty());
    if (mode == L"--watch")
        return watch();
    console();
    if (mode == L"--install")
    {
        std::string why;
        if (!setup::install(setup::places(), g_dir, kVersion, why))
            return say("%s", why.c_str()), 1;
        return say("BetterPhoenix %s is installed. It starts with Windows and puts the mods in Discord.", kVersion), 0;
    }
    if (mode == L"--check")
    {
        const fs::path exe = argc > 2 ? fs::path(argv[2]) : installed();
        say("Reading %s", utf8(exe.wstring()).c_str());
        return locate(exe, true) ? (say("This version of Discord is supported."), 0) : 1;
    }
    if (mode == L"--theme" && argc == 3)
        return import_theme(argv[2]) ? 0 : 1;
    if (mode == L"--dev")
        return dev();
    say("BetterPhoenix.exe [--install | --watch | --dev | --check [Discord.exe] | --theme <https link or .css file>]");
    return 2;
}
