// Discord fills the tooltip of a server with a closure: it gets the account and the server, and returns an element, or nothing.
// Its table is copied with our functions in it. They let the original work, then put its answer and our lines in a column.
//
// The values come from what Discord already has in memory, read under its own lock, like the original does. Nothing is asked
// to the network: a line whose value is not known is left out.
#include "details.hpp"
#include "element.hpp"
#include <atomic>
#include <unordered_map>

namespace
{
bp::Offsets g_o;
uint64_t g_base;
DetailFormat g_format;
bool g_known;
uint64_t g_table[6]; // free, size, alignment, then three ways to call it

struct Lines // never modified nor freed once published
{
    std::vector<Detail> all;
    bool wants[(int)DetailKind::kCount];
};
std::atomic<const Lines *> g_lines;

template <class F> F fn(uint32_t rva) { return (F)(g_base + rva); }
template <class T> T load(const void *p, size_t at)
{
    T v;
    memcpy(&v, (const uint8_t *)p + at, sizeof v);
    return v;
}

// Discord keeps a pointer to the text for as long as it wants: each one is kept forever, once.
std::unordered_map<std::string, char> *g_texts; // its keys never move. Interface thread only
SharedString keep(const std::string &text)
{
    const std::string &s = g_texts->try_emplace(clean_text(text)).first->first;
    return {0x18, s.c_str(), s.size()};
}

struct Facts
{
    std::string values[(int)DetailKind::kCount]; // empty: not known, or nothing to say
    std::string &operator[](DetailKind k) { return values[(int)k]; }
};

// The entry of a server. The table is { groups, mask, room left, count }: see servers_read in account.cpp.
const uint8_t *server(const uint8_t *state, uint64_t id)
{
    uint64_t t[4];
    memcpy(t, state + g_o.read_map, sizeof t);
    const uint8_t *groups = (const uint8_t *)t[0];
    if (!groups || t[1] >= 0x10000 || (t[1] & (t[1] + 1)) || t[3] > t[1])
        return nullptr;
    for (uint64_t i = 0; t[3] && i <= t[1]; i++)
        if (const uint8_t *e = groups - (i + 1) * g_o.read_entry; !(groups[i] & 0x80) && load<uint64_t>(e, 0) == id)
            return e;
    return nullptr;
}
using GetFn = const uint8_t *(*)(const void *map, const uint64_t *id);
std::string owner_name(const uint8_t *state, const uint8_t *e)
{
    const uint64_t id = load<uint64_t>(e, g_o.srv_owner);
    const uint8_t *user = fn<GetFn>(g_o.user_get)(state + g_o.user_map, &id);
    if (!user)
        return {};
    // { pointer, length }: the display name when there is one, else the user name. The text starts after two counts
    const size_t at = load<uint64_t>(user, 0x30) && load<uint64_t>(user, 0x38) ? 0x30 : 0x18;
    const char *text = load<const char *>(user, at);
    const uint64_t size = load<uint64_t>(user, at + 8);
    return text && size < 1000 ? std::string(text + 0x10, size) : std::string();
}
// Without the categories, nor the threads, which are channels too.
uint64_t channel_count(const uint8_t *state, const uint8_t *e)
{
    const uint8_t *ids = load<const uint8_t *>(e, g_o.srv_channels); // 16 bytes each, the id in the second half
    const uint64_t count = load<uint64_t>(e, g_o.srv_channels + 8);
    uint64_t n = 0;
    for (uint64_t i = 0; ids && count < 10000 && i < count; i++)
    {
        const uint64_t id = load<uint64_t>(ids, i * 16 + 8);
        const uint8_t *channel = fn<GetFn>(g_o.chan_get)(state + g_o.chan_map, &id);
        const uint16_t kind = channel ? load<uint16_t>(channel, g_o.chan_type) : 4;
        n += kind != 4 && !(kind >= 10 && kind <= 12) && kind != 19;
    }
    return n;
}
Facts look(const void *client, uint64_t id, const Lines &l)
{
    using K = DetailKind;
    constexpr int64_t kLatest = 4102444800000; // 2100
    auto wants = [&](K k) { return l.wants[(int)k]; };
    Facts f;
    int64_t joined = 0;
    uint64_t members = 0, channels = 0, roles = 0, boosts = 0;
    std::string language;

    uint64_t guard[8] = {};
    fn<void *(*)(void *, const void *, const void *)>(g_o.act_lock)(guard, client, (const void *)(g_base + g_o.page_loc));
    const uint8_t *state = (const uint8_t *)guard[0] + 0x10;
    const uint8_t *e = server(state, id);
    if (e)
    {
        // optional numbers: 1 and the number, or 0
        if (load<uint64_t>(e, g_o.srv_members) == 1)
            members = load<uint64_t>(e, g_o.srv_members + 8);
        if (load<uint64_t>(e, g_o.srv_joined) == 1)
            joined = load<int64_t>(e, g_o.srv_joined + 8);
        if (load<uint32_t>(e, g_o.srv_boosts) == 1)
            boosts = load<uint32_t>(e, g_o.srv_boosts + 4);
        if (wants(K::kOwner))
            f[K::kOwner] = owner_name(state, e);
        if (wants(K::kChannels))
            channels = channel_count(state, e);
        if (const uint8_t *table = load<const uint8_t *>(e, g_o.srv_roles))
            roles = load<uint64_t>(table, 0x28);
        // { capacity, pointer, length }, capacity -1 when there is none
        const uint64_t length = load<uint64_t>(e, g_o.srv_locale + 16);
        if (load<int64_t>(e, g_o.srv_locale) != -1 && length >= 2 && length <= 10)
            language.assign(load<const char *>(e, g_o.srv_locale + 8), length);
    }
    fn<void (*)(void *)>(g_o.act_unlock)(guard);

    if (!e)
        return f;
    auto number = [&](K k, uint64_t n)
    {
        if (n && wants(k))
            f[k] = g_format.number(n);
    };
    auto date = [&](K k, int64_t t)
    {
        if (t > 0 && t < kLatest && wants(k))
            f[k] = g_format.date(t);
    };
    number(K::kMembers, members);
    number(K::kChannels, channels);
    number(K::kRoles, roles ? roles - 1 : 0); // without @everyone
    number(K::kBoosts, boosts);
    date(K::kJoined, joined);
    date(K::kCreated, (int64_t)(id >> 22) + 1420070400000); // ids start with their date
    if (wants(K::kLanguage) && !language.empty() && language != "en-US") // what every server has when nobody chose
        f[K::kLanguage] = g_format.language(language);
    return f;
}

using DrawFn = void *(*)(void *out, const uint8_t *closure, void *window, void *app);
void *draw(DrawFn original, void *out, const uint8_t *closure, void *window, void *app)
{
    const Lines *l = g_lines.load(std::memory_order_acquire);
    if (!l || l->all.empty())
        return original(out, closure, window, app);
    // before the original: when it is called only once, it frees the closure
    Facts f = look(closure + g_o.tip_client, load<uint64_t>(closure, g_o.tip_server), *l);
    Element first;
    original(&first, closure, window, app);

    const void *where = (const void *)(g_base + g_o.page_loc);
    Div column, t;
    fn<NewDivFn>(g_o.div_new)(&column, where);
    fn<StyleFn>(g_o.page_flex)(&t, &column);
    fn<StyleFn>(g_o.page_col)(&column, &t);
    fn<GapFn>(g_o.page_gap)(&t, &column, 4);
    if (load<uint64_t>(&first, 0)) // not "nothing"
        fn<PushFn>(g_o.div_push)(&t, &first);
    for (const Detail &d : l->all)
        if (const std::string &value = f[d.kind]; !value.empty())
        {
            SharedString s = keep(d.before + value + d.after);
            Text text;
            fn<TextFn>(g_o.page_text)(&text, bp::kTextSmall, &s, where);
            fn<ChildFn>(g_o.page_child)(&column, &t, &text);
            t = column;
        }
    return fn<AnyFn>(g_o.page_any)(out, &t);
}
void *draw_once(void *out, const uint8_t *closure, void *window, void *app)
{
    return draw((DrawFn)load<uint64_t>((const void *)(g_base + g_o.tip_table), 24), out, closure, window, app);
}
void *draw_again(void *out, const uint8_t *closure, void *window, void *app)
{
    return draw((DrawFn)load<uint64_t>((const void *)(g_base + g_o.tip_table), 32), out, closure, window, app);
}
} // namespace

void details_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave, const DetailFormat &format)
{
    g_o = o, g_base = base, g_format = format;
    if (!(g_known = o.tip_lea && o.act_lock && o.act_unlock && o.page_text && o.page_loc))
        return;
    g_texts = new std::unordered_map<std::string, char>;
    memcpy(g_table, (const void *)(base + o.tip_table), sizeof g_table);
    g_table[3] = (uint64_t)&draw_once;
    g_table[4] = g_table[5] = (uint64_t)&draw_again;
    cave->tooltip = (uint64_t)g_table;
}
bool details_known() { return g_known; }
void details_set(const std::vector<Detail> &lines)
{
    auto *l = new Lines{lines, {}};
    for (const Detail &d : lines)
        l->wants[(int)d.kind] = true;
    g_lines.store(l, std::memory_order_release);
}
