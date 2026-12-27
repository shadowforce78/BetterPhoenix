#include "css.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <optional>
#include <tuple>

// Theme files come from strangers: every loop and every recursion below has a limit.
namespace
{
constexpr int kMaxDepth = 24;           // nested blocks, var(), parentheses
constexpr size_t kMaxValue = 4096;      // one value, once its var() are replaced
constexpr size_t kMaxVars = 20000;      // custom properties per theme
constexpr int kMaxSteps = 4000;         // var() replaced to compute one value
using sv = std::string_view;

bool space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
bool word(char c) { return (low(c) >= 'a' && low(c) <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || (c & 0x80); }
std::string lower(sv s)
{
    std::string r(s);
    for (char &c : r)
        c = low(c);
    return r;
}
sv trim(sv s)
{
    while (!s.empty() && space(s.front()))
        s.remove_prefix(1);
    while (!s.empty() && space(s.back()))
        s.remove_suffix(1);
    return s;
}
// position of the first of these characters outside strings, () and []; s.size() if there is none
size_t find_top(sv s, sv chars, size_t i = 0)
{
    int level = 0;
    for (; i < s.size(); i++)
    {
        const char c = s[i];
        if (!level && chars.find(c) != sv::npos)
            return i;
        if (c == '\\')
            i++;
        else if (c == '"' || c == '\'')
        {
            for (i++; i < s.size() && s[i] != c && s[i] != '\n'; i++)
                if (s[i] == '\\')
                    i++;
        }
        else if (c == '(' || c == '[')
            level++;
        else if ((c == ')' || c == ']') && level)
            level--;
    }
    return s.size();
}
std::vector<sv> split_top(sv s, sv chars)
{
    std::vector<sv> v;
    for (size_t i = 0; i <= s.size() && v.size() < 64;)
    {
        const size_t e = find_top(s, chars, i);
        v.push_back(trim(s.substr(i, e - i)));
        i = e + 1;
    }
    return v;
}
// s[i] is the opening bracket; returns the position of the closing one, or s.size()
size_t closing(sv s, size_t i, char close)
{
    const char open = s[i];
    for (int level = 1;;)
    {
        const char both[3] = {open, close, 0};
        i = find_top(s, close == '}' ? sv("{}") : sv(both, 2), i + 1);
        if (i >= s.size())
            return s.size();
        level += s[i] == open ? 1 : -1;
        if (!level)
            return i;
    }
}

// ---- selectors
// A property counts when it is set on the page itself. The page is seen as html (0) > body (1) > #app-mount (2).
struct Match
{
    int depth, ids, classes, types;
    bool operator<(const Match &o) const
    {
        return std::tie(depth, ids, classes, types) < std::tie(o.depth, o.ids, o.classes, o.types);
    }
};
bool theme_class(sv c, int theme) // the web client gives "theme-dark" to every dark theme
{
    static constexpr const char *kNames[kThemeCount] = {"theme-dark", "theme-light", "theme-midnight", "theme-darker"};
    return c == kNames[theme] || (theme != kLight && c == "theme-dark");
}
std::optional<Match> match(sv list, int theme, int level = 0);

std::optional<Match> match_compound(sv s, int theme, int level)
{
    Match m{0, 0, 0, 0};
    for (size_t i = 0; i < s.size();)
    {
        const char c = s[i];
        size_t e = i + 1;
        if (c == ':' && e < s.size() && s[e] == ':')
            return {};
        while (e < s.size() && word(s[e]))
            e++;
        const sv n = s.substr(c == '.' || c == '#' || c == ':' ? i + 1 : i, e - i - (c == '.' || c == '#' || c == ':'));
        if (c == '.')
        {
            const bool app = n.starts_with("app-mount") || n.starts_with("appMount") || n.starts_with("app_");
            if (!theme_class(n, theme) && !app && n != "visual-refresh" && n != "platform-win" && n != "full-motion")
                return {};
            m.classes++;
            if (app)
                m.depth = 2;
        }
        else if (c == '#')
        {
            if (n != "app-mount")
                return {};
            m.ids++, m.depth = 2;
        }
        else if (c == ':')
        {
            if (e < s.size() && s[e] == '(')
            {
                const size_t end = closing(s, e, ')');
                const auto in = match(s.substr(e + 1, end - e - 1), theme, level + 1);
                if (n == "not" ? in.has_value() : !in || (n != "is" && n != "where" && n != "matches" && n != "-webkit-any"))
                    return {};
                if (n != "where" && n != "not")
                    m.ids += in->ids, m.classes += in->classes, m.types += in->types;
                if (in)
                    m.depth = std::max(m.depth, in->depth);
                e = std::min(end + 1, s.size());
            }
            else if (n == "root")
                m.classes++;
            else
                return {};
        }
        else if (c == '*')
            m.depth = std::max(m.depth, 2);
        else if (word(c))
        {
            const std::string t = lower(n);
            if (t != "html" && t != "body")
                return {};
            m.types++, m.depth = std::max(m.depth, t == "body" ? 1 : 0);
        }
        else
            return {};
        i = e;
    }
    return m;
}
std::optional<Match> match(sv list, int theme, int level)
{
    std::optional<Match> best;
    if (level > kMaxDepth)
        return best;
    for (sv s : split_top(list, ","))
    {
        std::optional<Match> m;
        for (sv part : split_top(s, " \t\r\n\f>"))
        {
            if (part.empty())
                continue;
            const auto p = match_compound(part, theme, level);
            if (!p)
            {
                m.reset();
                break;
            }
            m = m ? Match{std::max(m->depth, p->depth), m->ids + p->ids, m->classes + p->classes, m->types + p->types} : *p;
        }
        if (m && (!best || *best < *m))
            best = m;
    }
    return best;
}

// ---- colours
struct Rgba
{
    double r = 0, g = 0, b = 0, a = 1; // 0 to 1
};
double clamp01(double v) { return v > 0 ? std::min(v, 1.0) : 0; } // also turns NaN into 0
uint32_t pack(const Rgba &c)
{
    auto b = [](double v) { return (uint32_t)std::lround(clamp01(v) * 255); };
    return b(c.r) << 24 | b(c.g) << 16 | b(c.b) << 8 | b(c.a);
}
Rgba unpack(uint32_t c)
{
    return {(c >> 24) / 255.0, (c >> 16 & 255) / 255.0, (c >> 8 & 255) / 255.0, (c & 255) / 255.0};
}
Rgba from_hsl(double h, double s, double l, double a)
{
    h = std::isfinite(h) ? std::fmod(std::fmod(h, 360) + 360, 360) : 0, s = clamp01(s), l = clamp01(l);
    auto f = [&](double n)
    {
        const double k = std::fmod(n + h / 30, 12);
        return l - s * std::min(l, 1 - l) * std::max(-1.0, std::min({k - 3, 9 - k, 1.0}));
    };
    return {f(0), f(8), f(4), a};
}
void to_hsl(const Rgba &c, double &h, double &s, double &l)
{
    const double hi = std::max({c.r, c.g, c.b}), lo = std::min({c.r, c.g, c.b}), d = hi - lo;
    l = (hi + lo) / 2, h = s = 0;
    if (d <= 0)
        return;
    s = d / (1 - std::fabs(2 * l - 1));
    h = hi == c.r ? (c.g - c.b) / d : hi == c.g ? 2 + (c.b - c.r) / d : 4 + (c.r - c.g) / d;
    h = std::fmod(h * 60 + 360, 360);
}
Rgba over(const Rgba &top, const Rgba &under) // under is opaque
{
    auto mix = [&](double t, double u) { return t * top.a + u * (1 - top.a); };
    return {mix(top.r, under.r), mix(top.g, under.g), mix(top.b, under.b), 1};
}

constexpr struct
{
    const char *name;
    uint32_t rgb;
} kNamed[] = {
    {"aqua", 0x00ffff}, {"aquamarine", 0x7fffd4}, {"beige", 0xf5f5dc}, {"black", 0x000000}, {"blue", 0x0000ff},
    {"blueviolet", 0x8a2be2}, {"brown", 0xa52a2a}, {"chocolate", 0xd2691e}, {"coral", 0xff7f50}, {"cornflowerblue", 0x6495ed},
    {"crimson", 0xdc143c}, {"cyan", 0x00ffff}, {"darkblue", 0x00008b}, {"darkcyan", 0x008b8b}, {"darkgray", 0xa9a9a9},
    {"darkgreen", 0x006400}, {"darkgrey", 0xa9a9a9}, {"darkorange", 0xff8c00}, {"darkred", 0x8b0000}, {"darkviolet", 0x9400d3},
    {"deeppink", 0xff1493}, {"deepskyblue", 0x00bfff}, {"dimgray", 0x696969}, {"dimgrey", 0x696969}, {"dodgerblue", 0x1e90ff},
    {"firebrick", 0xb22222}, {"forestgreen", 0x228b22}, {"fuchsia", 0xff00ff}, {"gold", 0xffd700}, {"goldenrod", 0xdaa520},
    {"gray", 0x808080}, {"green", 0x008000}, {"greenyellow", 0xadff2f}, {"grey", 0x808080}, {"hotpink", 0xff69b4},
    {"indianred", 0xcd5c5c}, {"indigo", 0x4b0082}, {"ivory", 0xfffff0}, {"khaki", 0xf0e68c}, {"lavender", 0xe6e6fa},
    {"lightblue", 0xadd8e6}, {"lightgray", 0xd3d3d3}, {"lightgreen", 0x90ee90}, {"lightgrey", 0xd3d3d3}, {"lightpink", 0xffb6c1},
    {"lightskyblue", 0x87cefa}, {"lime", 0x00ff00}, {"limegreen", 0x32cd32}, {"magenta", 0xff00ff}, {"maroon", 0x800000},
    {"mediumpurple", 0x9370db}, {"midnightblue", 0x191970}, {"mintcream", 0xf5fffa}, {"navy", 0x000080}, {"olive", 0x808000},
    {"orange", 0xffa500}, {"orangered", 0xff4500}, {"orchid", 0xda70d6}, {"pink", 0xffc0cb}, {"plum", 0xdda0dd},
    {"purple", 0x800080}, {"rebeccapurple", 0x663399}, {"red", 0xff0000}, {"royalblue", 0x4169e1}, {"salmon", 0xfa8072},
    {"seagreen", 0x2e8b57}, {"silver", 0xc0c0c0}, {"skyblue", 0x87ceeb}, {"slateblue", 0x6a5acd}, {"slategray", 0x708090},
    {"slategrey", 0x708090}, {"springgreen", 0x00ff7f}, {"steelblue", 0x4682b4}, {"tan", 0xd2b48c}, {"teal", 0x008080},
    {"tomato", 0xff6347}, {"turquoise", 0x40e0d0}, {"violet", 0xee82ee}, {"white", 0xffffff}, {"whitesmoke", 0xf5f5f5},
    {"yellow", 0xffff00}, {"yellowgreen", 0x9acd32}};

struct Number
{
    double v = 0;
    bool percent = false;
};
// numbers, + - * /, parentheses, calc(), and the channels of the "from" colour (h, s, l, r, g, b, alpha)
struct Expression
{
    sv s;
    const std::map<std::string, double> &channels;
    size_t i = 0;
    int level = 0;
    bool ok = true;

    Number fail() { return ok = false, Number{}; }
    void skip()
    {
        while (i < s.size() && space(s[i]))
            i++;
    }
    Number atom()
    {
        skip();
        if (i >= s.size() || level > kMaxDepth)
            return fail();
        const size_t from = i;
        if (s[i] == '(' || low(s[i]) == 'c')
        {
            if (s[i] != '(' && lower(s.substr(i, 5)) != "calc(")
                return fail();
            i += s[i] == '(' ? 1 : 5;
            level++;
            const Number n = sum();
            level--;
            skip();
            if (i >= s.size() || s[i++] != ')')
                return fail();
            return n;
        }
        if (low(s[i]) >= 'a' && low(s[i]) <= 'z')
        {
            while (i < s.size() && low(s[i]) >= 'a' && low(s[i]) <= 'z')
                i++;
            const std::string n = lower(s.substr(from, i - from));
            if (n == "none")
                return {};
            const auto it = channels.find(n);
            return it == channels.end() ? fail() : Number{it->second, false};
        }
        if (s[i] == '+' || s[i] == '-')
            i++;
        while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.'))
            i++;
        Number n{strtod(std::string(s.substr(from, i - from)).c_str(), nullptr), false};
        if (i == from || !((s[i - 1] >= '0' && s[i - 1] <= '9') || s[i - 1] == '.'))
            return fail();
        if (i < s.size() && s[i] == '%')
            i++, n.percent = true;
        else if (lower(s.substr(i, 3)) == "deg")
            i += 3;
        else if (lower(s.substr(i, 4)) == "turn")
            i += 4, n.v *= 360;
        return n;
    }
    Number product()
    {
        Number a = atom();
        for (skip(); ok && level && i < s.size() && (s[i] == '*' || s[i] == '/'); skip())
        {
            const char op = s[i++];
            const Number b = atom();
            a.v = op == '*' ? a.v * b.v : a.v / b.v;
            a.percent |= b.percent;
        }
        return a;
    }
    Number sum()
    {
        Number a = product();
        for (skip(); ok && level && i < s.size() && (s[i] == '+' || s[i] == '-'); skip())
        {
            const char op = s[i++];
            const Number b = product();
            a.v += op == '+' ? b.v : -b.v;
            a.percent |= b.percent;
        }
        return a;
    }
};

bool color(sv s, Rgba &out, int level);

// the content of rgb(), rgba(), hsl(), hsla()
bool function_color(sv args, bool hsl, Rgba &out, int level)
{
    std::map<std::string, double> channels;
    args = trim(args);
    if (lower(args.substr(0, 5)) == "from ")
    {
        args = trim(args.substr(5));
        const size_t e = find_top(args, " \t\r\n");
        Rgba c;
        if (!color(args.substr(0, e), c, level + 1))
            return false;
        double h, s, l;
        to_hsl(c, h, s, l);
        channels = {{"alpha", c.a}};
        if (hsl)
            channels.insert({{"h", h}, {"s", s * 100}, {"l", l * 100}});
        else
            channels.insert({{"r", c.r * 255}, {"g", c.g * 255}, {"b", c.b * 255}});
        args = args.substr(e);
    }
    Expression e{args, channels};
    double v[4] = {0, 0, 0, channels.empty() ? 1 : channels["alpha"]};
    for (int k = 0; k < 4; k++)
    {
        e.skip();
        if (e.i >= args.size())
        {
            if (k < 3)
                return false;
            break;
        }
        if (k && (args[e.i] == ',' || (k == 3 && args[e.i] == '/')))
            e.i++;
        const Number n = e.atom();
        if (!e.ok)
            return false;
        v[k] = k == 3 ? (n.percent ? n.v / 100 : n.v) : hsl ? n.v : n.percent ? n.v * 2.55 : n.v;
    }
    e.skip();
    if (e.i < args.size())
        return false;
    out = hsl ? from_hsl(v[0], v[1] / 100, v[2] / 100, v[3]) : Rgba{v[0] / 255, v[1] / 255, v[2] / 255, v[3]};
    return true;
}
// color-mix(in <space>, colour [p%], colour [p%]). Always mixed in sRGB: close enough for a theme.
bool mix_color(sv args, Rgba &out, int level)
{
    const auto part = split_top(args, ",");
    if (part.size() != 3 || lower(part[0].substr(0, 3)) != "in ")
        return false;
    Rgba c[2];
    double p[2] = {-1, -1};
    for (int k = 0; k < 2; k++)
    {
        sv s = part[(size_t)k + 1];
        if (s.ends_with('%'))
        {
            size_t b = s.size() - 1;
            while (b && !space(s[b - 1]))
                b--;
            p[k] = strtod(std::string(s.substr(b)).c_str(), nullptr) / 100;
            s = trim(s.substr(0, b));
        }
        if (!color(s, c[k], level + 1))
            return false;
    }
    if (p[0] < 0)
        p[0] = p[1] < 0 ? 0.5 : 1 - p[1];
    if (p[1] < 0)
        p[1] = 1 - p[0];
    const double total = p[0] + p[1];
    if (!(total > 0) || p[0] < 0 || p[1] < 0)
        return false;
    const double t = p[1] / total, a = c[0].a * (1 - t) + c[1].a * t;
    auto mix = [&](double x, double y) { return a > 0 ? (x * c[0].a * (1 - t) + y * c[1].a * t) / a : 0; };
    out = {mix(c[0].r, c[1].r), mix(c[0].g, c[1].g), mix(c[0].b, c[1].b), a * std::min(total, 1.0)};
    return true;
}
bool color(sv s, Rgba &out, int level)
{
    s = trim(s);
    if (s.empty() || level > kMaxDepth)
        return false;
    if (s[0] == '#')
    {
        uint32_t v = 0;
        for (char c : s.substr(1))
        {
            const int d = c >= '0' && c <= '9' ? c - '0' : low(c) >= 'a' && low(c) <= 'f' ? low(c) - 'a' + 10 : -1;
            if (d < 0 || s.size() > 9)
                return false;
            v = v << 4 | (uint32_t)d;
        }
        if (s.size() == 4)
            v = v << 4 | 15;
        if (s.size() == 4 || s.size() == 5)
            v = (v >> 12 & 15) * 0x11000000 | (v >> 8 & 15) * 0x110000 | (v >> 4 & 15) * 0x1100 | (v & 15) * 0x11;
        else if (s.size() == 7)
            v = v << 8 | 255;
        else if (s.size() != 9)
            return false;
        out = unpack(v);
        return true;
    }
    if (const size_t p = s.find('('); p != sv::npos)
    {
        const std::string f = lower(s.substr(0, p));
        if (closing(s, p, ')') != s.size() - 1)
            return false;
        const sv args = s.substr(p + 1, s.size() - p - 2);
        if (f == "rgb" || f == "rgba" || f == "hsl" || f == "hsla")
            return function_color(args, f[0] == 'h', out, level);
        return f == "color-mix" && mix_color(args, out, level);
    }
    const std::string n = lower(s);
    if (n == "transparent")
        return out = {0, 0, 0, 0}, true;
    for (auto &c : kNamed)
        if (n == c.name)
            return out = unpack(c.rgb << 8 | 255), true;
    // older themes write "--accentcolor: 255, 0, 0" and use it in rgb(var(--accentcolor))
    return s.find(',') != sv::npos && function_color(s, false, out, level);
}

// ---- names that are not Discord's current ones
// "=name" stands for every colour that Discord draws exactly like "name" in this theme: changing the accent colour once
// changes buttons, switches, badges... The last line wins when two of them change the same colour.
struct Alias
{
    const char *var, *targets;
    bool shade = false; // a veil drawn over the original colour, as ClearVision does over its background picture
};
constexpr const char *kAccent = "=background-brand text-brand icon-brand control-brand-foreground control-brand-foreground-new "
                                "tabs-indicator-default";
constexpr const char *kAccentHover = "=control-primary-background-hover =control-primary-background-active "
                                     "button-outline-brand-border-active";
constexpr Alias kAliases[] = {
    // Discord's names before its 2025 redesign, used by most existing themes
    {"background-primary", "=background-base-low =background-base-lower chat-background chat-background-default"},
    {"background-secondary", "=background-base-lowest"},
    {"background-secondary-alt", "panel-bg"},
    {"background-tertiary", "app-frame-background"},
    {"background-floating", "=background-surface-high =background-surface-higher =background-surface-highest"},
    {"background-modifier-hover", "background-mod-subtle interactive-background-hover message-background-hover"},
    {"background-modifier-active", "background-mod-normal interactive-background-active"},
    {"background-modifier-selected", "background-mod-strong interactive-background-selected"},
    {"background-modifier-accent", "border-subtle border-normal app-frame-border"},
    {"background-message-hover", "message-background-hover"},
    {"background-mentioned", "message-mentioned-background-default"},
    {"background-mentioned-hover", "message-mentioned-background-hover"},
    {"text-normal", "text-default input-text-default"},
    {"header-primary", "text-strong mobile-text-heading-primary"},
    {"header-secondary", "text-subtle"},
    {"interactive-normal", "interactive-text-default interactive-icon-default icon-subtle"},
    {"interactive-hover", "interactive-text-hover interactive-icon-hover"},
    {"interactive-active", "interactive-text-active interactive-icon-active"},
    {"text-positive", "text-feedback-positive"},
    {"text-warning", "text-feedback-warning"},
    {"text-danger", "text-feedback-critical"},
    {"brand-experiment", kAccent},
    {"brand-500", kAccent},
    {"brand-experiment-560", kAccentHover},
    {"brand-560", kAccentHover},
    // names that theme authors use
    {"accentcolor", kAccent},
    {"accent-color", kAccent},
    {"accent", kAccent},
    // ClearVision
    {"main-color", kAccent},
    {"main-color", "text-link icon-link mention-foreground"},
    {"hover-color", kAccentHover},
    {"success-color", "=control-connected-background-default text-feedback-positive icon-feedback-positive status-positive"},
    {"warning-color", "text-feedback-warning icon-feedback-warning status-warning"},
    {"danger-color", "=control-critical-primary-background-default status-danger"},
    {"online-color", "icon-status-online text-status-online status-online"},
    {"idle-color", "icon-status-idle text-status-idle"},
    {"dnd-color", "icon-status-dnd text-status-dnd"},
    {"offline-color", "icon-status-offline text-status-offline"},
    {"normal-text", "text-default input-text-default"},
    {"muted-text", "text-muted icon-muted chat-text-muted channel-text-area-placeholder input-placeholder-text-default"},
    {"channel-normal", "channels-default channel-icon"},
    {"channel-selected-bg", "interactive-background-selected"},
    {"background-shading", "=background-base-low =background-base-lower =background-base-lowest app-frame-background chat-background "
                           "chat-background-default panel-bg", true},
    {"popout-shading", "=background-surface-high =background-surface-higher =background-surface-highest", true},
    {"card-shading", "card-background-default embed-background embed-background-alternate", true},
    {"modal-shading", "modal-background modal-footer-background", true},
    {"input-shading", "chat-input-background input-background-default"},
};
// What fills the window, from back to front: only these may let the picture through. The rest (menus, dialogs, cards)
// is drawn over text, so it stays opaque.
constexpr sv kFrame = "app-frame-background";
constexpr sv kPanels[] = {"background-base-low", "background-base-lower", "background-base-lowest", "chat-background",
                          "chat-background-default", "panel-bg"};
bool see_through(sv name) { return name == kFrame || std::find(std::begin(kPanels), std::end(kPanels), name) != std::end(kPanels); }
// the panels lie on the frame: with the full veil on both, the picture would be darkened twice
constexpr double kPanelVeil = 0.5;
} // namespace

void css_veil(const std::vector<sv> &names, uint32_t *colors)
{
    for (size_t k = 0; k < names.size(); k++)
        if (see_through(names[k]) && (colors[k] & 255) != 255)
            return;
    for (size_t k = 0; k < names.size(); k++)
        if (see_through(names[k]))
            colors[k] = (colors[k] & ~255u) | (names[k] == kFrame ? 0x99 : 0x4d);
}

std::string Css::picture() const
{
    for (int t : {kDarker, kDark, kMidnight, kLight})
    {
        const auto &vars = vars_[t];
        auto it = vars.find(sv("background-image"));
        for (int hop = 0; hop < 8 && it != vars.end(); hop++)
        {
            const sv s = trim(it->second.text);
            if (lower(s.substr(0, 4)) == "url(")
            {
                sv u = trim(s.substr(4, closing(s, 3, ')') - 4));
                if (u.size() > 1 && (u[0] == '"' || u[0] == '\'') && u.back() == u[0])
                    u = u.substr(1, u.size() - 2);
                if (!u.empty())
                    return std::string(u);
                break;
            }
            if (!s.starts_with("var(") || s.back() != ')')
                break;
            const sv n = trim(s.substr(4, s.size() - 5));
            it = n.starts_with("--") ? vars.find(n.substr(2)) : vars.end();
        }
    }
    return {};
}

bool css_color(sv s, uint32_t &rgba)
{
    Rgba c;
    if (!color(s, c, 0))
        return false;
    rgba = pack(c);
    return true;
}

Css::Css(sv text)
{
    // "@name ..." lines of the first comment
    if (const size_t a = text.find("/*"), b = text.find("*/"); a != sv::npos && b != sv::npos && a < b)
        for (sv c = text.substr(a, b - a); !c.empty();)
        {
            const size_t e = std::min(c.find('\n'), c.size());
            sv l = c.substr(0, e);
            c.remove_prefix(std::min(e + 1, c.size()));
            while (!l.empty() && (space(l[0]) || l[0] == '*' || l[0] == '/'))
                l.remove_prefix(1);
            for (auto &[key, out] : {std::pair{sv("@name "), &name}, {sv("@author "), &author}, {sv("@version "), &version}})
                if (l.starts_with(key) && out->empty())
                    *out = std::string(trim(l.substr(key.size())).substr(0, 80));
        }
    std::string s; // without comments
    s.reserve(text.size());
    for (size_t i = 0; i < text.size(); i++)
    {
        const char c = text[i];
        if (c == '/' && i + 1 < text.size() && text[i + 1] == '*')
        {
            const size_t e = text.find("*/", i + 2);
            if (e == sv::npos)
                break;
            i = e + 1, s += ' ';
            continue;
        }
        s += c;
        if (c == '"' || c == '\'')
            while (++i < text.size())
            {
                s += text[i];
                if (text[i] == c || text[i] == '\n')
                    break;
                if (text[i] == '\\' && i + 1 < text.size())
                    s += text[++i];
            }
    }
    int order = 0;
    block(s, 0, order);
}

void Css::block(sv s, int depth, int &order)
{
    if (depth > kMaxDepth)
        return;
    for (size_t i = 0; i < s.size();)
    {
        const size_t e = find_top(s, "{;}", i);
        const sv head = trim(s.substr(i, e - i));
        if (e >= s.size() || s[e] != '{')
        {
            imports += lower(head.substr(0, 7)) == "@import";
            i = e + 1;
            continue;
        }
        const size_t end = closing(s, e, '}');
        const sv body = s.substr(e + 1, end - e - 1);
        if (!head.starts_with('@'))
            declare(head, body, order);
        else
        {
            const std::string h = lower(head);
            if (h.starts_with("@supports") || h.starts_with("@layer") || h == "@media screen" || h == "@media all")
                block(body, depth + 1, order);
        }
        i = end + 1;
    }
}

void Css::declare(sv selector, sv body, int &order)
{
    if (body.find("--") == sv::npos)
        return;
    std::optional<Match> m[kThemeCount];
    bool any = false;
    for (int t = 0; t < kThemeCount; t++)
        any |= (m[t] = match(selector, t)).has_value();
    for (size_t i = 0; any && i < body.size();)
    {
        const size_t e = find_top(body, ";{", i);
        if (e < body.size() && body[e] == '{') // nested rule: it is about something else than the page
        {
            i = closing(body, e, '}') + 1;
            continue;
        }
        const sv d = trim(body.substr(i, e - i));
        i = e + 1;
        const size_t colon = d.find(':');
        if (!d.starts_with("--") || colon == sv::npos)
            continue;
        const sv key = trim(d.substr(2, colon - 2));
        sv value = trim(d.substr(colon + 1));
        bool important = false;
        if (const size_t x = value.rfind('!'); x != sv::npos && lower(trim(value.substr(x + 1))) == "important")
            important = true, value = trim(value.substr(0, x));
        if (key.empty() || value.empty() || value.size() > kMaxValue)
            continue;
        order++;
        for (int t = 0; t < kThemeCount; t++)
        {
            if (!m[t] || vars_[t].size() >= kMaxVars)
                continue;
            const std::array<int, 6> rank{m[t]->depth, important, m[t]->ids, m[t]->classes, m[t]->types, order};
            Value &v = vars_[t][std::string(key)];
            if (v.text.empty() || v.rank < rank)
                v = {rank, std::string(value)};
        }
    }
}

Css::Result Css::apply(int theme, const std::vector<sv> &names, const uint32_t *original, uint32_t *out, bool glass) const
{
    const auto &vars = vars_[theme];
    auto index = [&](sv n) -> int
    {
        const auto it = std::lower_bound(names.begin(), names.end(), n);
        return it != names.end() && *it == n ? (int)(it - names.begin()) : -1;
    };
    // replaces every var(--x, fallback); a name the file does not set has Discord's own value
    int steps = 0;
    std::function<bool(sv, std::string &, int)> expand = [&](sv s, std::string &r, int level) -> bool
    {
        if (level > kMaxDepth)
            return false;
        while (!s.empty())
        {
            const size_t p = s.find("var(");
            r += s.substr(0, p);
            if (r.size() > kMaxValue || ++steps > kMaxSteps)
                return false;
            if (p == sv::npos)
                break;
            const size_t e = closing(s, p + 3, ')');
            const sv in = s.substr(p + 4, e - p - 4);
            const size_t c = find_top(in, ",");
            const sv n = trim(in.substr(0, c));
            const size_t before = r.size();
            bool ok = false;
            if (n.starts_with("--"))
            {
                if (const auto it = vars.find(n.substr(2)); it != vars.end())
                    ok = expand(it->second.text, r, level + 1);
                else if (const int k = index(n.substr(2)); k >= 0)
                {
                    char b[12];
                    snprintf(b, sizeof b, "#%08x", original[k]);
                    r += b, ok = true;
                }
            }
            if (!ok)
            {
                r.resize(before);
                if (c >= in.size() || !expand(in.substr(c + 1), r, level + 1))
                    return false;
            }
            s = e < s.size() ? s.substr(e + 1) : sv();
        }
        return true;
    };
    auto evaluate = [&](sv var, Rgba &c)
    {
        const auto it = vars.find(var);
        std::string s;
        steps = 0;
        return it != vars.end() && expand(it->second.text, s, 0) && color(s, c, 0);
    };
    std::vector<uint8_t> how(names.size());
    auto set = [&](size_t k, Rgba c, bool shade, bool keep_alpha)
    {
        const Rgba o = unpack(original[k]);
        if (glass && see_through(names[k]))
            c.a *= shade && names[k] != kFrame ? kPanelVeil : 1;
        // There is nothing behind the other backgrounds: a translucent one is drawn over the colour it replaces.
        else if (shade || (o.a == 1 && c.a < 1 && (names[k].find("background") != sv::npos || names[k].ends_with("-bg"))))
        {
            const double a = o.a;
            c = over(c, o), c.a = a;
        }
        else if (keep_alpha)
            c.a *= o.a;
        out[k] = pack(c);
    };
    for (const Alias &a : kAliases)
    {
        Rgba c;
        if (!evaluate(a.var, c))
            continue;
        for (sv t : split_top(a.targets, " "))
        {
            const bool group = t.starts_with('=');
            const int ref = index(group ? t.substr(1) : t);
            for (size_t k = ref < 0 ? names.size() : group ? 0 : (size_t)ref; k < (group ? names.size() : (size_t)ref + 1); k++)
                if (!group || original[k] >> 8 == original[ref] >> 8)
                    set(k, c, a.shade, group), how[k] = 1;
        }
    }
    for (size_t k = 0; k < names.size(); k++)
        if (Rgba c; evaluate(names[k], c))
            set(k, c, false, false), how[k] = 2;
    return {(int)std::count(how.begin(), how.end(), 2), (int)std::count(how.begin(), how.end(), 1)};
}
