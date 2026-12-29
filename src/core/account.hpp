// What belongs to the signed in account: the "Share my activity" setting, unread servers, the small buttons of mods, and their lines of text.
#pragma once
#include "../common/patch.hpp"
#include "host.hpp"
#include <string>

constexpr size_t kMaxAccountButtons = 8, kMaxTopButtons = 4;

// Mod thread. Needs theme_init to have worked: it is what gives us gpui's App.
void account_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave);

// ---- activity, Discord's interface thread only, between two messages
bool activity_known(); // false: this version of Discord has no known activity setting. Any thread
int activity_read();   // 1 shared, 0 hidden, -1 cannot tell right now
bool activity_write(bool shared); // false: not possible right now, try again later

// ---- unread servers, Discord's interface thread only, between two messages
bool servers_known(); // false: this version of Discord has no known way to do it. Any thread
int servers_read();   // marks every server as read, like Discord's own menu: how many things were unread. -1: try again later

// ---- buttons. Any thread, one at a time; the row must be drawn again to show a change
// Two places: next to the microphone, and small ones above the server list (top).
bool account_has_buttons();
bool top_has_buttons();
// ids always have their highest bit set, unlike those of ui.hpp. 0: no room left
uint32_t account_add(const std::string &label, uint16_t icon, bool danger, bool top = false);
bool account_update(uint32_t button, const std::string &label, uint16_t icon, bool danger);
void account_remove(uint32_t button);
void account_on_click(void (*sink)(uint32_t button)); // called on the interface thread: must be quick
uint64_t account_hook(); // 0 when there are no such buttons
uint64_t top_hook();     // same

// ---- panels: a line of text with buttons, above the microphone. Same rules. See Platform::set_panel for the arguments
bool panels_known();
uint32_t panel_set(uint32_t id, const Panel *panel);
uint64_t panel_hook(); // 0 when there are none
