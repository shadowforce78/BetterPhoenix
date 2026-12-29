#include "manager.hpp"
#include "../common/import.hpp"
#include "../common/theme_edit.hpp"
#include "css.hpp"
#include "dialogs.hpp"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <shellapi.h>

namespace fs = std::filesystem;
namespace
{
constexpr size_t kMaxFile = 4 << 20;

fs::path g_dir, g_themes; // folder of BetterPhoenix, and themes in it
HWND g_discord;
void (*g_changed)();
void (*g_log)(const std::string &);

std::mutex g_lock; // all that follows
std::condition_variable g_wake;
std::deque<std::pair<std::string, std::string>> g_clicks;
std::string g_status, g_editing, g_deleting; // message for the user; file in the editor; file whose deletion must be confirmed
bp::ThemeEdit g_edit;
bool g_picture; // the theme in the editor shows a picture

std::string utf8(const fs::path &p)
{
    const auto s = p.u8string();
    return {s.begin(), s.end()};
}
fs::path path(const std::string &file) { return g_themes / fs::path(std::u8string(file.begin(), file.end())); }

void say(const std::string &s)
{
    {
        std::lock_guard l(g_lock);
        g_status = s;
    }
    g_changed();
}
bool failed(const std::string &s)
{
    g_log("themes: " + s);
    say(s);
    return false;
}

bool load(const fs::path &p, std::string &s)
{
    s.clear();
    FILE *f = _wfopen(p.c_str(), L"rb");
    if (!f)
        return false;
    char b[8192];
    for (size_t n; s.size() <= kMaxFile && (n = fread(b, 1, sizeof b, f)) > 0;)
        s.append(b, n);
    fclose(f);
    return s.size() <= kMaxFile;
}
bool save(const fs::path &to, const std::string &s) // Discord never reads half a file
{
    const fs::path tmp = fs::path(to) += L".tmp";
    FILE *f = _wfopen(tmp.c_str(), L"wb");
    bool ok = f && fwrite(s.data(), 1, s.size(), f) == s.size();
    ok = f && !fclose(f) && ok;
    if (ok)
        for (int i = 0; i < 10; i++, Sleep(50)) // the reload may be reading the file
            if (MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING))
                return true;
    DeleteFileW(tmp.c_str());
    return failed("Cannot write " + utf8(to.filename()) + ".");
}
bool recycle(const fs::path &p)
{
    std::wstring from = p.wstring();
    from.push_back(0); // a list, ended by an empty name
    SHFILEOPSTRUCTW o{};
    o.wFunc = FO_DELETE, o.pFrom = from.c_str(), o.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    return !SHFileOperationW(&o) && !o.fAnyOperationsAborted;
}

