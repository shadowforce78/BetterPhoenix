// How the settings tab exists:
//  1. Discord's settings have a page nothing uses: number 0, "Profiles". It is in no section and its content is an
//     empty div. Our copy of the section table lists it at the end of the last section ("Other").
//     The Themes tab does the same with page "Phoenix Dev", which only Discord's developers see.
//  2. When Discord draws that page, hook_page fills the empty div with Discord's own text components.
//
// As in ui.cpp, what Discord may point to (strings, tables) is never modified nor freed once published.
#include "page.hpp"
#include <atomic>

namespace
{
constexpr size_t kMaxLines = 200, kMaxText = 300;

struct SharedString // smol_str: tag 0x18 means &'static str, so Discord copies it freely and never frees it
{
    uint8_t tag;
    const char *text;
    size_t len;
};
struct Line
{
    uint16_t style;
    SharedString text;
};
struct Content
{
    size_t count;
    Line lines[1];
};

bp::Offsets g_o;
uint64_t g_base;
bp::Cave *g_cave;
std::atomic<const Content *> g_content[kTabCount];

// Sizes are read from the machine code and checked by the locator. All of these take ownership of their input
// (a Rust move): each value is used exactly once.
struct alignas(16) Div
{
    uint8_t bytes[0x88];
};
struct alignas(16) Text
{
    uint8_t bytes[0x328];
};
using StyleFn = void *(*)(Div *out, Div *in);
using GapFn = void *(*)(Div *out, Div *in, float pixels);
using TextFn = void *(*)(Text *out, uint16_t style, SharedString *text, const void *location);
using ChildFn = void *(*)(Div *out, Div *in, Text *child);
using AnyFn = void *(*)(void *out, Div *in);

template <class F> F fn(uint32_t rva) { return (F)(g_base + rva); }

void *hook_page(void *out, Div *empty)
{
    const Content *c = g_content[g_cave->tab ? kTabThemes : kTabMain].load(std::memory_order_acquire);
    g_cave->tab = 0;
    if (!c)
        return fn<AnyFn>(g_o.page_any)(out, empty);
    Div d[2];
    Text t;
    fn<StyleFn>(g_o.page_flex)(&d[0], empty);
    fn<StyleFn>(g_o.page_col)(&d[1], &d[0]);
    fn<GapFn>(g_o.page_gap)(&d[0], &d[1], 8.0f);
    int cur = 0;
    for (size_t i = 0; i < c->count; i++, cur ^= 1)
    {
        SharedString s = c->lines[i].text;
        fn<TextFn>(g_o.page_text)(&t, c->lines[i].style, &s, (const void *)(g_base + g_o.page_loc));
        fn<ChildFn>(g_o.page_child)(&d[cur ^ 1], &d[cur], &t);
    }
    return fn<AnyFn>(g_o.page_any)(out, &d[cur]);
}

// A Rust str must be valid UTF-8, and names come from mods: drop anything else, control characters included.
std::string clean(const std::string &s)
{
    std::string r;
    for (size_t i = 0; i < s.size() && r.size() < kMaxText;)
    {
        const uint8_t b = (uint8_t)s[i];
        const size_t n = b < 0x80 ? 1 : b >= 0xc2 && b < 0xe0 ? 2 : b >= 0xe0 && b < 0xf0 ? 3 : b >= 0xf0 && b < 0xf5 ? 4 : 0;
        bool ok = n && n <= s.size() - i;
        uint32_t c = n > 1 ? b & (0x7f >> n) : b;
        for (size_t k = 1; ok && k < n; k++)
        {
            ok = ((uint8_t)s[i + k] & 0xc0) == 0x80;
            c = c << 6 | ((uint8_t)s[i + k] & 0x3f);
        }
        ok = ok && c >= 0x20 && c != 0x7f && !(n == 3 && c < 0x800) && !(n == 4 && (c < 0x10000 || c > 0x10ffff)) &&
             !(c >= 0xd800 && c < 0xe000);
        if (ok)
            r.append(s, i, n);
        i += ok ? n : 1;
    }
    return r;
}
} // namespace

bool page_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave)
{
    if (!o.page_call || o.page_section_count < 1 || o.page_section_count > bp::kMaxSections ||
        o.page_count > bp::kMaxPageCount)
        return false;
    memcpy(cave->sections, (const void *)(base + o.page_sections), o.page_section_count * 0x40);
    uint64_t *last = cave->sections + (o.page_section_count - 1) * 8; // [6] pages, [7] how many
    if (last[7] >= bp::kMaxPages)
        return false;
    size_t n = 0;
    for (size_t i = 0; i < last[7]; i++)
        if (const uint8_t p = ((const uint8_t *)last[6])[i]; !o.page_alt || p != o.page_alt)
            cave->pages[n++] = p;
    cave->pages[n++] = 0;
    if (o.page_alt)
        cave->pages[n++] = (uint8_t)o.page_alt;
    last[6] = (uint64_t)cave->pages, last[7] = n;
    memcpy(cave->icons, (const void *)(base + o.page_icons), o.page_count * 2);
    for (size_t i = 0; i < o.icons.size(); i++)
        if (o.icons[i] == "PuzzlePiece")
            cave->icons[0] = (uint16_t)i;
        else if (o.icons[i] == "PaintPalette" && o.page_alt)
            cave->icons[o.page_alt] = (uint16_t)i;
    memcpy(cave->name, bp::kPageName, sizeof bp::kPageName);
    memcpy(cave->alt_name, bp::kAltName, sizeof bp::kAltName);
    g_o = o, g_base = base, g_cave = cave;
    return true;
}

bool page_has_themes() { return g_base && g_o.page_alt; }
void page_set(int tab, const std::vector<PageLine> &lines)
{
    const size_t n = std::min(lines.size(), kMaxLines);
    auto *c = (Content *)calloc(1, sizeof(Content) + n * sizeof(Line));
    if (!c)
        return;
    for (size_t i = 0; i < n; i++)
    {
        const std::string s = clean(lines[i].text);
        char *p = (char *)malloc(s.size() + 1);
        if (!p)
            break;
        memcpy(p, s.c_str(), s.size() + 1);
        c->lines[c->count++] = {lines[i].style, {0x18, p, s.size()}};
    }
    g_content[tab].store(c, std::memory_order_release);
}

uint64_t page_hook() { return g_base ? (uint64_t)&hook_page : 0; }
