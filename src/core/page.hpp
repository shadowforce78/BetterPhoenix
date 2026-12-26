// The "BetterPhoenix" tab in Discord's user settings.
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
void page_set(const std::vector<PageLine> &lines);
uint64_t page_hook(); // 0 when there is no tab