std::vector<std::string> list()
{
    std::vector<std::string> v;
    std::error_code ec;
    for (fs::directory_iterator it(g_themes, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".css" && it->is_regular_file(ec))
            v.push_back(utf8(it->path().filename()));
    std::sort(v.begin(), v.end());
    return v;
}
bool known(const std::string &file) // a click may be older than the folder
{
    const auto v = list();
    return std::find(v.begin(), v.end(), file) != v.end() || failed("This theme is not there any more.");
}
std::string plain(const std::string &file) { return file.substr(std::min(file.find_first_not_of('_'), file.size())); }

// "_" in front of the name disables a theme. Gives the new name.
bool turn(std::string &file, bool on)
{
    const std::string to = on ? plain(file) : "_" + plain(file);
    if (to == file)
        return true;
    std::error_code ec;
    if (to.empty() || to == ".css" || fs::exists(path(to), ec))
        return failed("Another file is already called " + to + ".");
    for (int i = 0; i < 10; i++, Sleep(50))
        if (MoveFileExW(path(file).c_str(), path(to).c_str(), 0))
        {
            std::lock_guard l(g_lock);
            if (g_editing == file)
                g_editing = to;
            file = to;
            return true;
        }
    return failed("Cannot rename " + file + ".");
}
// One theme at a time: two of them would fight over the same colours. Renaming files by hand still allows several.
bool use_only(std::string &file)
{
    for (std::string other : list())
        if (other != file && other[0] != '_' && !turn(other, false))
            return false;
    return turn(file, true);
}

std::string name_of(const std::string &file)
{
    std::string css;
    load(path(file), css);
    const Css c(css);
    return c.name.empty() ? plain(file) : c.name;
}
bool shows_picture(const std::string &css, const bp::ThemeEdit &e)
{
    if (!e.picture.empty())
        return e.picture != "none";
    std::error_code ec;
    const std::string own = Css(bp::without_edit(css)).picture();
    return bp::plain_file(own) && fs::exists(path(own), ec);
}
bool open_editor(std::string file)
{
    std::string css;
    if (!use_only(file) || !load(path(file), css))
        return failed("Cannot open " + file + ".");
    const bp::ThemeEdit e = bp::read_edit(css);
    const bool picture = shows_picture(css, e);
    std::lock_guard l(g_lock);
    g_editing = file, g_edit = e, g_picture = picture, g_status.clear();
    return true;
}
// Changes the theme in the editor
bool change(const std::function<void(bp::ThemeEdit &)> &f)
{
    std::string file, css;
    {
        std::lock_guard l(g_lock);
        file = g_editing;
    }
    if (file.empty() || !load(path(file), css))
        return failed("This theme is not there any more.");
    bp::ThemeEdit e = bp::read_edit(css);
    f(e);
    const bool picture = shows_picture(css, e);
    if (!save(path(file), bp::write_edit(css, e, picture)))
        return false;
    {
        std::lock_guard l(g_lock);
        g_edit = e, g_picture = picture, g_status.clear();
    }
    g_changed();
    return true;
}

std::string trim(std::string s)
{
    s.erase(0, std::min(s.find_first_not_of(" \t\r\n"), s.size()));
    s.erase(s.find_last_not_of(" \t\r\n") + 1);
    return s;
}
std::string free_name(std::string base) // base ends with .css
{
    base = base.substr(0, base.size() - 4);
    std::error_code ec;
    for (int i = 1;; i++)
    {
        const std::string f = base + (i > 1 ? "-" + std::to_string(i) : "") + ".css";
        if (!fs::exists(path(f), ec) && !fs::exists(path("_" + f), ec))
            return f;
    }
}
void create()
{
    std::string name = "My theme";
    if (!ask_text(g_discord, L"Create a theme", L"Name of your theme:", L"Create", name))
        return;
    name = bp::clean_name(name);
    if (name.empty())
        name = "My theme";
    const std::string file = free_name(bp::theme_file_name(name + ".css"));
    if (save(path(file), bp::new_theme(name)) && open_editor(file))
        say("Theme created. Every change is applied right away.");
}

// Runs BetterPhoenix.exe --theme: this DLL has no network code. `from` is an https link or a path.
bool import(const std::string &from)
{
    if (from.find_first_of("\"\r\n\t") != from.npos || from.size() > 4000)
        return failed("This link is not valid.");
    say("Downloading...");
    std::vector<std::string> before = list();
    const std::wstring exe = (g_dir / L"BetterPhoenix.exe").wstring();
    std::wstring line = L"\"" + exe + L"\" --theme \"" + fs::path(std::u8string(from.begin(), from.end())).wstring() + L"\"";
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE in, out;
    if (!CreatePipe(&in, &out, &sa, 0))
        return failed("Cannot start the download.");
    SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
    // only this handle is given to the program: Discord may have others that can be inherited
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = out;
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<uint8_t> attributes(size);
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)attributes.data();
    PROCESS_INFORMATION pi{};
    const bool started = InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size) &&
                         UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &out, sizeof out, nullptr, nullptr) &&
                         CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, g_dir.c_str(),
                                        &si.StartupInfo, &pi);
    CloseHandle(out);
    if (!started)
    {
        CloseHandle(in);
        return failed("BetterPhoenix.exe was not found next to betterphoenix.dll.");
    }
    std::string said;
    char b[1024];
    for (DWORD n; ReadFile(in, b, sizeof b, &n, nullptr) && n;) // until the program ends; its downloads have time limits
        if (said.size() < 65536)
            said.append(b, n);
    DWORD code = 1;
    WaitForSingleObject(pi.hProcess, 5000);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread), CloseHandle(pi.hProcess), CloseHandle(in);
    std::vector<std::string> lines;
    for (size_t i = 0; i < said.size();)
    {
        const size_t e = std::min(said.find('\n', i), said.size());
        std::string l = said.substr(i, e - i);
        l.erase(l.find_last_not_of("\r ") + 1);
        if (!l.empty())
            lines.push_back(l);
        i = e + 1;
    }
    constexpr std::string_view kDone = "Theme installed: ";
    std::string file;
    for (auto &l : lines)
    {
        g_log("import: " + l);
        if (l.starts_with(kDone))
            file = l.substr(l.find_last_of("/\\") + 1);
    }
    if (code || file.empty())
    {
        std::string why = lines.empty() ? "no answer" : lines.back();
        why.erase(0, why.find_first_not_of(' '));
        return failed("Import failed: " + why);
    }
    // the same theme, disabled before: replaced by the new one
    if (std::find(before.begin(), before.end(), "_" + file) != before.end())
        recycle(path("_" + file));
    if (!use_only(file))
        return false;
    say(name_of(file) + " is installed and enabled.");
    return true;
}
void import_link()
{
    std::string link = clipboard_text();
    link = trim(link);
    if (!bp::https(link) || link.size() > 2000 || link.find_first_of(" \t\r\n") != link.npos)
        link.clear(); // whatever was copied, it is none of our business
    if (!ask_text(g_discord, L"Add a theme from a link", L"Link of the .css file (https):", L"Download", link))
        return;
    link = trim(link);
    if (!bp::https(link) || link.find_first_of(" \"") != link.npos)
        failed("This is not an https link.");
    else
        import(link);
}

