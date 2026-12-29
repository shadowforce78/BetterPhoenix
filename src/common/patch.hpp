// Les modifications faites dans Discord, calculees a partir des adresses trouvees par locate.hpp.
// Portable et sans effet : ce fichier dit quoi ecrire, l'appelant l'ecrit.
#pragma once
#include "locate.hpp"
#include <cstddef>
#include <initializer_list>

namespace bp
{
    struct Patch
    {
        uint32_t rva;
        uint8_t len;
        uint8_t mask; // nombre d'octets de debut verifies avant d'ecrire
        uint8_t expect[18], bytes[18];
    };

    // Donnees relues par le code de Discord a chaque rendu. Doit etre a moins de 2 Go de l'exe, comme les relais.
    struct Cave
    {
        uint64_t table;  // table de fin de barre en cours, terminee par une entree nulle
        uint64_t vtable; // vtable du clic pour la tuile en cours de dessin
        // Settings tab: our copies of Discord's tables, filled once before the patches are applied.
        uint64_t sections[kMaxSections * 8];
        uint16_t icons[kMaxPageCount];
        uint8_t pages[kMaxPages]; // pages of the last section, plus ours
        char name[16];
        uint8_t staff[kMaxPages]; // pages of the section that loses one, for the third tab
        char alt_name[16];
        char mods_name[16];
        uint8_t tab; // the page being drawn: 0, 1 for the second tab, 2 for the third
        // Custom themes
        uint64_t themes;          // Discord's theme table, or our copy
        uint64_t app, app_borrow; // gpui's App and the state of its RefCell, saved each time the server list is drawn
        uint64_t view;            // the two 32 bit numbers of the view that draws it: they lead to the account in use
        uint8_t quiet;            // 1: Discord must not tell the others that we are typing
        uint64_t tooltip;         // our copy of the table of the closure that fills the tooltip of a server
    };

    struct Hooks
    {
        uint64_t row, text, draw; // fonctions du coeur
        uint64_t page;            // content of the settings tab, 0 = no tab
        bool themes;              // Cave::themes is ready
        uint64_t account;         // buttons next to the microphone one, 0 = none
        uint64_t top;             // buttons above the server list, 0 = none
        bool tooltip;             // Cave::tooltip is ready
        uint64_t panel;           // lines above the microphone, 0 = none
        uint64_t menu;            // more rows in the menu of a member, 0 = none
        uint64_t room;            // more rows in the menu of a channel, 0 = none
        uint64_t split;           // called when a message is too long, 0 = none
        uint64_t paste;           // called when a text is pasted, to know whether it becomes a file. Goes with split
    };

    constexpr int kMaxPatches = 34; // 6 for the buttons, 7 + 3 + 4 for the settings tabs, 5 for the themes, 1 for the account row, 1 for the top of the server list, 1 for the tooltips, 1 for the lines above the microphone, 1 for the menu of a member, 1 for the menu of a channel, 1 for typing, 2 for long messages
    constexpr char kPageName[] = "BetterPhoenix", kAltName[] = "Themes", kModsName[] = "Mods";
    static_assert(sizeof(Cave) <= 4096 && sizeof kPageName <= sizeof(Cave::name));
    constexpr size_t kStubBytes = 376;

