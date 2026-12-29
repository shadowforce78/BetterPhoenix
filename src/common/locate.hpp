// Retrouve dans Discord.exe tout ce dont le coeur a besoin, sans adresse en dur.
// Portable : utilise par le lanceur (Windows) et par les tests (Linux).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace bp
{
    struct Offsets
    {
        uint32_t timestamp = 0, image_size = 0;
        uint32_t loop_lea = 0;    // lea rsi, [table]        debut de la boucle de fin de barre
        uint32_t loop_cmp = 0;    // cmp r13, N ; je fin
        uint32_t loop_end = 0;    // cible du je
        uint32_t table = 0;       // table statique { cle, longueur, type, 0 }
        uint32_t table_count = 0; // nombre d'entrees d'origine
        uint32_t row_call = 0;    // appel de la fonction « tuile simple » pour notre type
        uint32_t tile_fn = 0;
        uint32_t text_call = 0; // appel de la traduction du libelle
        uint32_t text_fn = 0;
        uint32_t draw_call = 0; // appel de la fonction commune (icone, identifiant)
        uint32_t draw_fn = 0;
        uint32_t vt_lea = 0; // lea rdi, [vtable du clic]
        uint32_t vtable = 0;
        uint32_t items_off = 0; // position du pointeur de liste dans l'objet de la barre
        uint32_t tile_tag = 0;  // type « Telecharger l'appli »
        uint32_t default_icon = 0;
        // Settings tab. Optional: all zero when this Discord's settings code is not recognised.
        uint32_t page_sec_lea1 = 0, page_sec_lea2 = 0, page_sec_lea3 = 0; // lea reg, [section table]
        uint32_t page_sections = 0, page_section_count = 0;               // 0x40 bytes per section
        uint32_t page_icon_lea = 0, page_icons = 0, page_count = 0;       // u16 icon number per page
        uint32_t page_label = 0, page_label_tail = 0;                     // label code of page 0, and "SharedString from str"
        uint32_t page_filter = 0;                                         // xor eax, eax ; ret: page 0 is never visible
        uint32_t page_call = 0;                                           // page 0 content: into_any(empty div)
        uint32_t page_loc = 0;                                            // a &'static Location
        uint32_t page_any = 0, page_text = 0, page_child = 0;             // div -> element, text component, div.child(text)
        uint32_t page_flex = 0, page_col = 0, page_gap = 0;               // div styles
        // Second tab, "Themes": a page only Discord's developers see. Optional: page_alt is 0 without it.
        uint32_t page_alt = 0, page_alt_label = 0, page_alt_case = 0; // number, label code, content code
        // Third tab, "Mods": "Developer Options", only for Discord's staff. Optional too: page_mods is 0 without it.
        uint32_t page_mods = 0, page_mods_label = 0, page_mods_case = 0;
        uint32_t page_mods_load = 0, page_load = 0; // what it does when it opens (an event); what page 0 does (nothing)
        uint32_t page_mods_section = 0;             // section it leaves
        uint32_t page_menu_lea = 0;                 // the cog's menu has its own copy of the section table
        uint32_t page_case = 0, page_visible = 0;   // content code of page 0, visible(page, flags)
        // Buttons in our tabs. Optional: btn_new is 0 without them.
        uint32_t btn_new = 0, btn_any = 0;  // Button::new(id, label), button -> element
        uint32_t div_new = 0, div_push = 0; // empty div, div.children.push(element)
        // Custom themes. Optional too.
        uint32_t theme_lea1 = 0, theme_lea2 = 0, theme_lea3 = 0;      // lea reg, [theme table]
        uint32_t theme_table = 0, theme_size = 0, theme_once = 0;     // four themes, and "0 = filled"
        uint32_t theme_names = 0, theme_colors = 0;                   // sorted { pointer, length }
        uint32_t theme_json = 0, theme_json_size = 0;                 // the file the table is filled from
        uint32_t theme_skip = 0;                                      // jne: "this window already has this theme"
        uint32_t theme_current = 0, theme_set = 0, theme_refresh = 0; // (app), (id, app), (app)
        uint32_t theme_id_off = 0, theme_mix_off = 0;                 // in the current theme; mix is 2 without gradient
        uint32_t theme_call = 0, theme_rail = 0;                      // drawing of the server list, its third argument leads to app
        // Translucent windows. Optional too: glass_set is 0 without it.
        uint32_t glass_set = 0;                  // set_background_appearance(&window, kind): 0 opaque, 1 transparent
        uint32_t glass_kind = 0, glass_hwnd = 0; // position of both in the state of a window
        // "Share my activity" setting of the account. Optional too: act_set is 0 without it.
        uint32_t act_session = 0;                             // (view id, view id, app) -> signed in account, or null
        uint32_t act_client = 0, act_id = 0, act_second = 0;  // in an account: its client, its number ; (client) -> second number
        uint32_t act_lock = 0, act_unlock = 0, act_state = 0; // (guard, client, location), (guard), settings in the locked state
        uint32_t act_read = 0, act_key = 0;                   // (settings, key) -> bool
        uint32_t act_set = 0;                                 // (name, length, value, number, second number, app)
        // Buttons next to the microphone one. Optional too: row_append is 0 without them.
        uint32_t row_append = 0, row_child = 0;                   // call that adds the microphone to the row: (row, node) -> row
        uint32_t node_new = 0, node_component = 0, node_push = 0; // (), (out, key, length, Rc<dyn Fn>, table, node), (node, component)
        // "X is typing...". Optional too: typing_call is 0 without it.
        uint32_t typing_call = 0, typing_due = 0; // call that decides whether to tell the others, and the function it calls
        // "Mark as read", for servers. Optional too: read_send is 0 without it.
        uint32_t read_now = 0, read_collect = 0; // (client) -> time ; (out, client, { ids, count, &time }, location)
        uint32_t read_notify = 0, read_send = 0; // (client, out + 0x18) ; (client, entries, count)
        uint32_t read_free = 0;                  // (entries)
        uint32_t read_map = 0, read_entry = 0;   // hash table of the servers in the locked state, size of its entries
        // Small buttons above the server list. Optional too: rail_call is 0 without it.
        uint32_t rail_call = 0;                            // draws the whole list: (out: a div, ...)
        uint32_t div_full = 0, div_min = 0, div_fixed = 0; // styles, (out, div): 100% wide and high ; may shrink to 0 ; never shrinks
        uint32_t div_center = 0, div_pad = 0;              // centers its children ; (out, div, pixels): space above and below
        // Text in the tooltip of a server. Optional too: tip_lea is 0 without it.
        uint32_t tip_lea = 0, tip_table = 0;                                                     // lea rdx, [table of the closure that fills the tooltip], and that table
        uint32_t tip_client = 0, tip_server = 0;                                                 // in the closure: the client of the account, id of the server
        uint32_t srv_owner = 0, srv_boosts = 0, srv_locale = 0, srv_members = 0, srv_joined = 0; // in an entry of the table of the servers
        uint32_t srv_roles = 0, srv_channels = 0;                                                // same: pointer to the shared table of the roles ; { pointer, count } of 16 byte ids
        uint32_t chan_map = 0, chan_get = 0, chan_type = 0;                                      // channels in the locked state ; (map, &id) -> channel, or null ; its kind
        uint32_t user_map = 0, user_get = 0;                                                     // same for the users Discord knows
        // Lines of mods above the microphone. Optional too: panel_call is 0 without them.
        uint32_t panel_call = 0, text_cut = 0; // adds the row of the account to the card ; (out, text): one line, then "..."
        uint32_t div_style = 0;                // (div) -> its style, and where each field is in it: a kind and a number
        uint32_t st_size = 0, st_least = 0, st_grow = 0, st_shrink = 0, st_basis = 0, st_padding = 0, st_align = 0;
        // Colours of a div, for the cards of our tabs. Optional too: st_background is 0 without them. What a field holds is in box.hpp
        uint32_t st_background = 0, st_border = 0, st_border_color = 0, st_radius = 0;
        // Permissions of a member, in the menu of a right click. Optional too: menu_call is 0 without it.
        uint32_t menu_call = 0, menu_rows = 0;                               // turns what the menu must have into rows: (out: Vec, entries, count, description, host, its table)
        uint32_t menu_grow = 0, menu_item = 0;                               // room for one more row: (Vec) ; how a row looks: (out, label, 0, 0)
        uint32_t menu_guild = 0, menu_user = 0;                              // in the description: { 1, id of the server } and the id of the user
        uint32_t srv_people = 0;                                             // in an entry of the table of the servers: { pointer, count } of the members Discord has loaded
        uint32_t person_size = 0, person_id = 0, person_roles = 0;           // a member: its id, and { pointer, count } of the ids of its roles
        uint32_t role_size = 0, role_name = 0, role_perms = 0, role_pos = 0; // a role, in the table of the roles. The id comes first
        // Permissions that a channel changes, in its menu. Optional too: room_call is 0 without it.
        uint32_t room_call = 0, room_clean = 0;   // last call of the function that makes the menu of a channel: (out: Vec, rows: Vec)
        uint32_t room_id = 0, room_app = 0;       // from rbp in that function: the id of the channel, and the app
        uint32_t chan_guild = 0, chan_parent = 0; // in a channel: { 1, id }
        uint32_t chan_rules = 0;                  // null, or { counts, room, pointer, count } of { id, allowed, denied, 0 for a role }
        // Long messages. Optional too: split_call is 0 without it.
        uint32_t split_call = 0, split_refuse = 0;                    // in split_submit, where the text is too long: (pane, { length, limit, limit < 2001 }, context)
        uint32_t split_submit = 0, split_window = 0;                  // what Enter does: (pane, ask, window, context) ; from rbp in there: the window
        uint32_t split_editor = 0, split_read = 0, split_text = 0;    // in a pane: the text box ; (app + 0x28, two numbers of the box) -> it ; in it: { pointer, length }
        uint32_t split_update = 0, split_change = 0, split_type = 0;  // (app, box, type, 54, closure, its table) ; table of the closure that replaces the text ; name of the type
        uint32_t split_paste = 0, split_long = 0;                     // when a text is pasted: asks whether it becomes a file ; (text, length) -> more than 4000 units
        std::vector<std::string> icons;
    };

    constexpr uint32_t kMaxSections = 16, kMaxPages = 32, kMaxPageCount = 64;
    // numbers of Discord's text styles, checked by the locator
    constexpr uint16_t kTextHeading = 7, kTextSmall = 15, kTextSmallBold = 17, kTextBody = 18, kTextTitle = 20;

    class Locator
    {
    public:
        Locator(const uint8_t *file, size_t size) : f_(file), n_(size) {}

        // vrai si tout a ete trouve ET recoupe ; sinon error() dit ou ca bloque
        bool run(Offsets &o)
        {
            if (!(headers(o) && loop(o) && tile(o) && row(o) && items(o) && icons(o)))
                return false;
            Offsets p = o;
            if (settings(p))
                o = p;
            else
                std::swap(err_, page_err_);
            p = o;
            if (o.page_call && buttons(p))
                o = p;
            else if (o.page_call)
                std::swap(err_, button_err_);
            p = o;
            if (themes(p))
                o = p;
            else
                std::swap(err_, theme_err_);
            p = o;
            if (glass(p))
                o = p;
            else
                std::swap(err_, glass_err_);
            p = o;
            if (activity(p))
                o = p;
            else
                std::swap(err_, activity_err_);
            p = o;
            if (account(p))
                o = p;
            else
                std::swap(err_, account_err_);
            p = o;
            if (typing(p))
                o = p;
            else
                std::swap(err_, typing_err_);
            p = o;
            if (reading(p))
                o = p;
            else
                std::swap(err_, reading_err_);
            p = o;
            if (top(p))
                o = p;
            else
                std::swap(err_, top_err_);
            p = o;
            if (details(p))
                o = p;
            else
                std::swap(err_, details_err_);
            p = o;
            if (panel(p))
                o = p;
            else
                std::swap(err_, panel_err_);
            p = o;
            if (cards(p))
                o = p;
            else
                std::swap(err_, card_err_);
            p = o;
            if (menu(p))
                o = p;
            else
                std::swap(err_, menu_err_);
            p = o;
            if (channel_menu(p))
                o = p;
            else
                std::swap(err_, room_err_);
            p = o;
            if (splitting(p))
                o = p;
            else
                std::swap(err_, split_err_);
            return true;
        }
        const std::string &error() const { return err_; }
        // why the settings tab is not available, empty when it is
        const std::string &page_error() const { return page_err_; }
        const std::string &button_error() const { return button_err_; }
        // same thing for custom themes
        const std::string &theme_error() const { return theme_err_; }
        // same thing for the picture behind Discord
        const std::string &glass_error() const { return glass_err_; }
        // same thing for the activity setting, and for the buttons next to the microphone one
        const std::string &activity_error() const { return activity_err_; }
        const std::string &account_error() const { return account_err_; }
        const std::string &typing_error() const { return typing_err_; }
        const std::string &reading_error() const { return reading_err_; }
        const std::string &top_error() const { return top_err_; }
        const std::string &details_error() const { return details_err_; }
        const std::string &panel_error() const { return panel_err_; }
        const std::string &card_error() const { return card_err_; }
        const std::string &menu_error() const { return menu_err_; }
        const std::string &channel_menu_error() const { return room_err_; }
        const std::string &split_error() const { return split_err_; }

    private:
        struct Section
        {
            std::string name;
            uint32_t rva, vsize, raw, rsize;
        };
        const uint8_t *f_;
        size_t n_;
        uint64_t base_ = 0;
        std::vector<Section> sec_;
        uint32_t style_print_ = 0; // prints every field of a style with its name, found by top()
        std::string err_, page_err_, theme_err_, glass_err_, button_err_, activity_err_, account_err_, typing_err_, reading_err_, top_err_, details_err_, panel_err_, card_err_, menu_err_, room_err_, split_err_;
        uint32_t compass_ = ~0u;

        bool fail(const std::string &m)
        {
            err_ = m;
            return false;
        }
        template <class T>
        T file(size_t off) const
        {
            T v{};
            if (off <= n_ && sizeof(T) <= n_ - off)
                memcpy(&v, f_ + off, sizeof(T));
            return v;
        }
        const Section *section(std::string_view name) const
        {
            for (auto &s : sec_)
                if (s.name == name)
                    return &s;
            return nullptr;
        }
        // pointeur vers n octets a cette adresse relative, ou nullptr
        const uint8_t *at(uint64_t rva, size_t n = 1) const
        {
            for (auto &s : sec_)
                if (rva >= s.rva && rva - s.rva < s.rsize && n <= s.rsize - (rva - s.rva))
                    return f_ + s.raw + (rva - s.rva);
            return nullptr;
        }
        template <class T>
        T get(uint64_t rva) const
        {
            T v{};
            if (auto p = at(rva, sizeof(T)))
                memcpy(&v, p, sizeof(T));
            return v;
        }
        std::string_view str(uint64_t va, uint64_t len) const
        {
            auto p = va >= base_ && len < 4096 ? at(va - base_, len) : nullptr;
            return p ? std::string_view((const char *)p, len) : std::string_view();
        }
        // cible d'une instruction dont le deplacement de 32 bits est a rva+op, longueur len
        uint32_t rel(uint32_t rva, int op, int len) const { return rva + len + get<int32_t>(rva + op); }

        bool headers(Offsets &o)
        {
            if (file<uint16_t>(0) != 0x5a4d)
                return fail("ce n'est pas un executable Windows");
            uint32_t pe = file<uint32_t>(0x3c);
            if (file<uint32_t>(pe) != 0x4550 || file<uint16_t>(pe + 24) != 0x20b)
                return fail("en-tete PE 64 bits introuvable");
            o.timestamp = file<uint32_t>(pe + 8);
            o.image_size = file<uint32_t>(pe + 24 + 56);
            base_ = file<uint64_t>(pe + 24 + 24);
            size_t t = pe + 24 + file<uint16_t>(pe + 20);
            for (int i = 0; i < file<uint16_t>(pe + 6); i++, t += 40)
            {
                Section s;
                char name[9] = {};
                for (int k = 0; k < 8; k++)
                    name[k] = file<char>(t + k);
                s.name = name;
                s.vsize = file<uint32_t>(t + 8);
                s.rva = file<uint32_t>(t + 12);
                s.rsize = file<uint32_t>(t + 16);
                s.raw = file<uint32_t>(t + 20);
                if (s.raw > n_ || s.rsize > n_ - s.raw)
                    return fail("fichier tronque");
                s.rsize = std::min(s.rsize, s.vsize);
                sec_.push_back(s);
            }
            if (!section(".text") || !section(".rdata") || !section(".pdata"))
                return fail("sections attendues absentes");
            return true;
        }

        // cherche une signature "48 8D ?? .." dans [from, to[ (adresses relatives) ; 0,0 = tout .text
        std::vector<uint32_t> scan(const char *sig, uint32_t from = 0, uint32_t to = 0) const
        {
            std::vector<int> pat;
            for (const char *s = sig; *s;)
            {
                if (*s == ' ')
                {
                    s++;
                    continue;
                }
                pat.push_back(*s == '?' ? -1 : (int)strtol(std::string(s, 2).c_str(), nullptr, 16));
                s += 2;
            }
            const Section *t = section(".text");
            if (!from)
            {
                from = t->rva;
                to = t->rva + t->rsize;
            }
            from = std::max(from, t->rva);
            to = std::min(to, t->rva + t->rsize);
            std::vector<uint32_t> out;
            if (to <= from || to - from < pat.size())
                return out;
            // ancre : la plus longue suite d'octets fixes, cherchee en premier
            size_t best = 0, blen = 0;
            for (size_t i = 0; i < pat.size();)
            {
                size_t j = i;
                while (j < pat.size() && pat[j] >= 0)
                    j++;
                if (j - i > blen)
                    best = i, blen = j - i;
                i = j + 1;
            }
            std::string anchor;
            for (size_t i = 0; i < blen; i++)
                anchor += (char)pat[best + i];
            const uint8_t *b = f_ + t->raw + (from - t->rva), *e = b + (to - from);
            std::boyer_moore_horspool_searcher s(anchor.begin(), anchor.end());
            for (const char *p = (const char *)b + best, *end = (const char *)e; out.size() < 64;)
            {
                p = std::search(p, end, s);
                if (p == end)
                    break;
                const uint8_t *m = (const uint8_t *)p - best;
                bool ok = m + pat.size() <= e;
                for (size_t i = 0; ok && i < pat.size(); i++)
                    ok = pat[i] < 0 || m[i] == pat[i];
                if (ok)
                    out.push_back(from + (uint32_t)(m - b));
                p++;
            }
            return out;
        }
        // debut de la fonction qui contient cette adresse (.pdata, morceaux chaines compris)
        uint32_t function(uint32_t rva) const
        {
            const Section *p = section(".pdata");
            for (int hop = 0; hop < 32; hop++)
            {
                size_t lo = 0, hi = p->rsize / 12;
                while (lo < hi)
                {
                    size_t m = (lo + hi) / 2;
                    uint32_t b = get<uint32_t>(p->rva + m * 12);
                    if (b && b <= rva)
                        lo = m + 1;
                    else
                        hi = m;
                }
                if (!lo)
                    return 0;
                uint32_t e = p->rva + (uint32_t)(lo - 1) * 12, b = get<uint32_t>(e), u = get<uint32_t>(e + 8);
                if (rva >= get<uint32_t>(e + 4))
                    return 0;
                if (!((get<uint8_t>(u) >> 3) & 4))
                    return b;
                rva = get<uint32_t>(u + 4 + 2 * ((get<uint8_t>(u + 2) + 1) & ~1));
            }
            return 0;
        }
        static std::string count(const std::vector<uint32_t> &v) { return std::to_string(v.size()) + " correspondance(s)"; }

        bool loop(Offsets &o)
        {
            auto m = scan("45 31 ED 48 8D 35 ?? ?? ?? ?? 41 B6 01 48 8D 9D ?? ?? ?? ?? 49 83 FD ?? 0F 84 ?? ?? ?? ?? "
                          "4D 8B 7C 35 00 4D 8B 64 35 08");
            std::vector<uint32_t> good;
            for (uint32_t a : m)
            {
                uint32_t tab = rel(a + 3, 3, 7), n = get<uint8_t>(a + 23) / 0x20;
                if (n < 1 || n > 3 || get<uint8_t>(a + 23) % 0x20)
                    continue;
                bool add = false;
                for (uint32_t i = 0; i < n; i++)
                    add |= str(get<uint64_t>(tab + i * 0x20), get<uint64_t>(tab + i * 0x20 + 8)) == "rail-add";
                if (add)
                    good.push_back(a);
            }
            if (good.size() != 1)
                return fail("fin de la barre des serveurs : " + count(good));
            uint32_t a = good[0];
            o.loop_lea = a + 3;
            o.loop_cmp = a + 20;
            o.loop_end = rel(a + 24, 2, 6);
            o.table = rel(o.loop_lea, 3, 7);
            o.table_count = get<uint8_t>(a + 23) / 0x20;
            return true;
        }

        bool tile(Offsets &o)
        {
            // cmp eax, TYPE ; jne ; ... ; traduction de DOWNLOAD_APPS ; ... ; fonction commune
            auto m = scan("4C 8D 05 ?? ?? ?? ?? 4C 89 47 18 48 89 5F 20 4C 89 47 28 48 89 5F 30 66 B8 ?? ?? 66 89 47 38 "
                          "48 89 77 40 48 89 74 24 30 48 89 7C 24 28 66 89 44 24 20 48 8D 8D ?? ?? ?? ?? "
                          "48 8D 95 ?? ?? ?? ?? 4D 89 C1 E8 ?? ?? ?? ??");
            std::vector<uint32_t> good;
            for (uint32_t a : m)
                if (str(base_ + rel(a, 3, 7), 13) == "rail-download")
                    good.push_back(a);
            if (good.size() != 1)
                return fail("tuile Telecharger : " + count(good));
            uint32_t a = good[0];
            o.default_icon = get<uint16_t>(a + 25);
            o.draw_call = a + 67;
            o.draw_fn = rel(o.draw_call, 1, 5);

            auto t = scan("48 8D 15 ?? ?? ?? ?? 48 8D BD ?? ?? ?? ?? 49 B9 ?? ?? ?? ?? ?? ?? ?? ?? 41 B8 0D 00 00 00 48 89 F9 E8 ?? ?? ?? ??",
                          a - 0x60, a);
            if (t.size() != 1 || str(base_ + rel(t[0], 3, 7), 13) != "DOWNLOAD_APPS")
                return fail("libelle de la tuile : " + count(t));
            o.text_call = t[0] + 33;
            o.text_fn = rel(o.text_call, 1, 5);

            auto c = scan("83 F8 ?? 0F 85 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ??", a - 0x90, t[0]);
            if (c.size() != 1)
                return fail("type de la tuile : " + count(c));
            o.tile_tag = get<uint8_t>(c[0] + 2);

            auto v = scan("48 89 02 48 8D 3D ?? ?? ?? ?? 48 89 7A 08", a, a + 0x200);
            if (v.size() != 1)
                return fail("clic de la tuile : " + count(v));
            o.vt_lea = v[0] + 3;
            o.vtable = rel(o.vt_lea, 3, 7);
            uint64_t q[6];
            for (int i = 0; i < 6; i++)
                q[i] = get<uint64_t>(o.vtable + 8 * i);
            const Section *x = section(".text");
            for (int i : {3, 4, 5})
                if (q[i] < base_ + x->rva || q[i] >= base_ + x->rva + x->rsize)
                    return fail("vtable du clic inattendue");
            if (q[1] > 0x1000 || q[2] != 8 || q[4] != q[5])
                return fail("vtable du clic inattendue");
            // juste apres, la tuile Decouvrir : sert a verifier la numerotation des icones
            auto d = scan("4C 8D 05 ?? ?? ?? ?? 4C 89 47 18 B8 0D 00 00 00", a, a + 0x400);
            if (d.size() == 1 && str(base_ + rel(d[0], 3, 7), 13) == "rail-discover")
            {
                auto i = scan("66 B8 ?? ?? 66 89 47 38", d[0], d[0] + 0x40);
                if (i.size() == 1)
                    compass_ = get<uint16_t>(i[0] + 2);
            }
            o.tile_fn = function(a);
            return o.tile_fn ? true : fail("fonction de la tuile introuvable");
        }

        bool row(Offsets &o)
        {
            auto m = scan("41 C7 01 ?? 00 00 00 C6 85 ?? ?? ?? ?? 01 48 8B 85 ?? ?? ?? ?? 48 89 44 24 28 48 89 5C 24 20 "
                          "48 8D 8D ?? ?? ?? ?? 4C 89 F2 4D 89 E8 E8 ?? ?? ?? ??");
            std::vector<uint32_t> good;
            for (uint32_t a : m)
                if (get<uint8_t>(a + 3) == o.tile_tag && rel(a + 44, 1, 5) == o.tile_fn)
                    good.push_back(a);
            if (good.size() != 1)
                return fail("ligne de la tuile : " + count(good));
            o.row_call = good[0] + 44;
            return true;
        }

        bool items(Offsets &o)
        {
            uint32_t f = function(o.row_call);
            auto m = scan("4C 3B 82 ?? ?? ?? ?? 0F 83 ?? ?? ?? ?? 4D 89 C5 49 89 D6 48 8B 82 ?? ?? ?? ?? 4C 89 C1 48 C1 E1 04 8B 34 08",
                          f, f + 0x100);
            if (!f || m.size() != 1)
                return fail("liste des elements : " + count(m));
            o.items_off = get<uint32_t>(m[0] + 22);
            if (get<uint32_t>(m[0] + 3) != o.items_off + 8)
                return fail("liste des elements : disposition inattendue");
            return true;
        }

        bool icons(Offsets &o)
        {
            const Section *r = section(".rdata");
            auto name = [&](uint32_t rva) -> std::string_view
            {
                uint64_t va = get<uint64_t>(rva), len = get<uint64_t>(rva + 8);
                if (len < 11 || len > 80 || va < base_ + r->rva || va >= base_ + r->rva + r->rsize)
                    return {};
                auto s = str(va, len);
                if (s.size() < 11 || s.substr(0, 6) != "icons/" || s.substr(s.size() - 4) != ".svg")
                    return {};
                return s.substr(6, s.size() - 10);
            };
            for (uint32_t a = r->rva; a + 48 <= r->rva + r->rsize; a += 8)
            {
                if (name(a).empty() || name(a + 24).empty())
                    continue;
                std::vector<std::string> v;
                uint32_t p = a;
                // les variantes (« CircleCheck.secondary ») sont dans la table mais n'ont pas de numero
                for (; !name(p).empty(); p += 24)
                    if (name(p).find('.') == std::string_view::npos)
                        v.emplace_back(name(p));
                // deux reperes connus : l'icone de la tuile Telecharger et celle de Decouvrir
                if (v.size() > 300 && o.default_icon < v.size() && v[o.default_icon] == "Download" && compass_ < v.size() &&
                    v[compass_] == "Compass")
                {
                    o.icons = std::move(v);
                    return true;
                }
                a = p - 8;
            }
            return fail("table des icones introuvable");
        }

        // The settings window has a page nothing uses: number 0, "Profiles". It is in no section, always filtered out, and
        // its content is an empty div. The tab takes its place.
        bool settings(Offsets &o)
        {
            // sidebar: loop over the sections
            auto m = scan("48 81 FE ?? ?? 00 00 0F 84 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 8B 44 0E 30 48 8B 4C 0E 38 48 01 C1");
            if (m.size() != 1)
                return fail("settings sections: " + count(m));
            const uint32_t a = m[0], bytes = get<uint32_t>(a + 3), side = function(a);
            o.page_sec_lea1 = a + 13;
            o.page_sections = rel(o.page_sec_lea1, 3, 7);
            o.page_section_count = bytes / 0x40;
            if (!side || bytes % 0x40 || o.page_section_count < 2 || o.page_section_count > kMaxSections)
                return fail("settings sections: unexpected size");
            uint32_t top = 0;
            for (uint32_t i = 0; i < o.page_section_count; i++)
            {
                const uint32_t s = o.page_sections + i * 0x40;
                const auto pages = str(get<uint64_t>(s + 0x30), get<uint64_t>(s + 0x38));
                if (str(get<uint64_t>(s + 8), get<uint64_t>(s + 16)).substr(0, 14) != "USER_SETTINGS_" &&
                    str(get<uint64_t>(s + 8), get<uint64_t>(s + 16)) != "BILLING")
                    return fail("settings sections: unexpected name");
                if (pages.empty() || pages.size() > kMaxPages)
                    return fail("settings sections: unexpected pages");
                for (char c : pages)
                {
                    if (!c)
                        return fail("settings page 0 is in use");
                    top = std::max(top, (uint32_t)(uint8_t)c);
                }
            }
            const uint32_t last = o.page_sections + (o.page_section_count - 1) * 0x40;
            if (str(get<uint64_t>(last + 8), get<uint64_t>(last + 16)) != "USER_SETTINGS_UTILITY_SECTION" ||
                get<uint64_t>(last + 0x38) >= kMaxPages)
                return fail("settings sections: unexpected last section");
            o.page_count = top + 1;
            if (o.page_count > kMaxPageCount)
                return fail("settings pages: too many");
            auto same = [&](const char *sig, uint32_t from, uint32_t to)
            {
                std::vector<uint32_t> v;
                for (uint32_t x : scan(sig, from, to))
                    if (rel(x, 3, 7) == o.page_sections)
                        v.push_back(x);
                return v;
            };
            auto l2 = same("48 8D 05 ?? ?? ?? ?? 48 01 C6 C6 85 ?? ?? ?? ?? 01 48 89 D9 48 89 F2 E8", a, a + 0x400);
            auto l3 = same("4C 8D 25 ?? ?? ?? ?? 48 8D 5D ?? 4B 8B 74 25 30 4F 8B 7C 25 38 49 83 C5 40", 0, 0);
            if (l2.size() != 1 || l3.size() != 1)
                return fail("settings sections: " + count(l2) + ", " + count(l3));
            o.page_sec_lea2 = l2[0], o.page_sec_lea3 = l3[0];

            // sidebar row: label(page), then the icon table, checked against icons whose meaning is known
            auto ic = scan("E8 ?? ?? ?? ?? 90 0F B6 85 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 66 8B 34 41", a, a + 0x800);
            if (ic.size() != 1)
                return fail("settings icons: " + count(ic));
            o.page_icon_lea = ic[0] + 13;
            o.page_icons = rel(o.page_icon_lea, 3, 7);
            auto icon = [&](uint32_t page) -> std::string
            {
                uint16_t i = get<uint16_t>(o.page_icons + 2 * page);
                return i < o.icons.size() ? o.icons[i] : "";
            };
            if (icon(0) != "User" || icon(11) != "PaintPalette" || icon(15) != "Language")
                return fail("settings icons: unexpected table");

            // label function: jump table by page; page 0 is "Profiles", another page shows how to return a plain string
            const uint32_t lf = rel(ic[0], 1, 5);
            auto jt = scan("0F B6 C2 48 8D 0D ?? ?? ?? ?? 48 63 04 81 48 01 C8 FF E0", lf, lf + 0x20);
            if (jt.size() != 1)
                return fail("settings labels: " + count(jt));
            const uint32_t lt = rel(jt[0] + 3, 3, 7);
            o.page_label = lt + get<int32_t>(lt);
            if (scan("48 8D 05 ?? ?? ?? ?? 48 8D 4C 24 30 48 89 01 48 C7 41 08 08 00 00 00", o.page_label, o.page_label + 23).size() != 1 ||
                str(base_ + rel(o.page_label, 3, 7), 8) != "Profiles")
                return fail("settings labels: unexpected page 0");
            for (uint32_t x : scan("48 8D 15 ?? ?? ?? ?? 41 B8 0F 00 00 00 48 89 F1 E8 ?? ?? ?? ?? E9", lf, lf + 0x1000))
                if (str(base_ + rel(x, 3, 7), 15) == "Build Overrides")
                    o.page_label_tail = x + 13;
            if (!o.page_label_tail)
                return fail("settings labels: no plain label");

            // visibility: the sidebar calls it, and it ends with "page 0: false, anything else: true"
            auto vf = scan("49 B8 00 00 00 00 00 00 00 01 48 89 D0 48 C1 E8 28 83 E0 01 F6 C2 01");
            if (vf.size() != 1)
                return fail("settings visibility: " + count(vf));
            auto vt = scan("45 85 C9 75 03 31 C0 C3 B0 01 C3", vf[0], vf[0] + 0x100);
            bool called = false;
            for (uint32_t x = a - 0x800; x < a && !called; x++)
                called = get<uint8_t>(x) == 0xe8 && rel(x, 1, 5) == vf[0];
            if (vt.size() != 1 || !called)
                return fail("settings visibility: " + count(vt));
            o.page_filter = vt[0] + 5;
            o.page_visible = vf[0];

            // content: jump table by page; page 0 is into_any(div())
            std::vector<uint32_t> cc;
            uint32_t cases = 0, current = 0; // jump table, position of the page number in the view
            for (uint32_t x : scan("48 8D 15 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 8D 95 ?? ?? ?? ?? 48 89 F1 E8 ?? ?? ?? ?? 90 E9"))
                if (location(rel(x, 3, 7)).ends_with("\\settings\\user\\host\\section.rs"))
                {
                    const uint32_t f = function(x);
                    for (uint32_t d : scan("0F B6 83 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 63 04 81 48 01 C8 FF E0", f, x))
                        if (uint32_t t = rel(d + 7, 3, 7); t + get<int32_t>(t) == x)
                            cc.push_back(x), cases = t, current = get<uint32_t>(d + 3);
                }
            if (cc.size() != 1)
                return fail("settings content: " + count(cc));
            o.page_loc = rel(cc[0], 3, 7);
            o.page_case = cc[0];
            o.page_call = cc[0] + 30;
            o.page_any = rel(o.page_call, 1, 5);

            // text component: used by the sidebar itself. 0x328 is its size, confirmed by the constructor.
            auto tx = scan("4C 8D 0D ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? 4C 8D 85 ?? ?? ?? ?? 66 BA ?? 00 E8 ?? ?? ?? ?? 90 48 8D 95 ?? ?? ?? ?? "
                           "C7 82 D8 02 00 00 ?? 00 00 00 48 8D B5 ?? ?? ?? ?? 41 B8 28 03 00 00 48 89 F1 E8 ?? ?? ?? ?? "
                           "C6 85 ?? ?? ?? ?? 00 48 8D 8D ?? ?? ?? ?? 48 8D 95 ?? ?? ?? ?? 49 89 F0 E8 ?? ?? ?? ??",
                           side, a);
            if (tx.size() != 1)
                return fail("settings text: " + count(tx));
            o.page_text = rel(tx[0] + 25, 1, 5);
            o.page_child = rel(tx[0] + 93, 1, 5);
            if (scan("66 89 9F 20 03 00 00 C7 87 D8 02 00 00 00 00 00 00", o.page_text, o.page_text + 0x140).size() != 1 ||
                scan("41 B8 88 00 00 00 48 89 F1 48 8B 55 ?? E8", o.page_child, o.page_child + 0x60).size() != 1)
                return fail("settings text: unexpected layout");
            // numbers of the text styles
            bool styles = false;
            const Section *r = section(".rdata");
            auto style = [&](uint32_t t, uint32_t n)
            { return str(get<uint64_t>(t + n * 0x28), get<uint64_t>(t + n * 0x28 + 8)); };
            for (uint32_t t = r->rva; t + 24 * 0x28 <= r->rva + r->rsize && !styles; t += 8)
                styles = get<uint64_t>(t + 8) == 17 && style(t, 0) == "heading-xs/medium" && style(t, kTextHeading) == "heading-lg/semibold" &&
                         style(t, kTextTitle) == "body-md/semibold" && style(t, kTextBody) == "body-md/normal" &&
                         style(t, kTextSmall) == "body-sm/normal" && style(t, kTextSmallBold) == "body-sm/semibold";
            if (!styles)
                return fail("settings text: unknown styles");

            // div styles, all three used in a row by the settings card
            std::vector<uint32_t> st;
            for (uint32_t x : scan("48 8D 4D 30 48 8D 55 A8 E8 ?? ?? ?? ?? 90 48 8D 4D A8 48 8D 55 30 E8 ?? ?? ?? ?? 90 C6 85 ?? ?? ?? ?? 01 B1 0C E8 "
                                   "?? ?? ?? ?? 90 C6 85 ?? ?? ?? ?? 00 48 8D 4D 30 48 8D 55 A8 0F 28 D0 E8"))
            {
                const uint32_t fl = rel(x + 8, 1, 5), co = rel(x + 22, 1, 5), ga = rel(x + 61, 1, 5);
                auto f = scan("C6 80 ?? ?? 00 00 01 41 B8 88 00 00 00", fl, fl + 0x60);
                auto c = scan("C6 80 ?? ?? 00 00 01 41 B8 88 00 00 00", co, co + 0x60);
                auto g = scan("66 0F 7E F1 48 C1 E1 20 48 89 88 ?? ?? 00 00 48 89 88 ?? ?? 00 00 41 B8 88 00 00 00", ga, ga + 0x60);
                // display, then the direction right after it; the gap is two consecutive lengths
                if (f.size() == 1 && c.size() == 1 && g.size() == 1 && get<uint32_t>(c[0] + 2) == get<uint32_t>(f[0] + 2) + 1 &&
                    get<uint32_t>(g[0] + 18) == get<uint32_t>(g[0] + 11) + 8 &&
                    (st.empty() || o.page_flex != fl || o.page_col != co || o.page_gap != ga))
                    st.push_back(x), o.page_flex = fl, o.page_col = co, o.page_gap = ga;
            }
            if (st.size() != 1)
                return fail("settings layout: " + count(st));

            // second tab: "Phoenix Dev", in the last section. Like page 0, opening it must load nothing and report nothing.
            uint32_t load = 0;
            for (uint32_t x : scan("41 0F B6 86 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 63 04 81 48 01 C8 FF E0"))
                if (get<uint32_t>(x + 4) == current)
                    load = load ? ~0u : rel(x + 8, 3, 7);
            for (char c : str(get<uint64_t>(last + 0x30), get<uint64_t>(last + 0x38)))
            {
                const uint32_t p = (uint8_t)c, label = lt + get<int32_t>(lt + 4 * p), at = cases + get<int32_t>(cases + 4 * p);
                if (load && load != ~0u && str(base_ + rel(label, 3, 7), 11) == "Phoenix Dev" &&
                    scan("48 8D 05 ?? ?? ?? ?? 48 8D 4C 24 30 48 89 01 48 C7 41 08 0B 00 00 00", label, label + 23).size() == 1 &&
                    get<uint32_t>(at) == 0xe8f98948 && get<int32_t>(load + 4 * p) == get<int32_t>(load))
                    o.page_alt = p, o.page_alt_label = label, o.page_alt_case = at;
            }
            if (o.page_alt && load && load != ~0u)
                mods_page(o, lt, cases, load);
            return true;
        }
        // Third tab. Unlike the two others, opening this page sends an event: it is replaced by what page 0 does.
        void mods_page(Offsets &o, uint32_t labels, uint32_t cases, uint32_t loads)
        {
            // same six sections, same pages: only then can our copy replace this one
            std::vector<uint32_t> menu;
            for (uint32_t x : scan("4C 8D 2D ?? ?? ?? ?? 48 8D 5D ?? 4C 8D 75 ?? 31 FF 49 81 FC"))
            {
                const uint32_t t = rel(x, 3, 7);
                bool same = get<uint32_t>(x + 20) == o.page_section_count * 0x40;
                for (uint32_t i = 0; i < o.page_section_count && same; i++)
                {
                    const uint32_t a = t + i * 0x40, b = o.page_sections + i * 0x40;
                    for (uint32_t k : {8u, 0x30u})
                        same = same && str(get<uint64_t>(a + k), get<uint64_t>(a + k + 8)) == str(get<uint64_t>(b + k), get<uint64_t>(b + k + 8));
                    same = same && get<uint8_t>(a) == get<uint8_t>(b) && get<uint64_t>(a + 0x28) == get<uint64_t>(b + 0x28);
                }
                if (same)
                    menu.push_back(x);
            }
            const uint32_t nothing = loads + get<int32_t>(loads);
            if (menu.size() != 1 || scan("48 83 BD ?? ?? 00 00 FF 74", nothing, nothing + 9).size() != 1)
                return;
            for (uint32_t i = 0; i + 1 < o.page_section_count; i++)
            {
                const uint32_t s = o.page_sections + i * 0x40;
                if (str(get<uint64_t>(s + 8), get<uint64_t>(s + 16)) != "USER_SETTINGS_STAFF_ONLY_SECTION")
                    continue;
                const auto pages = str(get<uint64_t>(s + 0x30), get<uint64_t>(s + 0x38));
                for (char c : pages)
                {
                    const uint32_t p = (uint8_t)c, label = labels + get<int32_t>(labels + 4 * p), at = cases + get<int32_t>(cases + 4 * p),
                                   open = loads + get<int32_t>(loads + 4 * p);
                    if (pages.size() > 1 && str(base_ + rel(label, 3, 7), 17) == "Developer Options" &&
                        scan("48 8D 15 ?? ?? ?? ?? 41 B8 11 00 00 00 E9", label, label + 14).size() == 1 && rel(label + 13, 1, 5) == o.page_label_tail &&
                        str(base_ + rel(open, 3, 7), 23) == "developer_options_panel" &&
                        scan("48 8D 15 ?? ?? ?? ?? 41 B8 17 00 00 00 E9", open, open + 14).size() == 1 && get<uint32_t>(at) == 0xe8f98948)
                        o.page_mods = p, o.page_mods_label = label, o.page_mods_case = at, o.page_mods_load = open, o.page_load = nothing,
                        o.page_mods_section = i, o.page_menu_lea = menu[0];
                }
            }
        }
        // Discord's own button component. We build one and set three of its fields: the constants are in page.cpp, and the
        // constructor must still write exactly there.
        bool buttons(Offsets &o)
        {
            const auto n = scan("48 89 C8 49 8B 48 10 48 89 88 F0 01 00 00 41 0F 10 00 0F 11 80 E0 01 00 00 0F 10 02 0F 10 4A 10 0F 11 80 B8 01 00 00 "
                                "0F 11 88 C8 01 00 00 48 8B 4A 20 48 89 88 D8 01 00 00");
            if (n.size() != 1)
                return fail("button: " + count(n));
            for (const char *field : {"C6 80 57 03 00 00 00", "48 C7 80 E8 02 00 00 00 00 00 00", "48 C7 80 3D 03 00 00 00 00 00 00",
                                      "48 B9 01 00 00 00 00 02 02 02 48 89 88 4B 03 00 00"})
                if (scan(field, n[0], n[0] + 0x1b0).size() != 1)
                    return fail("button: unexpected layout");
            // on_click(handler) is compiled once per handler: hundreds of copies that all write the same field (scan stops at 64)
            if (scan("48 89 82 E8 02 00 00 48 8D 05 ?? ?? ?? ?? 48 89 82 F0 02 00 00 41 B8 60 03 00 00").size() < 64)
                return fail("button: unknown click handler");
            // button -> element: takes the same 0x360 bytes, and names the type
            constexpr std::string_view kType = "mana_gpui::components::button::Button";
            o.btn_any = 0;
            for (uint32_t x : scan("56 48 81 EC ?? ?? 00 00 48 89 CE 48 8D 8C 24 ?? ?? ?? ?? 41 B8 60 03 00 00 E8"))
                for (uint32_t y : scan("48 8D 05 ?? ?? ?? ?? 48 89 84 24 ?? ?? ?? ?? 48 C7 84 24 ?? ?? ?? ?? 25 00 00 00", x, x + 0x90))
                    if (str(base_ + rel(y, 3, 7), kType.size()) == kType)
                    {
                        if (o.btn_any)
                            return fail("button: two conversions");
                        o.btn_any = x;
                    }
            if (!o.btn_any)
                return fail("button: no conversion");
            // page 0 makes its empty div right before the call we replace; a child is added in two steps, we need the second
            const auto push = scan("48 8D 55 D0 48 8B 4D F8 E8 ?? ?? ?? ?? 90 41 B8 88 00 00 00", o.page_child, o.page_child + 0x60);
            if (get<uint8_t>(o.page_call - 16) != 0xe8 || push.size() != 1)
                return fail("button: unexpected div");
            o.div_new = rel(o.page_call - 16, 1, 5), o.div_push = rel(push[0] + 8, 1, 5);
            o.btn_new = n[0];
            return true;
        }
        // Discord's own function that makes a window opaque or transparent; nothing is patched for it
        bool glass(Offsets &o)
        {
            const auto set = scan("48 83 EC 38 89 D0 48 8B 11 88 82 ?? ?? 00 00 48 8B 8A ?? ?? 00 00 8B 92 ?? ?? 00 00 0F B6 C0 4C 8D 05");
            if (set.size() != 1)
                return fail("window transparency: " + count(set));
            o.glass_kind = get<uint32_t>(set[0] + 11), o.glass_hwnd = get<uint32_t>(set[0] + 18);
            // 1: it hands the window over to the code that calls SetWindowCompositionAttribute
            const auto jump = scan("45 31 C0 48 83 C4 38 E9", set[0], set[0] + 0x60);
            const uint32_t accent = jump.size() == 1 ? rel(jump[0] + 7, 1, 5) : 0;
            bool named = false, located = false;
            for (uint32_t x : accent ? scan("48 8D 0D ?? ?? ?? ??", accent, accent + 0x180) : std::vector<uint32_t>())
            {
                const uint32_t to = rel(x, 3, 7);
                named |= str(base_ + to, 30) == std::string_view("SetWindowCompositionAttribute", 30);
                located |= location(to).ends_with("gpui_platform_windows/src\\window.rs");
            }
            if (!named || !located)
                return fail("window transparency: unexpected code");
            // 2: the function that draws a window reads the same byte, and gives it to the renderer
            int draws = 0;
            for (uint32_t x : scan("45 0F B6 8F ?? ?? 00 00 48 8D 4D ?? 48 89 F2 49 89 F8 E8"))
                if (const uint32_t f = function(x); f && get<uint32_t>(x + 4) == o.glass_kind)
                    for (uint32_t y : scan("48 8D 0D ?? ?? ?? ??", x, x + 0x60))
                        draws += location(rel(y, 3, 7)).ends_with("gpui_platform_windows/src\\window.rs");
            if (draws != 1)
                return fail("window transparency: not used by the drawing code");
            o.glass_set = set[0];
            return true;
        }
        bool themes(Offsets &o)
        {
            // the three functions that read the theme table; all of them first check that it is filled
            constexpr const char *kOnce = "8B 05 ?? ?? ?? ?? 85 C0 75 ?? ";
            auto one = [&](const char *sig, uint32_t from, uint32_t to) -> uint32_t
            {
                auto m = scan((std::string(kOnce) + sig).c_str(), from, to);
                return m.size() == 1 ? m[0] : 0;
            };
            const uint32_t a = one("0F B6 C3 48 69 C0 ?? ?? 00 00 48 8D 0D ?? ?? ?? ?? 48 01 C8 48 83 C0 60 48 83 C4 20 5B C3", 0, 0);
            const uint32_t b = !a ? 0 : one("0F B6 C3 48 69 C8 ?? ?? 00 00 48 8D 05 ?? ?? ?? ?? 48 01 C8 48 83 C4 20 5B C3", a, a + 0x4000);
            const uint32_t c = !a ? 0 : one("40 0F B6 C7 48 8D 0D ?? ?? ?? ?? 44 0F B6 0C 08 48 8D 0D ?? ?? ?? ?? 4C 63 04 81 49 01 C8 0F B6 C3 "
                                            "48 69 C0 ?? ?? 00 00 48 8D 15 ?? ?? ?? ?? 48 01 C2",
                                            a, a + 0x4000);
            if (!a || !b || !c)
                return fail("theme table: a reader is missing");
            o.theme_lea1 = a + 20, o.theme_lea2 = b + 20, o.theme_lea3 = c + 50;
            o.theme_table = rel(o.theme_lea1, 3, 7);
            o.theme_once = rel(a, 2, 6);
            o.theme_size = get<uint32_t>(a + 16);
            if (o.theme_size < 0x400 || o.theme_size > 0x4000 || o.theme_size != get<uint32_t>(b + 16) || o.theme_size != get<uint32_t>(c + 46) ||
                rel(o.theme_lea2, 3, 7) != o.theme_table || rel(o.theme_lea3, 3, 7) != o.theme_table || rel(b, 2, 6) != o.theme_once ||
                rel(c, 2, 6) != o.theme_once)
                return fail("theme table: the readers disagree");
            // header 0x60, colours, saturation, id
            o.theme_colors = (o.theme_size - 0x68) / 4;

            // names of the colours: the one sorted table with exactly that many entries
            const Section *r = section(".rdata");
            auto name = [&](uint32_t rva) -> std::string_view
            {
                const auto n = get<uint64_t>(rva + 8);
                const auto s = n < 100 ? str(get<uint64_t>(rva), n) : std::string_view();
                return s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") == s.npos ? s : std::string_view();
            };
            for (uint32_t x = r->rva; x + 16 <= r->rva + r->rsize; x += 8)
            {
                if (get<uint64_t>(x + 8) != 19 || name(x) != "background-base-low")
                    continue;
                uint32_t f = x, e = x;
                while (!name(f - 16).empty() && name(f - 16) < name(f))
                    f -= 16;
                while (!name(e + 16).empty() && name(e) < name(e + 16))
                    e += 16;
                if ((e - f) / 16 + 1 == o.theme_colors)
                {
                    // the exe has several copies of this table
                    for (uint32_t i = 0; o.theme_names && i < o.theme_colors; i++)
                        if (name(o.theme_names + 16 * i) != name(f + 16 * i))
                            return fail("theme colours: two different tables of names");
                    o.theme_names = f;
                }
            }
            if (!o.theme_names)
                return fail("theme colours: no table of " + std::to_string(o.theme_colors) + " names");

            // the embedded file: the core compares it with the table before it changes anything
            constexpr std::string_view kStart = "{\n  \"name\": \"Mana\",";
            const char *d = (const char *)f_ + r->raw, *end = d + r->rsize;
            const char *j = std::search(d, end, std::boyer_moore_horspool_searcher(kStart.begin(), kStart.end()));
            if (j == end)
                return fail("embedded themes not found");
            const std::string_view rest(j, (size_t)(end - j));
            const size_t stop = rest.find("\n}");
            if (stop == rest.npos || stop > (2 << 20))
                return fail("embedded themes: unexpected size");
            o.theme_json = r->rva + (uint32_t)(j - d), o.theme_json_size = (uint32_t)stop + 2;

            // appearance settings of a window: "same id and no gradient: nothing to do"
            auto m = scan("48 89 D9 E8 ?? ?? ?? ?? 40 38 B0 ?? ?? 00 00 75 11 48 89 D9 E8 ?? ?? ?? ?? 80 B8 ?? ?? 00 00 02 74 ?? 89 F1 48 89 DA E8");
            if (m.size() != 1)
                return fail("theme of a window: " + count(m));
            o.theme_id_off = get<uint32_t>(m[0] + 11), o.theme_mix_off = get<uint32_t>(m[0] + 27);
            o.theme_skip = m[0] + 15;
            o.theme_current = rel(m[0] + 3, 1, 5);
            o.theme_set = rel(m[0] + 39, 1, 5);
            const uint32_t window = function(m[0]);
            // set: theme(id), then a jump to code of theme.rs
            if (rel(m[0] + 20, 1, 5) != o.theme_current || !window ||
                scan("56 48 83 EC 20 48 89 D6 E8 ?? ?? ?? ?? 48 89 F1 31 D2 49 89 C0 48 83 C4 20 5E E9", o.theme_set, o.theme_set + 31).size() != 1 ||
                rel(o.theme_set + 8, 1, 5) != function(b))
                return fail("theme of a window: unexpected code");
            bool named = false;
            for (uint32_t x : scan("48 8D 15 ?? ?? ?? ?? 48 89 F1 E8", o.theme_current, o.theme_current + 0x200))
                named |= location(rel(x, 3, 7)).ends_with("mana-gpui/src\\theme.rs");
            if (!named)
                return fail("theme of a window: unexpected getter");

            // the function that applies the appearance settings to every window
            std::vector<uint32_t> all;
            for (uint32_t x : scan("48 8B 17 48 8B 47 08 48 6B 4F 10 ?? 48 01 C1 48 89 45 ?? 48 89 45 ?? 48 89 55 ?? 48 89 4D ?? 48 8D 1D ?? ?? ?? ??"))
                if (location(rel(x + 31, 3, 7)).ends_with("desktop-platform/src\\appearance.rs"))
                    all.push_back(x);
            if (all.size() != 1)
                return fail("appearance settings: " + count(all));
            o.theme_refresh = function(all[0]);
            // it reaches the code above through one or two closures
            auto calls = [&](uint32_t f, uint32_t size, auto &&self, int hops) -> bool
            {
                for (uint32_t x = f; x < f + size; x++)
                    if (get<uint8_t>(x) == 0xe8)
                    {
                        const uint32_t t = rel(x, 1, 5);
                        if (t == window || (hops && t != f && t > window - 0x400000 && t < window + 0x400000 && function(t) == t &&
                                            self(t, 0x150, self, hops - 1)))
                            return true;
                    }
                return false;
            };
            if (!o.theme_refresh || !calls(o.theme_refresh, 0x250, calls, 2))
                return fail("appearance settings: unexpected code");

            // drawing of the server list: called from one place. The same pass checks that nothing else reads the table.
            o.theme_rail = function(o.loop_lea);
            const Section *t = section(".text");
            const uint8_t *p = f_ + t->raw;
            std::vector<uint32_t> rail;
            int reads = 0;
            for (uint32_t i = 3; i + 4 <= t->rsize; i++)
            {
                int32_t v;
                memcpy(&v, p + i, 4);
                const uint32_t to = t->rva + i + 4 + (uint32_t)v;
                if (to == o.theme_rail && p[i - 1] == 0xe8)
                    rail.push_back(t->rva + i - 1);
                else if (to - o.theme_table < o.theme_size * 4 && (p[i - 1] & 0xc7) == 5 &&
                         std::string_view("\x8b\x8d\x63\xb6\x10\x28\x6f").find((char)p[i - 2]) != std::string_view::npos)
                    reads++; // lea or load, relative to rip
            }
            if (rail.size() != 1)
                return fail("server list: " + count(rail));
            if (reads != 6) // three readers, and three calls to fill the table
                return fail("theme table: " + std::to_string(reads) + " uses instead of 6");
            o.theme_call = rail[0];
            if (scan("4D 89 C6 48 89 95 ?? ?? ?? ?? 49 89 CF", o.theme_rail, o.theme_rail + 0x80).size() != 1 ||
                scan("49 8B 36 48 89 F1 E8", o.theme_rail, o.theme_rail + 0x100).size() != 1)
                return fail("server list: unexpected arguments");
            return true;
        }
        // call of a function we know, at this address
        uint32_t called(uint32_t rva) const { return get<uint8_t>(rva) == 0xe8 ? rel(rva, 1, 5) : 0; }
        bool named(uint32_t lea, std::string_view name) const { return str(base_ + rel(lea, 3, 7), name.size()) == name; }
        // Reads and writes "Share my activity". We go through what Discord's own settings pages use, so that nothing is sent
        // by us: Discord saves the setting itself, as if its switch had been clicked.
        bool activity(Offsets &o)
        {
            if (!o.theme_rail)
                return fail("activity: needs the server list");
            // write: two settings pages set another setting by its name. Same function, and same way to name the account.
            const auto a = scan("48 8D 0D ?? ?? ?? ?? 4C 8D 85 ?? ?? ?? ?? BA 1F 00 00 00 49 89 C1 E8");
            const auto b = scan("48 8D 0D ?? ?? ?? ?? 4C 8D 45 ?? BA 1F 00 00 00 49 89 C1 E8");
            uint32_t w1 = 0, w2 = 0, g1 = 0, g2 = 0, site = 0;
            auto pair = [&](uint32_t x) -> uint32_t
            {
                const auto c = scan("E8 ?? ?? ?? ?? 90 48 8B ?? C6 85", x - 0x30, x), d = scan("E8 ?? ?? ?? ?? 90 48 8B ?? C6 45", x - 0x30, x);
                return c.size() + d.size() == 1 ? rel(c.empty() ? d[0] : c[0], 1, 5) : 0;
            };
            for (uint32_t x : a)
                if (named(x, "privacy.activity_restricted_all"))
                    w1 = rel(x + 22, 1, 5), g1 = pair(x), site = x;
            for (uint32_t x : b)
                if (named(x, "appearance.timestamp_hour_cycle"))
                    w2 = rel(x + 19, 1, 5), g2 = pair(x);
            if (!w1 || w1 != w2 || !g1 || g1 != g2)
                return fail("activity: settings are not written as expected");
            // the value is 0x48 bytes; the last two arguments are on the stack
            if (scan("4D 89 CB 48 8B 84 24 B0 00 00 00 4C 8B 94 24 B8 00 00 00", w1, w1 + 0x30).size() != 1 ||
                scan("B9 09 00 00 00 4C 89 CF 4C 89 C6 F3 48 A5", w1, w1 + 0x40).size() != 1)
                return fail("activity: unexpected arguments");
            const auto id = scan("56 48 83 EC 20 48 8B 71 ?? 48 83 C1 ?? E8 ?? ?? ?? ?? 48 89 C2 48 89 F0", g1, g1 + 24);
            if (id.size() != 1)
                return fail("activity: account number: " + count(id));
            const uint32_t client = get<uint8_t>(g1 + 12), second = rel(g1 + 13, 1, 5);

            // read: the switch of the privacy page
            std::vector<uint32_t> r;
            for (uint32_t x : scan("C6 44 24 38 ?? 48 C7 44 24 20 08 00 00 00 48 8D 15 ?? ?? ?? ?? 4C 8D 0D ?? ?? ?? ?? 41 B8 18 00 00 00 48 89 D9 E8"))
                if (named(x + 14, "activity_privacy_setting") && named(x + 21, "ap-share"))
                    r.push_back(x);
            if (r.size() != 1)
                return fail("activity: switch: " + count(r));
            const uint32_t key = get<uint8_t>(r[0] + 4), page = rel(r[0] + 37, 1, 5);
            const auto rd = scan("48 89 C2 E8 ?? ?? ?? ?? 90 44 8A BD ?? ?? 00 00 B9 ?? ?? ?? ?? 48 03 4D ?? 44 89 FA E8 ?? ?? ?? ?? 90 41 88 C4 "
                                 "C6 45 ?? 01 4C 8D 6D ?? 4C 89 E9 E8",
                                 page, page + 0x100);
            if (rd.size() != 1)
                return fail("activity: reader: " + count(rd));
            o.act_lock = rel(rd[0] + 3, 1, 5), o.act_state = get<uint32_t>(rd[0] + 17);
            const uint32_t read = rel(rd[0] + 28, 1, 5);
            o.act_unlock = rel(rd[0] + 48, 1, 5);
            if (scan("48 8B 02 48 8B 90 ?? ?? 00 00 48 83 C2 10 E9", o.act_lock, o.act_lock + 15).size() != 1 ||
                scan("48 C7 C0 F0 FF FF FF F0 48 0F C1 01", o.act_unlock, o.act_unlock + 0x30).size() != 1)
                return fail("activity: unexpected lock");
            const auto jump = scan("0F B6 D2 4C 8D 0D ?? ?? ?? ?? 49 63 14 91 4C 01 CA FF E2", read, read + 0x30);
            if (jump.size() != 1)
                return fail("activity: keys: " + count(jump));
            const uint32_t table = rel(jump[0] + 3, 3, 7), at = table + get<int32_t>(table + 4 * key);
            const auto field = scan("83 B9 ?? ?? 00 00 02 0F 94 C2 80 B9 ?? ?? 00 00 00", at, at + 17);
            if (field.size() != 1)
                return fail("activity: key " + std::to_string(key) + " is unknown");

            // both ends must meet: the name "status.show_current_game" leads to code that writes the byte read above
            int proofs = 0;
            for (uint32_t x : scan("66 0F 74 0D ?? ?? ?? ?? 66 0F 74 05 ?? ?? ?? ?? 66 0F DB C1 66 0F D7 C0 3D FF FF 00 00 0F 85 ?? ?? ?? ?? "
                                   "48 B8 01 00 00 00 00 00 00 80 48 8B 8D ?? ?? ?? ?? 48 39 01 0F 85 ?? ?? ?? ?? 44 0F B6 41 08 "
                                   "48 8D 8D ?? ?? ?? ?? 48 89 FA E8"))
            {
                if (str(base_ + rel(x, 4, 8), 9) != std::string_view("ent_game", 9) || str(base_ + rel(x + 8, 4, 8), 16) != "status.show_curr")
                    continue;
                const uint32_t f = rel(x + 76, 1, 5);
                for (uint32_t y = f; y < f + 0x40; y++)
                    if (get<uint8_t>(y + 1) == 0x8d && (get<uint8_t>(y + 2) & 0xc7) == 5)
                    {
                        const uint32_t t = rel(y, 3, 7);
                        for (uint32_t z : scan("88 9E ?? ?? 00 00", t, t + 0x60))
                            proofs += get<uint32_t>(z + 2) == get<uint32_t>(field[0] + 12) &&
                                      scan("83 B9 ?? ?? 00 00 02 75", t, z).size() == 1;
                    }
            }
            if (proofs != 1)
                return fail("activity: the name and the switch do not lead to the same setting: " + std::to_string(proofs));
            // a boolean is written the same way by the page used above
            const uint32_t f = function(site);
            bool tag = false;
            for (uint32_t x = f; x < site && !tag; x++)
                tag = get<uint64_t>(x) == 0x8000000000000001ull;
            if (!tag)
                return fail("activity: unknown kind of value");

            // account: the server list asks for its own, from the numbers of the view that is being drawn
            for (uint32_t x = o.theme_rail; x < o.theme_rail + 0x200; x++)
            {
                const uint32_t t = called(x);
                if (t && scan("8B 79 08 8B 59 0C 48 8B 31 89 F9 89 DA 49 89 F0 E8 ?? ?? ?? ?? 48 85 C0 75 ?? 48 8D 05", t, t + 0x30).size() == 1 &&
                    named(t + 0x21, "discord_desktop_guild_rail::rail::"))
                {
                    const uint32_t s = rel(t + 0x17, 1, 5);
                    if (o.act_session && o.act_session != s)
                        return fail("activity: two ways to find the account");
                    o.act_session = s;
                }
            }
            // it gives an account, or null when nobody is signed in
            if (!o.act_session || scan("48 85 C0 0F 84 ?? ?? ?? ?? 48 89 C6 48 83 B8", o.act_session, o.act_session + 0x50).size() != 1)
                return fail("activity: account not found");
            o.act_client = client, o.act_id = get<uint8_t>(g1 + 8), o.act_second = second;
            o.act_read = read, o.act_key = key, o.act_set = w1;
            return true;
        }
        // The row at the bottom left: name, microphone, headphones, settings. It is not made of gpui elements but accepts them,
        // wrapped in a "component". Our button is Discord's own, with an icon only, like its closing crosses.
        bool account(Offsets &o)
        {
            if (!o.btn_new)
                return fail("account buttons: need the button component");
            // functions that use these three names
            constexpr std::string_view kNames[] = {"account-input-pair", "user-panel-mute", "row-ring"};
            std::vector<uint32_t> uses[3];
            const Section *t = section(".text"), *r = section(".rdata");
            const uint8_t *p = f_ + t->raw;
            for (uint32_t i = 2; i + 4 <= t->rsize; i++)
            {
                if (p[i - 2] != 0x8d || (p[i - 1] & 0xc7) != 5)
                    continue;
                int32_t v;
                memcpy(&v, p + i, 4);
                const uint32_t to = t->rva + i + 4 + (uint32_t)v - r->rva;
                if (to >= r->rsize || r->rsize - to < 32 || (f_[r->raw + to] != 'a' && f_[r->raw + to] != 'u' && f_[r->raw + to] != 'r'))
                    continue;
                for (int k = 0; k < 3; k++)
                    if (!memcmp(f_ + r->raw + to, kNames[k].data(), kNames[k].size()))
                        if (const uint32_t f = function(t->rva + i); f && std::find(uses[k].begin(), uses[k].end(), f) == uses[k].end())
                            uses[k].push_back(f);
            }
            std::vector<uint32_t> both;
            for (uint32_t f : uses[0])
                if (std::find(uses[1].begin(), uses[1].end(), f) != uses[1].end())
                    both.push_back(f);
            if (both.size() != 1 || uses[2].size() != 1)
                return fail("account buttons: " + count(both) + ", " + count(uses[2]));
            // called twice by the row: microphone, then headphones; each result is added to the row right after
            std::vector<uint32_t> calls;
            for (uint32_t x = both[0] - 0x100000; x < both[0] + 0x100000; x++)
                if (called(x) == both[0])
                    calls.push_back(x);
            if (calls.size() != 2 || function(calls[0]) != function(calls[1]) || get<uint16_t>(calls[0] - 8) != 0xc931 ||
                get<uint16_t>(calls[1] - 8) != 0x01b1)
                return fail("account buttons: row: " + count(calls));
            uint32_t add[2];
            for (int i = 0; i < 2; i++)
            {
                const auto m = scan("90 C6 85 ?? ?? ?? ?? 00 48 89 F9 48 89 C2 E8", calls[i] + 5, calls[i] + 20);
                if (m.size() != 1)
                    return fail("account buttons: addition to the row: " + count(m));
                add[i] = m[0] + 14;
            }
            o.row_child = rel(add[0], 1, 5);
            if (o.row_child != rel(add[1], 1, 5))
                return fail("account buttons: two ways to add to the row");

            // a gpui element inside a row: Discord does it for the outline of a message
            const auto m = scan("01 E8 ?? ?? ?? ?? 90 C6 85 ?? ?? ?? ?? 00 48 89 44 24 20 48 8D 15 ?? ?? ?? ?? 48 8D 4D ?? 41 B8 08 00 00 00 4C 8D 8D ?? ?? ?? ?? "
                                "E8 ?? ?? ?? ?? 90 C6 85 ?? ?? ?? ?? 00 48 8D 55 ?? 48 89 D9 E8",
                                uses[2][0], uses[2][0] + 0x180);
            if (m.size() != 1 || !named(m[0] + 19, kNames[2]))
                return fail("account buttons: component: " + count(m));
            o.node_new = rel(m[0] + 1, 1, 5), o.node_push = rel(m[0] + 63, 1, 5);
            const uint32_t wrap = rel(m[0] + 43, 1, 5);
            const auto c = scan("4C 89 74 24 28 48 8D 05 ?? ?? ?? ?? 48 89 44 24 20 48 89 F1 48 89 DA 49 89 F8 E8", wrap, wrap + 0xb0);
            if (c.size() != 1)
                return fail("account buttons: constructor: " + count(c));
            o.node_component = rel(c[0] + 26, 1, 5);
            // table of a closure: drop, size, align, then three ways to call it
            const uint32_t vt = rel(c[0] + 5, 3, 7);
            if (get<uint64_t>(vt + 8) != 0x20 || get<uint64_t>(vt + 16) != 8 || !at(get<uint64_t>(vt + 24) - base_) ||
                get<uint64_t>(vt + 32) != get<uint64_t>(vt + 40) ||
                scan("48 89 CE 48 8B BD ?? ?? 00 00 48 8B 9D ?? ?? 00 00 4C 89 8D", o.node_component, o.node_component + 0x50).size() != 1)
                return fail("account buttons: unexpected constructor");
            // size of a component, kept by account.cpp
            if (scan("41 B8 68 01 00 00 48 89 F1 E8", o.node_push, o.node_push + 0x40).size() != 1)
                return fail("account buttons: unexpected component");

            // icon of a button, "icon only" and look 8: Discord's closing crosses
            if (scan("66 C7 80 3A 03 00 00 FF FF C6 80 3C 03 00 00 00", o.btn_new, o.btn_new + 0x80).size() != 1)
                return fail("account buttons: unexpected icon");
            const auto cross = std::find(o.icons.begin(), o.icons.end(), "XLarge");
            int seen = 0;
            for (uint32_t x : scan("3A 03 00 00 ?? ?? C6 ?? 3C 03 00 00 01"))
                seen += get<uint16_t>(x + 4) == (uint16_t)(cross - o.icons.begin()) &&
                        !scan("57 03 00 00 08", x, x + 0x500).empty();
            if (cross == o.icons.end() || seen < 2)
                return fail("account buttons: icon only: " + std::to_string(seen));
            o.row_append = add[0];
            return true;
        }
        // "X is typing...": one function is told about every change of the text, and asks another one whether the others must
        // know now. When the text is empty, that one forgets the last notice and answers no: that is what we want too.
        bool typing(Offsets &o)
        {
            const auto m = scan("0F B6 85 ?? ?? 00 00 48 81 C1 ?? ?? 00 00 48 89 5C 24 28 88 44 24 20 44 89 FA 4D 89 F0 E8 ?? ?? ?? ?? 90 49 89 C7 49 89 D6");
            if (m.size() != 1)
                return fail("typing: " + count(m));
            const uint32_t call = m[0] + 29, due = rel(call, 1, 5), f = function(call);
            // (state, forced, text, length, ...): not forced and nothing in the text, or forced and no length -> forget, answer no
            const auto a = scan("56 48 83 EC 20 48 89 CE 84 D2 74 ?? 4D 85 C9 74 ??", due, due + 17);
            if (a.size() != 1)
                return fail("typing: unexpected arguments");
            const uint32_t none = due + 17 + get<int8_t>(due + 16);
            if (scan("48 C7 06 00 00 00 00 83 7E 10 01 75 ?? 48 C7 46 10 00 00 00 00 EB ??", none, none + 23).size() != 1)
                return fail("typing: unexpected state");
            for (uint32_t end : {none + 13 + get<int8_t>(none + 12), none + 23 + get<int8_t>(none + 22)})
                if (scan("31 C0 48 83 C4 20 5E C3", end, end + 8).size() != 1)
                    return fail("typing: unexpected answer");
            // the notice: at least 8 seconds after the last one, valid for 10
            if (scan("49 81 F9 40 1F 00 00", none, none + 0xa0).size() != 1 || scan("48 81 C1 10 27 00 00", none, none + 0xa0).size() != 1)
                return fail("typing: unexpected delays");
            // what follows a yes comes from typing.rs, and starts a task that sends the request with this address
            const auto yes = scan("41 F6 C7 01 0F 84", call, call + 0x120);
            // tested in two places, a no leads to the end from both
            if (!f || yes.size() != 2 || rel(yes[0] + 4, 2, 6) != rel(yes[1] + 4, 2, 6))
                return fail("typing: answer not used as expected: " + count(yes));
            const uint32_t skip = rel(yes[1] + 4, 2, 6);
            int files = 0;
            std::vector<uint32_t> tasks;
            for (uint32_t x = yes[1]; x < skip && skip - yes[1] < 0x400; x++)
            {
                if (get<uint8_t>(x + 1) != 0x8d || (get<uint8_t>(x + 2) & 0xc7) != 5)
                    continue;
                const uint32_t to = rel(x, 3, 7);
                files += location(to).ends_with("client/src\\ops\\typing.rs");
                const uint64_t run = get<uint64_t>(to + 24) - base_;
                if (get<uint64_t>(to + 16) != 8 || run > 0xffffffff || !at(run) || function((uint32_t)run) != run)
                    continue;
                for (uint32_t y = (uint32_t)run; y < run + 0x1000 && function(y) == run; y++)
                    if (get<uint8_t>(y + 1) == 0x8d && (get<uint8_t>(y + 2) & 0xc7) == 5 && named(y, std::string_view("\n/channels/\xc0\x07/typing\0", 21)))
                    {
                        tasks.push_back(x);
                        break;
                    }
            }
            if (files < 2 || tasks.size() != 1)
                return fail("typing: request: " + std::to_string(files) + ", " + count(tasks));
            o.typing_call = call, o.typing_due = due;
            return true;
        }
        // "Mark as read" on a server. Five menus and shortcuts do the same thing, inlined: find what is unread in a list of
        // servers, refresh the interface, then queue the requests. We do the same with every server of the account.
        bool reading(Offsets &o)
        {
            if (!o.act_set)
                return fail("mark as read: needs the account");
            const auto m = scan("E8 ?? ?? ?? ?? 90 48 8D 8D ?? ?? ?? ?? 48 89 01 48 8B 85 ?? ?? ?? ?? 48 8B 90 ?? ?? ?? ?? 0F 10 80 ?? ?? ?? ?? "
                                "4C 8D 85 ?? ?? ?? ?? 41 0F 11 00 49 89 48 10 4C 8D 0D ?? ?? ?? ?? 48 89 E9 E8 ?? ?? ?? ?? 90 48 8B 45 10 48 89 85 ?? ?? ?? ?? "
                                "0F 10 45 00 0F 29 85 ?? ?? ?? ?? 48 8B 45 28 48 8D 95 ?? ?? ?? ?? 48 89 42 10 0F 10 45 18 0F 29 02 48 8B 85 ?? ?? ?? ?? "
                                "48 8B 88 ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 8B 85 ?? ?? ?? ?? 48 8B 88 ?? ?? ?? ?? 48 8B 95 ?? ?? ?? ?? 4C 8B 85 ?? ?? ?? ?? "
                                "E8 ?? ?? ?? ?? 90 48 8D 8D ?? ?? ?? ?? 48 8B 71 10 E8");
            if (m.size() < 3)
                return fail("mark as read: " + count(m));
            for (uint32_t x : m)
            {
                const uint32_t f[5] = {rel(x, 1, 5), rel(x + 62, 1, 5), rel(x + 126, 1, 5), rel(x + 160, 1, 5), rel(x + 177, 1, 5)};
                const uint32_t out = get<uint32_t>(x + 86); // where the entries are: capacity, pointer, count
                if (!location(rel(x + 52, 3, 7)).ends_with("client/src\\ops\\read_states.rs") || get<uint32_t>(x + 149) != out + 8 ||
                    get<uint32_t>(x + 156) != out + 16 || get<uint32_t>(x + 169) != out)
                    return fail("mark as read: unexpected list");
                if (o.read_send && (f[0] != o.read_now || f[1] != o.read_collect || f[2] != o.read_notify || f[3] != o.read_send || f[4] != o.read_free))
                    return fail("mark as read: two ways to do it");
                o.read_now = f[0], o.read_collect = f[1], o.read_notify = f[2], o.read_send = f[3], o.read_free = f[4];
            }
            // entries are 24 bytes; the state starts 0x10 bytes after the lock, as for every setting
            const auto a = scan("49 8B 1F 4D 8B 77 08 49 8B 47 10 49 8B 54 24 18 48 83 C2 10", o.read_collect, o.read_collect + 0x60);
            const auto b = scan("48 8D 4D ?? 49 89 D8 4D 89 F1 E8", o.read_collect, o.read_collect + 0xa0);
            if (a.size() != 1 || b.size() != 1)
                return fail("mark as read: unexpected arguments");
            const uint32_t pick = rel(b[0] + 10, 1, 5);
            const auto last = scan("E8 ?? ?? ?? ?? 90 48 8D 4D ?? BA 08 00 00 00 41 B8 18 00 00 00 E8", pick, pick + 0x260);
            const auto first = scan("48 8D 4D ?? 48 8D 55 ?? E8", pick, pick + 0x80);
            if (last.size() != 1 || first.size() != 1)
                return fail("mark as read: unexpected selection");
            // The ids we give are looked up in the table of the servers. Two functions do it, for the channels and for the welcome
            // questions: they must agree on where it is. { groups, mask, room left, count, hash keys }
            const uint32_t end = rel(last[0], 1, 5), chain = rel(first[0] + 8, 1, 5);
            const auto c = scan("48 83 BF ?? ?? 00 00 00 74", end, end + 0x520), d = scan("49 8B B4 24 ?? ?? 00 00 49 8B 8C 24 ?? ?? 00 00", end, end + 0x520),
                       e = scan("48 69 F8 ?? ?? 00 00 48 8D 14 3E 48 81 C2", end, end + 0x520);
            const auto g = scan("48 89 D1 E8", chain, chain + 0x40);
            if (c.size() != 1 || d.size() != 1 || e.size() != 1 || g.size() != 1)
                return fail("mark as read: servers: " + count(c) + ", " + count(d) + ", " + count(e) + ", " + count(g));
            const uint32_t next = rel(g[0] + 3, 1, 5);
            const auto h = scan("49 8B 57 50 4C 8B 00 48 8D 4D ?? E8", next, next + 0x90);
            if (h.size() != 1)
                return fail("mark as read: channels of a server: " + count(h));
            const uint32_t find = rel(h[0] + 11, 1, 5);
            const auto i = scan("48 83 BA ?? ?? 00 00 00 0F 84", find, find + 0x80), j = scan("48 8B B7 ?? ?? 00 00 48 8B 97 ?? ?? 00 00", find, find + 0x80),
                       k = scan("4C 69 F1 ?? ?? 00 00", find, find + 0x100);
            const uint32_t map = get<uint32_t>(d[0] + 4), size = get<uint32_t>(e[0] + 3);
            if (i.size() != 1 || j.size() != 1 || k.size() != 1 || get<uint32_t>(j[0] + 3) != map || get<uint32_t>(j[0] + 10) != map + 8 ||
                get<uint32_t>(i[0] + 3) != map + 0x18 || get<uint32_t>(k[0] + 3) != size)
                return fail("mark as read: the servers are not where expected");
            if (get<uint32_t>(d[0] + 12) != map + 8 || get<uint32_t>(c[0] + 3) != map + 0x18 || get<int32_t>(e[0] + 14) != -(int32_t)size)
                return fail("mark as read: two tables of servers");
            // the id is at the start of an entry
            const uint32_t same = rel(e[0] + 22, 1, 5);
            if (get<uint8_t>(e[0] + 22) != 0xe8 || scan("48 8B 01 48 3B 02 0F 94 C0 C3", same, same + 10).size() != 1)
                return fail("mark as read: unexpected ids");
            o.read_map = map, o.read_entry = size;
            return true;
        }
        // Small buttons above the server list. The function that draws the list returns a div: we put it in another one, below
        // our buttons. The styles we need are small functions; what they write is checked against the names that gpui gives
        // to these fields when it prints a style.
        bool top(Offsets &o)
        {
            if (!o.theme_call || !o.btn_new || !o.page_loc)
                return fail("top buttons: need the server list and the button component");
            const uint32_t draw = function(o.theme_call);
            const Section *t = section(".text");
            std::vector<uint32_t> from;
            for (uint32_t i = 0; i + 5 <= t->rsize; i++)
                if (f_[t->raw + i] == 0xe8 && called(t->rva + i) == draw)
                    from.push_back(t->rva + i);
            if (!draw || from.size() != 1)
                return fail("top buttons: server list: " + count(from));
            // draw(out, view, ...) ; ... ; copy of out, 0x88 bytes like every div
            const uint32_t c = from[0];
            if (scan("48 8D 4D A0 4C 8D 4D ?? 48 89 FA 49 89 D8 E8", c - 14, c + 1).size() != 1 ||
                scan("48 8D 55 A0 41 B8 88 00 00 00 E8", c, c + 0x60).size() != 1)
                return fail("top buttons: unexpected call");
            // it is the "rail" div that is returned: new div, then its name
            int named_rail = 0;
            for (uint32_t x : scan("4C 8D 05 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? 48 8D 95 ?? ?? ?? ?? 41 B9 04 00 00 00", draw, draw + 0x4000))
                named_rail += named(x, "rail");
            if (named_rail != 1)
                return fail("top buttons: name of the list: " + std::to_string(named_rail));

            // printing a style: "lea r9, [rsi + field] ; ... ; lea rdx, name ; ... ; mov r8d, length"
            const auto print = scan("4C 8D 8E ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 89 44 24 20 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 28 41 B8 0F 00 00 00 E8");
            uint32_t refine = 0, justify = 0;
            for (uint32_t x : print)
                if (named(x + 19, "justify_content"))
                {
                    if (refine)
                        return fail("top buttons: two kinds of styles");
                    refine = function(x), justify = get<uint32_t>(x + 3);
                }
            if (!refine)
                return fail("top buttons: no style names");
            auto field = [&](std::string_view name) -> uint32_t
            {
                uint32_t r = 0;
                for (uint32_t x : scan("4C 8D 8E ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 89 44 24 20 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 28 41 B8", refine, refine + 0xc00))
                    if (get<uint32_t>(x + 33) == name.size() && named(x + 19, name))
                        r = r ? ~0u : get<uint32_t>(x + 3);
                return r;
            };
            style_print_ = refine;
            const uint32_t display = field("display"), direction = field("flex_direction"), size = field("size"), least = field("min_size"),
                           shrink = field("flex_shrink"), padding = field("padding"), grow = field("flex_grow"), basis = field("flex_basis"),
                           align = field("align_items");
            for (uint32_t f : {display, direction, size, least, shrink, padding, grow, basis, align})
                if (!f || f > 0x400)
                    return fail("top buttons: unknown style field");
            // the styles we already use must agree with these names
            if (get<uint32_t>(o.page_flex + 0x31) != display || get<uint32_t>(o.page_col + 0x31) != direction)
                return fail("top buttons: names do not match the known styles");

            // the setters: same frame, the style is found by one function, one write, then the div is copied to out
            auto hex = [](uint32_t v)
            {
                char s[13];
                snprintf(s, sizeof s, "%02X %02X %02X %02X ", v & 255, v >> 8 & 255, v >> 16 & 255, v >> 24);
                return std::string(s);
            };
            const std::string frame = "55 56 48 83 EC 38 48 8D 6C 24 30 48 C7 45 00 FE FF FF FF 48 89 CE 48 89 55 F8 48 89 D1 E8 ?? ?? ?? ?? 90 ",
                              copy = "41 B8 88 00 00 00 48 89 F1 48 8B 55 F8 E8";
            uint32_t style = 0;
            auto setter = [&](const std::string &sig, uint32_t get_style)
            {
                for (uint32_t x : scan(sig.c_str()))
                {
                    uint32_t s = rel(x + get_style, 1, 5);
                    if (get<uint8_t>(s) == 0xe9) // one jump away for some copies
                        s = rel(s, 1, 5);
                    if (!style && scan("48 8B 01 48 85 C0 74 06 80 78 10 00 74 ?? 48 8B 41 08 48 8B 80 48 04 00 00 48 83 C4 28 C3", s, s + 0x30).size() == 1)
                        style = s;
                    if (style && s == style)
                        return x;
                }
                return 0u;
            };
            o.div_full = setter(frame + "48 B9 02 00 00 00 00 00 80 3F 48 89 88 " + hex(size) + "48 89 88 " + hex(size + 8) + copy, 29);
            o.div_min = setter(frame + "48 C7 80 " + hex(least + 8) + "00 00 00 00 " + copy, 29);
            o.div_fixed = setter(frame + "48 C7 80 " + hex(shrink) + "01 00 00 00 " + copy, 29);
            o.div_center = setter(frame + "C6 80 " + hex(justify) + "04 " + copy, 29);
            o.div_pad = setter("55 56 48 83 EC 48 48 8D 6C 24 40 0F 29 75 F0 48 C7 45 E8 FE FF FF FF 66 0F 6F F2 48 89 CE 48 89 55 E0 48 89 D1 E8 ?? ?? ?? ?? 90 "
                               "66 0F 7E F1 48 C1 E1 20 48 89 88 " +
                                   hex(padding) + "48 89 88 " + hex(padding + 16) + "41 B8 88 00 00 00",
                               37);
            if (!o.div_full || !o.div_min || !o.div_fixed || !o.div_center || !o.div_pad)
                return fail("top buttons: unknown styles");
            // panel() writes these fields itself. Discord's own functions tell how: "centered" is 4, "the room that is left" is
            // 1, 1 and a basis of kind 2, "no minimum width" is 0, "all the width" is 1 of kind 2, and paddings are pixels, kind 0
            if (setter(frame + "C6 80 " + hex(align) + "04 " + copy, 29) && setter(frame + "48 C7 80 " + hex(least) + "00 00 00 00 " + copy, 29) &&
                !scan(("48 BF 01 00 00 00 00 00 80 3F 48 89 B8 " + hex(grow) + "48 8B 4D F0 E8 ?? ?? ?? ?? 90 48 89 B8 " + hex(shrink) +
                       "48 8B 4D F0 E8 ?? ?? ?? ?? 90 48 C7 80 " + hex(basis) + "02 00 00 00")
                          .c_str())
                     .empty())
                o.div_style = style, o.st_size = size, o.st_least = least, o.st_grow = grow, o.st_shrink = shrink, o.st_basis = basis,
                o.st_padding = padding, o.st_align = align;
            o.rail_call = c;
            return true;
        }
        // The card at the bottom left is a column: a call in progress, then the row with the microphone, added last. Our lines go
        // just before that row.
        bool panel(Offsets &o)
        {
            if (!o.row_append || !o.div_style)
                return fail("panels: need the row of the microphone and the styles");
            // the function that builds that row gives it right away to the one that builds the card, as its third argument
            const uint32_t row = function(o.row_append);
            std::vector<uint32_t> cards;
            for (uint32_t x = row - 0x100000; x < row + 0x100000; x++)
                if (called(x) == row)
                    for (uint32_t k : scan("90 C6 85 ?? ?? ?? ?? 00 48 8D 95 ?? ?? ?? ?? 48 89 F9 49 89 C0 E8", x + 5, x + 5 + 26))
                        cards.push_back(called(k + 21));
            if (cards.size() != 1 || !cards[0] || function(cards[0]) != cards[0])
                return fail("panels: card: " + count(cards));
            // which adds it at the very end, with the function that adds the microphone to the row
            const uint32_t card = cards[0];
            const auto add = scan("48 89 C1 48 89 F2 E8 ?? ?? ?? ?? 90 48 81 C4 ?? ?? 00 00", card, card + 0x600);
            if (add.size() != 1 || function(add[0]) != card || called(add[0] + 6) != o.row_child ||
                scan("4C 89 C6 48 89 95 ?? ?? ?? ?? 48 89 CF", card, card + 0x40).size() != 1)
                return fail("panels: row: " + count(add));
            bool names[2] = {};
            for (uint32_t k : scan("48 8D 15 ?? ?? ?? ??", card, add[0]))
                names[0] |= named(k, "user-panels"), names[1] |= named(k, "USER_ACCOUNT_REGION_A11Y_LABEL");
            if (!names[0] || !names[1])
                return fail("panels: not the card of the account");

            // a text on one line, cut with "...": nothing out of its box, no new line, and these three dots
            const auto cut = scan("56 57 53 48 81 EC 70 06 00 00 48 89 CE 66 C7 82 80 02 00 00 02 02 48 8D BC 24 ?? ?? 00 00 41 B8 28 03 00 00 48 89 F9 E8 ?? ?? ?? ?? "
                                  "48 8D 5C 24 ?? 48 89 D9 48 89 FA E8 ?? ?? ?? ?? 48 89 F1 48 89 DA E8");
            if (cut.size() != 1)
                return fail("panels: texts: " + count(cut));
            const uint32_t line = rel(cut[0] + 55, 1, 5), dots = rel(cut[0] + 66, 1, 5);
            const auto d = scan("48 C7 42 20 00 00 00 00 0F 10 05 ?? ?? ?? ?? 0F 11 42 28 48 8B 05", dots, dots + 0x80);
            if (scan("C6 80 ?? 00 00 00 01 41 B8 28 03 00 00", line, line + 0x40).size() != 1 || d.size() != 1)
                return fail("panels: unexpected text");
            const uint32_t s = rel(d[0] + 8, 3, 7);
            if (get<uint8_t>(s) != 0x18 || str(get<uint64_t>(s + 8), get<uint64_t>(s + 16)) != "\xe2\x80\xa6")
                return fail("panels: unexpected end of a text");
            o.text_cut = cut[0];
            o.panel_call = add[0] + 6;
            return true;
        }
        // Backgrounds, borders and round corners of our cards. The fields have a name in the code that prints a style, and the
        // functions Discord uses for its own cards must write them the way box.hpp does.
        bool cards(Offsets &o)
        {
            if (!o.div_style || !o.div_center || !o.btn_new || !style_print_)
                return fail("cards: need the styles and the buttons");
            auto field = [&](std::string_view name) -> uint32_t
            {
                uint32_t r = 0;
                for (uint32_t x : scan("4C 8D 8E ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 89 44 24 20 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 28 41 B8", style_print_, style_print_ + 0xc00))
                    if (get<uint32_t>(x + 33) == name.size() && named(x + 19, name))
                        r = r ? ~0u : get<uint32_t>(x + 3);
                return r;
            };
            const uint32_t back = field("background"), width = field("border_widths"), color = field("border_color"), radius = field("corner_radii");
            for (uint32_t f : {back, width, color, radius})
                if (!f || f > 0x400)
                    return fail("cards: unknown style field");
            auto hex = [](uint32_t v)
            {
                char s[13];
                snprintf(s, sizeof s, "%02X %02X %02X %02X ", v & 255, v >> 8 & 255, v >> 16 & 255, v >> 24);
                return std::string(s);
            };
            // one colour: kind 0, then the colour, then nothing up to the end of the 0x48 bytes
            const std::string plain = "48 C7 80 " + hex(back) + "00 00 00 00 41 0F 10 00 0F 11 80 " + hex(back + 8) + "0F 57 C0 0F 11 80 " + hex(back + 0x18) +
                                      "0F 11 80 " + hex(back + 0x28) + "0F 11 80 " + hex(back + 0x38);
            // the colour of a border comes after a 1; its four widths, and the four corners, are pixels: kind 0
            const std::string line = "C7 80 " + hex(color) + "01 00 00 00 41 0F 10 00 0F 11 80 " + hex(color + 4);
            const std::string thin = "0F ?? 05 ?? ?? ?? ?? 0F 11 80 " + hex(width) + "0F 11 80 " + hex(width + 16);
            std::string round;
            for (int i = 0; i < 4; i++)
                round += "C7 80 " + hex(radius + 8 * i) + "00 00 00 00 F3 0F 11 B0 " + hex(radius + 8 * i + 4);
            bool pixel = false;
            for (uint32_t x : scan(thin.c_str()))
            {
                const uint32_t v = rel(x, 3, 7);
                pixel |= get<uint64_t>(v) == 0x3f80000000000000 && get<uint64_t>(v + 8) == 0x3f80000000000000;
            }
            if (scan(plain.c_str()).empty() || scan(line.c_str()).empty() || scan(round.c_str()).empty() || !pixel)
                return fail("cards: unexpected styles");
            // a gradient is kind 1: its angle at +0x18, then two colours with their position at +0x1c and +0x30
            int gradients = 0;
            for (uint32_t x : scan("48 83 EC 58 8B 01 4C 8D 05 ?? ?? ?? ?? 49 63 04 80 4C 01 C0 FF E0"))
            {
                const uint32_t table = rel(x + 6, 3, 7), one = table + get<int32_t>(table + 4);
                for (uint32_t k : scan("48 8D 41 18 4C 8D 41 1C 48 83 C1 30", one, one + 12))
                    for (uint32_t s : scan("4C 8D 05 ?? ?? ?? ??", k, k + 0x50))
                        gradients += str(base_ + rel(s, 3, 7), 16) == "\x0fLinearGradient(";
            }
            if (gradients != 1)
                return fail("cards: gradients: " + std::to_string(gradients));
            // a text says which colour it wants at +0x2d8, one of the theme or, with 10, the one at +0x2dc. The code that draws it
            // reads both, and 10 skips the reading of the theme
            int texts = 0;
            for (uint32_t x : scan("8B BE D8 02 00 00 8B B6 DC 02 00 00"))
                for (uint32_t j : scan("4C 8D 05 ?? ?? ?? ?? 49 63 14 90 4C 01 C2 FF E2", x, x + 0x80))
                {
                    const uint32_t table = rel(j, 3, 7), first = table + get<int32_t>(table), ten = table + get<int32_t>(table + 40);
                    texts += first > x && first < x + 0x100 && get<uint16_t>(first) == 0x348b && ten == first + 3;
                    break;
                }
            if (texts != 1)
                return fail("cards: colours of a text: " + std::to_string(texts));
            o.st_background = back, o.st_border = width, o.st_border_color = color, o.st_radius = radius;
            return true;
        }
        // The menu of a right click on a member. Discord first writes down what it must have, with the ids of the server and of the
        // user, then turns that into rows: ours are added there. The permissions are computed like Discord does, from the table of
        // the roles: the code that does it says where everything is.
        bool menu(Offsets &o)
        {
            if (!o.srv_roles || !o.act_lock || !o.act_client)
                return fail("member menu: need the server details and the account");
            // describe(description, user, guild kind, guild, ...), then rows(out, entries, count, description, host, table)
            const auto w = scan("E8 ?? ?? ?? ?? 49 8B 97 D8 01 00 00 4D 8B 87 E0 01 00 00 48 8B 85 ?? ?? ?? ?? 48 89 44 24 28 48 89 5C 24 20 48 8D 8D ?? ?? ?? ?? 4D 89 F9 E8");
            if (w.size() != 1)
                return fail("member menu: " + count(w));
            const uint32_t whole = function(w[0]), describe = called(w[0]), call = w[0] + 46, rows = called(call);
            if (!describe || !rows || function(describe) != describe || function(rows) != rows)
                return fail("member menu: unexpected calls");
            // the host gives the account, which has its client where we know it
            const auto c = scan("48 8B 43 20 48 89 CF FF 15 ?? ?? ?? ?? 48 89 C1 E8 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 48 8D 95", whole, w[0]);
            if (c.size() != 1 || !location(rel(c[0] + 21, 3, 7)).ends_with("user_menu\\builders.rs") ||
                get<uint32_t>(called(c[0] + 16)) != (0x00418d48 | o.act_client << 24) || get<uint8_t>(called(c[0] + 16) + 4) != 0xc3)
                return fail("member menu: account: " + count(c));
            // the description starts with the server; the user comes later. It is built on the stack, then copied
            const auto d = scan("4C 8B 85 ?? ?? ?? ?? 41 F6 C0 01 48 8B 95 ?? ?? ?? ?? 4C 8B 8D ?? ?? ?? ?? 4C 0F 45 CA 31 C0 48 89 85 ?? ?? ?? ?? 48 89 85 ?? ?? ?? ?? 48 8B 8D ?? ?? ?? ?? "
                                "48 89 8D ?? ?? 00 00 4C 89 45 ?? 48 89 55 ??",
                                describe, describe + 0x1000);
            if (d.size() != 1 || get<uint8_t>(d[0] + 66) != get<uint8_t>(d[0] + 62) + 8)
                return fail("member menu: description: " + count(d));
            const uint32_t start = get<uint8_t>(d[0] + 62), user = get<uint32_t>(d[0] + 55) - start;
            char sig[96];
            snprintf(sig, sizeof sig, "48 8D 55 %02X 41 B8 D0 01 00 00 E8", start);
            const auto copy = scan(sig, describe, describe + 0x4600);
            auto saved = [&](const char *store, uint32_t from) // an argument, saved at the start of the function
            {
                snprintf(sig, sizeof sig, "%s %02X %02X 00 00", store, get<uint8_t>(from), get<uint8_t>(from + 1));
                return scan(sig, describe, describe + 0x80).size() == 1;
            };
            if (copy.empty() || !saved("4C 89 8D", d[0] + 14) || !saved("48 89 95", d[0] + 48))
                return fail("member menu: unexpected description");
            int names = 0;
            for (uint32_t k : scan("4C 8D 3D ?? ?? ?? ??", describe, describe + 0x400))
                names += named(k, "guild channel user menu");
            snprintf(sig, sizeof sig, "4C 8B 87 %02X %02X 00 00 48 8B 40 60 48 C7 44 24 20 0F 00 00 00 4C 8D 0D", user & 0xff, user >> 8);
            const auto open = scan(sig, rows, rows + 0x100); // opens the private messages with that user
            if (names != 1 || open.size() != 1 || !named(open[0] + 20, "dm_context_menu"))
                return fail("member menu: unexpected names");
            // 4 is a line between two rows. A row takes 0x220 bytes; here is how one is added
            const auto g = scan("48 C7 85 ?? ?? ?? ?? 04 00 00 00 4C 8B BD ?? ?? ?? ?? 4C 3B BD ?? ?? ?? ?? 75 09 4C 89 E1 E8 ?? ?? ?? ?? 90 49 69 CF 20 02 00 00", rows, rows + 0x220);
            const auto l = scan("48 89 C8 B1 FF 88 88 A8 00 00 00 0F 10 02 0F 11 80 90 00 00 00 48 8B 52 10 48 89 90 A0 00 00 00");
            if (g.size() != 1 || l.size() != 1)
                return fail("member menu: rows: " + count(g) + ", " + count(l));
            // a row that opens another menu: { 0, Rc<dyn Fn() -> Vec of rows>, its table, 2, 0, 0, the look }
            int opens = 0, clicks = 0;
            for (uint32_t k : scan("45 31 C0 E8 ?? ?? ?? ?? 90 48 8B 8D ?? ?? 00 00 E8 ?? ?? ?? ?? 90 48 89 C7 48 8D 4E 30 48 8D 55 ?? 41 B8 F0 01 00 00 E8 ?? ?? ?? ?? "
                                   "48 C7 06 00 00 00 00 48 89 7E 08 48 8D 05 ?? ?? ?? ?? 48 89 46 10 48 C7 46 18 02 00 00 00"))
            {
                const uint32_t t = rel(k + 55, 3, 7), box = called(k + 16), run = (uint32_t)(get<uint64_t>(t + 40) - base_);
                if (called(k + 3) != l[0] || get<uint64_t>(t + 8) != 0x18 || get<uint64_t>(t + 16) != 8 || get<uint8_t>(run) != 0xe9)
                    continue;
                // that one gives a copy of a Vec of rows; its Rc starts with two counts of 1
                opens += scan("49 89 CE 48 8B 5A 08 48 8B 7A 10 48 C7 44 24 20 20 02 00 00", rel(run, 1, 5), rel(run, 1, 5) + 0x60).size() == 1 &&
                         scan("B8 01 00 00 00 48 89 45 D0 48 89 45 D8 0F 10 01 0F 11 45 E0", box, box + 0x40).size() == 1;
            }
            // a row to click: { 2, 0, Rc<dyn Fn>, its table, the look }
            for (uint32_t x = rows; x < rows + 0x212; x++)
                if (const uint32_t f = called(x); f && function(f) == f)
                    for (uint32_t y = f; y < f + 0x2d00 && function(y) == f; y++)
                        if (const uint32_t r = called(y); r && function(r) == r)
                            clicks += scan("48 8D 4E 20 48 8D 55 ?? 41 B8 F0 01 00 00 E8 ?? ?? ?? ?? 48 C7 46 08 00 00 00 00 48 89 7E 10 48 8D 05 ?? ?? ?? ?? 48 89 46 18 48 C7 06 02 00 00 00", r, r + 0x80).size() == 1;
            if (!opens || clicks < 5)
                return fail("member menu: unexpected rows: " + std::to_string(opens) + ", " + std::to_string(clicks));

            // code that checks what a member may do: finds it among those of the server, then gives the owner, the roles of the server
            // and those of the member to the function that computes it. The entry of the server is read backwards from its end
            const auto m = scan("49 8D 8C 24 ?? ?? FF FF 4C 8D 6D ?? 4C 89 EA E8 ?? ?? ?? ?? 48 83 F8 01");
            if (m.size() != 1)
                return fail("member menu: members: " + count(m));
            const auto e = scan("49 8B 84 24 ?? ?? ?? FF 48 39 C2 0F 83 ?? ?? ?? ?? 49 8B 9C 24 ?? ?? ?? FF 4C 69 F2 ?? ?? 00 00 49 8B 84 24 ?? ?? ?? FF 49 8B 8C 24 ?? ?? ?? FF "
                                "48 83 C1 10 F3 42 0F 6F 44 33 ??",
                                m[0], m[0] + 0x80);
            const auto h = scan("48 8D 4D D0 E8", m[0], m[0] + 0xa0);
            if (e.size() != 1 || h.size() != 1 || get<uint32_t>(e[0] + 36) != o.srv_owner - o.read_entry || get<uint32_t>(e[0] + 44) != o.srv_roles - o.read_entry)
                return fail("member menu: unexpected members: " + count(e));
            const uint32_t people = get<uint32_t>(e[0] + 21) + o.read_entry, size = get<uint32_t>(e[0] + 28), find = called(m[0] + 15), may = called(h[0] + 4);
            const auto id = scan("48 8B 0A 31 C0 48 3B 8F ?? ?? 00 00 0F 94 C0", find, find + 0x40);
            if (get<uint32_t>(e[0] + 4) + o.read_entry != people + 8 || get<uint32_t>(m[0] + 4) + o.read_entry != people - 8 || id.size() != 1 || size > 0x400 || get<uint32_t>(id[0] + 8) >= size)
                return fail("member menu: unexpected list of members");
            // everything for an administrator (8), else what the roles add up to
            const auto p = scan("4C 69 E9 ?? ?? 00 00 4B 8D 14 2F", may, may + 0x120), r = scan("4D 01 EF 4D 8B 77 ??", may, may + 0x140), s = scan("4D 01 F5 49 89 DE 4D 0B 75 ??", may, may + 0x240);
            if (p.size() != 1 || r.size() != 1 || s.size() != 1 || get<uint8_t>(r[0] + 6) != get<uint8_t>(s[0] + 9) ||
                scan("41 F6 C6 08 48 B8 FF FF FF FF FF 7F 3F 00 49 0F 44 C6", may, may + 0x297).size() != 1)
                return fail("member menu: unexpected permissions");
            const uint32_t role = get<uint32_t>(p[0] + 3), perms = role + get<int8_t>(r[0] + 6);

            // a role saved to disk: the names of the fields, which come right after the id. The permissions are where we just saw them
            uint32_t save = 0, name = 0, pos = 0, bits = 0;
            for (uint32_t k : scan("4C 8D 4E ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 20 41 B8 0D 00 00 00 E8"))
                if (named(k + 4, "unicode_emoji"))
                    if (const uint32_t f = function(k); f && !scan("4C 8D 8E ?? ?? 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 20 41 B8 05 00 00 00 E8", f, k).empty())
                        save = save && save != f ? ~0u : f;
            if (!save || save == ~0u)
                return fail("member menu: saved role");
            for (uint32_t k : scan("4C 8D 4E ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 20 41 B8 ?? 00 00 00 E8", save, save + 0x340))
            {
                const uint32_t n = get<uint8_t>(k + 18), f = called(k + 22);
                if (n == 11 && named(k + 4, "permissions"))
                    bits = get<uint8_t>(k + 3) + 8;
                // { pointer, length }: the text starts 0x10 bytes after the pointer
                if (n == 4 && named(k + 4, "name") && scan("48 8B 1F 48 8B 7F 08", f, f + 0x80).size() == 1 && scan("48 83 C3 10", f, f + 0x90).size() == 1)
                    name = get<uint8_t>(k + 3) + 8;
            }
            for (uint32_t k : scan("48 8D 96 ?? ?? 00 00 48 8D 4C 24 20 E8", save, save + 0x340))
                if (const uint32_t f = called(k + 12); f && get<uint8_t>(f) == 0x80 && named(f + 12, "position") && get<uint8_t>(f + 25) == 0xe9)
                    if (scan("8B 3F 48 8B 0E", rel(f + 25, 1, 5), rel(f + 25, 1, 5) + 0x80).size() == 1) // 32 bits
                        pos = get<uint32_t>(k + 3) + 8;
            if (!name || !pos || bits != perms || pos + 4 > role)
                return fail("member menu: names of the fields of a role");

            o.menu_rows = rows, o.menu_grow = called(g[0] + 30), o.menu_item = l[0];
            o.menu_guild = 0, o.menu_user = user;
            o.srv_people = people, o.person_size = size, o.person_id = get<uint32_t>(id[0] + 8), o.person_roles = get<uint8_t>(e[0] + 58);
            o.role_size = role, o.role_name = name, o.role_perms = perms, o.role_pos = pos;
            o.menu_call = call;
            return true;
        }
        // The menu of a right click on a channel, a category or a thread. One function makes its rows, which are the same as those of a
        // member, then hands them to another one that removes the useless lines. That call is ours: the rows are still open there.
        bool channel_menu(Offsets &o)
        {
            if (!o.menu_call || !o.chan_type || !o.chan_get || !o.user_get || !o.act_session)
                return fail("channel menu: need the menu of a member");
            // it saves the id of the channel, then asks the app for the account
            const auto s = scan("48 89 D7 49 89 CC 48 8B 8D ?? ?? 00 00 48 89 95 ?? ?? 00 00 E8 ?? ?? ?? ?? 48 89 C1 E8 ?? ?? ?? ?? 48 8B 00 F0 48 FF 00");
            const auto t = scan("C6 85 ?? ?? 00 00 00 4C 89 E1 E8 ?? ?? ?? ?? 90 48 8B 85 ?? ?? 00 00 F0 48 FF 08 75 0C 48 8D 8D ?? ?? 00 00 E8 ?? ?? ?? ?? 4C 89 E0 48 81 C4");
            if (s.size() != 1 || t.size() != 1)
                return fail("channel menu: " + count(s) + ", " + count(t));
            const uint32_t whole = function(s[0]), call = t[0] + 10, clean = called(call), account = called(s[0] + 20);
            if (!whole || function(call) != whole || call < s[0] || !clean || get<uint8_t>(clean) != 0xe9)
                return fail("channel menu: unexpected function");
            if (get<uint32_t>(called(s[0] + 28)) != (0x00418d48 | o.act_client << 24))
                return fail("channel menu: unexpected account");
            // { app, two halves of the number of the view }
            const auto a = scan("8B 79 08 8B 59 0C 48 8B 31 89 F9 89 DA 49 89 F0 E8", account, account + 0x30);
            if (a.size() != 1 || called(a[0] + 16) != o.act_session)
                return fail("channel menu: unexpected view");
            char sig[64];
            const uint32_t id = get<uint32_t>(s[0] + 16);
            auto times = [&](const char *op) // on the place of the id: written once, then only read
            {
                snprintf(sig, sizeof sig, "%s %02X %02X 00 00", op, id & 0xff, id >> 8 & 0xff);
                return scan(sig, whole, call).size();
            };
            if (times("48 89 95") != 1 || times("48 89 85") || times("48 89 8D") || times("48 8D 95") < 1)
                return fail("channel menu: unexpected frame");
            int edit = 0, fold = 0, grow = 0;
            for (uint32_t x = s[0]; x < call; x++)
                if (get<uint8_t>(x) == 0x48 && get<uint16_t>(x + 1) == 0x158d)
                    edit += named(x, "EDIT_CHANNEL"), fold += named(x, "COLLAPSE_CATEGORY");
                else if (get<uint8_t>(x) == 0xe8)
                    grow += called(x) == o.menu_grow;
            if (!edit || !fold || grow < 5)
                return fail("channel menu: unexpected rows");

            // a channel saved to disk: the names of the fields. Its type must be where the tooltips found it
            uint32_t rules = 0, parent = 0, list = 0;
            for (uint32_t k : scan("4C 8D 4E ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 30 41 B8 15 00 00 00 E8"))
            {
                const uint32_t f = function(k);
                if (!f || !named(k + 4, "permission_overwrites"))
                    continue;
                snprintf(sig, sizeof sig, "4C 8D 8E %02X %02X 00 00 48 8D 15", o.chan_type & 0xff, o.chan_type >> 8);
                const auto type = scan(sig, f, k), guild = scan("48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 30 41 B8 08 00 00 00 49 89 F1 E8", f, k),
                           up = scan("4C 8D 4E ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 30 41 B8 09 00 00 00 E8", f, k);
                if (type.size() != 1 || !named(type[0] + 7, "type") || guild.size() != 1 || !named(guild[0], "guild_id") || up.size() != 1 || !named(up[0] + 4, "parent_id"))
                    continue;
                if (rules)
                    return fail("channel menu: saved more than once");
                rules = get<uint8_t>(k + 3), parent = get<uint8_t>(up[0] + 3), list = called(k + 22);
            }
            const auto j = scan("48 89 F1 48 89 FA 48 83 C4 20 5B 5F 5E 41 5E 41 5F E9", list, list + 0x90);
            if (!rules || !list || j.size() != 1)
                return fail("channel menu: saved channel");
            const uint32_t each = rel(j[0] + 17, 1, 5);
            const auto v = scan("48 8B 78 18 4C 8B 78 20", each, each + 0x40), n = scan("49 C1 E7 05 48 83 C7 20", each, each + 0x80), w = scan("48 89 F9 48 89 F2 E8", each, each + 0x60);
            if (v.size() != 1 || n.size() != 1 || w.empty())
                return fail("channel menu: saved permissions");
            const uint32_t one = called(w[0] + 6);
            const auto kind = scan("4C 8D 4E 18 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 28 41 B8 04 00 00 00 E8", one, one + 0x100),
                       yes = scan("4C 8D 4E 08 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 28 41 B8 05 00 00 00 E8", one, one + 0x100),
                       no = scan("48 83 C6 10 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 28 41 B8 04 00 00 00 49 89 F1 E8", one, one + 0x100);
            if (kind.size() != 1 || !named(kind[0] + 4, "type") || yes.size() != 1 || !named(yes[0] + 4, "allow") || no.size() != 1 || !named(no[0] + 4, "deny"))
                return fail("channel menu: names of the fields of a permission");
            // and the code that computes what a role may do in a channel: @everyone first, what is denied then what is allowed
            if (scan("80 7C 06 18 00 75 ?? 48 3B 1C 06 75 ?? 48 8B 4C 06 10 48 F7 D1 48 21 CF 48 0B 7C 06 08").size() != 1)
                return fail("channel menu: unexpected permissions");

            o.room_clean = clean, o.room_id = id, o.room_app = get<uint32_t>(s[0] + 9);
            o.chan_guild = 0, o.chan_parent = parent, o.chan_rules = rules;
            o.room_call = call;
            return true;
        }
        // Text in the tooltip of a server. Discord fills it with a closure that returns an element, or nothing. We put our own
        // function in a copy of its table. The numbers come from the table of the servers; where each one is comes from the
        // names Discord gives them when it saves a server to disk, checked against the code that reads that table.
        bool details(Offsets &o)
        {
            if (!o.read_map || !o.page_call || !o.div_new)
                return fail("server details: need the servers and the components of the settings");
            const auto m = scan("48 89 41 ?? 48 89 71 ?? 88 59 ?? 0F 10 45 F0 0F 10 4D 00 0F 10 55 10 0F 29 01 0F 29 49 10 0F 29 51 20 48 8B 45 20 48 89 41 30 "
                                "C6 45 2F 00 E8 ?? ?? ?? ?? 90 48 8D 15 ?? ?? ?? ?? 48 81 C4 B8 00 00 00");
            if (m.size() != 1)
                return fail("server details: tooltip: " + count(m));
            const uint32_t lea = m[0] + 0x34, table = rel(lea, 3, 7), client = get<uint8_t>(m[0] + 3), server = get<uint8_t>(m[0] + 7);
            const uint64_t slot[6] = {get<uint64_t>(table), get<uint64_t>(table + 8), get<uint64_t>(table + 16), get<uint64_t>(table + 24), get<uint64_t>(table + 32), get<uint64_t>(table + 40)};
            const uint32_t drop = (uint32_t)(slot[0] - base_), once = (uint32_t)(slot[3] - base_), draw = (uint32_t)(slot[4] - base_);
            if (slot[1] != 0x50 || slot[2] != 8 || slot[4] != slot[5] || function(draw) != draw || function(once) != once || client != 0x38 || server != 0x40)
                return fail("server details: unexpected closure");
            // called once: calls the other one with the same arguments, then frees the closure
            const auto a = scan("48 89 CE 48 89 55 F8 E8 ?? ?? ?? ?? 90 48 8B 4D F8 E8 ?? ?? ?? ?? 48 89 F0", once, once + 0x33);
            if (a.size() != 1 || rel(a[0] + 7, 1, 5) != draw || rel(a[0] + 17, 1, 5) != drop)
                return fail("server details: unexpected call");
            // it is the tooltip of a server, it reads the state of the account we expect, and returns an element or nothing
            const auto b = scan("48 8D 70 38 4C 8B 68 40 4C 8D 05 ?? ?? ?? ?? 48 8D 4D ?? 48 89 F2 E8", draw, draw + 0x100);
            if (b.size() != 1 || rel(b[0] + 22, 1, 5) != o.act_lock || !location(rel(b[0] + 8, 3, 7)).ends_with("src\\rail\\items.rs"))
                return fail("server details: unexpected arguments");
            const auto c = scan("48 8D 4D ?? 48 8D 95 ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 0F 10 45 ?? 0F 10 8D ?? ?? ?? ?? 41 0F 11 4F 10 41 0F 11 07", draw, draw + 0x1400);
            const auto d = scan("49 C7 07 00 00 00 00", draw, draw + 0x1400);
            if (c.size() != 1 || d.size() != 1 || rel(c[0] + 11, 1, 5) != o.page_any)
                return fail("server details: unexpected answer: " + count(c) + ", " + count(d));
            int tooltip = 0;
            for (uint32_t x = draw; x < draw + 0x1000; x++)
                if (get<uint8_t>(x) == 0x48 && get<uint8_t>(x + 1) == 0x8d && (get<uint8_t>(x + 2) & 0xc7) == 5)
                    tooltip += named(x, "guild-tooltip-sort") + named(x, "guild-tooltip-affinity-answers");
            if (tooltip != 2)
                return fail("server details: not the tooltip of a server");

            // A server saved to disk: its properties first, then what else is known about it.
            // "lea r9, [rax + field] ; lea rdx, name ; lea rcx, ... ; mov r8d, length ; call"
            uint32_t save = 0, owner = 0, boosts = 0, locale = 0, members = 0, joined = 0;
            for (uint32_t x : scan("4C 8D 88 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 20 41 B8 1A 00 00 00 E8"))
                if (named(x + 7, "premium_subscription_count"))
                    save = save ? ~0u : function(x), boosts = get<uint32_t>(x + 3);
            for (uint32_t x : scan("4C 8D 88 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 20 41 B8 ?? 00 00 00 E8", save, save == ~0u ? 0 : save + 0xa00))
            {
                const uint32_t n = get<uint8_t>(x + 21);
                owner = n == 8 && named(x + 7, "owner_id") ? get<uint32_t>(x + 3) : owner;
                locale = n == 16 && named(x + 7, "preferred_locale") ? get<uint32_t>(x + 3) : locale;
            }
            for (uint32_t x : scan("4C 8D 8E ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 28 41 B8 0C 00 00 00 E8 ?? ?? ?? ?? 48 85 C0 0F 85 ?? ?? ?? ?? 80 7C 24 28 01 75"))
            {
                const auto j = scan("48 81 C6 ?? ?? 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 28 41 B8 0C 00 00 00 49 89 F1 E8", x, x + 0x60);
                const uint32_t f = function(x);
                if (!named(x + 7, "member_count") || j.size() != 1 || !named(j[0] + 7, "joined_at_ms"))
                    continue;
                const auto props = scan("48 89 F1 48 89 FA E8", f, x); // the properties are at the start
                if (members || props.size() != 1 || rel(props[0] + 6, 1, 5) != save)
                    return fail("server details: unexpected saved server");
                members = get<uint32_t>(x + 3), joined = get<uint32_t>(j[0] + 3);
            }
            if (!save || save == ~0u || !owner || !boosts || !locale || !members || !joined)
                return fail("server details: names of the fields");

            // code that computes the position of an entry in the table of the servers. The entry starts with the id, then the same
            // fields; they are read backwards from its end
            const Section *t = section(".text");
            std::vector<uint32_t> index;
            for (uint32_t i = 0; i + 7 <= t->rsize; i++)
                if (const uint8_t *x = f_ + t->raw + i; x[1] == 0x69 && x[2] >= 0xc0 && (x[0] & 0xfa) == 0x48 && !memcmp(x + 3, &o.read_entry, 4))
                    index.push_back(t->rva + i);
            auto uses = [&](uint32_t field)
            {
                int n = 0;
                const uint32_t back = field + 8 - o.read_entry;
                for (uint32_t i : index)
                    if (const uint8_t *x = at(i, 0x1000))
                        for (int k = 0; k + 4 <= 0x1000; k++)
                            if (!memcmp(x + k, &back, 4))
                            {
                                n += function(i + k) == function(i);
                                break;
                            }
                return n;
            };
            for (uint32_t f : {owner, boosts, members, joined})
                if (uses(f) < 5)
                    return fail("server details: field not used as expected");
            if (!uses(locale)) // same block as the owner and the boosts, seldom read
                return fail("server details: language not used as expected");

            // what a member may do: everything for the owner, else it depends on the roles
            const auto e = scan("49 8B 84 24 ?? ?? ?? FF 49 8B 8C 24 ?? ?? ?? FF 48 83 C1 10 F3 42 0F 6F 44 33 38 48 8B 55 38 48 89 55 F8 48 C7 45 D0 01 00 00 00 48 89 45 D8 48 89 4D E0");
            if (e.size() != 1 || get<uint32_t>(e[0] + 4) != owner + 8 - o.read_entry)
                return fail("server details: owner: " + count(e));
            const auto g = scan("48 8D 4D D0 E8", e[0], e[0] + 0x60);
            const uint32_t roles = get<uint32_t>(e[0] + 12) + o.read_entry - 8, may = g.size() == 1 ? rel(g[0] + 4, 1, 5) : 0;
            if (!may || scan("83 39 01 75 ?? 48 8B 41 30 48 39 41 08 75 ??", may, may + 0x40).size() != 1 ||
                scan("48 8B 59 10 48 8B 41 28", may, may + 0x60).size() != 1 || scan("48 83 7B 18 00", may, may + 0x80).size() != 1)
                return fail("server details: unexpected roles");
            // the count of the roles is at 0x28 after that pointer: "mov reg, [entry - x] ; cmp qword [reg + 0x28], 0"
            int empty = 0;
            const uint32_t back = roles + 8 - o.read_entry;
            for (uint32_t i = 4; i + 9 <= t->rsize; i++)
                if (const uint8_t *x = f_ + t->raw + i; !memcmp(x, &back, 4) && x[5] == 0x83 && ((x[6] >= 0x78 && x[6] < 0x80 && x[7] == 0x28 && !x[8]) || (x[6] == 0x7c && x[7] == 0x24 && x[8] == 0x28)))
                    empty++;
            if (empty < 10 || uses(roles) < 10)
                return fail("server details: roles not used as expected");

            // the channels of a server: a list of ids, looked up in the table of the channels, whose kind is then compared
            const auto h = scan("4D 8B BE ?? ?? ?? FF 4D 85 FF 0F 84 ?? ?? ?? ?? 49 8B 9E ?? ?? ?? FF 49 C1 E7 04 4C 8D B7 ?? ?? 00 00 48 83 C3 08 BD 00 1C 08 00");
            if (h.size() != 1)
                return fail("server details: channels: " + count(h));
            const uint32_t channels = get<uint32_t>(h[0] + 19) + o.read_entry - 8, chan = get<uint32_t>(h[0] + 30);
            const auto i = scan("E8 ?? ?? ?? ?? 48 83 F8 01 75 ?? 48 3B 97 ?? ?? 00 00 73 ?? 48 8D 04 52 48 C1 E0 06 48 03 87 ?? ?? 00 00 0F B7 88 ?? ?? 00 00 83 F9 13", h[0], h[0] + 0xa0);
            if (i.size() != 1 || get<uint32_t>(h[0] + 3) != get<uint32_t>(h[0] + 19) + 8 || get<uint32_t>(i[0] + 14) != chan + 0x30 || get<uint32_t>(i[0] + 31) != chan + 0x28 ||
                uses(channels) < 5 || uses(channels + 8) < 5)
                return fail("server details: unexpected channels");
            // (map, &id) -> entry, or null. Entries are 0xc0 bytes for the channels, 0x90 for the users
            auto getter = [&](const char *size)
            { return scan(("56 48 83 EC 20 48 89 CE E8 ?? ?? ?? ?? " + std::string(size) + " 48 03 4E 28 45 31 C0 48 3B 56 30 49 0F 43 C8 A8 01 49 0F 44 C8 48 89 C8 48 83 C4 20 5E C3").c_str()); };
            uint32_t channel = 0;
            for (uint32_t x : getter("48 8D 0C 52 48 C1 E1 06"))
                if (rel(x + 8, 1, 5) == rel(i[0], 1, 5))
                    channel = channel ? ~0u : x;
            if (!channel || channel == ~0u)
                return fail("server details: no function for the channels");

            // the name of a user: found in the table of the users, then the display name when there is one, else the user name
            const auto j = scan("B9 ?? ?? 00 00 48 03 8D ?? ?? ?? ?? 48 8D 95 ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 85 C0 0F 84 ?? ?? ?? ?? 48 89 C1 44 89 F2 E8");
            const auto k = scan("49 8D 88 ?? ?? 00 00 E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 48 89 C1 89 DA E8");
            uint32_t user = 0, user_map = 0;
            for (uint32_t x : j)
            {
                const uint32_t f = rel(x + 19, 1, 5), name = rel(x + 40, 1, 5);
                const auto text = scan("48 83 79 30 00 0F 94 C0 48 83 79 38 00 4C 8D 41 30 41 0F 94 C1 41 08 C1 45 84 C9 B8 18 00 00 00 BE 30 00 00 00 48 0F 45 F0 48 8D 59 18 49 0F 44 D8", name, name + 0x60);
                if (text.size() != 1 || scan("49 8B 56 18 4D 8B 46 20 48 83 C2 10", name, name + 0x160).size() != 1) // the text starts 0x10 bytes after the pointer
                    continue;
                for (uint32_t y : k) // same thing, from the start of the state rather than from the lock
                    if (rel(y + 7, 1, 5) == f && rel(y + 26, 1, 5) == name && get<uint32_t>(y + 3) + 0x10 == get<uint32_t>(x + 1))
                    {
                        if (user && (user != f || user_map != get<uint32_t>(y + 3)))
                            return fail("server details: two tables of users");
                        user = f, user_map = get<uint32_t>(y + 3);
                    }
            }
            const auto known = getter("48 8D 0C D2 48 C1 E1 04");
            if (!user || std::find(known.begin(), known.end(), user) == known.end())
                return fail("server details: names: " + count(j) + ", " + count(k));

            o.tip_table = table, o.tip_client = client, o.tip_server = server;
            o.srv_owner = owner + 8, o.srv_boosts = boosts + 8, o.srv_locale = locale + 8, o.srv_members = members + 8, o.srv_joined = joined + 8;
            o.srv_roles = roles + 8, o.srv_channels = channels + 8;
            o.chan_map = chan, o.chan_get = channel, o.chan_type = get<uint32_t>(i[0] + 38);
            o.user_map = user_map, o.user_get = user;
            o.tip_lea = lea;
            return true;
        }
        // Long messages. One function gives the text of a message that could not be sent back to the box: it knows where the box is,
        // how to read it and how to change it. What Enter does must agree on the first two, and must compare with 2000 or 4000.
        bool splitting(Offsets &o)
        {
            const auto a = scan("48 8D 96 ?? ?? 00 00 4C 8B 45 ?? 49 8B 40 10 48 8D 4D ?? 48 89 41 10 F3 41 0F 6F 00 66 0F 7F 01 48 8D 45 ?? C6 00 00 48 89 4D ?? 48 89 55 ?? 48 89 45 ?? "
                                "48 8D 05 ?? ?? ?? ?? 48 89 44 24 28 4C 89 7C 24 20 4C 8D 05 ?? ?? ?? ?? 41 B9 36 00 00 00 48 89 F9 E8");
            if (a.size() != 1)
                return fail("long messages: change of the text: " + count(a));
            const uint32_t give = function(a[0]), box = get<uint32_t>(a[0] + 3), change = rel(a[0] + 51, 3, 7), type = rel(a[0] + 68, 3, 7), update = rel(a[0] + 84, 1, 5);
            uint32_t replace = (uint32_t)(get<uint64_t>(change + 24) - base_);
            if (get<uint8_t>(replace) == 0xe9)
                replace = rel(replace, 1, 5);
            const auto b = scan("48 8D 4F 28 8B 96 ?? ?? 00 00 44 8B 86 ?? ?? 00 00 C6 85 ?? ?? 00 00 01 E8", give, a[0]);
            const auto c = scan("49 83 7C 24 ?? 00 0F 84", give, a[0]);
            if (!give || b.size() != 1 || c.size() != 1 || get<uint32_t>(b[0] + 6) != box || get<uint32_t>(b[0] + 13) != box + 4 ||
                str(base_ + type, 54) != "mana_gpui::components::rich_text::state::RichTextState")
                return fail("long messages: unexpected text box: " + count(b) + ", " + count(c));
            if (get<uint64_t>(change) || get<uint64_t>(change + 8) != 24 || get<uint64_t>(change + 16) != 8 || !at(replace) ||
                scan("48 8B 01 48 8B 08 48 C7 00 FF FF FF FF 48 83 F9 FF 0F 84", replace, replace + 0x40).size() != 1)
                return fail("long messages: unexpected change of the text");
            const uint32_t read = rel(b[0] + 24, 1, 5), length = get<uint8_t>(c[0] + 4);

            const auto d = scan("48 8B 41 10 48 8D 55 ?? 48 89 42 10 F3 0F 6F 01 66 0F 7F 02 B0 01 88 85 ?? ?? 00 00 88 85 ?? ?? 00 00 88 85 ?? ?? 00 00 4C 89 F9 49 89 D8 E8 ?? ?? ?? ?? 90 E9");
            if (d.size() != 1)
                return fail("long messages: refusal: " + count(d));
            const uint32_t call = d[0] + 46, submit = function(call), refuse = rel(call, 1, 5);
            const auto e = scan("55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC ?? ?? 00 00 48 8D AC 24 80 00 00 00 48 C7 85 ?? ?? 00 00 FE FF FF FF 4C 89 CB 4D 89 C4 89 D6 49 89 CF", submit, submit + 0x40);
            const auto f = scan("4C 89 A5 ?? ?? 00 00 4C 89 B5 ?? ?? 00 00 48 8B 0B 48 83 C1 28 41 8B 97 ?? ?? 00 00 45 8B 87 ?? ?? 00 00 E8", submit, call);
            const auto g = scan("4D 8B 75 ?? 4D 8B 6D ??", submit, call);
            if (!submit || e.size() != 1 || f.size() != 1 || g.size() != 1 || get<uint32_t>(f[0] + 24) != box || get<uint32_t>(f[0] + 31) != box + 4 ||
                rel(f[0] + 35, 1, 5) != read || get<uint8_t>(g[0] + 7) != length || get<uint8_t>(g[0] + 3) + 8u != length)
                return fail("long messages: unexpected submit: " + count(e) + ", " + count(f) + ", " + count(g));
            // the window is the one that the other questions of this function use, just before
            const uint32_t window = get<uint32_t>(f[0] + 3);
            const auto h = scan("4C 89 F9 48 8B 95 ?? ?? 00 00 49 89 D8 E8 ?? ?? ?? ?? 90 E9", d[0] - 24, d[0]);
            // Enter: (pane, window, context), and it asks
            int enter = 0;
            for (uint32_t x : scan("4D 89 C1 49 89 D0 B2 01 E9"))
                enter += rel(x + 8, 1, 5) == submit;
            if (h.size() != 1 || get<uint32_t>(h[0] + 6) != window || enter != 1)
                return fail("long messages: unexpected window: " + count(h) + ", " + std::to_string(enter));
            // Answer 5 is the refusal: third entry of the switch, which starts at 3
            const auto i = scan("48 8D 48 FD 83 F8 03 BA 05 00 00 00 48 0F 4D D1 48 83 FA 09 0F 87 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 63 14 91 48 01 CA 48 8D 8D", submit, d[0]);
            if (i.size() != 1 || rel(i[0] + 26, 3, 7) + get<int32_t>(rel(i[0] + 26, 3, 7) + 8) != d[0])
                return fail("long messages: unexpected answers: " + count(i));
            // and it is made after a comparison with the limit: 2000, or 4000 with Nitro
            const auto j = scan("48 39 C7 0F 83 ?? ?? ?? ?? 48 81 FF D1 07 00 00 48 89 85 ?? ?? ?? ?? 48 89 BD ?? ?? ?? ?? 0F 92 85 ?? ?? ?? ?? 48 C7 85 ?? ?? ?? ?? 05 00 00 00");
            const auto k = j.size() == 1 ? scan("48 89 F1 E8 ?? ?? ?? ?? 90 48 89 C7", j[0] - 0x20, j[0]) : j;
            const uint32_t limit = k.size() == 1 ? rel(k[0] + 3, 1, 5) : 0;
            if (!limit || scan("B9 A0 0F 00 00 B8 D0 07 00 00 48 0F 45 C1", limit, limit + 0x20).size() != 1)
                return fail("long messages: unexpected limit: " + count(j) + ", " + count(k));
            const uint32_t place[4] = {get<uint32_t>(j[0] + 19), get<uint32_t>(j[0] + 26), get<uint32_t>(j[0] + 33), get<uint32_t>(j[0] + 40)};
            if (place[0] != place[3] + 8 || place[1] != place[3] + 16 || place[2] != place[3] + 24)
                return fail("long messages: unexpected details of the refusal");

            // A long text that is pasted becomes message.txt, and never reaches the box. The question is counted like the limit, and asked
            // by the function that makes the name of the file and changes the same box.
            const auto l = scan("48 83 EC 28 E8 ?? ?? ?? ?? 48 3D A1 0F 00 00 0F 93 C0 48 83 C4 28 C3");
            const auto m = scan("4C 89 F1 4C 89 FA E8 ?? ?? ?? ?? 90", j[0] - 12, j[0]);
            if (l.size() != 1 || m.size() != 1 || rel(l[0] + 4, 1, 5) != rel(m[0] + 6, 1, 5))
                return fail("long messages: pasted text: " + count(l) + ", " + count(m));
            uint32_t paste = 0;
            int asked = 0;
            for (uint32_t x : scan("E8 ?? ?? ?? ?? 90 84 C0 74 ?? 83 7D ?? 02 0F 85"))
                if (rel(x, 1, 5) == l[0])
                    paste = x, asked++;
            const uint32_t clip = asked == 1 ? function(paste) : 0;
            const auto name = clip ? scan("48 BA 6D 65 73 73 61 67 65 2E", paste, paste + 0x800) : m;
            const auto put = clip ? scan("4C 8D 05 ?? ?? ?? ?? 41 B9 36 00 00 00 48 89 F9 E8", paste, paste + 0x800) : m;
            const auto same = clip ? scan("48 8D 96 ?? ?? 00 00 48 8B 3F", paste, paste + 0x800) : m;
            if (!clip || name.size() != 1 || put.size() != 1 || same.size() != 1 || function(name[0]) != clip || function(put[0]) != clip || rel(put[0], 3, 7) != type ||
                rel(put[0] + 16, 1, 5) != update || get<uint32_t>(same[0] + 3) != box)
                return fail("long messages: pasted text: " + std::to_string(asked) + ", " + count(name) + ", " + count(put) + ", " + count(same));

            o.split_paste = paste, o.split_long = l[0];
            o.split_refuse = refuse, o.split_submit = submit, o.split_window = window, o.split_editor = box, o.split_read = read, o.split_text = length - 8;
            o.split_update = update, o.split_change = change, o.split_type = type;
            o.split_call = call;
            return true;
        }
        // file of a core::panic::Location
        std::string_view location(uint32_t rva) const { return str(get<uint64_t>(rva), get<uint64_t>(rva + 8)); }
    };

// ---- fichier d'adresses : une ligne « nom valeur », puis « icon Nom » dans l'ordre
#define BP_FIELDS(X)                                                                                                                                                                                                 \
    X(timestamp)                                                                                                                                                                                                     \
    X(image_size)                                                                                                                                                                                                    \
    X(loop_lea) X(loop_cmp) X(loop_end) X(table) X(table_count) X(row_call) X(tile_fn)                                                                                                                               \
        X(text_call) X(text_fn) X(draw_call) X(draw_fn) X(vt_lea) X(vtable) X(items_off) X(tile_tag) X(default_icon)                                                                                                 \
            X(page_sec_lea1) X(page_sec_lea2) X(page_sec_lea3) X(page_sections) X(page_section_count) X(page_icon_lea)                                                                                               \
                X(page_icons) X(page_count) X(page_label) X(page_label_tail) X(page_filter) X(page_call) X(page_loc) X(page_any)                                                                                     \
                    X(page_text) X(page_child) X(page_flex) X(page_col) X(page_gap) X(page_alt) X(page_alt_label) X(page_alt_case) X(page_case)                                                                      \
                        X(page_visible) X(theme_lea1) X(theme_lea2) X(theme_lea3)                                                                                                                                    \
                            X(theme_table) X(theme_size) X(theme_once) X(theme_names) X(theme_colors) X(theme_json) X(theme_json_size)                                                                               \
                                X(theme_skip) X(theme_current) X(theme_set) X(theme_refresh) X(theme_id_off) X(theme_mix_off)                                                                                        \
                                    X(theme_call) X(theme_rail) X(glass_set) X(glass_kind) X(glass_hwnd) X(btn_new) X(btn_any) X(div_new) X(div_push)                                                                \
                                        X(act_session) X(act_client) X(act_id) X(act_second) X(act_lock) X(act_unlock) X(act_state) X(act_read) X(act_key) X(act_set)                                                \
                                            X(page_mods) X(page_mods_label) X(page_mods_case) X(page_mods_load) X(page_load) X(page_mods_section) X(page_menu_lea)                                                   \
                                                X(row_append) X(row_child) X(node_new) X(node_component) X(node_push)                                                                                                \
                                                    X(typing_call) X(typing_due)                                                                                                                                     \
                                                        X(read_now) X(read_collect) X(read_notify) X(read_send) X(read_free) X(read_map) X(read_entry)                                                               \
                                                            X(rail_call) X(div_full) X(div_min) X(div_fixed) X(div_center) X(div_pad)                                                                                \
                                                                X(tip_lea) X(tip_table) X(tip_client) X(tip_server) X(srv_owner) X(srv_boosts) X(srv_locale) X(srv_members) X(srv_joined)                            \
                                                                    X(srv_roles) X(srv_channels) X(chan_map) X(chan_get) X(chan_type) X(user_map) X(user_get)                                                        \
                                                                        X(panel_call) X(text_cut) X(div_style) X(st_size) X(st_least) X(st_grow) X(st_shrink) X(st_basis) X(st_padding) X(st_align) X(st_background) X(st_border) X(st_border_color) X(st_radius)                  \
                                                                            X(menu_call) X(menu_rows) X(menu_grow) X(menu_item) X(menu_guild) X(menu_user) X(srv_people) X(person_size) X(person_id) X(person_roles) \
                                                                                X(role_size) X(role_name) X(role_perms) X(role_pos)                                                                                  \
                                                                                    X(room_call) X(room_clean) X(room_id) X(room_app) X(chan_guild) X(chan_parent) X(chan_rules) \
                                                                                        X(split_call) X(split_refuse) X(split_submit) X(split_window) X(split_editor) X(split_read) X(split_text) X(split_update) X(split_change) X(split_type) X(split_paste) X(split_long)

    inline std::string to_text(const Offsets &o)
    {
        std::string s = "betterphoenix 18\n";
        char b[96];
#define X(f)                                \
    snprintf(b, sizeof b, #f " %x\n", o.f); \
    s += b;
        BP_FIELDS(X)
#undef X
        for (auto &i : o.icons)
            s += "icon " + i + "\n";
        return s + "end\n";
    }
    inline bool from_text(const std::string &s, Offsets &o)
    {
        if (s.rfind("betterphoenix 18\n", 0) != 0 || s.size() < 4 || s.compare(s.size() - 4, 4, "end\n"))
            return false;
        std::map<std::string, uint32_t> v;
        o.icons.clear();
        for (size_t p = s.find('\n'); p < s.size();)
        {
            size_t e = s.find('\n', p), sp = s.find(' ', p);
            if (e == std::string::npos)
                break;
            if (sp < e)
            {
                std::string k = s.substr(p, sp - p), x = s.substr(sp + 1, e - sp - 1);
                if (k == "icon")
                    o.icons.push_back(x);
                else
                    v[k] = (uint32_t)strtoul(x.c_str(), nullptr, 16);
            }
            p = e + 1;
        }
        bool ok = !o.icons.empty();
#define X(f)                \
    ok &= v.count(#f) == 1; \
    o.f = v[#f];
        BP_FIELDS(X)
#undef X
        return ok;
    }
} // namespace bp
