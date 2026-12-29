// The activity setting: Discord knows which account a view belongs to. We ask it with the numbers of the server list, saved
// each time it is drawn, then read or write the setting with the functions of Discord's own settings pages. No token and no
// network here: Discord saves the change itself.
//
// The buttons: the row at the bottom left is built in one function, which adds the microphone to it. hook_append adds ours
// just before. The row is not made of gpui elements, but takes "components": a name, and a closure that returns an element.
//
// Above the server list: the whole list is drawn by one function that returns a div. hook_rail puts it in another one, with
// our buttons first. The list itself is not touched: it only gets less height.
//
// Above the microphone: the card at the bottom left is a column that ends with that row. hook_panel adds a component to it
// just before, the same way.
//
// As in ui.cpp, what Discord may point to is never modified nor freed once published.
#include "account.hpp"
#include "element.hpp"
#include <algorithm>
#include <atomic>
#include <vector>

namespace
{
bp::Offsets g_o;
uint32_t g_rail; // draws the server list
uint64_t g_base;
bp::Cave *g_cave;
bool g_activity, g_buttons, g_top, g_servers, g_panel;
std::atomic<void (*)(uint32_t)> g_sink;

struct Item
{
    uint32_t id;
    std::string label;
    uint16_t icon;
    bool danger, top;
};
std::vector<Item> g_items; // mod thread
uint32_t g_serial, g_last;
std::vector<std::pair<uint32_t, Panel>> g_panels; // same, by id

struct Handler // Rc<dyn Fn(&ClickEvent, &mut Window, &mut App)>, see page.cpp
{
    int64_t strong, weak;
    uint32_t button;
};
struct Shown
{
    SharedString id, label;
    uint16_t icon;
    bool danger;
    const Handler *handler;
};
struct Row // Rc<dyn Fn(&mut Window, &mut App) -> AnyElement>
{
    int64_t strong, weak; // starts far from zero: Discord never frees it
    const Row *self;      // what the closure gets a pointer to
    SharedString key;     // new for each version: a component may be kept from one frame to the next
    size_t count;
    Shown items[kMaxAccountButtons];
};
std::atomic<const Row *> g_row, g_top_row;
struct Stack // same, for the panels
{
    int64_t strong, weak;
    const Stack *self;
    SharedString key;
    size_t count;
    struct
    {
        SharedString title, text;
        size_t count;
        Shown buttons[kMaxPanelButtons];
    } panels[kMaxPanels];
};
std::atomic<const Stack *> g_stack;

template <class F> F fn(uint32_t rva) { return (F)(g_base + rva); }

// Discord's App, or 0 when it is in use further up the stack. Same checks as theme_refresh.
uint64_t free_app()
{
    const uint64_t app = std::atomic_ref<uint64_t>(g_cave->app).load(std::memory_order_acquire);
    return app && (int64_t)g_cave->app_borrow == -1 && !((const int64_t *)app)[-1] ? app : 0;
}
uint8_t *session(uint64_t app)
{
    const uint64_t view = g_cave->view;
    return ((uint8_t * (*)(uint32_t, uint32_t, uint64_t))(g_base + g_o.act_session))((uint32_t)view, (uint32_t)(view >> 32), app);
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
void publish(bool top)
{
    auto *r = (Row *)calloc(1, sizeof(Row));
    if (!r)
        return;
    const std::string version = std::to_string(++g_serial);
    r->strong = r->weak = 1ll << 40, r->self = r;
    r->key = leak("bp-account-" + version);
    for (const Item &i : g_items)
        if (i.top == top)
            r->items[r->count++] = {leak("bp-account-" + version + "-" + std::to_string(i.id)), leak(i.label), i.icon, i.danger,
                                new Handler{1ll << 40, 1ll << 40, i.id}};
    (top ? g_top_row : g_row).store(r, std::memory_order_release);
}

void publish_panels()
{
    auto *s = (Stack *)calloc(1, sizeof(Stack));
    if (!s)
        return;
    const std::string version = std::to_string(++g_serial);
    s->strong = s->weak = 1ll << 40, s->self = s;
    s->key = leak("bp-panel-" + version);
    for (auto &[id, panel] : g_panels)
    {
        auto &p = s->panels[s->count++];
        p.title = leak(panel.title), p.text = leak(panel.text);
        for (const PanelButton &b : panel.buttons)
        {
            const uint32_t button = id + 1 + (uint32_t)p.count;
            p.buttons[p.count++] = {leak("bp-panel-" + version + "-" + std::to_string(button)), leak(b.label), b.icon, b.danger, new Handler{1ll << 40, 1ll << 40, button}};
        }
    }
    g_stack.store(s, std::memory_order_release);
}

// ---- called by Discord
void clicked(const uint32_t *button, void *, void *, void *)
{
    if (auto sink = g_sink.load(std::memory_order_acquire))
        sink(*button);
}
void dropped(void *) {}
void *const g_click_table[6] = {(void *)&dropped, (void *)8, (void *)8, (void *)&clicked, (void *)&clicked, (void *)&clicked};

void add_button(Div *parent, const Shown &b, uint8_t size)
{
    const ElementId id{2, b.id, 0};
    RawButton raw;
    Element e;
    fn<NewButtonFn>(g_o.btn_new)(&raw, &id, &b.label);
    const void *table = g_click_table;
    memcpy(raw.bytes + RawButton::kClick, &b.handler, 8);
    memcpy(raw.bytes + RawButton::kClickTable, &table, 8);
    memcpy(raw.bytes + RawButton::kIcon, &b.icon, 2);
    raw.bytes[RawButton::kIconOnly] = 1;
    raw.bytes[RawButton::kSize] = size;
    raw.bytes[RawButton::kLook] = b.danger ? RawButton::kLookDangerSoft : RawButton::kLookIcon;
    fn<ButtonAnyFn>(g_o.btn_any)(&e, &raw);
    fn<PushFn>(g_o.div_push)(parent, &e);
}
void *draw(void *out, const Row *const *self, void *, void *)
{
    const Row *r = *self;
    Div row, t;
    fn<NewDivFn>(g_o.div_new)(&t, (const void *)(g_base + g_o.page_loc));
    fn<StyleFn>(g_o.page_flex)(&row, &t);
    fn<GapFn>(g_o.page_gap)(&t, &row, 8); // like the row itself
    for (size_t i = 0; i < r->count; i++)
        add_button(&t, r->items[i], 1); // 32 pixels, like its neighbours
    return fn<AnyFn>(g_o.page_any)(out, &t);
}
void *const g_draw_table[6] = {(void *)&dropped, (void *)8, (void *)8, (void *)&draw, (void *)&draw, (void *)&draw};

struct alignas(16) Component
{
    uint8_t bytes[0x168 + 0x18]; // 0x168: checked by the locator
};
void *add_component(void *parent, const SharedString &key, const void *data, void *const *table)
{
    Component c;
    void *fallback = fn<void *(*)()>(g_o.node_new)();
    fn<void *(*)(Component *, const char *, size_t, const void *, const void *, void *)>(g_o.node_component)(&c, key.text, key.len, data, table, fallback);
    return fn<void *(*)(void *, Component *)>(g_o.node_push)(parent, &c);
}
void *hook_append(void *row, void *microphone)
{
    if (const Row *r = g_row.load(std::memory_order_acquire); r && r->count && row)
        row = add_component(row, r->key, r, g_draw_table);
    return fn<void *(*)(void *, void *)>(g_o.row_child)(row, microphone);
}

// A div and its styles. Each style takes the div and gives it back.
struct Box
{
    Div div;
    Box() { fn<NewDivFn>(g_o.div_new)(&div, (const void *)(g_base + g_o.page_loc)); }
    Box &style(uint32_t rva)
    {
        Div t;
        fn<StyleFn>(rva)(&t, &div);
        return div = t, *this;
    }
    Box &style(uint32_t rva, float pixels)
    {
        Div t;
        fn<GapFn>(rva)(&t, &div, pixels);
        return div = t, *this;
    }
    Box &child(Div *d)
    {
        Element e;
        fn<AnyFn>(g_o.page_any)(&e, d);
        return fn<PushFn>(g_o.div_push)(&div, &e), *this;
    }
    // a field of its style: 0 for pixels, 2 for a part of the parent, and 1 for a number alone
    Box &set(uint32_t field, uint32_t kind, float value)
    {
        uint8_t *at = fn<uint8_t *(*)(Div *)>(g_o.div_style)(&div) + field;
        memcpy(at, &kind, 4), memcpy(at + 4, &value, 4);
        return *this;
    }
    // one line, cut with "..." when it is too long
    Box &text(uint16_t style, SharedString s)
    {
        Text whole, cut;
        Div t;
        fn<TextFn>(g_o.page_text)(&whole, style, &s, (const void *)(g_base + g_o.page_loc));
        fn<void *(*)(Text *, Text *)>(g_o.text_cut)(&cut, &whole);
        fn<ChildFn>(g_o.page_child)(&t, &div, &cut);
        return div = t, *this;
    }
};
void *draw_panels(void *out, const Stack *const *self, void *, void *)
{
    const Stack *s = *self;
    Box all;
    all.style(g_o.page_flex).style(g_o.page_col).set(g_o.st_size, 2, 1);
    for (size_t i = 0; i < s->count; i++)
    {
        const auto &p = s->panels[i];
        Box line, words;
        words.style(g_o.page_flex).style(g_o.page_col).set(g_o.st_grow, 1, 1).set(g_o.st_shrink, 1, 1).set(g_o.st_basis, 2, 0).set(g_o.st_least, 0, 0);
        words.text(bp::kTextSmallBold, p.title);
        if (p.text.len)
            words.text(bp::kTextSmall, p.text);
        line.style(g_o.page_flex).style(g_o.page_gap, 4).set(g_o.st_size, 2, 1);
        *(fn<uint8_t *(*)(Div *)>(g_o.div_style)(&line.div) + g_o.st_align) = 4; // centered
        constexpr float kPadding[] = {8, 8, 0, 12}; // top, right, bottom, left
        for (int k = 0; k < 4; k++)
            line.set(g_o.st_padding + k * 8, 0, kPadding[k]);
        line.child(&words.div);
        for (size_t k = 0; k < p.count; k++)
            add_button(&line.div, p.buttons[k], 1); // 32 pixels, like the microphone
        all.child(&line.div);
    }
    return fn<AnyFn>(g_o.page_any)(out, &all.div);
}
void *const g_panel_table[6] = {(void *)&dropped, (void *)8, (void *)8, (void *)&draw_panels, (void *)&draw_panels, (void *)&draw_panels};
void *hook_panel(void *card, void *row)
{
    if (const Stack *s = g_stack.load(std::memory_order_acquire); s && s->count && card)
        card = add_component(card, s->key, s, g_panel_table);
    return fn<void *(*)(void *, void *)>(g_o.row_child)(card, row);
}
using RailFn = void *(*)(Div *out, void *, void *, void *);
void *hook_rail(Div *out, void *view, void *model, void *context)
{
    const RailFn original = fn<RailFn>(g_rail);
    const Row *r = g_top_row.load(std::memory_order_acquire);
    if (!r || !r->count)
        return original(out, view, model, context);
    Div rail;
    original(&rail, view, model, context);
    Box all, list;
    all.style(g_o.page_flex).style(g_o.page_col).style(g_o.div_full);
    for (size_t i = 0; i < r->count; i += 2) // two per line: the list is 72 pixels wide
    {
        Box line;
        line.style(g_o.page_flex).style(g_o.div_center).style(g_o.div_fixed).style(g_o.page_gap, 4).style(g_o.div_pad, 4);
        for (size_t k = i; k < i + 2 && k < r->count; k++)
            add_button(&line.div, r->items[k], 0); // 24 pixels
        all.child(&line.div);
    }
    all.child(&list.style(g_o.div_full).style(g_o.div_min).child(&rail).div); // the height that is left
    *out = all.div;
    return out;
}
} // namespace

void account_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave)
{
    g_o = o, g_base = base, g_cave = cave;
    g_activity = o.act_set && o.theme_rail && o.page_loc;
    g_buttons = o.row_append && o.btn_new && o.page_loc;
    if ((g_top = o.rail_call && o.btn_new && o.page_loc))
    {
        int32_t to; // where the call goes: read before it is patched
        memcpy(&to, (const void *)(base + o.rail_call + 1), 4);
        g_rail = o.rail_call + 5 + (uint32_t)to;
    }
    g_servers = g_activity && o.read_send && o.read_map;
    g_panel = g_buttons && o.panel_call && o.div_style && o.text_cut;
}

