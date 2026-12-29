// Discord's own interface elements, as page.cpp and account.cpp build them.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

struct SharedString // smol_str: tag 0x18 means &'static str, so Discord copies it freely and never frees it
{
    uint8_t tag;
    const char *text;
    size_t len;
};

// Sizes are read from the machine code and checked by the locator. All of these take ownership of their input
// (a Rust move): each value is used exactly once.
struct alignas(16) Div
{
    uint8_t bytes[0x88];
};
struct alignas(16) Text
{
    static constexpr size_t kInk = 0x2d8; // u32: which colour of the theme, or 10 for the one that follows
    uint8_t bytes[0x328];
};
struct alignas(16) Element // AnyElement
{
    uint8_t bytes[0x20];
};
struct alignas(16) RawButton
{
    static constexpr size_t kClick = 0x2e8, kClickTable = 0x2f0, kSize = 0x350, kLook = 0x357;
    static constexpr size_t kIcon = 0x33a, kIconOnly = 0x33c;       // u16, and a boolean
    static constexpr uint8_t kLookDangerSoft = 3, kLookIcon = 8; // red on a faint background, no background
    uint8_t bytes[0x360];
};
struct ElementId
{
    uint64_t kind; // 2: a name
    SharedString name;
    uint64_t unused;
};
static_assert(sizeof(ElementId) == 0x28 && sizeof(SharedString) == 0x18);
using NewDivFn = void *(*)(Div *out, const void *location);
using NewButtonFn = void *(*)(RawButton *out, const ElementId *id, const SharedString *label);
using ButtonAnyFn = void *(*)(Element *out, RawButton *in);
using PushFn = void (*)(Div *parent, Element *child);
using StyleFn = void *(*)(Div *out, Div *in);
using GapFn = void *(*)(Div *out, Div *in, float pixels);
using TextFn = void *(*)(Text *out, uint16_t style, SharedString *text, const void *location);
using ChildFn = void *(*)(Div *out, Div *in, Text *child);
using AnyFn = void *(*)(void *out, Div *in);

// Discord keeps a pointer to a text for as long as it wants: each one is kept forever, once. Interface thread only.
SharedString keep_text(const std::string &text); // in details.cpp

// A Rust str must be valid UTF-8, and names come from mods: drop anything else, control characters included.
inline std::string clean_text(const std::string &s)
{
    std::string r;
    for (size_t i = 0; i < s.size() && r.size() < 300;)
    {
        const uint8_t b = (uint8_t)s[i];
        const size_t n = b < 0x80 ? 1 : b >= 0xc2 && b < 0xe0 ? 2 : b >= 0xe0 && b < 0xf0 ? 3 : b >= 0xf0 && b < 0xf5 ? 4 : 0;
        bool ok = n && n <= s.size() - i;
        uint32_t c = n > 1 ? b & (0x7f >> n) : b;
        for (size_t k = 1; ok && k < n; k++)
        {
            ok = ((uint8_t)s[i + k] & 0xc0) == 0x80;
            c = c << 6 | ((uint8_t)s[i + k] & 0x3f);
        }
        ok = ok && c >= 0x20 && c != 0x7f && !(n == 3 && c < 0x800) && !(n == 4 && (c < 0x10000 || c > 0x10ffff)) &&
             !(c >= 0xd800 && c < 0xe000);
        if (ok)
            r.append(s, i, n);
        i += ok ? n : 1;
    }
    return r;
}
