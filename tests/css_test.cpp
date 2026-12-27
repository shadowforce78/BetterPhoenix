// Theme files: css.cpp, and the inlining of @import by the loader (import.hpp). No Discord needed.
#include "../src/common/import.hpp"
#include "../src/common/theme_edit.hpp"
#include "../src/core/css.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int g_bad;
#define CHECK(x) ((x) ? (void)0 : (void)(printf("css_test.cpp:%d: %s\n", __LINE__, #x), g_bad++))

static uint32_t color(const char *s)
{
    uint32_t c = 0x12345678;
    return css_color(s, c) ? c : 0x12345678;
}
constexpr uint32_t kNone = 0x12345678;

static const std::vector<std::string_view> kNames = {
    "app-frame-background", "background-base-low", "background-base-lower", "background-base-lowest", "background-brand",
    "background-surface-high", "badge", "button-soft", "text-default", "text-link", "text-muted"};
enum { kFrame, kLow, kLower, kLowest, kBrand, kSurface, kBadge, kSoft, kText, kLink, kMuted, kCount };
static const uint32_t kOriginal[kCount] = {0x070709ff, 0x202024ff, 0x1a1a1eff, 0x121214ff, 0x5865f2ff, 0x242429ff,
                                           0x5865f2ff, 0x5865f280, 0xefeff1ff, 0x4d96eeff, 0x96979eff};
struct Applied
{
    uint32_t c[kCount];
    Css::Result r;
};
static Applied apply(std::string_view css, int theme = kDarker, bool glass = false)
{
    Applied a;
    memcpy(a.c, kOriginal, sizeof a.c);
    a.r = Css(css).apply(theme, kNames, kOriginal, a.c, glass);
    return a;
}

static void colors()
{
    CHECK(color("#fff") == 0xffffffff && color("#1234") == 0x11223344 && color("#2780e6") == 0x2780e6ff && color("#2780E680") == 0x2780e680);
    CHECK(color("rgb(1, 2, 3)") == 0x010203ff && color("rgba(1,2,3,.5)") == 0x01020380 && color("rgb(1 2 3 / 50%)") == 0x01020380);
    CHECK(color("rgb(100% 0% 0%)") == 0xff0000ff && color("RGB(300,-5,0)") == 0xff0000ff);
    CHECK(color("hsl(0 100% 50%)") == 0xff0000ff && color("hsla(120deg, 100%, 25%, 1)") == 0x008000ff && color("hsl(-120 100% 50%)") == 0x0000ffff);
    CHECK(color("hsl(235 calc(1 * 86%) calc(60% + 5%))") == color("hsl(235, 86%, 65%)"));
    CHECK(color("hsl(from #2780e6 h s l / alpha)") == 0x2780e6ff && color("hsl(from rgba(255,0,0,.5) h calc(1*s) l/.1)") == 0xff00001a);
    CHECK(color("rgb(from #102030 r g b / 50%)") == 0x10203080);
    CHECK(color("color-mix(in srgb, red, blue)") == 0x800080ff && color("color-mix(in srgb, #000 75%, white)") == 0x404040ff);
    CHECK(color("Tomato") == 0xff6347ff && color("transparent") == 0 && color("255, 0, 10") == 0xff000aff);
    for (const char *s : {"", "#", "#12", "#12345", "#1234567890", "#ggg", "url(x)", "linear-gradient(red, blue)", "rgb(1,2)", "rgb(1,2,3",
                          "rgb(1,2,3,4,5)", "hsl(from nope h s l)", "calc(1)", "rgb(calc(1,2,3)", "10px", "inherit", "rgb(,,)", "rgb(1px 2 3)"})
        CHECK(color(s) == kNone);
    color("rgb(calc(1/0), calc(0/0), 5)"); // no crash, whatever the colour
}