    // returns the number of patches
    // base : adresse de l'exe ; cave / stubs : adresses des deux zones ; stub : contenu a ecrire dans la zone des relais
    inline int make_patches(const Offsets &o, uint64_t base, uint64_t cave, uint64_t stubs, const Hooks &h, uint8_t *stub,
                            Patch *p)
    {
        memset(stub, 0xcc, kStubBytes);
        auto put32 = [](uint8_t *d, uint64_t from_end, uint64_t to)
        {
            int32_t v = (int32_t)(int64_t)(to - from_end);
            memcpy(d, &v, 4);
        };
        // relais : jmp [rip+0] ; adresse
        const std::pair<int, uint64_t> relays[] = {{0, h.row}, {16, h.text}, {32, h.draw}, {48, h.page}, {192, h.account}, {256, h.top}, {272, h.panel}, {288, h.menu}, {360, h.paste}};
        for (auto &[at, target] : relays)
        {
            static const uint8_t jmp[6] = {0xff, 0x25, 0, 0, 0, 0};
            memcpy(stub + at, jmp, 6);
            memcpy(stub + at + 6, &target, 8);
        }
        // fin de boucle : cmp qword [rsi+r13], 0 ; je fin ; jmp suite
        uint8_t *l = stub + 64;
        const uint64_t la = stubs + 64;
        static const uint8_t cmp[5] = {0x4a, 0x83, 0x3c, 0x2e, 0x00};
        memcpy(l, cmp, 5);
        l[5] = 0x0f, l[6] = 0x84;
        put32(l + 7, la + 11, base + o.loop_end);
        l[11] = 0xe9;
        put32(l + 12, la + 16, base + o.loop_cmp + 10);

        // server list: mov rax, [r8] ; mov [app], rax ; mov rax, [rax-8] ; mov [app_borrow], rax ;
        // mov rax, [r8+8] ; mov [view], rax ; jmp to the original.
        // rax is free at a function call, and r8 is a context, whose fields are app and the numbers of the view.
        uint8_t *a = stub + 80;
        const uint64_t aa = stubs + 80;
        static const uint8_t save[21] = {0x49, 0x8b, 0x00, 0x48, 0x89, 0x05, 0, 0, 0, 0, 0x48, 0x8b, 0x40, 0xf8, 0x48, 0x89, 0x05};
        memcpy(a, save, sizeof save);
        put32(a + 6, aa + 10, cave + offsetof(Cave, app));
        put32(a + 17, aa + 21, cave + offsetof(Cave, app_borrow));
        static const uint8_t view[7] = {0x49, 0x8b, 0x40, 0x08, 0x48, 0x89, 0x05};
        memcpy(a + 21, view, sizeof view);
        put32(a + 28, aa + 32, cave + offsetof(Cave, view));
        a[32] = 0xe9;
        put32(a + 33, aa + 37, base + o.theme_rail);

        // menu of a channel: mov r8, [rbp+id] ; mov r9, [rbp+app] ; jmp [rip+0] ; address
        // the function we replace only has two arguments: the others are free
        static const uint8_t frame[20] = {0x4c, 0x8b, 0x85, 0, 0, 0, 0, 0x4c, 0x8b, 0x8d, 0, 0, 0, 0, 0xff, 0x25, 0, 0, 0, 0};
        memcpy(stub + 304, frame, sizeof frame);
        memcpy(stub + 307, &o.room_id, 4);
        memcpy(stub + 314, &o.room_app, 4);
        memcpy(stub + 324, &h.room, 8);

        // message too long: mov r9, [rbp+window] ; jmp [rip+0] ; address. That call only has three arguments
        static const uint8_t window[13] = {0x4c, 0x8b, 0x8d, 0, 0, 0, 0, 0xff, 0x25};
        memcpy(stub + 336, window, sizeof window);
        memcpy(stub + 339, &o.split_window, 4);
        memcpy(stub + 349, &h.split, 8);

        int n = 0;
        auto add = [&](uint32_t rva, std::initializer_list<uint8_t> old, std::initializer_list<uint8_t> neu, uint8_t len,
                       uint64_t to)
        {
            Patch &x = p[n++];
            memset(&x, 0x90, sizeof x);
            x.rva = rva, x.len = len, x.mask = (uint8_t)old.size();
            std::copy(old.begin(), old.end(), x.expect);
            std::copy(neu.begin(), neu.end(), x.bytes);
            put32(x.bytes + neu.size(), base + rva + neu.size() + 4, to);
        };
        // lea reg,[adresse] devient mov reg,[case de la cave] : meme longueur
        add(o.vt_lea, {0x48, 0x8d, 0x3d}, {0x48, 0x8b, 0x3d}, 7, cave + offsetof(Cave, vtable));
        add(o.text_call, {0xe8}, {0xe8}, 5, stubs + 16);
        add(o.draw_call, {0xe8}, {0xe8}, 5, stubs + 32);
        add(o.row_call, {0xe8}, {0xe8}, 5, stubs + 0);
        add(o.loop_lea, {0x48, 0x8d, 0x35}, {0x48, 0x8b, 0x35}, 7, cave + offsetof(Cave, table));
        add(o.loop_cmp, {0x49, 0x83, 0xfd, (uint8_t)(o.table_count * 0x20), 0x0f, 0x84}, {0xe9}, 10, stubs + 64);
        if (h.themes && o.theme_table)
        {
            add(o.theme_lea1, {0x48, 0x8d, 0x0d}, {0x48, 0x8b, 0x0d}, 7, cave + offsetof(Cave, themes));
            add(o.theme_lea2, {0x48, 0x8d, 0x05}, {0x48, 0x8b, 0x05}, 7, cave + offsetof(Cave, themes));
            add(o.theme_lea3, {0x48, 0x8d, 0x15}, {0x48, 0x8b, 0x15}, 7, cave + offsetof(Cave, themes));
            add(o.theme_call, {0xe8}, {0xe8}, 5, stubs + 80);
            // "same theme, nothing to do": jne -> jmp, or a new copy of the table would never be looked at
            Patch &j = p[n++];
            memset(&j, 0x90, sizeof j);
            j.rva = o.theme_skip, j.len = j.mask = 2;
            j.expect[0] = 0x75, j.expect[1] = 0x11;
            j.bytes[0] = 0xeb, j.bytes[1] = 0x11;
        }
        if (h.account && o.row_append)
            add(o.row_append, {0xe8}, {0xe8}, 5, stubs + 192);
        if (h.top && o.rail_call)
            add(o.rail_call, {0xe8}, {0xe8}, 5, stubs + 256);
        if (h.panel && o.panel_call)
            add(o.panel_call, {0xe8}, {0xe8}, 5, stubs + 272);
        if (h.menu && o.menu_call)
            add(o.menu_call, {0xe8}, {0xe8}, 5, stubs + 288);
        if (h.room && o.room_call)
            add(o.room_call, {0xe8}, {0xe8}, 5, stubs + 304);
        if (h.split && o.split_call)
            add(o.split_call, {0xe8}, {0xe8}, 5, stubs + 336), add(o.split_paste, {0xe8}, {0xe8}, 5, stubs + 360);
        if (h.tooltip && o.tip_lea)
            add(o.tip_lea, {0x48, 0x8d, 0x15}, {0x48, 0x8b, 0x15}, 7, cave + offsetof(Cave, tooltip));
        if (o.typing_call)
        {
            // typing: cmp byte [quiet], 0 ; je + ; mov dl, 1 ; xor r9d, r9d ; + jmp to the original.
            // "forced, and no text": Discord forgets its last notice and sends nothing
            static const uint8_t quiet[19] = {0x80, 0x3d, 0, 0, 0, 0, 0, 0x74, 5, 0xb2, 1, 0x45, 0x31, 0xc9, 0xe9};
            uint8_t *t = stub + 224;
            memcpy(t, quiet, sizeof quiet);
            put32(t + 2, stubs + 224 + 7, cave + offsetof(Cave, quiet));
            put32(t + 15, stubs + 224 + 19, base + o.typing_due);
            add(o.typing_call, {0xe8}, {0xe8}, 5, stubs + 224);
        }
        if (!h.page || !o.page_call)
            return n;

        // settings tab: three uses of the section table and the icon table now read our copies
        const uint64_t sections = cave + offsetof(Cave, sections);
        add(o.page_sec_lea1, {0x48, 0x8d, 0x0d}, {0x48, 0x8d, 0x0d}, 7, sections);
        add(o.page_sec_lea2, {0x48, 0x8d, 0x05}, {0x48, 0x8d, 0x05}, 7, sections);
        add(o.page_sec_lea3, {0x4c, 0x8d, 0x25}, {0x4c, 0x8d, 0x25}, 7, sections);
        add(o.page_icon_lea, {0x48, 0x8d, 0x0d}, {0x48, 0x8d, 0x0d}, 7, cave + offsetof(Cave, icons));
        add(o.page_call, {0xe8}, {0xe8}, 5, stubs + 48);
        // label: lea rdx, name ; mov r8d, length ; jmp to the code that returns a plain string
        auto label = [&](uint32_t rva, size_t name, uint32_t len, uint8_t lea = 0x05)
        {
            add(rva, {0x48, 0x8d, lea}, {0x48, 0x8d, 0x15}, 18, cave + name);
            uint8_t *b = p[n - 1].bytes;
            b[7] = 0x41, b[8] = 0xb8;
            memcpy(b + 9, &len, 4);
            b[13] = 0xe9;
            put32(b + 14, base + rva + 18, base + o.page_label_tail);
        };
        label(o.page_label, offsetof(Cave, name), sizeof kPageName - 1);
        // visibility of page 0: xor eax, eax -> mov al, 1
        Patch &v = p[n++];
        memset(&v, 0x90, sizeof v);
        v.rva = o.page_filter, v.len = 3, v.mask = 3;
        v.expect[0] = 0x31, v.expect[1] = 0xc0, v.expect[2] = 0xc3;
        v.bytes[0] = 0xb0, v.bytes[1] = 0x01, v.bytes[2] = 0xc3;
        if (!o.page_alt)
            return n;

        // second tab. Its label, then its visibility:
        //   cmp cl, page ; je yes ; cmp cl, third page ; je yes ; (the instruction we replace) ; jmp back ; yes: mov al, 1 ; ret
        // Without a third tab, the second test repeats the first.
        label(o.page_alt_label, offsetof(Cave, alt_name), sizeof kAltName - 1);
        static const uint8_t visible[28] = {0x80, 0xf9, 0, 0x74, 20, 0x80, 0xf9, 0, 0x74, 15, 0x49, 0xb8, 0, 0, 0, 0, 0, 0, 0, 1, 0xe9, 0, 0, 0, 0, 0xb0, 1, 0xc3};
        uint8_t *s = stub + 128;
        memcpy(s, visible, sizeof visible);
        s[2] = (uint8_t)o.page_alt;
        s[7] = (uint8_t)(o.page_mods ? o.page_mods : o.page_alt);
        put32(s + 21, stubs + 128 + 25, base + o.page_visible + 10);
        add(o.page_visible, {0x49, 0xb8, 0, 0, 0, 0, 0, 0, 0, 1}, {0xe9}, 10, stubs + 128);
        // its content: mov byte [tab], number ; jmp to the content of page 0, where hook_page reads tab
        auto content = [&](uint32_t rva, size_t at, uint8_t number)
        {
            uint8_t *c = stub + at;
            c[0] = 0xc6, c[1] = 0x05, c[6] = number, c[7] = 0xe9;
            put32(c + 2, stubs + at + 7, cave + offsetof(Cave, tab));
            put32(c + 8, stubs + at + 12, base + o.page_case);
            add(rva, {0x48, 0x89, 0xf9, 0xe8}, {0xe9}, 5, stubs + at);
        };
        content(o.page_alt_case, 160, 1);
        if (!o.page_mods)
            return n;

        // third tab: same thing, and opening it does what opening page 0 does. The cog's menu reads our sections too.
        label(o.page_mods_label, offsetof(Cave, mods_name), sizeof kModsName - 1, 0x15);
        content(o.page_mods_case, 208, 2);
        add(o.page_mods_load, {0x48, 0x8d, 0x15}, {0xe9}, 7, base + o.page_load);
        add(o.page_menu_lea, {0x4c, 0x8d, 0x2d}, {0x4c, 0x8d, 0x2d}, 7, sections);
        return n;
    }
} // namespace bp
