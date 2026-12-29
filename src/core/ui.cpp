// Comment un bouton existe :
//  1. la fin de la barre est construite depuis une table ; la notre a une entree par bouton, de type « Telecharger ».
//     Les 12 octets libres de l'element portent notre numero de case.
//  2. quand Discord dessine cette tuile, on remplace libelle, icone, identifiant et vtable du clic.
//
// Ce que Discord lit (vues, textes, tables) n'est jamais modifie ni libere une fois publie : il peut garder des
// pointeurs dessus. Un changement publie une nouvelle version ; la perte est de quelques dizaines d'octets.
#include "ui.hpp"
#include <atomic>
#include <utility>

namespace
{
struct Message // &'static str de Rust, puis arguments
{
    const char *text;
    size_t len, kind, zero;
};
struct TileProps // zone preparee par la tuile avant l'appel commun
{
    uint8_t label[0x18];
    const char *id;
    size_t id_len;
    const char *id2;
    size_t id2_len;
    uint16_t icon;
};
struct Entry
{
    const char *key;
    uint64_t key_len;
    uint32_t type, slot, gen, zero;
};
struct View
{
    const char *label;
    size_t len;
    uint16_t icon;
    uint32_t gen;
    char id[16]; // 13 caracteres : Discord compare et copie cette longueur en dur
};

bp::Offsets g_o;
uint64_t g_base;
bp::Cave *g_cave;
ClickSink g_sink;
const Entry *g_original;
std::atomic<const View *> g_view[kMaxButtons];  // boutons existants
std::atomic<const View *> g_shown[kMaxButtons]; // derniere version, gardee apres suppression jusqu'au prochain rendu
std::atomic<uint32_t> g_clickable[kMaxButtons]; // identifiant du bouton affiche dans cette case
uint32_t g_gen, g_serial;
void *g_vtable[kMaxButtons][6];

// thread d'interface uniquement
const View *g_current;

uint32_t make_id(int slot, uint32_t gen) { return gen * kMaxButtons + (uint32_t)slot + 1; }

template <int N> void click(void *, void *, void *, void *)
{
    if (uint32_t b = g_clickable[N].load(std::memory_order_acquire))
        g_sink(b);
}
template <int... N> void fill_vtables(void *const *orig, std::integer_sequence<int, N...>)
{
    ((memcpy(g_vtable[N], orig, sizeof g_vtable[N]), g_vtable[N][4] = g_vtable[N][5] = (void *)&click<N>), ...);
}

void store(uint64_t &where, const void *v)
{
    std::atomic_ref<uint64_t>(where).store((uint64_t)(uintptr_t)v, std::memory_order_release);
}

void publish_table()
{
    int n = (int)g_o.table_count;
    for (auto &v : g_view)
        n += v.load(std::memory_order_relaxed) != nullptr;
    Entry *t = (Entry *)calloc((size_t)n + 1, sizeof(Entry)), *e = t;
    if (!t)
        return;
    memcpy(e, g_original, g_o.table_count * sizeof(Entry));
    e += g_o.table_count;
    for (int i = 0; i < kMaxButtons; i++)
        if (const View *v = g_view[i].load(std::memory_order_relaxed))
            *e++ = {v->id, 13, g_o.tile_tag, (uint32_t)i + 1, v->gen, 0};
    store(g_cave->table, t);
}
bool publish_view(int slot, const char *label, size_t len, uint16_t icon, uint32_t gen)
{
    View *v = (View *)calloc(1, sizeof(View));
    char *s = (char *)malloc(len + 1);
    if (!v || !s)
        return free(v), free(s), false;
    memcpy(s, label, len);
    s[len] = 0;
    v->label = s, v->len = len, v->icon = icon, v->gen = gen;
    // identifiant neuf a chaque version : Discord garde des etats (survol, traduction) par identifiant
    memcpy(v->id, "bp-", 3);
    uint32_t x = ++g_serial;
    for (int i = 12; i >= 3; i--, x /= 10)
        v->id[i] = (char)('0' + x % 10);
    g_shown[slot].store(v, std::memory_order_release);
    g_view[slot].store(v, std::memory_order_release);
    return true;
}
int slot_of(uint32_t button)
{
    int s = button ? (int)((button - 1) % kMaxButtons) : 0;
    return button && g_clickable[s].load(std::memory_order_relaxed) == button ? s : -1;
}

// ---- appelees par Discord a la place des siennes
using RowFn = void *(*)(void *, uint8_t *, uint64_t, const uint32_t *, void *, void *);
using TextFn = void *(*)(void *, const char *, size_t, uint64_t, Message *);
using DrawFn = void *(*)(void *, void *, const char *, const char *, uint16_t, TileProps *, void *);

void *hook_row(void *out, uint8_t *self, uint64_t index, const uint32_t *type, void *window, void *app)
{
    const uint8_t *items = *(const uint8_t *const *)(self + g_o.items_off);
    uint32_t slot = 0;
    memcpy(&slot, items + index * 16 + 4, 4);
    g_current = slot >= 1 && slot <= kMaxButtons ? g_shown[slot - 1].load(std::memory_order_acquire) : nullptr;
    store(g_cave->vtable, g_current ? (const void *)g_vtable[slot - 1] : (const void *)(g_base + g_o.vtable));
    void *r = ((RowFn)(g_base + g_o.tile_fn))(out, self, index, type, window, app);
    g_current = nullptr;
    return r;
}
void *hook_text(void *out, const char *key, size_t len, uint64_t hash, Message *m)
{
    if (const View *v = g_current)
    {
        // cle et hash inconnus de Discord : il utilise le texte fourni
        key = v->id, len = 13, m->text = v->label, m->len = v->len;
        uint64_t h = 0xcbf29ce484222325ull;
        for (int i = 0; i < 13; i++)
            h = (h ^ (uint8_t)v->id[i]) * 0x100000001b3ull;
        hash = h;
    }
    return ((TextFn)(g_base + g_o.text_fn))(out, key, len, hash, m);
}
void *hook_draw(void *out, void *ctx, const char *id, const char *id2, uint16_t icon, TileProps *p, void *app)
{
    if (const View *v = g_current)
    {
        id = id2 = p->id = p->id2 = v->id;
        icon = p->icon = v->icon;
    }
    return ((DrawFn)(g_base + g_o.draw_fn))(out, ctx, id, id2, icon, p, app);
}
} // namespace

