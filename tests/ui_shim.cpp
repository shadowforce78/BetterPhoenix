// Petite DLL de test : expose ui.cpp et patch.hpp a l'emulateur.
#include "../src/core/account.hpp"
#include "../src/core/details.hpp"
#include "../src/core/member.hpp"
#include "../src/core/page.hpp"
#include "../src/core/split.hpp"
#include "../src/core/theme.hpp"
#include "../src/core/ui.hpp"
#define X extern "C" __declspec(dllexport)
static bp::Offsets g;
static uint32_t g_clicked;
static bp::Cave *g_cave;
static std::string g_why;
X int t_patch_size() { return sizeof(bp::Patch); }
X uint32_t t_clicked() { return g_clicked; }
X int t_setup(const uint32_t *v, uint64_t base, bp::Cave *cave, uint8_t *stubs, bp::Patch *p, const uint32_t *icons, size_t icon_count)
{
    int i = 0;
#define F(f) g.f = v[i++];
    BP_FIELDS(F)
    ui_init(g, base, cave, [](uint32_t b)
            { g_clicked = b; });
    g.icons.assign(icon_count, "");
    g.icons[icons[0]] = "PuzzlePiece";
    g.icons[icons[1]] = "PaintPalette";
    g.icons[icons[2]] = "Wrench";
    page_init(g, base, cave);
    bp::Hooks h = ui_hooks();
    h.page = page_hook();
    g_cave = cave;
    h.themes = theme_init(g, base, cave, g_why);
    account_init(g, base, cave);
    account_on_click([](uint32_t b) { g_clicked = b; });
    h.account = account_hook();
    h.top = top_hook();
    h.panel = panel_hook();
    details_init(g, base, cave, {[](uint64_t n) { return std::to_string(n); }, [](int64_t t) { return "@" + std::to_string(t); }, [](const std::string &s) { return "<" + s + ">"; }});
    h.tooltip = details_known();
    h.menu = member_hook(g, base);
    h.room = channel_hook();
    h.split = split_hook(g, base);
    h.paste = paste_hook();
    return bp::make_patches(g, base, (uint64_t)cave, (uint64_t)stubs, h, stubs, p);
}
X uint32_t t_add(const char *l, size_t n, uint16_t i) { return ui_add(l, n, i); }
X int t_update(uint32_t b, const char *l, size_t n, uint16_t i) { return ui_update(b, l, n, i); }
X void t_page() { page_set(kTabMain, {{bp::kTextHeading, "BetterPhoenix 1.0"}, {bp::kTextBody, "Été 🐟\n\xff\xed\xa0\x80!"}, {bp::kTextSmall, "a rather long line, longer than an inline string"}}); }
static std::string g_action;
X void t_page_themes()
{
    page_on_click([](const std::string &a, const std::string &b) { g_action = a + "|" + b; });
    page_set(kTabThemes, {{bp::kTextHeading, "Themes (1 active)"}, {0, "", {{"Create", "create", "", PageButton::kPrimary}, {"Open", "open", "é.css"}}},
                          {bp::kTextTitle, "One"}, {bp::kTextSmall, "by me"}, {0, "", {{"Delete", "delete", "one.css", PageButton::kDanger}}}});
}
X void t_page_mods() { page_set(kTabMods, {{bp::kTextHeading, "Mods"}, {bp::kTextTitle, "Salmon"}, {0, "", {{"Disable", "mod-off", "saumons"}}}}); }
X const char *t_action() { return g_action.c_str(); }
X void t_remove(uint32_t b) { ui_remove(b); }
X const char *t_why() { return g_why.c_str(); }
X uint64_t *t_app() { return &g_cave->app; }
X uint64_t *t_themes() { return &g_cave->themes; }
X int t_gradient() { return theme_gradient(); }
X int t_refresh() { return theme_refresh(g_why); }
X uint64_t *t_view() { return &g_cave->view; }
X void t_split(int count) { split_set(count); }
X void t_quiet(int v) { g_cave->quiet = (uint8_t)v; }
X void t_details(int first, int count) // that many kinds, from the first one
{
    std::vector<Detail> l;
    for (int i = first; i < first + count; i++)
        l.push_back({(DetailKind)i, std::string(kDetailNames[i]) + "=", "."});
    details_set(l);
}
X void t_permissions(int on)
{
    const PermissionsMenu m{"Permissions", "Owner!", "Admin!", "Unknown", "None", "Roles", "+", "-", "Same", {{"Moderation", {{1, "Kick"}, {2, "Ban"}}}, {"Text", {{11, "Send"}, {14, "Embed"}, {52, "Slow"}}}}};
    member_set(on ? &m : nullptr);
}
X int t_servers() { return servers_read(); }
X int t_activity() { return activity_read(); }
X int t_set_activity(int v) { return activity_write(v); }
X uint32_t t_account_add(const char *l, size_t n, uint16_t i, int danger) { return account_add({l, n}, i, danger); }
X uint32_t t_top_add(const char *l, size_t n, uint16_t i, int danger) { return account_add({l, n}, i, danger, true); }
X int t_account_update(uint32_t b, const char *l, size_t n, uint16_t i, int danger) { return account_update(b, {l, n}, i, danger); }
X uint32_t t_panel(uint32_t id, const char *title, const char *text, const uint16_t *icons, int buttons) // -1: remove it
{
    if (buttons < 0)
        return panel_set(id, nullptr);
    Panel p{title, text, {}};
    for (int i = 0; i < buttons; i++)
        p.buttons.push_back({"b" + std::to_string(i), icons[i], !i});
    return panel_set(id, &p);
}
X void t_account_remove(uint32_t b) { account_remove(b); }
