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
// Cards as dllmain.cpp and manager.cpp make them
X void t_page_cards()
{
    std::vector<uint8_t> taken;
    std::vector<PageLine> v;
    PageCard top;
    top.shape = PageCard::kBanner, top.title = "Mods", top.from = 0x4752c4, top.to = 0xa21caf, top.pill = "3 of 5 running";
    top.text = "Turn them on and off as you like. Changes apply right away, and are kept for next time.";
    v.push_back({0, "", {}, top});
    v.push_back({0, "", {{"Open the folder", "mods-folder", ""}}});
    auto mod = [&](const char *id, const char *name, const char *text, PageCard::State s, const char *pill)
    {
        PageCard c = mod_card(id, name, taken);
        c.about = "v1.0.0 by SaumonDeLuxe", c.text = text, c.state = s, c.pill = pill;
        v.push_back({0, "", {{s == PageCard::kOff ? "Enable" : "Disable", s == PageCard::kOff ? "mod-on" : "mod-off", id, s == PageCard::kOff ? PageButton::kPrimary : PageButton::kSecondary}}, c});
    };
    mod("game-activity-toggle", "Game Activity Toggle", "A button next to the microphone that shows or hides the game you are playing.", PageCard::kOn, "Running");
    mod("_invisible-typing", "Invisible Typing", "Others do not see when you are typing. A button next to the microphone turns it on and off.", PageCard::kOff, "Disabled");
    mod("music-controls", "Music Controls", "What Spotify is playing, above your microphone, with buttons for the previous track, pause and the next track. Works with other players too.", PageCard::kOn, "Running");
    mod("read-all", "Read All", "Stopped by an error: betterphoenix.log says which one.", PageCard::kWrong, "Error");
    mod("saumons", "\xc3\xa9t\xc3\xa9 et saumons !", "Un bouton qui fait pleuvoir des saumons sur Discord.", PageCard::kOn, "Running");
    page_set(kTabMods, v);

    v.clear();
    top.title = "Themes", top.pill = "", top.from = 0xbe185d, top.to = 0xc2410c, top.text = "Create your own, or add one made for BetterDiscord: its colours and its background picture are applied.";
    v.push_back({0, "", {}, top});
    v.push_back({0, "", {{"Create a theme", "create", "", PageButton::kPrimary}, {"Add from a link", "link", ""}, {"Add a file", "file", ""}, {"Open the folder", "folder", ""}}});
    auto theme = [&](const char *file, const char *name, const char *text, bool on, uint32_t accent, uint32_t background, uint32_t ink)
    {
        PageCard c;
        c.title = name, c.about = "v7.0.1 by ClearVision Team", c.text = text, c.state = on ? PageCard::kOn : PageCard::kOff, c.pill = on ? "Enabled" : "";
        c.preview = true, c.accent = accent, c.background = background, c.ink = ink;
        v.push_back({0, "", {{on ? "Disable" : "Enable", on ? "off" : "on", file, on ? PageButton::kSecondary : PageButton::kPrimary}, {"Edit", "edit", file}, {"Delete", "delete", file, PageButton::kDangerSoft}}, c});
    };
    theme("clearvision.css", "ClearVision V7", "214 colours changed, picture shown.", true, 0x2780e6, 0x101318, 0xdfe0e2);
    theme("_rose.css", "Rose", "", false, 0xe11d74, 0x2a1020, 0xffe4f0);
    theme("_light.css", "Paper", "", false, 0xc2410c, 0xf6f1e7, 0x2b2620);
    auto row = [&](const char *title, const char *about, std::vector<PageButton> b, bool tile, uint32_t color)
    {
        PageCard c;
        c.shape = PageCard::kRow, c.title = title, c.about = about, c.tile = tile, c.from = c.to = color;
        v.push_back({0, "", std::move(b), c});
    };
    row("Accent", "#2780e6", {{"Choose", "color", "accent"}, {"Type a code", "code", "accent"}, {"Reset", "own", "accent"}}, true, 0x2780e6);
    row("Background", "Colour of the theme", {{"Choose", "color", "background"}, {"Type a code", "code", "background"}}, true, 0x101318);
    row("Picture behind Discord", "Picture of the theme", {{"Choose", "picture", ""}, {"No picture", "nopicture", ""}}, false, 0);
    page_set(kTabThemes, v);
}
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