static void cascade()
{
    CHECK(apply(":root{--text-default:#111}").c[kText] == 0x111111ff);
    CHECK(apply("/* :root{--text-default:#111} */").c[kText] == kOriginal[kText]);
    // themes: every dark theme is also .theme-dark
    const char *per = ".theme-dark{--text-default:#010101}.theme-light{--text-default:#020202}.theme-midnight{--text-default:#030303}";
    CHECK(apply(per, kDark).c[kText] == 0x010101ff && apply(per, kLight).c[kText] == 0x020202ff);
    CHECK(apply(per, kMidnight).c[kText] == 0x030303ff && apply(per, kDarker).c[kText] == 0x010101ff);
    CHECK(apply(":is(.theme-darker, .theme-light .theme-darker){--text-default:#111}").c[kText] == 0x111111ff);
    CHECK(apply(".theme-light .theme-dark{--text-default:#111}").c[kText] == kOriginal[kText]);
    CHECK(apply(":root:not(.theme-light){--text-default:#111}").c[kText] == 0x111111ff);
    CHECK(apply(":root:not(.theme-dark){--text-default:#111}").c[kText] == kOriginal[kText]);
    // order, specificity, importance, elements
    CHECK(apply(":root{--text-default:#111}:root{--text-default:#222}").c[kText] == 0x222222ff);
    CHECK(apply("html.theme-dark{--text-default:#111}:root{--text-default:#222}").c[kText] == 0x111111ff);
    CHECK(apply(":root{--text-default:#111 !important}html:root{--text-default:#222}").c[kText] == 0x111111ff);
    CHECK(apply("body{--text-default:#111}html.theme-dark:root{--text-default:#222}").c[kText] == 0x111111ff);
    // somewhere else in the page
    for (const char *s : {".chat_abc", ".theme-dark .chat_abc", "div", "#other", ":root::before", ":root:hover", "html > div", "[data-x]", ".theme-dark + body"})
        CHECK(apply(std::string(s) + "{--text-default:#111}").c[kText] == kOriginal[kText]);
    CHECK(apply(":root{.x{--text-default:#333}--text-default:#111}").c[kText] == 0x111111ff);
    CHECK(apply("@supports (color:red){:root{--text-default:#111}}").c[kText] == 0x111111ff);
    CHECK(apply("@media print{:root{--text-default:#111}}").c[kText] == kOriginal[kText]);
    CHECK(apply("@keyframes x{from{--text-default:#111}}:root{--text-muted:#222}").c[kMuted] == 0x222222ff);
    CHECK(apply(":root{--x:url(\"a;b}/*\");--text-default:#111}").c[kText] == 0x111111ff);
}

static void variables()
{
    CHECK(apply(":root{--a:var(--b);--b:#111;--text-default:var(--a)}").c[kText] == 0x111111ff);
    CHECK(apply(":root{--text-default:var(--none, #222)}").c[kText] == 0x222222ff && apply(":root{--text-default:var(--none,var(--no,#333))}").c[kText] == 0x333333ff);
    CHECK(apply(":root{--text-default:var(--none)}").c[kText] == kOriginal[kText]);
    CHECK(apply(":root{--text-default:var(--text-muted)}").c[kText] == kOriginal[kMuted]); // Discord's own value
    CHECK(apply(":root{--rgb:1, 2, 3;--text-default:rgba(var(--rgb), .5)}").c[kText] == 0x01020380);
    CHECK(apply(":root{--h:0;--text-default:hsl(var(--h) calc(var(--saturation-factor, 1)*100%) 50%)}").c[kText] == 0xff0000ff);
    CHECK(apply(":root{--a:var(--b);--b:var(--a);--text-default:var(--a)}").c[kText] == kOriginal[kText]);
    CHECK(apply(":root{--text-default:var(--text-default)}").c[kText] == kOriginal[kText]);
    // every value doubles the previous one
    std::string bomb = ":root{--v0:#111";
    for (int i = 1; i < 60; i++)
        bomb += ";--v" + std::to_string(i) + ":var(--v" + std::to_string(i - 1) + ") var(--v" + std::to_string(i - 1) + ")";
    CHECK(apply(bomb + ";--text-default:var(--v59)}").c[kText] == kOriginal[kText]);
}

