// What belongs to the signed in account: the "Share my activity" setting, and buttons next to the microphone one.
#pragma once
#include "../common/patch.hpp"
#include <string>

constexpr size_t kMaxAccountButtons = 8;

// Mod thread. Needs theme_init to have worked: it is what gives us gpui's App.
void account_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave);

// ---- activity, Discord's interface thread only, between two messages
bool activity_known(); // false: this version of Discord has no known activity setting. Any thread
int activity_read();   // 1 shared, 0 hidden, -1 cannot tell right now
bool activity_write(bool shared); // false: not possible right now, try again later

// ---- buttons. Any thread, one at a time; the row must be drawn again to show a change
bool account_has_buttons();
// ids always have their highest bit set, unlike those of ui.hpp. 0: no room left
uint32_t account_add(const std::string &label, uint16_t icon, bool danger);
bool account_update(uint32_t button, const std::string &label, uint16_t icon, bool danger);
void account_remove(uint32_t button);
void account_on_click(void (*sink)(uint32_t button)); // called on the interface thread: must be quick
uint64_t account_hook(); // 0 when there are no such buttons