void pick(const std::string &which)
{
    auto field = [&](bp::ThemeEdit &e) -> std::string & { return which == "accent" ? e.accent : which == "background" ? e.background : e.text; };
    bp::ThemeEdit before;
    {
        std::lock_guard l(g_lock);
        before = g_edit;
    }
    const std::string old = field(before);
    uint32_t c = !old.empty() ? bp::to_rgb(old) : which == "accent" ? 0x5865f2 : which == "background" ? 0x1a1a1e : 0xf2f3f5;
    auto set = [&](const std::string &v) { change([&](bp::ThemeEdit &e) { field(e) = v; }); };
    if (ask_color(g_discord, c, [&](uint32_t live) { set(bp::to_hex(live)); }))
        set(bp::to_hex(c));
    else
        set(old);
}
void type_color(const std::string &which)
{
    auto field = [&](bp::ThemeEdit &e) -> std::string & { return which == "accent" ? e.accent : which == "background" ? e.background : e.text; };
    std::string s;
    {
        std::lock_guard l(g_lock);
        s = field(g_edit);
    }
    if (!ask_text(g_discord, L"Colour", L"Code of the colour, such as #7c5cff:", L"Apply", s))
        return;
    s = trim(s);
    uint32_t c; // everything a theme file may contain is understood: #abc, rgb(1, 2, 3), tomato
    if (css_color(s, c) || css_color("#" + s, c))
        change([&](bp::ThemeEdit &e) { field(e) = bp::to_hex(c >> 8); });
    else
        failed("\"" + s.substr(0, 40) + "\" is not a colour. Example: #7c5cff.");
}
void pick_picture()
{
    std::wstring from;
    if (!ask_file(L"Picture behind Discord", L"Pictures\0*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.gif\0", from))
        return;
    std::string file, ext = utf8(fs::path(from).extension());
    for (char &c : ext)
        c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
    if (ext != ".jpg" && ext != ".jpeg" && ext != ".png" && ext != ".webp" && ext != ".bmp" && ext != ".gif")
        return (void)failed("This is not a picture that can be used.");
    {
        std::lock_guard l(g_lock);
        file = plain(g_editing);
    }
    // a copy, with a new name each time: the previous one may be on screen
    const std::string stem = file.substr(0, file.size() - 4);
    std::error_code ec;
    std::string to;
    for (int i = 1; to.empty() || fs::exists(path(to), ec); i++)
        to = stem + "-picture" + (i > 1 ? std::to_string(i) : "") + ext;
    if (!bp::plain_file(to) || !CopyFileW(from.c_str(), path(to).c_str(), TRUE))
        return (void)failed("Cannot copy the picture to the themes folder.");
    change([&](bp::ThemeEdit &e) { e.picture = to; });
}

