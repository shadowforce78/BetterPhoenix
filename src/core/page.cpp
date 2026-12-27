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
struct Action
{
    std::string name, argument;
};
// What Discord calls when a button is clicked: Rc<dyn Fn(&ClickEvent, &mut Window, &mut App)>. Discord clones it with the
// count, starts far from zero, and so never frees it.
struct Handler
{
    int64_t strong, weak;
    const Action *action;
};
struct Button
{
    SharedString id, label;
    uint8_t look;
    const Handler *handler;
};
struct Line
{
    uint16_t style;
    SharedString text;
    size_t button_count;
    const Button *buttons;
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
void (*g_sink)(const std::string &, const std::string &);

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
struct alignas(16) Element // AnyElement
{
    uint8_t bytes[0x20];
};
struct alignas(16) RawButton
{
    static constexpr size_t kClick = 0x2e8, kClickTable = 0x2f0, kSize = 0x350, kLook = 0x357;
    uint8_t bytes[0x360];
};
struct ElementId
{
    uint64_t kind; // 2: a name
    SharedString name;
    uint64_t unused;
};
static_assert(sizeof(ElementId) == 0x28 && sizeof(SharedString) == 0x18);
using NewDivFn = void *(*)(Div *out, const void *location);
using NewButtonFn = void *(*)(RawButton *out, const ElementId *id, const SharedString *label);
using ButtonAnyFn = void *(*)(Element *out, RawButton *in);
using PushFn = void (*)(Div *parent, Element *child);
using StyleFn = void *(*)(Div *out, Div *in);
using GapFn = void *(*)(Div *out, Div *in, float pixels);
using TextFn = void *(*)(Text *out, uint16_t style, SharedString *text, const void *location);
using ChildFn = void *(*)(Div *out, Div *in, Text *child);
using AnyFn = void *(*)(void *out, Div *in);

template <class F> F fn(uint32_t rva) { return (F)(g_base + rva); }

void clicked(const Action *const *self, void *, void *, void *)
{
    if (g_sink)
        g_sink((*self)->name, (*self)->argument);
}
void dropped(void *) {}
void *const g_handler_table[6] = {(void *)&dropped, (void *)8, (void *)8, (void *)&clicked, (void *)&clicked, (void *)&clicked};

// d becomes a column or a row
void layout(Div &d, bool column, float gap)
{
    Div t;
    fn<StyleFn>(g_o.page_flex)(&t, &d);
    if (column)
    {
        fn<StyleFn>(g_o.page_col)(&d, &t);
        t = d;
    }
    fn<GapFn>(g_o.page_gap)(&d, &t, gap);
}
void add(Div &parent, Div &child)
{
    Element e;
    fn<AnyFn>(g_o.page_any)(&e, &child);
    fn<PushFn>(g_o.div_push)(&parent, &e);
}
void add_row(Div &parent, const Line &l)
{
    Div row;
    fn<NewDivFn>(g_o.div_new)(&row, (const void *)(g_base + g_o.page_loc));
    layout(row, false, 8);
    for (size_t i = 0; i < l.button_count; i++)
    {
        const Button &b = l.buttons[i];
        const ElementId id{2, b.id, 0};
        RawButton raw;
        Element e;
        fn<NewButtonFn>(g_o.btn_new)(&raw, &id, &b.label);
        const void *table = g_handler_table;
        memcpy(raw.bytes + RawButton::kClick, &b.handler, 8);
        memcpy(raw.bytes + RawButton::kClickTable, &table, 8);
        raw.bytes[RawButton::kSize] = 1; // small
        raw.bytes[RawButton::kLook] = b.look;
        fn<ButtonAnyFn>(g_o.btn_any)(&e, &raw);
        fn<PushFn>(g_o.div_push)(&row, &e);
    }
    add(parent, row);
}

void *hook_page(void *out, Div *empty)
{
    const Content *c = g_content[g_cave->tab ? kTabThemes : kTabMain].load(std::memory_order_acquire);
    g_cave->tab = 0;
    if (!c)
        return fn<AnyFn>(g_o.page_any)(out, empty);
    // Blocks far from each other, lines close together. Without buttons, a single column.
    const bool blocks = g_o.btn_new;
    Div page, block, t;
    memcpy(&page, empty, sizeof page);
    layout(page, true, blocks ? 24 : 8);
    Div *to = blocks ? &block : &page;
    bool open = false;
    for (size_t i = 0; i < c->count; i++)
    {
        const Line &l = c->lines[i];
        if (blocks && (!open || (!l.button_count && (l.style == bp::kTextHeading || l.style == bp::kTextTitle))))
        {
            if (open)
                add(page, block);
            fn<NewDivFn>(g_o.div_new)(&block, (const void *)(g_base + g_o.page_loc));
            layout(block, true, 8);
            open = true;
        }
        if (l.button_count)
        {
            add_row(block, l);
            continue;
        }
        SharedString s = l.text;
        Text text;
        fn<TextFn>(g_o.page_text)(&text, l.style, &s, (const void *)(g_base + g_o.page_loc));
        fn<ChildFn>(g_o.page_child)(&t, to, &text);
        *to = t;
    }
    if (open)
        add(page, block);
    return fn<AnyFn>(g_o.page_any)(out, &page);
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
SharedString leak(const std::string &text)
{
    const std::string s = clean(text);
    char *p = (char *)malloc(s.size() + 1);
    if (!p)
        return {0x18, "", 0};
    memcpy(p, s.c_str(), s.size() + 1);
    return {0x18, p, s.size()};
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

bool page_has_buttons() { return g_base && g_o.btn_new; }
void page_on_click(void (*sink)(const std::string &, const std::string &)) { g_sink = sink; }
bool page_has_themes() { return g_base && g_o.page_alt; }
void page_set(int tab, const std::vector<PageLine> &lines)
{
    const size_t n = std::min(lines.size(), kMaxLines);
    auto *c = (Content *)calloc(1, sizeof(Content) + n * sizeof(Line));
    if (!c)
        return;
    for (size_t i = 0; i < n; i++)
    {
        const auto &from = lines[i].buttons;
        if (from.empty())
        {
            c->lines[c->count++] = {lines[i].style, leak(lines[i].text), 0, nullptr};
            continue;
        }
        if (!page_has_buttons())
            continue;
        auto *b = new Button[from.size()];
        for (size_t k = 0; k < from.size(); k++)
            b[k] = {leak("bp-" + from[k].action + "-" + from[k].argument), leak(from[k].label), (uint8_t)from[k].look,
                    new Handler{1ll << 40, 1ll << 40, new Action{from[k].action, from[k].argument}}};
        c->lines[c->count++] = {0, {}, from.size(), b};
    }
    g_content[tab].store(c, std::memory_order_release);
}

uint64_t page_hook() { return g_base ? (uint64_t)&hook_page : 0; }
