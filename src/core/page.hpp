// The "BetterPhoenix", "Mods" and "Themes" tabs in Discord's user settings.
// page_init and page_set are called from the mod thread; the content is drawn on Discord's interface thread.
#pragma once
#include "../common/patch.hpp"
#include <optional>
#include <string>
#include <vector>

struct PageButton
{
    std::string label, action, argument; // the last two are given back when the button is clicked
    enum { kPrimary, kSecondary, kDanger, kDangerSoft } look = kSecondary;
};
struct PageCard // colours are 0xRRGGBB
{
    enum Shape { kBanner, kHalf, kRow } shape = kHalf; // top of a tab ; two per line ; a line of its own, with its buttons on the right
    enum State { kNone, kOn, kOff, kWrong } state = kNone;
    std::string title, about, text; // about: small line under the title
    std::string badge;              // one character in the coloured square
    std::string pill;               // state, in one or two words
    bool tile = false;              // coloured square, from one colour to the other
    uint32_t from = 0, to = 0;
    bool preview = false; // what a theme looks like, drawn with its own colours
    uint32_t accent = 0, background = 0, ink = 0;
};
struct PageLine
{
    uint16_t style; // bp::kText..., headings and titles start a new block
    std::string text;
    std::vector<PageButton> buttons; // a row of buttons instead of the text
    std::optional<PageCard> card;    // a card instead of the text, with these buttons. Becomes plain lines where Discord's styles are unknown
};

// false when this version of Discord has no known settings code: nothing is patched there
bool page_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave);
enum { kTabMain, kTabThemes, kTabMods, kTabCount }; // same numbers as Cave::tab
bool page_has_themes(); // false: this version of Discord only has room for the main tab
bool page_has_mods();   // same thing for the third one
void page_set(int tab, const std::vector<PageLine> &lines);
PageCard mod_card(const std::string &id, const std::string &name, std::vector<uint8_t> &taken); // its square: a letter and two colours of its own
bool page_has_cards();   // false: cards become plain lines
bool page_has_buttons(); // false: buttons are left out, the text must be enough
void page_on_click(void (*sink)(const std::string &action, const std::string &argument)); // called on the interface thread: must be quick
uint64_t page_hook(); // 0 when there is no tab