static void mapping()
{
    auto a = apply(":root{--main-color:#010203}");
    CHECK(a.c[kBrand] == 0x010203ff && a.c[kBadge] == 0x010203ff && a.c[kSoft] == 0x01020380 && a.c[kLink] == 0x010203ff && a.c[kText] == kOriginal[kText]);
    CHECK(a.r.direct == 0 && a.r.mapped == 4);
    a = apply(":root{--main-color:#010203;--text-link:#ffffff}"); // Discord's own name wins
    CHECK(a.c[kLink] == 0xffffffff && a.r.direct == 1 && a.r.mapped == 3);
    a = apply(".theme-dark{--background-shading:rgba(0,0,0,.5)}");
    CHECK(a.c[kLow] == 0x101012ff && a.c[kLower] == 0x0d0d0fff && a.c[kSurface] == kOriginal[kSurface]);
    a = apply(":root{--background-primary:#111;--background-secondary:#222;--background-tertiary:#333;--text-normal:#444}");
    CHECK(a.c[kLower] == 0x111111ff && a.c[kLowest] == 0x222222ff && a.c[kFrame] == 0x333333ff && a.c[kText] == 0x444444ff);
    // nothing is drawn behind a background: it stays opaque
    CHECK(apply(":root{--background-base-low:transparent}").c[kLow] == kOriginal[kLow]);
    // unless there is a picture: then only the large surfaces let it through
    CHECK(apply(":root{--background-base-low:transparent}", kDarker, true).c[kLow] == 0);
    CHECK(apply(":root{--background-surface-high:rgba(0,0,0,.5)}", kDarker, true).c[kSurface] == 0x121215ff);
    a = apply(":root{--background-shading:rgba(0,0,0,.5);--popout-shading:rgba(0,0,0,.5)}", kDarker, true);
    CHECK(a.c[kFrame] == 0x00000080 && a.c[kLow] == 0x00000040 && a.c[kLowest] == 0x00000040 && a.c[kSurface] == 0x121215ff);
    auto veil = a;
    css_veil(kNames, veil.c); // already translucent: untouched
    CHECK(!memcmp(veil.c, a.c, sizeof a.c));
    veil = apply("");
    css_veil(kNames, veil.c);
    CHECK(veil.c[kFrame] == 0x07070999 && veil.c[kLow] == 0x2020244d && veil.c[kSurface] == kOriginal[kSurface] && veil.c[kText] == kOriginal[kText]);
    auto picture = [](const char *s) { return Css(s).picture(); };
    CHECK(picture(":root{--background-image:url(https://a.b/c.jpg)}") == "https://a.b/c.jpg" && picture(":root{--background-image: url( \"a b.png\" )}") == "a b.png");
    CHECK(picture(":root{--background-image:var(--x);--x:url('p.jpg')}") == "p.jpg" && picture(":root{--background-image:var(--background-image)}").empty());
    CHECK(picture(":root{--background-image:none}").empty() && picture("").empty() && picture(":root{--background-image:url()}").empty());
}

static void file()
{
    const Css c("/**\r\n * @name My theme\r\n * @author Someone\r\n * @version 1.2\r\n */\r\n@import url(https://a.b/c.css);\r\n@import 'x.css';\r\n:root{--text-default:red}");
    CHECK(c.name == "My theme" && c.author == "Someone" && c.version == "1.2" && c.imports == 2);
    // damaged files: only has to survive
    const std::string whole = "/* @name x */ @import url(a);:is(.theme-dark, :root:not(.a .b)){--a:var(--b,rgb(1 2 3/50%));--text-default:hsl(from var(--a) h calc(1*(s + 2)) l/alpha)!important}"
                              "@supports (a){:root{--main-color:color-mix(in srgb,red 10%,#fff);.x{--y:z}}}";
    for (size_t i = 0; i <= whole.size(); i++)
        apply(whole.substr(0, i)), apply(whole.substr(i));
    static constexpr std::string_view kNoise = "(){}[];:,'\"\\/*-.#@ \xff%";
    srand(1);
    for (int n = 0; n < 4000; n++)
    {
        std::string s = whole;
        for (int k = 0; k < 6; k++)
            s[(size_t)rand() % s.size()] = kNoise[(size_t)rand() % kNoise.size()];
        apply(s);
    }
    for (const char *p : {"(", "{", "[", "calc(", ":is(", ":root{--a:", "@supports{", "\\", "'"})
    {
        std::string s;
        for (int i = 0; i < 20000; i++)
            s += p;
        apply(s), apply(":root{--text-default:rgb(" + s.substr(0, 3000));
    }
}