bool activity_known() { return g_activity; }
int activity_read()
{
    const uint64_t app = g_activity ? free_app() : 0;
    const uint8_t *account = app ? session(app) : nullptr;
    if (!account)
        return -1;
    uint64_t guard[8] = {}; // Discord uses the first two or three
    fn<void *(*)(void *, const void *, const void *)>(g_o.act_lock)(guard, account + g_o.act_client, (const void *)(g_base + g_o.page_loc));
    const bool shared = fn<bool (*)(uint64_t, uint32_t)>(g_o.act_read)(guard[0] + g_o.act_state, g_o.act_key);
    fn<void (*)(void *)>(g_o.act_unlock)(guard);
    return shared;
}
bool activity_write(bool shared)
{
    static constexpr char kName[] = "status.show_current_game";
    const uint64_t app = g_activity ? free_app() : 0;
    const uint8_t *account = app ? session(app) : nullptr;
    if (!account)
        return false;
    uint64_t number, value[9] = {0x8000000000000001ull, shared}; // a boolean, checked by the locator
    memcpy(&number, account + g_o.act_id, 8);
    const uint64_t second = fn<uint64_t (*)(const void *)>(g_o.act_second)(account + g_o.act_client);
    fn<void (*)(const char *, size_t, const void *, uint64_t, uint64_t, uint64_t)>(g_o.act_set)(kName, sizeof kName - 1, value, number, second, app);
    return true;
}

