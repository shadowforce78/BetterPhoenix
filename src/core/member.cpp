// The menu of a member is a list of rows that Discord makes when it opens. We add two: a line, and a row that opens another menu.
// Such a row holds a closure that returns the rows of its menu when it is needed. Ours all read g_view, filled at the right
// click: only one of these menus is open at a time.
//
// The permissions are those of the server, before what each channel changes. They are computed like Discord does, from the
// roles it already has in memory, under its own lock. Nothing is asked to the network.
#include "member.hpp"
#include "details.hpp"
#include "element.hpp"
#include <algorithm>
#include <atomic>

namespace
{
bp::Offsets g_o;
uint64_t g_base;
std::atomic<const PermissionsMenu *> g_menu; // never modified nor freed once published

template <class F> F fn(uint32_t rva) { return (F)(g_base + rva); }
template <class T> T load(const void *p, size_t at)
{
    T v;
    memcpy(&v, (const uint8_t *)p + at, sizeof v);
    return v;
}

constexpr uint64_t kAdministrator = 1 << 3;
struct Role
{
    uint64_t id, permissions;
    int32_t position;
    std::string name;
};
struct View
{
    const PermissionsMenu *menu;
    bool known, owner;
    uint64_t permissions;
    std::vector<Role> roles; // of the member, the highest one first. Every member has the last one, @everyone
};
View *g_view; // interface thread only

// Sizes checked by the locator
struct Row
{
    static constexpr uint64_t kOpen = 0, kClick = 2, kLine = 4;
    uint64_t words[0x220 / 8];
};
struct Rows
{
    uint64_t room;
    Row *all;
    uint64_t count;
};
enum Kind : uint32_t { kNothing, kRoot, kGroup, kRoles, kRole };
struct Closure // what an Rc points to
{
    uint64_t strong = 1ull << 40, weak = 1ull << 40; // Discord counts its copies, and never reaches 0
    Kind kind;
    uint32_t index;
};
// The table of a closure: free (nothing to do), size, alignment, then three ways to call it
const Closure *closure(Kind kind, uint32_t index)
{
    static std::vector<Closure *> *all; // kept forever, once each
    if (!all)
        all = new std::vector<Closure *>;
    for (Closure *c : *all)
        if (c->kind == kind && c->index == index)
            return c;
    return all->emplace_back(new Closure{.kind = kind, .index = index});
}
uint64_t nothing() { return 0; }
Rows *open(Rows *out, const uint8_t *self);
const uint64_t *table(bool click)
{
    static uint64_t t[2][6];
    for (int i = 0; i < 2 && !t[1][5]; i++)
        t[i][1] = 8, t[i][2] = 8, t[i][3] = t[i][4] = t[i][5] = i ? (uint64_t)&nothing : (uint64_t)&open;
    return t[click];
}

void push(Rows &to, const Row &row)
{
    if (to.count == to.room)
        fn<void (*)(Rows *)>(g_o.menu_grow)(&to); // with Discord's own memory: it frees the list
    to.all[to.count++] = row;
}
void push(Rows &to, const std::string &label, Kind opens = kNothing, uint32_t index = 0)
{
    Row r{};
    const SharedString s = keep_text(label);
    const uint64_t rc = (uint64_t)closure(opens, index), t = (uint64_t)table(!opens);
    if (opens)
        r.words[0] = Row::kOpen, r.words[1] = rc, r.words[2] = t, r.words[3] = 2;
    else
        r.words[0] = Row::kClick, r.words[2] = rc, r.words[3] = t;
    fn<void (*)(void *, const SharedString *, uint8_t, uint8_t)>(g_o.menu_item)(&r.words[opens ? 6 : 4], &s, 0, 0);
    push(to, r);
}
uint32_t push_names(Rows *to, const PermissionGroup &g, uint64_t permissions) // how many; no list: only counts
{
    uint32_t n = 0;
    for (auto &[bit, name] : g.names)
        if (permissions >> bit & 1)
        {
            n++;
            if (to)
                push(*to, name);
        }
    return n;
}

// Called by Discord when one of our menus is needed.
Rows *open(Rows *out, const uint8_t *self)
{
    const auto *c = (const Closure *)(self - offsetof(Closure, kind));
    *out = {0, (Row *)8, 0}; // an empty Vec
    if (!g_view || !g_view->menu)
        return out;
    const View &v = *g_view;
    const PermissionsMenu &m = *v.menu;
    const size_t groups = m.groups.size();
    switch (c->kind)
    {
    case kRoot:
    {
        if (v.owner)
            push(*out, m.owner);
        else if (!v.known)
            push(*out, m.unknown);
        else if (v.permissions & kAdministrator)
            push(*out, m.administrator);
        else
        {
            for (uint32_t i = 0; i < groups; i++)
                if (const uint32_t n = push_names(nullptr, m.groups[i], v.permissions))
                    push(*out, m.groups[i].label + " (" + std::to_string(n) + ")", kGroup, i);
            if (!out->count)
                push(*out, m.none);
        }
        if (v.roles.empty())
            break;
        Row line{};
        line.words[0] = Row::kLine;
        push(*out, line);
        push(*out, m.roles, kRoles);
        break;
    }
    case kGroup:
        if (c->index < groups)
            push_names(out, m.groups[c->index], v.permissions);
        break;
    case kRoles:
        for (uint32_t i = 0; i < v.roles.size(); i++)
            push(*out, v.roles[i].name, kRole, i);
        break;
    case kRole:
        if (c->index < v.roles.size())
        {
            const uint64_t p = v.roles[c->index].permissions;
            if (p & kAdministrator)
                push(*out, m.administrator);
            else
                for (auto &g : m.groups)
                    push_names(out, g, p);
            if (!out->count)
                push(*out, m.none);
        }
        break;
    default:
        break;
    }
    return out;
}

// The roles that both the server and the list have. The table is { counts, groups, mask, room left, count }.
std::vector<Role> roles_of(const uint8_t *entry, const std::vector<uint64_t> &ids)
{
    std::vector<Role> r;
    const uint8_t *t = load<const uint8_t *>(entry, g_o.srv_roles);
    const uint8_t *groups = t ? load<const uint8_t *>(t, 0x10) : nullptr;
    const uint64_t mask = t ? load<uint64_t>(t, 0x18) : 0;
    if (!groups || mask >= 0x10000 || (mask & (mask + 1)) || !load<uint64_t>(t, 0x28))
        return r;
    for (uint64_t i = 0; i <= mask; i++)
    {
        const uint8_t *e = groups - (i + 1) * g_o.role_size;
        if ((groups[i] & 0x80) || std::find(ids.begin(), ids.end(), load<uint64_t>(e, 0)) == ids.end())
            continue;
        const char *name = load<const char *>(e, g_o.role_name); // the text starts after two counts
        const uint64_t size = load<uint64_t>(e, g_o.role_name + 8);
        r.push_back({load<uint64_t>(e, 0), load<uint64_t>(e, g_o.role_perms), load<int32_t>(e, g_o.role_pos),
                     name && size < 1000 ? std::string(name + 0x10, size) : std::string()});
    }
    return r;
}
void look(View &v, const void *client, uint64_t guild, uint64_t user)
{
    v.known = v.owner = false, v.permissions = 0, v.roles.clear();
    uint64_t guard[8] = {};
    fn<void *(*)(void *, const void *, const void *)>(g_o.act_lock)(guard, client, (const void *)(g_base + g_o.page_loc));
    if (const uint8_t *e = server_entry(g_o, (const uint8_t *)guard[0] + 0x10, guild))
    {
        v.owner = load<uint64_t>(e, g_o.srv_owner) == user;
        const uint8_t *people = load<const uint8_t *>(e, g_o.srv_people);
        const uint64_t count = load<uint64_t>(e, g_o.srv_people + 8);
        for (uint64_t i = 0; people && count < 10000000 && i < count; i++)
        {
            const uint8_t *p = people + i * g_o.person_size;
            if (load<uint64_t>(p, g_o.person_id) != user)
                continue;
            const uint8_t *ids = load<const uint8_t *>(p, g_o.person_roles);
            const uint64_t n = load<uint64_t>(p, g_o.person_roles + 8);
            std::vector<uint64_t> mine{guild}; // @everyone has the id of the server
            for (uint64_t k = 0; ids && n < 1000 && k < n; k++)
                mine.push_back(load<uint64_t>(ids, k * 8));
            v.roles = roles_of(e, mine);
            break;
        }
    }
    fn<void (*)(void *)>(g_o.act_unlock)(guard);

    // without the role of everybody, what we have is not complete: better say that we do not know
    if (!(v.known = std::any_of(v.roles.begin(), v.roles.end(), [&](const Role &r) { return r.id == guild; })))
        v.roles.clear();
    std::sort(v.roles.begin(), v.roles.end(), [&](const Role &a, const Role &b)
              {
                  if ((a.id == guild) != (b.id == guild))
                      return b.id == guild;
                  return a.position != b.position ? a.position > b.position : a.id < b.id; });
    for (const Role &r : v.roles)
        v.permissions |= r.permissions;
}

// Instead of the function that makes the rows of the menu.
using RowsFn = Rows *(*)(Rows *out, const void *entries, size_t count, const uint8_t *description, void *host, const uint64_t *methods);
Rows *hook_rows(Rows *out, const void *entries, size_t count, const uint8_t *description, void *host, const uint64_t *methods)
{
    // the original first: it borrows the description, which lives until the menu is done
    Rows *r = fn<RowsFn>(g_o.menu_rows)(out, entries, count, description, host, methods);
    const PermissionsMenu *m = g_menu.load(std::memory_order_acquire);
    const uint64_t guild = load<uint64_t>(description, g_o.menu_guild + 8), user = load<uint64_t>(description, g_o.menu_user);
    if (!m || load<uint64_t>(description, g_o.menu_guild) != 1 || !guild || !user) // not on a server
        return r;
    if (!g_view)
        g_view = new View{};
    const uint8_t *account = ((const uint8_t *(*)(void *))methods[4])(host);
    look(*g_view, account + g_o.act_client, guild, user);
    g_view->menu = m;
    Row line{};
    line.words[0] = Row::kLine;
    push(*out, line);
    push(*out, m->label, kRoot);
    return r;
}
} // namespace

uint64_t member_hook(const bp::Offsets &o, uint64_t base)
{
    g_o = o, g_base = base;
    return o.menu_call && o.act_lock && o.act_unlock && o.page_loc ? (uint64_t)&hook_rows : 0;
}
void member_set(const PermissionsMenu *menu)
{
    g_menu.store(menu ? new PermissionsMenu(*menu) : nullptr, std::memory_order_release);
}