static void imports()
{
    CHECK(bp::url_join("https://a.b/c/d.css", "e.css") == "https://a.b/c/e.css" && bp::url_join("https://a.b/c/d.css", "/e.css") == "https://a.b/e.css");
    CHECK(bp::url_join("https://a.b/c/d.css", "//x.y/e.css") == "https://x.y/e.css" && bp::url_join("https://a.b", "e.css") == "https://a.b/e.css");
    CHECK(bp::url_join("https://a.b/c.css", "http://x.y/e.css").empty() && bp::url_join("https://a.b/c.css", "file:///e.css").empty() && bp::url_join("", "e.css").empty());
    CHECK(bp::raw_url("https://github.com/u/r/blob/main/a/b.css") == "https://raw.githubusercontent.com/u/r/main/a/b.css");
    CHECK(bp::raw_url("https://a.b/github.com/blob/x.css") == "https://a.b/github.com/blob/x.css");
    CHECK(bp::theme_file_name("https://a.b/My%20Theme.theme.css?x=1#y") == "My-20Theme.theme.css" && bp::theme_file_name("C:\\x\\_a.css") == "a.css");
    CHECK(bp::theme_file_name("https://a.b/c/") == "theme.css" && bp::theme_file_name("https://a.b/..") == "theme.css" && bp::theme_file_name("https://a.b/con") == "theme-con.css");
    std::vector<std::string> asked;
    auto fetch = [&](const std::string &u, std::string &out)
    {
        asked.push_back(u);
        if (u == "https://a.b/loop.css")
            out = "@import 'loop.css';.loop{}";
        else if (u == "https://a.b/one.css")
            out = "@import url(\"sub/two.css\");.one{}";
        else if (u == "https://a.b/sub/two.css")
            out = ".two{}";
        else
            return false;
        return true;
    };
    std::string r = bp::inline_imports("/* @import 'no.css'; */@import url(one.css);\n@import url(https://a.b/404.css);@import url(one.css) print;.me{}", "https://a.b/t.css", fetch);
    CHECK(r.find(".two{}") < r.find(".one{}") && r.find(".one{}") < r.find(".me{}") && asked.size() == 3);
    CHECK(r.find("@import url(https://a.b/404.css);") != r.npos && r.find("@import url(one.css) print;") != r.npos && r.find("no.css") != r.npos);
    asked.clear();
    r = bp::inline_imports("@import 'https://a.b/loop.css';", "", fetch);
    CHECK(asked.size() == 1 && r.find(".loop{}") != r.npos);

    asked.clear();
    auto store = [&](const std::string &u, std::string &name) { asked.push_back(u); name = "p" + std::to_string(asked.size()) + ".jpg"; return u.find("404") == u.npos; };
    const std::string css = ":root{--background-image: url( 'https://a.b/x.jpg' );--c:1}\n.y{--background-image:url(https://a.b/x.jpg)}"
                            ".z{--background-image:url(https://a.b/404.jpg);--background-image-size:url(https://a.b/no.jpg)}";
    r = bp::inline_pictures(css, "", store);
    CHECK(r == ":root{--background-image: url(\"p1.jpg\");--c:1}\n.y{--background-image:url(\"p1.jpg\")}"
               ".z{--background-image:url(https://a.b/404.jpg);--background-image-size:url(https://a.b/no.jpg)}");
    CHECK(asked.size() == 2);
    for (std::string s : {":root{--background-image:url(\"mine.jpg\")}", ":root{--background-image:none}", ":root{--background-image:var(--x)}",
                          ":root{--background-image", ":root{--background-image:url(", ":root{--background-image:url(http://a.b/c.jpg)}", ""})
        CHECK(bp::inline_pictures(s, "", store) == s);
    CHECK(bp::inline_pictures("a{--background-image:url(i/x.png)}", "https://a.b/c/d.css", store) == "a{--background-image:url(\"p3.jpg\")}" && asked.back() == "https://a.b/c/i/x.png");
    CHECK(bp::picture_type("\xff\xd8\xff\xe0") == ".jpg" && bp::picture_type("RIFF1234WEBPVP8 ") == ".webp" && bp::picture_type("<html>").empty() && bp::picture_type("").empty());
}