bool servers_known() { return g_servers; }
int servers_read()
{
    const uint64_t app = g_servers ? free_app() : 0;
    const uint8_t *account = app ? session(app) : nullptr;
    if (!account)
        return -1;
    const uint8_t *client = account + g_o.act_client;
    const void *where = (const void *)(g_base + g_o.page_loc);

    // ids of the servers, copied while Discord cannot change them. Its table: { groups, mask, room left, count }, one byte per
    // place with its highest bit set when the place is empty, and the entries backwards before these bytes.
    std::vector<uint64_t> ids;
    uint64_t guard[8] = {};
    fn<void *(*)(void *, const void *, const void *)>(g_o.act_lock)(guard, client, where);
    uint64_t t[4];
    memcpy(t, (const void *)(guard[0] + 0x10 + g_o.read_map), sizeof t);
    const uint8_t *groups = (const uint8_t *)t[0];
    const bool sound = groups && t[1] < 0x10000 && !(t[1] & (t[1] + 1)) && t[3] <= t[1]; // an empty table has a mask of 0
    for (uint64_t i = 0; sound && t[3] && i <= t[1]; i++)
        if (!(groups[i] & 0x80))
        {
            uint64_t id;
            memcpy(&id, groups - (i + 1) * g_o.read_entry, 8);
            ids.push_back(id);
        }
    fn<void (*)(void *)>(g_o.act_unlock)(guard);
    if (!sound || ids.size() != t[3])
        return -1;
    if (ids.empty())
        return 0;

    // same steps as "Mark as read" in the menu of a server or of a folder
    struct List
    {
        uint64_t capacity;
        void *items;
        uint64_t count;
    } out[4] = {}; // entries, then what changed for the interface
    const uint64_t now = fn<uint64_t (*)(const void *)>(g_o.read_now)(client);
    const struct
    {
        const uint64_t *ids;
        uint64_t count;
        const uint64_t *now;
    } what{ids.data(), ids.size(), &now};
    fn<void *(*)(void *, const void *, const void *, const void *)>(g_o.read_collect)(out, client, &what, where);
    const int count = (int)out[0].count;
    fn<void (*)(const void *, void *)>(g_o.read_notify)(client, &out[1]); // frees it
    fn<void (*)(const void *, const void *, uint64_t)>(g_o.read_send)(client, out[0].items, out[0].count);
    fn<void (*)(void *)>(g_o.read_free)(&out[0]);
    return count;
}