void remove(const std::string &file)
{
    const std::string name = name_of(file), stem = plain(file).substr(0, plain(file).size() - 4);
    if (!recycle(path(file)))
        return (void)failed("Cannot delete " + file + ".");
    // its pictures: files called like the theme that no other theme names
    std::string others, css;
    for (auto &o : list())
        if (load(path(o), css))
            others += css;
    std::error_code ec;
    std::vector<fs::path> pictures;
    for (fs::directory_iterator it(g_themes, ec), end; !ec && it != end; it.increment(ec))
    {
        const std::string f = utf8(it->path().filename());
        if (it->path().extension() != ".css" && it->is_regular_file(ec) && (f.starts_with(stem + ".") || f.starts_with(stem + "-picture")) &&
            others.find(f) == others.npos)
            pictures.push_back(it->path());
    }
    for (auto &p : pictures)
        recycle(p);
    say(name + " is in the recycle bin.");
}

void run(const std::string &action, std::string file)
{
    {
        std::lock_guard l(g_lock);
        g_deleting.clear();
        g_status.clear();
    }
    if (action == "create")
        create();
    else if (action == "link")
        import_link();
    else if (action == "file")
    {
        if (std::wstring from; ask_file(L"Add a theme", L"BetterDiscord themes (*.css)\0*.css\0", from))
            import(utf8(from));
    }
    else if (action == "folder")
        ShellExecuteW(nullptr, L"open", g_themes.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    else if (action == "done")
    {
        std::lock_guard l(g_lock);
        g_editing.clear();
    }
    else if (action == "color")
        pick(file);
    else if (action == "code")
        type_color(file);
    else if (action == "own") // back to the colour of the theme
        change([&](bp::ThemeEdit &e) { (file == "accent" ? e.accent : file == "background" ? e.background : e.text).clear(); });
    else if (action == "picture")
        pick_picture();
    else if (action == "nopicture")
        change([](bp::ThemeEdit &e) { e.picture = "none"; });
    else if (action == "ownpicture")
        change([](bp::ThemeEdit &e) { e.picture.clear(); });
    else if (action == "veil")
        change([&](bp::ThemeEdit &e) { e.veil = std::clamp((e.veil < 0 ? bp::kDefaultVeil : e.veil) + (file == "more" ? 10 : -10), 0, 100); });
    else if (!known(file))
        ;
    else if (action == "on")
    {
        if (use_only(file))
            say(name_of(file) + " is enabled.");
    }
    else if (action == "off")
    {
        if (turn(file, false))
            say(name_of(file) + " is disabled.");
    }
    else if (action == "edit")
        open_editor(file);
    else if (action == "text")
        ShellExecuteW(nullptr, nullptr, L"notepad.exe", (L"\"" + path(file).wstring() + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
    else if (action == "rename")
    {
        std::string name = name_of(file), css;
        if (ask_text(g_discord, L"Rename the theme", L"New name:", L"Rename", name) && !(name = bp::clean_name(name)).empty() && load(path(file), css))
            save(path(file), bp::rename_theme(css, name));
    }
    else if (action == "delete")
    {
        std::lock_guard l(g_lock);
        g_deleting = file;
    }
    else if (action == "really")
        remove(file);
    g_changed();
}

DWORD WINAPI worker(void *)
{
    if (const auto c = GetWindowDpiAwarenessContext(g_discord))
        SetThreadDpiAwarenessContext(c);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    for (;;)
    {
        std::pair<std::string, std::string> c;
        {
            std::unique_lock l(g_lock);
            g_wake.wait(l, [] { return !g_clicks.empty(); });
            c = std::move(g_clicks.front());
            g_clicks.pop_front();
        }
        run(c.first, c.second);
        std::lock_guard l(g_lock);
        g_clicks.clear(); // clicks made while a window was open were about an older tab
    }
}
using Look = PageButton;
PageLine buttons(std::vector<PageButton> b) { return {0, "", std::move(b)}; }

void warn_gradient(std::vector<PageLine> &v)
{
    v.push_back({bp::kTextTitle, "\xe2\x9a\xa0\xef\xb8\x8f Most of your theme's colours are hidden"});
    v.push_back({bp::kTextBody, "Discord is using one of its gradient themes, which computes its own colours. To see yours, open Appearance in "
                                "Discord's settings and choose one of the standard themes."});
}
PageCard banner(const std::string &title, const std::string &text)
{
    PageCard c;
    c.shape = PageCard::kBanner, c.title = title, c.text = text, c.from = 0xbe185d, c.to = 0xc2410c;
    return c;
}
void editor(std::vector<PageLine> &v, const ThemeInfo &theme, bool gradient)
{
    v.push_back({0, "", {}, banner("Editing " + theme.name, "Discord changes as you choose. The original theme is kept: any setting can go back to it.")});
    if (!g_status.empty())
        v.push_back({bp::kTextBody, g_status});
    if (gradient)
        warn_gradient(v);
    auto setting = [&](const char *title, const std::string &about, std::vector<PageButton> b, std::optional<uint32_t> sample = {})
    {
        PageCard c;
        c.shape = PageCard::kRow, c.title = title, c.about = about;
        if (sample)
            c.tile = true, c.from = c.to = *sample;
        v.push_back({0, "", std::move(b), c});
    };
    auto color = [&](const char *title, const char *key, const std::string &now, const char *none, uint32_t sample)
    {
        std::vector<PageButton> b{{"Choose", "color", key}, {"Type a code", "code", key}};
        if (!now.empty())
            b.push_back({"Reset", "own", key});
        setting(title, now.empty() ? none : now, std::move(b), now.empty() ? sample : bp::to_rgb(now));
    };
    color("Accent", "accent", g_edit.accent, "Buttons, links, mentions", theme.accent);
    color("Background", "background", g_edit.background, "Colour of the theme", theme.background);
    color("Text", "text", g_edit.text, g_edit.background.empty() ? "Colour of the theme" : "Chosen to be readable", theme.text);
    std::vector<PageButton> b{{"Choose", "picture", ""}};
    if (g_picture)
        b.push_back({"No picture", "nopicture", ""});
    if (!g_edit.picture.empty())
        b.push_back({"Reset", "ownpicture", ""});
    setting("Picture behind Discord", !g_picture ? "None" : g_edit.picture.empty() ? "Picture of the theme" : g_edit.picture, std::move(b));
    if (g_picture)
        setting("Veil over the picture", (g_edit.veil < 0 ? "Default" : std::to_string(g_edit.veil) + " %") + std::string(". Stronger: text is easier to read"),
                {{"Lighter", "veil", "less"}, {"Stronger", "veil", "more"}});
    v.push_back(buttons({{"Done", "done", "", Look::kPrimary}, {"Rename", "rename", g_editing}, {"Edit the file", "text", g_editing}}));
}
} // namespace

void manager_click(const std::string &action, const std::string &argument)
{
    std::lock_guard l(g_lock);
    if (g_clicks.size() < 4)
        g_clicks.emplace_back(action, argument);
    g_wake.notify_one();
}

void manager_start(const fs::path &folder, HWND discord, void (*changed)(), void (*log)(const std::string &))
{
    g_dir = folder, g_themes = folder / L"themes", g_discord = discord, g_changed = changed, g_log = log;
    if (!page_has_buttons())
        return;
    if (HANDLE t = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr))
        CloseHandle(t);
}

std::vector<PageLine> manager_page(const std::vector<ThemeInfo> &themes, const std::string &note, bool gradient)
{
    std::vector<PageLine> v;
    std::lock_guard l(g_lock);
    const auto now = std::find_if(themes.begin(), themes.end(), [](const ThemeInfo &t) { return !g_editing.empty() && t.file == g_editing; });
    if (now != themes.end())
    {
        editor(v, *now, gradient);
        return v;
    }
    const auto active = std::count_if(themes.begin(), themes.end(), [](const ThemeInfo &t) { return t.enabled; });
    v.push_back({0, "", {}, banner("Themes", "Create your own, or add one made for BetterDiscord: its colours and its background picture are applied.")});
    if (!g_status.empty())
        v.push_back({bp::kTextBody, g_status});
    if (page_has_buttons())
        v.push_back(buttons({{"Create a theme", "create", "", Look::kPrimary}, {"Add from a link", "link", ""}, {"Add a file", "file", ""}, {"Open the folder", "folder", ""}}));
    else
        v.push_back({bp::kTextSmall, "To add a theme, run: BetterPhoenix.exe --theme <link>. Put _ in front of the name of a file to disable it. Folder: " + utf8(g_themes)});
    if (active && gradient)
        warn_gradient(v);
    if (themes.empty())
        v.push_back({bp::kTextTitle, "No themes yet"});
    // By name: a theme must not move when it is enabled, which renames its file
    std::vector<const ThemeInfo *> list;
    for (auto &t : themes)
        list.push_back(&t);
    std::stable_sort(list.begin(), list.end(), [](auto *x, auto *y) { return _stricmp(x->name.c_str(), y->name.c_str()) < 0; });
    for (const ThemeInfo *t : list)
    {
        PageCard c;
        c.title = t->name, c.about = (t->version.empty() ? "" : "v" + t->version) + (t->author.empty() ? "" : (t->version.empty() ? "by " : " by ") + t->author);
        if (c.about.empty())
            c.about = t->file;
        if (t->enabled)
            c.text = std::to_string(t->direct + t->mapped) + " colours changed" + (t->picture.empty() ? "" : ", " + t->picture) + ".";
        c.state = t->enabled ? PageCard::kOn : PageCard::kOff, c.pill = t->enabled ? "Enabled" : "";
        c.preview = true, c.accent = t->accent, c.background = t->background, c.ink = t->text;
        PageLine l{0, "", {}, c};
        if (g_deleting == t->file)
            l.buttons = {{"Delete this theme", "really", t->file, Look::kDanger}, {"Keep it", "keep", t->file}};
        else
            l.buttons = {{t->enabled ? "Disable" : "Enable", t->enabled ? "off" : "on", t->file, t->enabled ? Look::kSecondary : Look::kPrimary},
                         {"Edit", "edit", t->file},
                         {"Delete", "delete", t->file, Look::kDangerSoft}};
        v.push_back(std::move(l));
    }
    if (active && !note.empty())
        v.push_back({bp::kTextSmall, note});
    return v;
}
