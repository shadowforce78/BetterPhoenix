// Reads BetterDiscord-style theme files. Portable, no Discord and no Windows here: see tests/css_test.cpp.
//
// Phoenix has no web page, so a CSS file cannot be applied as such. What carries over is its custom properties:
// Discord's colours have the same names in Phoenix ("text-default") and on the web ("--text-default").
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// Discord's built-in themes, in the order of its own table
enum { kDark, kLight, kMidnight, kDarker, kThemeCount };

class Css
{
public:
    std::string name, author, version; // from the comment at the top of the file
    int imports = 0;                   // @import lines, which are not followed

    explicit Css(std::string_view text);

    struct Result
    {
        int direct = 0; // colours the file sets by their Discord name
        int mapped = 0; // colours deduced from older or theme-specific names, such as --main-color
    };
    // names: Discord's colours, sorted; original: their values (0xRRGGBBAA); out: receives the colours the file changes
    // glass: a picture is drawn behind the window, so its large backgrounds may be translucent
    Result apply(int theme, const std::vector<std::string_view> &names, const uint32_t *original, uint32_t *out, bool glass = false) const;
    // content of url() in --background-image, empty without one
    std::string picture() const;

private:
    struct Value
    {
        std::array<int, 6> rank{}; // cascade: the highest wins
        std::string text;
    };
    std::map<std::string, Value, std::less<>> vars_[kThemeCount];

    void block(std::string_view s, int depth, int &order);
    void declare(std::string_view selector, std::string_view body, int &order);
};

// Makes the large backgrounds translucent when the theme left them all opaque: its picture would never be seen
void css_veil(const std::vector<std::string_view> &names, uint32_t *colors);
// "#rgb", "rgb()", "hsl(from ...)", "color-mix()", a colour name... without var(). false if it is not a colour.
bool css_color(std::string_view s, uint32_t &rgba);
