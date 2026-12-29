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
        uint32_t page_case = 0, page_visible = 0;                     // content code of page 0, visible(page, flags)
        // Buttons in our tabs. Optional: btn_new is 0 without them.
        uint32_t btn_new = 0, btn_any = 0;  // Button::new(id, label), button -> element
        uint32_t div_new = 0, div_push = 0; // empty div, div.children.push(element)
        // Custom themes. Optional too.
        uint32_t theme_lea1 = 0, theme_lea2 = 0, theme_lea3 = 0;       // lea reg, [theme table]
        uint32_t theme_table = 0, theme_size = 0, theme_once = 0;      // four themes, and "0 = filled"
        uint32_t theme_names = 0, theme_colors = 0;                    // sorted { pointer, length }
        uint32_t theme_json = 0, theme_json_size = 0;                  // the file the table is filled from
        uint32_t theme_skip = 0;                                       // jne: "this window already has this theme"
        uint32_t theme_current = 0, theme_set = 0, theme_refresh = 0;  // (app), (id, app), (app)
        uint32_t theme_id_off = 0, theme_mix_off = 0;                  // in the current theme; mix is 2 without gradient
        uint32_t theme_call = 0, theme_rail = 0;                       // drawing of the server list, its third argument leads to app
        // Translucent windows. Optional too: glass_set is 0 without it.
        uint32_t glass_set = 0;                   // set_background_appearance(&window, kind): 0 opaque, 1 transparent
        uint32_t glass_kind = 0, glass_hwnd = 0;  // position of both in the state of a window
        // "Share my activity" setting of the account. Optional too: act_set is 0 without it.
        uint32_t act_session = 0;                               // (view id, view id, app) -> signed in account, or null
        uint32_t act_client = 0, act_id = 0, act_second = 0;    // in an account: its client, its number ; (client) -> second number
        uint32_t act_lock = 0, act_unlock = 0, act_state = 0;   // (guard, client, location), (guard), settings in the locked state
        uint32_t act_read = 0, act_key = 0;                     // (settings, key) -> bool
        uint32_t act_set = 0;                                   // (name, length, value, number, second number, app)
        // Buttons next to the microphone one. Optional too: row_append is 0 without them.
        uint32_t row_append = 0, row_child = 0;                 // call that adds the microphone to the row: (row, node) -> row
        uint32_t node_new = 0, node_component = 0, node_push = 0; // (), (out, key, length, Rc<dyn Fn>, table, node), (node, component)
        std::vector<std::string> icons;
    };

    constexpr uint32_t kMaxSections = 16, kMaxPages = 32, kMaxPageCount = 64;
    // numbers of Discord's text styles, checked by the locator
    constexpr uint16_t kTextHeading = 7, kTextSmall = 15, kTextBody = 18, kTextTitle = 20;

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
        std::string err_, page_err_, theme_err_, glass_err_, button_err_, activity_err_, account_err_;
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
                         style(t, kTextSmall) == "body-sm/normal";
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
                                            "48 69 C0 ?? ?? 00 00 48 8D 15 ?? ?? ?? ?? 48 01 C2", a, a + 0x4000);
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
                                 "C6 45 ?? 01 4C 8D 6D ?? 4C 89 E9 E8", page, page + 0x100);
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
                                "E8 ?? ?? ?? ?? 90 C6 85 ?? ?? ?? ?? 00 48 8D 55 ?? 48 89 D9 E8", uses[2][0], uses[2][0] + 0x180);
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
        // file of a core::panic::Location
        std::string_view location(uint32_t rva) const { return str(get<uint64_t>(rva), get<uint64_t>(rva + 8)); }
    };

// ---- fichier d'adresses : une ligne « nom valeur », puis « icon Nom » dans l'ordre
#define BP_FIELDS(X)                                                                                                             \
    X(timestamp)                                                                                                                 \
    X(image_size) X(loop_lea) X(loop_cmp) X(loop_end) X(table) X(table_count) X(row_call) X(tile_fn)                             \
        X(text_call) X(text_fn) X(draw_call) X(draw_fn) X(vt_lea) X(vtable) X(items_off) X(tile_tag) X(default_icon)             \
            X(page_sec_lea1) X(page_sec_lea2) X(page_sec_lea3) X(page_sections) X(page_section_count) X(page_icon_lea)           \
                X(page_icons) X(page_count) X(page_label) X(page_label_tail) X(page_filter) X(page_call) X(page_loc) X(page_any) \
                    X(page_text) X(page_child) X(page_flex) X(page_col) X(page_gap) X(page_alt) X(page_alt_label) X(page_alt_case) X(page_case)         \
                        X(page_visible) X(theme_lea1) X(theme_lea2) X(theme_lea3)    \
                        X(theme_table) X(theme_size) X(theme_once) X(theme_names) X(theme_colors) X(theme_json) X(theme_json_size)   \
                            X(theme_skip) X(theme_current) X(theme_set) X(theme_refresh) X(theme_id_off) X(theme_mix_off)            \
                                X(theme_call) X(theme_rail) X(glass_set) X(glass_kind) X(glass_hwnd) X(btn_new) X(btn_any) X(div_new) X(div_push) \
                                    X(act_session) X(act_client) X(act_id) X(act_second) X(act_lock) X(act_unlock) X(act_state) X(act_read) X(act_key) X(act_set) \
                                    X(page_mods) X(page_mods_label) X(page_mods_case) X(page_mods_load) X(page_load) X(page_mods_section) X(page_menu_lea) \
                                    X(row_append) X(row_child) X(node_new) X(node_component) X(node_push)

    inline std::string to_text(const Offsets &o)
    {
        std::string s = "betterphoenix 8\n";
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
        if (s.rfind("betterphoenix 8\n", 0) != 0 || s.size() < 4 || s.compare(s.size() - 4, 4, "end\n"))
            return false;
        std::map<std::string, uint32_t> v;
        o.icons.clear();
        for (size_t p = 15; p < s.size();)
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
