// A div of Discord and its styles, for what we draw ourselves. Interface thread only.
#pragma once
#include "../common/locate.hpp"
#include "element.hpp"
#include <algorithm>
#include <cstring>

// 0xRRGGBBAA, like Discord's own table of colours
constexpr uint32_t rgba(uint32_t rgb, double alpha = 1) { return rgb << 8 | (uint32_t)(alpha * 255 + 0.5); }

// Colour of a text: one of the theme, or any other
struct Ink
{
    uint32_t kind = 0, value = 0;
};
constexpr Ink kInkStrong{1, 0}, kInkMuted{3, 0};
constexpr Ink ink(uint32_t color) { return {10, color}; }

struct Box
{
    static inline bp::Offsets o;
    static inline uint64_t base = 0;
    template <class F> static F fn(uint32_t rva) { return (F)(base + rva); }

    Div div;
    Box() { fn<NewDivFn>(o.div_new)(&div, (const void *)(base + o.page_loc)); }
    // Discord's own styles: each one takes the div and gives it back
    Box &style(uint32_t rva)
    {
        Div t;
        fn<StyleFn>(rva)(&t, &div);
        return div = t, *this;
    }
    Box &style(uint32_t rva, float pixels)
    {
        Div t;
        fn<GapFn>(rva)(&t, &div, pixels);
        return div = t, *this;
    }
    Box &row(float gap) { return style(o.page_flex).style(o.page_gap, gap); }
    Box &column(float gap) { return style(o.page_flex).style(o.page_col).style(o.page_gap, gap); }
    Box &child(Div *d)
    {
        Element e;
        fn<AnyFn>(o.page_any)(&e, d);
        return child(&e);
    }
    Box &child(Element *e) { return fn<PushFn>(o.div_push)(&div, e), *this; }
    Box &child(Box &b) { return child(&b.div); }

    // Fields of the style, written directly
    uint8_t *field(uint32_t at) { return fn<uint8_t *(*)(Div *)>(o.div_style)(&div) + at; }
    // kind: 0 for pixels, 2 for a part of the parent, and 1 for a number alone
    Box &set(uint32_t at, uint32_t kind, float value)
    {
        uint8_t *p = field(at);
        memcpy(p, &kind, 4), memcpy(p + 4, &value, 4);
        return *this;
    }
    Box &wide() { return set(o.st_size, 2, 1); }
    Box &fill_rest() { return set(o.st_grow, 1, 1).set(o.st_shrink, 1, 1).set(o.st_basis, 2, 0).set(o.st_least, 0, 0); }
    Box &middle() { return *field(o.st_align) = 4, *this; } // centered across its direction
    Box &size(float w, float h) { return set(o.st_size, 0, w).set(o.st_size + 8, 0, h).set(o.st_shrink, 1, 0); }
    Box &pad(float top, float right, float bottom, float left)
    {
        return set(o.st_padding, 0, top).set(o.st_padding + 8, 0, right).set(o.st_padding + 16, 0, bottom).set(o.st_padding + 24, 0, left);
    }

    // The rest needs o.st_background
    static void color(uint8_t *out, uint32_t c) // hue, saturation, lightness, opacity, all from 0 to 1
    {
        const float r = (c >> 24) / 255.f, g = (c >> 16 & 255) / 255.f, b = (c >> 8 & 255) / 255.f;
        const float hi = std::max({r, g, b}), lo = std::min({r, g, b}), d = hi - lo;
        float v[4] = {0, 0, (hi + lo) / 2, (c & 255) / 255.f};
        if (d > 0)
        {
            v[0] = (hi == r ? (g - b) / d + (g < b ? 6 : 0) : hi == g ? 2 + (b - r) / d : 4 + (r - g) / d) / 6;
            v[1] = d / (1 - (v[2] > 0.5f ? 2 * v[2] - 1 : 1 - 2 * v[2]));
        }
        memcpy(out, v, sizeof v);
    }
    // { kind, colour space, plain colour, angle, two of { colour, position }, unused }: 0x48 bytes
    Box &paint(uint32_t c)
    {
        uint8_t *p = field(o.st_background);
        memset(p, 0, 0x48);
        color(p + 8, c);
        return *this;
    }
    Box &paint(float angle, uint32_t from, uint32_t to) // same angles as CSS
    {
        uint8_t *p = field(o.st_background);
        const uint32_t kind = 1;
        const float end = 1;
        memset(p, 0, 0x48);
        memcpy(p, &kind, 4), memcpy(p + 0x18, &angle, 4);
        color(p + 0x1c, from), color(p + 0x30, to);
        memcpy(p + 0x40, &end, 4);
        return *this;
    }
    Box &border(float pixels, uint32_t c)
    {
        for (int i = 0; i < 4; i++)
            set(o.st_border + 8 * i, 0, pixels);
        uint8_t *p = field(o.st_border_color);
        const uint32_t some = 1;
        memcpy(p, &some, 4);
        color(p + 4, c);
        return *this;
    }
    Box &round(float pixels)
    {
        for (int i = 0; i < 4; i++)
            set(o.st_radius + 8 * i, 0, pixels);
        return *this;
    }

    // cut: one line, that ends with "..." when it is too long
    Box &text(uint16_t style, SharedString s, bool cut = true, Ink color = {})
    {
        Text whole, line;
        Div t;
        fn<TextFn>(o.page_text)(&whole, style, &s, (const void *)(base + o.page_loc));
        if (color.kind)
            memcpy(whole.bytes + Text::kInk, &color, sizeof color);
        if (cut && o.text_cut)
            fn<void *(*)(Text *, Text *)>(o.text_cut)(&line, &whole);
        else
            line = whole;
        fn<ChildFn>(o.page_child)(&t, &div, &line);
        return div = t, *this;
    }
};
