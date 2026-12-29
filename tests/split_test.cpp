// Where long messages are cut.
#include "../src/core/split.hpp"
#include <cstdio>
#include <random>
#include <vector>

static int failures;
#define CHECK(x) ((x) ? (void)0 : (void)(failures++, printf("FAILED line %d: %s\n", __LINE__, #x)))

static size_t units(std::string_view s)
{
    size_t n = 0;
    for (unsigned char c : s)
        n += (c & 0xc0) != 0x80 ? 1 + (c >= 0xf0) : 0;
    return n;
}
static std::vector<std::string> all(std::string text, size_t limit)
{
    std::vector<std::string> out;
    while (!text.empty() && out.size() < 10000)
    {
        Cut c = split_text(text, limit);
        if (c.piece.empty())
            return out.push_back("STUCK"), out;
        CHECK(units(c.piece) <= limit && c.rest.size() < text.size());
        out.push_back(c.piece), text = c.rest;
    }
    return out;
}
static std::string many(const std::string &s, int n)
{
    std::string r;
    while (n--)
        r += s;
    return r;
}
static std::string solid(const std::vector<std::string> &v) // without what the cuts may change: blanks and the marks of the blocks
{
    std::string r;
    for (auto &s : v)
        for (char c : s)
            if (c != ' ' && c != '\n' && c != '\t' && c != '`')
                r += c;
    return r;
}

int main()
{
    using V = std::vector<std::string>;
    // short enough: one piece
    CHECK(all("hello", 200) == V{"hello"} && split_text("", 200).piece.empty() && split_text(" \n ", 200).piece.empty());
    CHECK(all(many("a", 200), 200) == V{many("a", 200)});
    // paragraphs first, then lines, sentences, words
    const std::string w90 = many("word ", 18), w = w90.substr(0, 89);
    CHECK((all(w + "\n" + w + "\n\n" + w, 200) == V{w + "\n" + w, w}));
    CHECK((all(w + "\n" + w + "\n" + w, 200) == V{w + "\n" + w, w}));
    CHECK((all(w + ". " + w + ". " + w, 200) == V{w + ". " + w + ".", w}));
    for (auto &p : all(many("word ", 500), 200))
        CHECK(p.size() % 5 == 4 && p.starts_with("word") && p.ends_with("word"));
    // the spaces at the start of a line are kept
    CHECK((all(w + "\n" + w + "\n    " + w, 200) == V{w + "\n" + w, "    " + w}));
    // nothing to cut at: in the middle, but never inside a character, a mention or an emoji
    CHECK((all(many("a", 450), 200) == V{many("a", 200), many("a", 200), many("a", 50)}));
    for (auto &p : all(many("\U0001f41f", 450), 200)) // two units each
        CHECK(p.size() % 4 == 0 && units(p) <= 200);
    for (auto &p : all(many("\U0001f468\u200d\U0001f469\u200d\U0001f467", 100), 200))
        CHECK(p.starts_with("\U0001f468") && p.ends_with("\U0001f467"));
    for (auto &p : all(many("<@123456789012345678>", 60), 200))
        CHECK(p.starts_with("<@") && p.ends_with(">"));
    for (auto &p : all(many("e\u0301", 300), 200))
        CHECK(p.starts_with("e") && p.ends_with("\u0301"));
    // blocks of code are closed, and opened again with their language
    {
        const auto v = all("Look:\n```js\n" + many("const salmon = 1;\n", 40) + "```\nThe end", 200);
        CHECK(v.size() > 3 && v[0].starts_with("Look:\n```js\nconst") && v[0].ends_with("1;\n```") && v.back().ends_with("The end"));
        for (size_t i = 1; i + 1 < v.size(); i++)
            CHECK(v[i].starts_with("```js\nconst salmon") && v[i].ends_with("1;\n```"));
    }
    // a block that starts just before the limit goes to the next message, and one that ends there is not opened again
    {
        const auto v = all(many("word ", 37) + "\n```py\nprint(1)\n" + many("print(2)\n", 5) + "```", 200);
        CHECK(v.size() == 2 && v[0].find('`') == std::string::npos && v[1].starts_with("```py\nprint(1)"));
        const auto u = all("```\n" + many("123456789\n", 19) + "\n```", 200);
        CHECK(u.size() == 1 || (u.size() == 2 && u[1] != "```\n```"));
    }
    // what follows never looks like a command
    {
        const auto v = all(many("word ", 39) + "/nick salmon " + many("word ", 30), 200);
        const auto u = all(many("word ", 39) + "s/a/b " + many("word ", 30), 200);
        for (auto &x : {v, u})
            for (auto &p : x)
                CHECK(!p.starts_with("/") && !p.starts_with("s/"));
        // but a comment or a path is not a command
        CHECK((all(w + "\n" + w + "\n// " + w, 200) == V{w + "\n" + w, "// " + w}) && (all(w + "\n" + w + "\n/* " + w, 200) == V{w + "\n" + w, "/* " + w}));
        CHECK((all(w + "\n" + w + "\n/usr/bin " + w, 200) == V{w + "\n" + w, "/usr/bin " + w}));
        for (auto &p : all(w + "\n" + w + "\n  /nick " + w, 200))
            CHECK(!p.starts_with("  /nick") && !p.starts_with("/nick"));
    }
    // anything: it ends, nothing is lost, and every piece is short enough
    std::mt19937 rng(7);
    const char *bits[] = {"a", "word", " ", " ", "\n", "\n\n", "```", "```js\n", "`", "<@123>", "<:fish:12345>", "\U0001f41f", "\u00e9", "e\u0301", "https://example.com/a/b", ". ", "<", ">", "\u4e2d\u6587", "* ", "\t"};
    for (int round = 0; round < 3000; round++)
    {
        std::string text;
        for (int n = 100 + (int)(rng() % 900); n--;)
            if (const std::string bit = bits[rng() % (sizeof bits / sizeof *bits)]; round % 2 || bit.find("```") == bit.npos)
                text += bit;
        const auto v = all(text, 200 + rng() % 300);
        if (v.empty() || v.back() == "STUCK")
        {
            CHECK(v.empty());
            continue;
        }
        // the language of a block comes back with each piece: found may have more, but never less, nor in another order
        const std::string found = solid(v), wanted = solid({text});
        size_t at = 0;
        for (char c : found)
            at += at < wanted.size() && c == wanted[at];
        CHECK(at == wanted.size() && (text.find("```") != text.npos || found == wanted));
    }
    printf(failures ? "%d failures\n" : "split_test: OK\n", failures);
    return failures != 0;
}
