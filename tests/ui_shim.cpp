// Petite DLL de test : expose ui.cpp et patch.hpp a l'emulateur.
#include "../src/core/page.hpp"
#include "../src/core/ui.hpp"
#define X extern "C" __declspec(dllexport)
static bp::Offsets g;
static uint32_t g_clicked;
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
    page_init(g, base, cave);
    bp::Hooks h = ui_hooks();
    h.page = page_hook();
    return bp::make_patches(g, base, (uint64_t)cave, (uint64_t)stubs, h, stubs, p);
}
X uint32_t t_add(const char *l, size_t n, uint16_t i) { return ui_add(l, n, i); }
X int t_update(uint32_t b, const char *l, size_t n, uint16_t i) { return ui_update(b, l, n, i); }
X void t_page() { page_set({{bp::kTextHeading, "BetterPhoenix 1.0"}, {bp::kTextBody, "Été 🐟\n\xff\xed\xa0\x80!"}, {bp::kTextSmall, "a rather long line, longer than an inline string"}}); }
X void t_remove(uint32_t b) { ui_remove(b); }
