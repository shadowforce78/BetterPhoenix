// Les 6 modifications faites dans Discord, calculees a partir des adresses trouvees par locate.hpp.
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
        uint8_t expect[10], bytes[10];
    };

    // Donnees relues par le code de Discord a chaque rendu. Doit etre a moins de 2 Go de l'exe, comme les relais.
    struct Cave
    {
        uint64_t table;  // table de fin de barre en cours, terminee par une entree nulle
        uint64_t vtable; // vtable du clic pour la tuile en cours de dessin
    };

    struct Hooks
    {
        uint64_t row, text, draw; // fonctions du coeur
    };

    constexpr int kPatches = 6;
    constexpr size_t kStubBytes = 128;

    // base : adresse de l'exe ; cave / stubs : adresses des deux zones ; stub : contenu a ecrire dans la zone des relais
    inline void make_patches(const Offsets &o, uint64_t base, uint64_t cave, uint64_t stubs, const Hooks &h, uint8_t *stub,
                             Patch *p)
    {
        memset(stub, 0xcc, kStubBytes);
        auto put32 = [](uint8_t *d, uint64_t from_end, uint64_t to)
        {
            int32_t v = (int32_t)(int64_t)(to - from_end);
            memcpy(d, &v, 4);
        };
        // relais : jmp [rip+0] ; adresse
        const uint64_t target[3] = {h.row, h.text, h.draw};
        for (int i = 0; i < 3; i++)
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
    }
} // namespace bp