bool account_has_buttons() { return g_buttons; }
bool top_has_buttons() { return g_top; }
uint32_t account_add(const std::string &label, uint16_t icon, bool danger, bool top)
{
    const auto used = std::count_if(g_items.begin(), g_items.end(), [&](const Item &i) { return i.top == top; });
    if (!(top ? g_top : g_buttons) || (size_t)used >= (top ? kMaxTopButtons : kMaxAccountButtons))
        return 0;
    g_items.push_back({0x80000000u | (++g_last & 0x7fffffff), label, icon, danger, top});
    publish(top);
    return g_items.back().id;
}
bool account_update(uint32_t button, const std::string &label, uint16_t icon, bool danger)
{
    for (Item &i : g_items)
        if (i.id == button)
            return i.label = label, i.icon = icon, i.danger = danger, publish(i.top), true;
    return false;
}
void account_remove(uint32_t button)
{
    for (size_t i = 0; i < g_items.size(); i++)
        if (g_items[i].id == button)
        {
            const bool top = g_items[i].top;
            g_items.erase(g_items.begin() + i);
            return publish(top);
        }
}
void account_on_click(void (*sink)(uint32_t)) { g_sink = sink; }
uint64_t account_hook() { return g_buttons ? (uint64_t)&hook_append : 0; }
uint64_t top_hook() { return g_top ? (uint64_t)&hook_rail : 0; }

bool panels_known() { return g_panel; }
uint32_t panel_set(uint32_t id, const Panel *panel)
{
    auto it = std::find_if(g_panels.begin(), g_panels.end(), [&](auto &x) { return x.first == id; });
    if (!g_panel || (id ? it == g_panels.end() : !panel || g_panels.size() >= kMaxPanels) || (panel && panel->buttons.size() > kMaxPanelButtons))
        return 0;
    if (!panel)
        g_panels.erase(it);
    else if (id)
        it->second = *panel;
    else // its buttons have the next numbers
    {
        id = 0x80000000u | (++g_last & 0x7fffffff), g_last += kMaxPanelButtons;
        g_panels.emplace_back(id, *panel);
    }
    return publish_panels(), id;
}
uint64_t panel_hook() { return g_panel ? (uint64_t)&hook_panel : 0; }
