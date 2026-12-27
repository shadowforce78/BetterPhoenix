// The "BetterPhoenix" and "Themes" tabs in Discord's user settings.
// page_init and page_set are called from the mod thread; the content is drawn on Discord's interface thread.
#pragma once
#include "../common/patch.hpp"
#include <string>
#include <vector>

struct PageLine
{
    uint16_t style; // bp::kText...
    std::string text;
};

// false when this version of Discord has no known settings code: nothing is patched there
bool page_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave);
enum { kTabMain, kTabThemes, kTabCount };
bool page_has_themes(); // false: this version of Discord only has room for the main tab
void page_set(int tab, const std::vector<PageLine> &lines);
uint64_t page_hook(); // 0 when there is no tab