static void editor()
{
    const std::string base = "/**\n * @name One\n * @version 2\n */\n:root { --main-color: #111111; --background-image: url(\"a.jpg\"); }\n";
    bp::ThemeEdit e;
    e.accent = "#ff8000", e.background = "#202030", e.veil = 40;
    const std::string s = bp::write_edit(base, e, true);
    const bp::ThemeEdit r = bp::read_edit(s);
    CHECK(r.accent == e.accent && r.background == e.background && r.text.empty() && r.picture.empty() && r.veil == 40); // settings read back
    CHECK(bp::without_edit(s) == base && bp::write_edit(s, {}, true) == base); // the original comes back
    CHECK(bp::write_edit(s, r, true) == s); // a second save changes nothing
    CHECK(Css(s).picture() == "a.jpg"); // picture of the theme kept
    e.picture = "none";
    CHECK(Css(bp::write_edit(s, e, false)).picture().empty()); // no picture
    e.picture = "my picture.png";
    CHECK(Css(bp::write_edit(s, e, true)).picture() == "my picture.png"); // other picture
    // what Discord gets: the chosen colours win over the ones of the theme, and a picture stays visible
    const auto wall = ::apply(bp::write_edit(base, e, false)), veil = ::apply(s, kDarker, true);
    CHECK(wall.c[kLow] == 0x202030ff && wall.c[kText] == 0xf2f3f5ff && wall.c[kLink] == 0xff8000ff && wall.c[kLower] != wall.c[kLow]);
    CHECK((veil.c[kLow] & 255) < 255 && veil.c[kLow] >> 8 == 0x202030);
    bp::ThemeEdit light;
    light.background = "#ffffff";
    CHECK(::apply(bp::write_edit(base, light, false)).c[kText] == 0x1f2023ff);
    CHECK(::apply(bp::new_theme("Mine")).c[kLow] == 0x1b1a26ff && ::apply(bp::new_theme("Mine"), kLight).c[kLow] == 0x1b1a26ff);
    const Css c(bp::new_theme("Mine"));
    CHECK(c.name == "Mine" && !bp::read_edit(bp::new_theme("Mine")).empty()); // new theme
    CHECK(bp::theme_title(base) == "One" && Css(bp::rename_theme(s, "Two")).name == "Two" && Css(bp::rename_theme(":root{}", "Two")).name == "Two"); // rename
    CHECK(bp::clean_name("  a */ b\n") == "a    b" && bp::clean_name(std::string(59, 'x') + "\xc3\xa9") == std::string(59, 'x')); // clean names
    CHECK(!bp::plain_file("../x.png") && !bp::plain_file("a\"b") && bp::plain_file("a b.png")); // file names
}

int main(int argc, char **argv)
{
    colors(), cascade(), variables(), mapping(), file(), imports(), editor();
    if (argc > 1) // a real theme file: prints what it changes on the small table above
        if (FILE *f = fopen(argv[1], "rb"))
        {
            std::string s;
            for (int c; (c = fgetc(f)) != EOF;)
                s += (char)c;
            fclose(f);
            const auto a = apply(s);
            for (int i = 0; i < kCount; i++)
                printf("%-26s %08x -> %08x\n", std::string(kNames[(size_t)i]).c_str(), kOriginal[i], a.c[i]);
        }
    puts(g_bad ? "themes: FAILED" : "themes: OK");
    return g_bad != 0;
}
