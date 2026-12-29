// How the settings tab exists:
//  1. Discord's settings have a page nothing uses: number 0, "Profiles". It is in no section and its content is an
//     empty div. Our copy of the section table lists it at the end of the last section ("Other").
//     The Themes tab does the same with page "Phoenix Dev", and the Mods tab with "Developer Options": only Discord's
//     own developers and staff see them.
//  2. When Discord draws that page, hook_page fills the empty div with Discord's own text components, and with cards
//     where the fields of its styles are known: see box.hpp.
//
// As in ui.cpp, what Discord may point to (strings, tables) is never modified nor freed once published.
#include "page.hpp"
#include "box.hpp"
#include "../common/theme_edit.hpp"
#include <atomic>

namespace
{
constexpr size_t kMaxLines = 400;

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
struct Card : PageCard
{
    SharedString title, about, text, badge, pill;
};
struct Line
{
    uint16_t style;
    SharedString text;
    size_t button_count;
    const Button *buttons;
    const Card *card;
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
void add_buttons(Div &row, const Line &l)
{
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
}
void add_row(Div &parent, const Line &l)
{
    Div row;
    fn<NewDivFn>(g_o.div_new)(&row, (const void *)(g_base + g_o.page_loc));
    layout(row, false, 8);
    add_buttons(row, l);
    add(parent, row);
}

// ---- cards. Backgrounds are faint tints over Discord's own, so that its text stays readable with a dark or a light theme.
constexpr uint32_t kWhite = 0xffffff, kGrey = 0x80848e;
constexpr uint32_t kPills[] = {0x4e5058, 0x1f7a44, 0x4e5058, 0xb3261e}; // by state, dark enough for white text

void add_tile(Box &to, const Card &c)
{
    Box tile;
    tile.style(g_o.page_flex).style(g_o.div_center).middle().size(40, 40).round(12).paint(135, rgba(c.from), rgba(c.to));
    if (c.state == PageCard::kOff)
        tile.paint(rgba(kGrey, 0.45));
    if (c.badge.len)
        tile.text(bp::kTextHeading, c.badge, false, ink(rgba(kWhite)));
    else
        tile.border(1, rgba(kGrey, 0.6)); // a sample of a colour, which may be the one behind it
    to.child(tile);
}
void add_words(Box &to, const Card &c)
{
    Box words;
    words.column(0).fill_rest().text(bp::kTextTitle, c.title, true, kInkStrong);
    if (c.about.len)
        words.text(bp::kTextSmall, c.about, true, kInkMuted);
    to.child(words);
}
void add_pill(Box &to, const Card &c)
{
    Box pill;
    pill.style(g_o.page_flex).middle().set(g_o.st_shrink, 1, 0).pad(2, 10, 2, 10).round(11).paint(rgba(kPills[c.state]));
    pill.text(bp::kTextSmallBold, c.pill, false, ink(rgba(kWhite)));
    to.child(pill);
}
void bar(Box &to, float width, float height, uint32_t color)
{
    Box b;
    to.child(b.size(width, height).round(height / 2).paint(color));
}
// A message in a small Discord: a picture, two lines of text and a button
void add_preview(Box &to, const Card &c)
{
    Box view, text, rest;
    view.row(12).middle().pad(0, 16, 0, 16).set(g_o.st_size + 8, 0, 76).set(g_o.st_shrink, 1, 0).round(10).border(1, rgba(kGrey, 0.35));
    view.paint(120, rgba(c.background), rgba(bp::mix_rgb(c.background, c.accent, 0.45)));
    bar(view, 36, 36, rgba(c.accent));
    text.column(8);
    bar(text, 72, 8, rgba(c.ink));
    bar(text, 116, 8, rgba(c.ink, 0.55));
    view.child(text).child(rest.fill_rest());
    bar(view, 48, 22, rgba(c.accent));
    to.child(view);
}
void draw_card(Box &card, const Line &l)
{
    const Card &c = *l.card;
    if (c.shape == PageCard::kBanner)
    {
        card.column(4).pad(20, 24, 20, 24).round(16).paint(120, rgba(c.from), rgba(c.to));
        card.text(bp::kTextHeading, c.title, false, ink(rgba(kWhite)));
        if (c.text.len)
            card.text(bp::kTextBody, c.text, false, ink(rgba(kWhite, 0.92)));
        if (c.pill.len)
        {
            Box line, pill;
            pill.style(g_o.page_flex).set(g_o.st_shrink, 1, 0).pad(2, 10, 2, 10).round(11).paint(rgba(0x000000, 0.28));
            pill.text(bp::kTextSmallBold, c.pill, false, ink(rgba(kWhite)));
            card.child(line.row(0).pad(6, 0, 0, 0).child(pill));
        }
        return;
    }
    const uint32_t tint = c.state == PageCard::kWrong ? 0xda373c : c.preview ? c.accent : c.from;
    card.round(14);
    if (c.shape == PageCard::kRow)
        card.pad(12, 14, 12, 14);
    if (c.state == PageCard::kOn)
        card.paint(135, rgba(tint, 0.26), rgba(c.preview ? tint : c.to, 0.07)).border(1, rgba(tint, 0.55));
    else if (c.state == PageCard::kWrong)
        card.paint(rgba(tint, 0.12)).border(1, rgba(tint, 0.55));
    else
        card.paint(rgba(kGrey, 0.10)).border(1, rgba(kGrey, 0.25));
    if (c.shape == PageCard::kRow)
    {
        card.row(12).middle();
        if (c.tile)
            add_tile(card, c);
        add_words(card, c);
        add_buttons(card.div, l);
        return;
    }
    card.column(10);
    if (c.preview)
        add_preview(card, c);
    Box head;
    head.row(12).middle();
    if (c.tile)
        add_tile(head, c);
    add_words(head, c);
    if (c.preview && c.pill.len)
        add_pill(head, c);
    card.child(head);
    Box text, foot;
    text.set(g_o.st_grow, 1, 1); // takes the height that is left: the buttons of two neighbours are on the same line
    if (c.text.len)
        text.text(bp::kTextSmall, c.text, false);
    card.child(text);
    if (!c.preview && c.pill.len)
    {
        Box rest;
        add_pill(foot, c);
        foot.child(rest.fill_rest());
    }
    add_buttons(foot.row(8).middle().div, l);
    card.child(foot);
}
// Cards that follow each other, from line i ; gives the line after them
size_t add_cards(Div &page, const Content *c, size_t i)
{
    Box list;
    list.column(12);
    while (i < c->count && c->lines[i].card)
    {
        if (c->lines[i].card->shape != PageCard::kHalf)
        {
            Box one;
            draw_card(one, c->lines[i++]);
            list.child(one);
            continue;
        }
        Box line;
        line.row(12);
        for (int k = 0; k < 2; k++) // an empty place keeps the width of the last one, so it takes as much room
        {
            Box half;
            half.fill_rest().pad(14, 14, 14, 14);
            if (i < c->count && c->lines[i].card && c->lines[i].card->shape == PageCard::kHalf)
                draw_card(half, c->lines[i++]);
            line.child(half);
        }
        list.child(line);
    }
    add(page, list.div);
    return i;
}

void *hook_page(void *out, Div *empty)
{
    const Content *c = g_content[g_cave->tab < kTabCount ? g_cave->tab : 0].load(std::memory_order_acquire);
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
        if (l.card)
        {
            if (open)
                add(page, block);
            open = false;
            i = add_cards(page, c, i) - 1;
            continue;
        }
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

SharedString leak(const std::string &text)
{
    const std::string s = clean_text(text);
    char *p = (char *)malloc(s.size() + 1);
    if (!p)
        return {0x18, "", 0};
    memcpy(p, s.c_str(), s.size() + 1);
    return {0x18, p, s.size()};
}
const Card *leak(const PageCard &from)
{
    auto *c = new Card;
    static_cast<PageCard &>(*c) = from;
    c->title = leak(from.title), c->about = leak(from.about), c->text = leak(from.text), c->badge = leak(from.badge), c->pill = leak(from.pill);
    return c;
}
// The same thing without colours
void plain(std::vector<PageLine> &v, const PageLine &l)
{
    const PageCard &c = *l.card;
    const bool banner = c.shape == PageCard::kBanner;
    v.push_back({banner ? bp::kTextHeading : bp::kTextTitle, c.title + (c.state == PageCard::kOn ? " (enabled)" : "")});
    if (!c.text.empty())
        v.push_back({bp::kTextBody, c.text});
    if (std::string about = c.about + (c.about.empty() || c.pill.empty() ? "" : ". ") + c.pill; !about.empty())
        v.push_back({bp::kTextSmall, about});
    if (!l.buttons.empty())
        v.push_back({0, "", l.buttons});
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
    if (o.page_mods && n + 2 <= bp::kMaxPages && o.page_mods_section < o.page_section_count - 1)
    {
        cave->pages[n++] = (uint8_t)o.page_mods; // and it leaves its section, or it would be listed twice
        uint64_t *from = cave->sections + o.page_mods_section * 8;
        size_t kept = 0;
        for (size_t i = 0; i < from[7]; i++)
            if (const uint8_t p = ((const uint8_t *)from[6])[i]; p != o.page_mods)
                cave->staff[kept++] = p;
        from[6] = (uint64_t)cave->staff, from[7] = kept;
    }
    if (o.page_alt)
        cave->pages[n++] = (uint8_t)o.page_alt;
    last[6] = (uint64_t)cave->pages, last[7] = n;
    memcpy(cave->icons, (const void *)(base + o.page_icons), o.page_count * 2);
    for (size_t i = 0; i < o.icons.size(); i++)
        if (o.icons[i] == "PuzzlePiece")
            cave->icons[0] = (uint16_t)i;
        else if (o.icons[i] == "PaintPalette" && o.page_alt)
            cave->icons[o.page_alt] = (uint16_t)i;
        else if (o.icons[i] == "Wrench" && o.page_mods)
            cave->icons[o.page_mods] = (uint16_t)i;
    memcpy(cave->name, bp::kPageName, sizeof bp::kPageName);
    memcpy(cave->alt_name, bp::kAltName, sizeof bp::kAltName);
    memcpy(cave->mods_name, bp::kModsName, sizeof bp::kModsName);
    g_o = Box::o = o, g_base = Box::base = base, g_cave = cave;
    return true;
}

PageCard mod_card(const std::string &id, const std::string &name, std::vector<uint8_t> &taken)
{
    // white must be readable on each of them, and none is red: that is for errors
    static constexpr uint32_t kPairs[][2] = {{0x5865f2, 0x8b5cf6}, {0xdb2777, 0xf43f5e}, {0x047857, 0x0d9488}, {0xb45309, 0xea580c}, {0x0369a1, 0x0891b2},
                                             {0x7c3aed, 0xd946ef}, {0x86198f, 0xc026d3}, {0x4d7c0f, 0x15803d}, {0x1d4ed8, 0x0ea5e9}, {0x9d174d, 0x7c3aed}};
    constexpr size_t n = sizeof kPairs / sizeof *kPairs;
    if (std::count(taken.begin(), taken.end(), 1) >= (ptrdiff_t)n)
        taken.clear();
    taken.resize(n);
    uint32_t h = 0x811c9dc5; // the same colours each time, but not those of another mod while there are some left
    for (const char b : id[0] == '_' ? id.substr(1) : id)
        h = (h ^ (uint8_t)b) * 0x01000193;
    size_t i = h % n;
    while (taken[i])
        i = (i + 1) % n;
    taken[i] = 1;
    PageCard c;
    c.title = clean_text(name), c.tile = true, c.from = kPairs[i][0], c.to = kPairs[i][1];
    size_t end = c.title.empty() ? 0 : 1;
    while (end < c.title.size() && ((uint8_t)c.title[end] & 0xc0) == 0x80)
        end++;
    c.badge = c.title.substr(0, end);
    if (end == 1 && c.badge[0] >= 'a' && c.badge[0] <= 'z')
        c.badge[0] -= 32;
    return c;
}
bool page_has_cards() { return page_has_buttons() && g_o.st_background && g_o.div_style && g_o.div_center; }
bool page_has_buttons() { return g_base && g_o.btn_new; }
void page_on_click(void (*sink)(const std::string &, const std::string &)) { g_sink = sink; }
bool page_has_themes() { return g_base && g_o.page_alt; }
bool page_has_mods() { return g_base && g_o.page_mods; }
void page_set(int tab, const std::vector<PageLine> &wanted)
{
    std::vector<PageLine> lines;
    for (auto &l : wanted)
        if (l.card && !page_has_cards())
            plain(lines, l);
        else
            lines.push_back(l);
    const size_t n = std::min(lines.size(), kMaxLines);
    auto *c = (Content *)calloc(1, sizeof(Content) + n * sizeof(Line));
    if (!c)
        return;
    for (size_t i = 0; i < n; i++)
    {
        const auto &from = lines[i].buttons;
        const Card *card = lines[i].card ? leak(*lines[i].card) : nullptr;
        if (from.empty())
        {
            c->lines[c->count++] = {lines[i].style, leak(lines[i].text), 0, nullptr, card};
            continue;
        }
        if (!page_has_buttons())
            continue;
        auto *b = new Button[from.size()];
        for (size_t k = 0; k < from.size(); k++)
            b[k] = {leak("bp-" + from[k].action + "-" + from[k].argument), leak(from[k].label), (uint8_t)from[k].look,
                    new Handler{1ll << 40, 1ll << 40, new Action{from[k].action, from[k].argument}}};
        c->lines[c->count++] = {0, {}, from.size(), b, card};
    }
    g_content[tab].store(c, std::memory_order_release);
}

uint64_t page_hook() { return g_base ? (uint64_t)&hook_page : 0; }