void ui_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave, ClickSink sink)
{
    g_o = o, g_base = base, g_cave = cave, g_sink = sink;
    g_original = (const Entry *)(base + o.table);
    fill_vtables((void *const *)(base + o.vtable), std::make_integer_sequence<int, kMaxButtons>());
    store(cave->vtable, (const void *)(base + o.vtable));
    publish_table();
}
bp::Hooks ui_hooks() { return {(uint64_t)&hook_row, (uint64_t)&hook_text, (uint64_t)&hook_draw, 0, false, 0}; }

uint32_t ui_add(const char *label, size_t len, uint16_t icon)
{
    for (int i = 0; i < kMaxButtons; i++)
        if (!g_view[i].load(std::memory_order_relaxed))
        {
            uint32_t gen = ++g_gen;
            if (!publish_view(i, label, len, icon, gen))
                return 0;
            g_clickable[i].store(make_id(i, gen), std::memory_order_release);
            publish_table();
            return make_id(i, gen);
        }
    return 0;
}
bool ui_update(uint32_t button, const char *label, size_t len, uint16_t icon)
{
    int s = slot_of(button);
    if (s < 0 || !publish_view(s, label, len, icon, g_view[s].load(std::memory_order_relaxed)->gen))
        return false;
    publish_table();
    return true;
}
void ui_remove(uint32_t button)
{
    int s = slot_of(button);
    if (s < 0)
        return;
    g_clickable[s].store(0, std::memory_order_release);
    g_view[s].store(nullptr, std::memory_order_release);
    publish_table();
}
