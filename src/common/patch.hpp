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
    };

    struct Hooks
    {
        uint64_t row, text, draw; // fonctions du coeur
        uint64_t page;            // content of the settings tab, 0 = no tab
    };

    constexpr int kMaxPatches = 13; // 6 for the buttons, 7 for the settings tab
    constexpr char kPageName[] = "BetterPhoenix";
    static_assert(sizeof(Cave) <= 4096 && sizeof kPageName <= sizeof(Cave::name));
    constexpr size_t kStubBytes = 128;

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
        const uint64_t target[4] = {h.row, h.text, h.draw, h.page};
        for (int i = 0; i < 4; i++)
        {
            static const uint8_t jmp[6] = {0xff, 0x25, 0, 0, 0, 0};
            memcpy(stub + 16 * i, jmp, 6);
            memcpy(stub + 16 * i + 6, &target[i], 8);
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
        if (!h.page || !o.page_call)
            return n;

        // settings tab: three uses of the section table and the icon table now read our copies
        const uint64_t sections = cave + offsetof(Cave, sections);
        add(o.page_sec_lea1, {0x48, 0x8d, 0x0d}, {0x48, 0x8d, 0x0d}, 7, sections);
        add(o.page_sec_lea2, {0x48, 0x8d, 0x05}, {0x48, 0x8d, 0x05}, 7, sections);
        add(o.page_sec_lea3, {0x4c, 0x8d, 0x25}, {0x4c, 0x8d, 0x25}, 7, sections);
        add(o.page_icon_lea, {0x48, 0x8d, 0x0d}, {0x48, 0x8d, 0x0d}, 7, cave + offsetof(Cave, icons));
        add(o.page_call, {0xe8}, {0xe8}, 5, stubs + 48);
        // label of page 0: lea rdx, name ; mov r8d, length ; jmp to the code that returns a plain string
        add(o.page_label, {0x48, 0x8d, 0x05}, {0x48, 0x8d, 0x15}, 18, cave + offsetof(Cave, name));
        uint8_t *b = p[n - 1].bytes;
        b[7] = 0x41, b[8] = 0xb8;
        const uint32_t len = sizeof kPageName - 1;
        memcpy(b + 9, &len, 4);
        b[13] = 0xe9;
        put32(b + 14, base + o.page_label + 18, base + o.page_label_tail);
        // visibility of page 0: xor eax, eax -> mov al, 1
        Patch &v = p[n++];
        memset(&v, 0x90, sizeof v);
        v.rva = o.page_filter, v.len = 3, v.mask = 3;
        v.expect[0] = 0x31, v.expect[1] = 0xc0, v.expect[2] = 0xc3;
        v.bytes[0] = 0xb0, v.bytes[1] = 0x01, v.bytes[2] = 0xc3;
        return n;
    }
} // namespace bp
