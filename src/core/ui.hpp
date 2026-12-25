// Les boutons de la barre des serveurs. ui_* s'appelle depuis le thread des mods ; le reste tourne chez Discord.
#pragma once
#include "../common/patch.hpp"

constexpr int kMaxButtons = 32;

// appele quand un bouton est clique, sur le thread d'interface de Discord : ne jamais bloquer
using ClickSink = void (*)(uint32_t button);

void ui_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave, ClickSink sink);
bp::Hooks ui_hooks();
// renvoie un identifiant (jamais 0), ou 0 s'il n'y a plus de place
uint32_t ui_add(const char *label, size_t len, uint16_t icon);
bool ui_update(uint32_t button, const char *label, size_t len, uint16_t icon);
void ui_remove(uint32_t button);
