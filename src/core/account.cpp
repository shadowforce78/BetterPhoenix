// The activity setting: Discord knows which account a view belongs to. We ask it with the numbers of the server list, saved
// each time it is drawn, then read or write the setting with the functions of Discord's own settings pages. No token and no
// network here: Discord saves the change itself.
//
// The buttons: the row at the bottom left is built in one function, which adds the microphone to it. hook_append adds ours
// just before. The row is not made of gpui elements, but takes "components": a name, and a closure that returns an element.
//
// As in ui.cpp, what Discord may point to is never modified nor freed once published.
#include "account.hpp"
#include "element.hpp"
#include <atomic>
#include <vector>

namespace
{
bp::Offsets g_o;
uint64_t g_base;
bp::Cave *g_cave;
bool g_activity, g_buttons;
std::atomic<void (*)(uint32_t)> g_sink;

struct Item
{
    uint32_t id;
    std::string label;
    uint16_t icon;
    bool danger;
};
std::vector<Item> g_items; // mod thread
uint32_t g_serial;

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
std::atomic<const Row *> g_row;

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
void publish()
{
    auto *r = (Row *)calloc(1, sizeof(Row));
    if (!r)
        return;
    const std::string version = std::to_string(++g_serial);
    r->strong = r->weak = 1ll << 40, r->self = r;
    r->key = leak("bp-account-" + version);
    for (const Item &i : g_items)
        r->items[r->count++] = {leak("bp-account-" + version + "-" + std::to_string(i.id)), leak(i.label), i.icon, i.danger,
                                new Handler{1ll << 40, 1ll << 40, i.id}};
    g_row.store(r, std::memory_order_release);
}

// ---- called by Discord
void clicked(const uint32_t *button, void *, void *, void *)
{
    if (auto sink = g_sink.load(std::memory_order_acquire))
        sink(*button);
}
void dropped(void *) {}
void *const g_click_table[6] = {(void *)&dropped, (void *)8, (void *)8, (void *)&clicked, (void *)&clicked, (void *)&clicked};

void *draw(void *out, const Row *const *self, void *, void *)
{
    const Row *r = *self;
    Div row, t;
    fn<NewDivFn>(g_o.div_new)(&t, (const void *)(g_base + g_o.page_loc));
    fn<StyleFn>(g_o.page_flex)(&row, &t);
    fn<GapFn>(g_o.page_gap)(&t, &row, 8); // like the row itself
    for (size_t i = 0; i < r->count; i++)
    {
        const Shown &b = r->items[i];
        const ElementId id{2, b.id, 0};
        RawButton raw;
        Element e;
        fn<NewButtonFn>(g_o.btn_new)(&raw, &id, &b.label);
        const void *table = g_click_table;
        memcpy(raw.bytes + RawButton::kClick, &b.handler, 8);
        memcpy(raw.bytes + RawButton::kClickTable, &table, 8);
        memcpy(raw.bytes + RawButton::kIcon, &b.icon, 2);
        raw.bytes[RawButton::kIconOnly] = 1;
        raw.bytes[RawButton::kSize] = 1; // 32 pixels, like its neighbours
        raw.bytes[RawButton::kLook] = b.danger ? RawButton::kLookDangerSoft : RawButton::kLookIcon;
        fn<ButtonAnyFn>(g_o.btn_any)(&e, &raw);
        fn<PushFn>(g_o.div_push)(&t, &e);
    }
    return fn<AnyFn>(g_o.page_any)(out, &t);
}
void *const g_draw_table[6] = {(void *)&dropped, (void *)8, (void *)8, (void *)&draw, (void *)&draw, (void *)&draw};

struct alignas(16) Component
{
    uint8_t bytes[0x168 + 0x18]; // 0x168: checked by the locator
};
void *hook_append(void *row, void *microphone)
{
    if (const Row *r = g_row.load(std::memory_order_acquire); r && r->count && row)
    {
        Component c;
        void *fallback = fn<void *(*)()>(g_o.node_new)();
        fn<void *(*)(Component *, const char *, size_t, const void *, const void *, void *)>(g_o.node_component)(
            &c, r->key.text, r->key.len, r, g_draw_table, fallback);
        row = fn<void *(*)(void *, Component *)>(g_o.node_push)(row, &c);
    }
    return fn<void *(*)(void *, void *)>(g_o.row_child)(row, microphone);
}
} // namespace

void account_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave)
{
    g_o = o, g_base = base, g_cave = cave;
    g_activity = o.act_set && o.theme_rail && o.page_loc;
    g_buttons = o.row_append && o.btn_new && o.page_loc;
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

bool account_has_buttons() { return g_buttons; }
uint32_t account_add(const std::string &label, uint16_t icon, bool danger)
{
    static uint32_t last;
    if (!g_buttons || g_items.size() >= kMaxAccountButtons)
        return 0;
    g_items.push_back({0x80000000u | (++last & 0x7fffffff), label, icon, danger});
    publish();
    return g_items.back().id;
}
bool account_update(uint32_t button, const std::string &label, uint16_t icon, bool danger)
{
    for (Item &i : g_items)
        if (i.id == button)
            return i.label = label, i.icon = icon, i.danger = danger, publish(), true;
    return false;
}
void account_remove(uint32_t button)
{
    if (std::erase_if(g_items, [&](const Item &i) { return i.id == button; }))
        publish();
}
void account_on_click(void (*sink)(uint32_t)) { g_sink = sink; }
uint64_t account_hook() { return g_buttons ? (uint64_t)&hook_append : 0; }
