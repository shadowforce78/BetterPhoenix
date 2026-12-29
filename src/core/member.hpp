// Permissions in the menu of a right click: what a member may do on a server, and what a channel changes.
// Mods only give the texts. The roles are read and the rows are made here, on the interface thread, and never reach JavaScript.
#pragma once
#include "../common/patch.hpp"
#include "host.hpp"

uint64_t member_hook(const bp::Offsets &o, uint64_t base); // 0: not possible in this version of Discord
uint64_t channel_hook(); // the same for channels, to call after
void member_set(const PermissionsMenu *menu); // copied; null removes it. Does not block. Seen the next time a menu opens
