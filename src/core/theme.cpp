// How custom themes work:
//  1. Discord's four built-in themes are a static table { header, colours[752], saturation, id }, filled once at startup
//     from a JSON file embedded in the exe. Three small functions read it.
//  2. These three functions now read the table through a pointer in our cave. A theme is a copy of the table with other
//     colours. As everywhere, what is published is never modified nor freed: Discord keeps pointers to it.
//  3. Discord only looks at the table when its appearance settings change. theme_refresh calls that same function.
#include "theme.hpp"
#include "css.hpp"
#include <algorithm>
#include <atomic>
#include <cstdlib>

namespace fs = std::filesystem;
namespace
{
constexpr uint32_t kHeader = 0x60; // checked by the locator
constexpr size_t kMaxFile = 4 << 20, kMaxFiles = 32;

bp::Offsets g_o;
uint64_t g_base;
bp::Cave *g_cave;
std::vector<std::string_view> g_names;
const uint8_t *g_original;
fs::path g_picture;
std::atomic<const uint8_t *> g_opaque, g_glass; // tables of the last scan; the second one only with a picture
std::string g_seen = "?", g_failed; // fingerprints of the folder: last one applied, last one that could not be read

template <class T> T read(const void *p)
{
    T v;
    memcpy(&v, p, sizeof v);
    return v;
}
void publish(const uint8_t *table, const uint8_t *glass = nullptr)
{
    g_opaque = table, g_glass = glass;
    std::atomic_ref<uint64_t>(g_cave->themes).store((uint64_t)table, std::memory_order_release);
}

// Compares every colour in memory with the embedded JSON: proves the order, the format and that the table is filled.
bool verify(std::string &why)
{
    std::string_view json((const char *)(g_base + g_o.theme_json), g_o.theme_json_size);
    for (int t = 0; t < kThemeCount; t++)
    {
        size_t p = json.find("\"colors\": {");
        if (p == std::string_view::npos)
            return why = "embedded themes: unexpected format", false;
        json.remove_prefix(p + 11);
        const uint32_t *c = (const uint32_t *)(g_original + t * g_o.theme_size + kHeader);
        for (size_t i = 0; i < g_names.size(); i++)
        {
            // next line: "name": "#rrggbbaa", in the same order as the table
            const std::string key = "\"" + std::string(g_names[i]) + "\": \"#";
            p = json.find('"');
            if (p == std::string_view::npos || json.compare(p, key.size(), key) || json.size() - p < key.size() + 9 ||
                strtoul(std::string(json.substr(p + key.size(), 8)).c_str(), nullptr, 16) != c[i])
                return why = "colour " + std::string(g_names[i]) + " is not where it was expected", false;
            json.remove_prefix(p + key.size() + 9);
        }
        if (g_original[(t + 1) * g_o.theme_size - 4] != t)
            return why = "embedded themes: unexpected order", false;
    }
    return true;
}

bool load(const fs::path &p, std::string &s)
{
#ifdef _WIN32
    FILE *f = _wfopen(p.c_str(), L"rb");
#else
    FILE *f = fopen(p.c_str(), "rb");
#endif
    if (!f)
        return false;
    char b[8192];
    for (size_t n; s.size() <= kMaxFile && (n = fread(b, 1, sizeof b, f)) > 0;)
        s.append(b, n);
    fclose(f);
    return s.size() <= kMaxFile;
}
std::string utf8(const fs::path &p)
{
    const auto s = p.u8string();
    return {s.begin(), s.end()};
}
bool is_picture(const fs::path &p)
{
    std::string e = utf8(p.extension());
    for (char &c : e)
        c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return e == ".jpg" || e == ".jpeg" || e == ".png" || e == ".webp" || e == ".bmp" || e == ".gif";
}
// The file of --background-image: only a plain name, in the themes folder. A theme must not make Discord open anything else.
fs::path picture(const fs::path &folder, const ThemeInfo &i, const std::string &url, std::string &said)
{
    std::error_code ec;
    if (url.starts_with("https://") || url.starts_with("http://") || url.starts_with("//"))
        said = "picture not downloaded yet, run: BetterPhoenix.exe --theme \"themes\\" + i.file + "\"";
    else if (url.find_first_of("/\\:") != url.npos || url[0] == '.')
        said = "picture ignored, only a file of the themes folder can be used";
    else if (const fs::path p = folder / fs::path(std::u8string(url.begin(), url.end())); is_picture(p) && fs::is_regular_file(p, ec))
        return said = "picture " + url, p;
    else
        said = "picture " + url + " not found in the themes folder";
    return {};
}
} // namespace

