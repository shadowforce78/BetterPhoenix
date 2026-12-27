// What the theme editor changes in a .css file: one block at the end, which wins over the rest. The theme itself is left
// as it is, so any theme can be edited, and removing the block gives the original back. Portable, see tests/css_test.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace bp
{
    struct ThemeEdit // empty: what the theme says
    {
        std::string accent, background, text; // "#rrggbb"
        std::string picture;                  // "none", or a file of the themes folder
        int veil = -1;                        // 0 to 100, over the picture
        bool empty() const { return accent.empty() && background.empty() && text.empty() && picture.empty() && veil < 0; }
    };
    constexpr std::string_view kEditStart = "/* BetterPhoenix editor:", kEditEnd = "/* BetterPhoenix editor end */";
    constexpr int kDefaultVeil = 60;

    inline bool hex_color(std::string_view s) { return s.size() == 7 && s[0] == '#' && s.find_first_not_of("0123456789abcdefABCDEF", 1) == s.npos; }
    inline uint32_t to_rgb(std::string_view s) { return hex_color(s) ? (uint32_t)strtoul(std::string(s.substr(1)).c_str(), nullptr, 16) : 0; }
    inline std::string to_hex(uint32_t rgb)
    {
        char b[8];
        snprintf(b, sizeof b, "#%06x", (unsigned)(rgb & 0xffffff));
        return b;
    }
    inline uint32_t mix_rgb(uint32_t a, uint32_t b, double k) // k = 1 gives b
    {
        uint32_t r = 0;
        for (int s = 0; s < 24; s += 8)
            r |= (uint32_t)((double)(a >> s & 255) * (1 - k) + (double)(b >> s & 255) * k + 0.5) << s;
        return r;
    }
    inline bool is_dark(uint32_t c) { return 0.299 * (c >> 16 & 255) + 0.587 * (c >> 8 & 255) + 0.114 * (c & 255) < 128; }
    // a name that can be written in url("...") and in our comment
    inline bool plain_file(std::string_view s) { return !s.empty() && s.size() < 200 && s[0] != '.' && s.find_first_of("\"'\\/:*?<>|()\r\n") == s.npos; }

    inline std::string without_edit(const std::string &css)
    {
        std::string s = css;
        for (size_t a; (a = s.find(kEditStart)) != s.npos;)
        {
            const size_t e = s.find(kEditEnd, a);
            s.erase(a, e == s.npos ? e : e + kEditEnd.size() - a);
        }
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
            s.pop_back();
        return s.empty() ? s : s + "\n";
    }
    inline ThemeEdit read_edit(const std::string &css)
    {
        ThemeEdit t;
        const size_t a = css.rfind(kEditStart), e = a == css.npos ? a : css.find("*/", a);
        if (e == css.npos)
            return t;
        const std::string s = css.substr(a + kEditStart.size(), e - a - kEditStart.size());
        auto value = [&](const std::string &key) -> std::string
        {
            const size_t p = s.find(" " + key + "=\""), from = p + key.size() + 3, to = p == s.npos ? p : s.find('"', from);
            return to == s.npos ? "" : s.substr(from, to - from);
        };
        auto color = [&](const char *key)
        {
            const std::string v = value(key);
            return hex_color(v) ? v : "";
        };
        t.accent = color("accent"), t.background = color("background"), t.text = color("text");
        if (const std::string p = value("picture"); plain_file(p))
            t.picture = p;
        if (const std::string v = value("veil"); !v.empty() && v.size() < 4 && v.find_first_not_of("0123456789") == v.npos)
            t.veil = std::min(std::stoi(v), 100);
        return t;
    }
    // picture: the theme will show one, its own or the one of `t`. The backgrounds must then be a veil, not a wall.
    inline std::string write_edit(const std::string &css, const ThemeEdit &t, bool picture)
    {
        std::string s = without_edit(css);
        if (t.empty())
            return s;
        auto set = [&](std::initializer_list<const char *> names, const std::string &v)
        {
            for (const char *n : names)
                s += std::string("    --") + n + ": " + v + " !important;\n";
        };
        s += "\n" + std::string(kEditStart);
        for (auto &[key, v] : {std::pair<const char *, std::string>{"accent", t.accent}, {"background", t.background}, {"text", t.text}, {"picture", t.picture},
                               {"veil", t.veil < 0 ? "" : std::to_string(t.veil)}})
            if (!v.empty())
                s += std::string(" ") + key + "=\"" + v + "\"";
        s += " */\n:root {\n";
        if (!t.accent.empty())
            set({"main-color"}, t.accent), set({"hover-color"}, to_hex(mix_rgb(to_rgb(t.accent), 0, 0.18)));
        if (!t.picture.empty())
            set({"background-image"}, t.picture == "none" ? t.picture : "url(\"" + t.picture + "\")");
        const uint32_t bg = to_rgb(t.background);
        const double step = is_dark(bg) ? 1 : 0.3;
        if (!t.background.empty())
        {
            const std::string low = to_hex(bg), lower = to_hex(mix_rgb(bg, 0, 0.12 * step)), lowest = to_hex(mix_rgb(bg, 0, 0.24 * step)),
                              frame = to_hex(mix_rgb(bg, 0, 0.36 * step)), high = to_hex(mix_rgb(bg, 0xffffff, 0.06)), input = to_hex(mix_rgb(bg, 0xffffff, 0.1));
            set({"background-primary"}, low), set({"background-secondary"}, lowest), set({"background-secondary-alt"}, lower), set({"background-tertiary"}, frame);
            // ClearVision's names, and Discord's own: they would win otherwise
            set({"background-floating", "popout-shading", "modal-shading", "card-shading"}, high), set({"input-shading"}, input);
            set({"background-surface-high", "background-surface-higher", "background-surface-highest", "modal-background"}, high);
            if (!picture)
            {
                set({"background-base-low", "chat-background", "chat-background-default", "background-shading"}, low);
                set({"background-base-lower", "panel-bg"}, lower), set({"background-base-lowest"}, lowest), set({"app-frame-background"}, frame);
            }
        }
        if (picture && (!t.background.empty() || t.veil >= 0))
        {
            char b[48];
            snprintf(b, sizeof b, "rgba(%u, %u, %u, %.2f)", bg >> 16 & 255, bg >> 8 & 255, bg & 255, (t.veil < 0 ? kDefaultVeil : t.veil) / 100.0);
            set({"background-shading"}, b);
        }
        if (!t.text.empty() || !t.background.empty()) // a background alone could make Discord's text unreadable
        {
            const uint32_t text = !t.text.empty() ? to_rgb(t.text) : is_dark(bg) ? 0xf2f3f5 : 0x1f2023;
            const uint32_t behind = t.background.empty() ? (is_dark(text) ? 0xffffff : 0) : bg;
            set({"text-normal", "text-default", "normal-text", "header-primary", "text-strong", "interactive-active"}, to_hex(text));
            set({"text-muted", "muted-text", "header-secondary", "text-subtle", "interactive-normal", "channel-normal", "channels-default"},
                to_hex(mix_rgb(text, behind, 0.32)));
        }
        return s + "}\n" + std::string(kEditEnd) + "\n";
    }

    inline std::string clean_name(const std::string &name) // for the @name line
    {
        std::string s;
        for (char c : name)
            s += (uint8_t)c < 0x20 || c == '*' || c == '/' || c == '\\' ? ' ' : c;
        const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
        s = a == s.npos ? "" : s.substr(a, b - a + 1);
        if (s.size() > 60) // not in the middle of a character
            for (s.resize(60); !s.empty() && ((uint8_t)s.back() & 0xc0) == 0x80;)
                s.pop_back();
        return !s.empty() && (uint8_t)s.back() >= 0xc0 ? s.substr(0, s.size() - 1) : s;
    }
    inline std::string theme_title(const std::string &css) // content of the @name line
    {
        const size_t end = css.find("*/"), p = css.find("@name ");
        return css.find("/*") < end && p < end ? clean_name(css.substr(p + 6, std::min(css.find_first_of("\r\n", p), end) - p - 6)) : "";
    }
    inline std::string rename_theme(const std::string &css, const std::string &name)
    {
        const size_t end = css.find("*/"), p = css.find("@name ");
        if (css.find("/*") < end && p < end)
        {
            const size_t e = std::min(css.find_first_of("\r\n", p), end);
            return css.substr(0, p + 6) + name + (e == end ? " " : "") + css.substr(e);
        }
        return "/**\n * @name " + name + "\n */\n" + css;
    }
    inline std::string new_theme(const std::string &name)
    {
        ThemeEdit t;
        t.accent = "#7c5cff", t.background = "#1b1a26";
        return write_edit("/**\n * @name " + name + "\n * @version 1.0\n * Made with the theme editor of BetterPhoenix.\n */\n", t, false);
    }
} // namespace bp