bool theme_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave, std::string &why)
{
    why.clear();
    if (!o.theme_table)
        return false;
    g_o = o, g_base = base, g_cave = cave;
    if (read<uint32_t>((const void *)(base + o.theme_once))) // 0 = done
        return why = "Discord has not loaded its themes yet", false;
    g_original = (const uint8_t *)(base + o.theme_table);
    g_names.clear();
    for (uint32_t i = 0; i < o.theme_colors; i++)
    {
        const auto e = (const uint64_t *)(base + o.theme_names) + 2 * i;
        g_names.emplace_back((const char *)e[0], e[1]);
    }
    if (!verify(why))
        return false;
    publish(g_original);
    return true;
}

bool theme_scan(const fs::path &folder, std::vector<ThemeInfo> &found, const std::function<void(const std::string &)> &log)
{
    std::vector<fs::path> files, pictures;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
        if (const fs::path &p = it->path(); p.extension() == ".css" && it->is_regular_file(ec))
            files.push_back(p);
        else if (is_picture(p))
            pictures.push_back(p);
    std::sort(files.begin(), files.end());
    std::sort(pictures.begin(), pictures.end());
    files.resize(std::min(files.size(), kMaxFiles));
    pictures.insert(pictures.begin(), files.begin(), files.end());
    std::string seen;
    for (auto &p : pictures)
        seen += utf8(p) + "|" + std::to_string((long long)fs::last_write_time(p, ec).time_since_epoch().count()) + "|" +
                std::to_string((long long)fs::file_size(p, ec)) + "\n";
    if (seen == g_seen)
        return false;
    const bool first = g_seen == "?";
    std::vector<ThemeInfo> all;
    std::vector<std::string> lines; // logged at the end: a file that stays unreadable must not fill the log
    const size_t size = (size_t)g_o.theme_size * kThemeCount;
    uint8_t *table = (uint8_t *)malloc(size * 2), *glass = table + size; // the second half is for a window with a picture behind
    if (!table)
        return false;
    memcpy(table, g_original, size);
    memcpy(glass, g_original, size);
    fs::path shown;
    for (auto &p : files)
    {
        ThemeInfo i;
        i.file = utf8(p.filename());
        i.enabled = i.file[0] != '_';
        std::string text;
        if (!load(p, text))
        {
            // An editor may be saving it: keep the current colours, and look again next time
            if (g_failed != seen)
                log("theme " + i.file + ": cannot be read, or larger than 4 MB");
            g_failed = seen;
            free(table);
            return false;
        }
        const Css css(text);
        for (int t = 0; t < kThemeCount && i.enabled; t++)
        {
            const size_t at = t * (size_t)g_o.theme_size + kHeader;
            const auto r = css.apply(t, g_names, (const uint32_t *)(g_original + at), (uint32_t *)(table + at));
            css.apply(t, g_names, (const uint32_t *)(g_original + at), (uint32_t *)(glass + at), true);
            i.direct = std::max(i.direct, r.direct), i.mapped = std::max(i.mapped, r.mapped);
        }
        // what its card shows, enabled or not
        const auto *dark = (const uint32_t *)(g_original + kDark * (size_t)g_o.theme_size + kHeader);
        std::vector<uint32_t> own(dark, dark + g_names.size());
        css.apply(kDark, g_names, dark, own.data());
        for (auto [name, to] : {std::pair{"background-brand", &i.accent}, {"background-base-lower", &i.background}, {"text-default", &i.text}})
            if (const auto n = std::lower_bound(g_names.begin(), g_names.end(), std::string_view(name)); n != g_names.end() && *n == name)
                *to = own[n - g_names.begin()] >> 8;
        if (const std::string url = css.picture(); !url.empty())
            if (fs::path p = picture(folder, i, url, i.picture); i.enabled && !p.empty())
                shown = std::move(p);
        i.name = css.name.empty() ? i.file : css.name, i.version = css.version, i.author = css.author;
        if (i.enabled)
            lines.push_back("theme " + i.file + ": " + std::to_string(i.direct) + " colours set by name, " + std::to_string(i.mapped) + " deduced" +
                            (i.picture.empty() ? "" : "; " + i.picture) +
                            (css.imports ? "; " + std::to_string(css.imports) + " @import not followed, import it with BetterPhoenix.exe --theme" : ""));
        all.push_back(std::move(i));
    }
    for (auto &l : lines)
        log(l);
    g_seen = seen, found = std::move(all), g_picture = shown;
    for (int t = 0; t < kThemeCount; t++)
        css_veil(g_names, (uint32_t *)(glass + t * (size_t)g_o.theme_size + kHeader));
    if (std::none_of(found.begin(), found.end(), [](const ThemeInfo &i) { return i.enabled; }))
    {
        free(table); // never published
        publish(g_original);
        return !first || !found.empty();
    }
    publish(table, shown.empty() ? nullptr : glass);
    return true;
}

fs::path theme_picture() { return g_picture; }

int theme_gradient()
{
    // same precautions as theme_refresh; this only reads
    const uint64_t app = std::atomic_ref<uint64_t>(g_cave->app).load(std::memory_order_acquire);
    if (!app || (int64_t)g_cave->app_borrow != -1 || ((const int64_t *)app)[-1])
        return -1;
    return ((const uint8_t *(*)(uint64_t))(g_base + g_o.theme_current))(app)[g_o.theme_mix_off] != 2;
}

bool theme_refresh(std::string &why, bool glass)
{
    // `app` was saved while Discord was drawing: gpui's App, inside RefCell { borrow, App }.
    // While drawing, borrow is -1; between two messages it must be 0, or Discord is using it further up the stack.
    const uint64_t app = std::atomic_ref<uint64_t>(g_cave->app).load(std::memory_order_acquire);
    if (!app)
        return why = "Discord has not drawn its server list yet", false;
    if ((int64_t)g_cave->app_borrow != -1)
        return why = "unexpected state while drawing (" + std::to_string((int64_t)g_cave->app_borrow) + ")", false;
    if (const int64_t borrow = ((const int64_t *)app)[-1])
        return why = "Discord is busy (" + std::to_string(borrow) + ")", false;
    const uint8_t *translucent = g_glass, *table = glass && translucent ? translucent : g_opaque.load();
    std::atomic_ref<uint64_t>(g_cave->themes).store((uint64_t)table, std::memory_order_release);
    // the theme shared by all windows, unless it is a gradient, then the theme of each window
    const auto current = (const uint8_t *(*)(uint64_t))(g_base + g_o.theme_current);
    const uint8_t *now = current(app);
    if (now[g_o.theme_mix_off] == 2 && now[g_o.theme_id_off] < kThemeCount)
        ((void (*)(uint32_t, uint64_t))(g_base + g_o.theme_set))(now[g_o.theme_id_off], app);
    ((void (*)(uint64_t))(g_base + g_o.theme_refresh))(app);
    now = current(app);
    static constexpr const char *kThemes[] = {"dark", "light", "midnight", "darker"};
    why = now[g_o.theme_mix_off] != 2 ? "a gradient theme is active: it hides most of the colours"
                                      : std::string("on Discord's theme ") + (now[g_o.theme_id_off] < kThemeCount ? kThemes[now[g_o.theme_id_off]] : "?");
    return true;
}
