// Discord checks the length of a text when Enter is pressed, and opens a window when it is too long. We replace that window: we
// put the first piece in the text box and call what Enter does, then the next piece, and so on. Discord does all the rest, with
// its own checks. What we do not send stays in the box, where it can be seen.
//
// A long text that is pasted would become a file, message.txt, before that: we let it go to the box instead.
#include "split.hpp"
#include <algorithm>
#include <atomic>
#include <cstring>

namespace
{
using std::string;
using std::string_view;

// ---- where to cut

size_t units(string_view s) // of UTF-16: what Discord counts
{
    size_t n = 0;
    for (unsigned char c : s)
        n += (c & 0xc0) != 0x80 ? 1 + (c >= 0xf0) : 0;
    return n;
}
size_t prefix(string_view s, size_t limit) // bytes of the longest start that has limit units at most
{
    size_t n = 0;
    for (size_t i = 0; i < s.size(); i++)
        if (const unsigned char c = s[i]; (c & 0xc0) != 0x80 && (n += 1 + (c >= 0xf0)) > limit)
            return i;
    return s.size();
}
bool blank(char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r'; }
string_view trim(string_view s) // empty lines at the start, but not the spaces of the first line that is not ; everything blank at the end
{
    while (!s.empty() && blank(s.back()))
        s.remove_suffix(1);
    for (size_t i = 0; i < s.size() && blank(s[i]); i++)
        if (s[i] == '\n')
            s.remove_prefix(i + 1), i = (size_t)-1;
    return s;
}
bool command(string_view s) // "/" and a name: letters of any language, digits, - and _. Not "// comment", "/* comment", "/usr/bin"
{
    if (!s.starts_with('/'))
        return false;
    const string_view name = s.substr(1, s.find_first_of(" \n\t\r") - 1);
    for (unsigned char c : name)
        if (c < 0x80 && !(c >= '0' && c <= '9') && !((c | 32) >= 'a' && (c | 32) <= 'z') && c != '-' && c != '_')
            return false;
    return !name.empty();
}
bool risky(string_view s) // Discord would not send it as it is: "/command", "s/old/new", "+:reaction:"
{
    while (!s.empty() && blank(s[0]))
        s.remove_prefix(1);
    return command(s) || s.starts_with("s/") || s.starts_with("+:");
}
bool inside(string_view s, size_t at) // of <@mention>, <:emoji:1>, ``` or of a character made of several ones
{
    if (at >= s.size())
        return false;
    if (s[at] == '`' && s[at - 1] == '`')
        return true;
    if (const size_t open = s.rfind('<', at - 1); open != s.npos && at - open < 100)
        if (const size_t end = s.find_first_of("> \n", open); end != s.npos && s[end] == '>' && end >= at)
            return true;
    static constexpr string_view joiner = "\u200d", after[] = {joiner, "\ufe0f", "\u20e3", "\U0001f3fb", "\U0001f3fc", "\U0001f3fd", "\U0001f3fe", "\U0001f3ff"};
    if (s.substr(0, at).ends_with(joiner) || (s[at] == '\xcc' || (s[at] == '\xcd' && (unsigned char)s[at + 1] < 0xb0))) // accents
        return true;
    for (string_view x : after)
        if (s.substr(at).starts_with(x))
            return true;
    return false;
}

struct Fence // the block of code that is open at some place of a text
{
    bool open = false;
    size_t at = 0, body = 0; // where it starts, and what comes after its first line
    string_view language;
};
Fence fence(string_view s, size_t at)
{
    Fence f;
    for (size_t i = s.find("```"); i < at; i = s.find("```", i + 3))
    {
        f.open = !f.open, f.at = i, f.body = i + 3, f.language = {};
        const size_t line = s.find('\n', f.body);
        const string_view name = line == s.npos ? string_view() : s.substr(f.body, line - f.body);
        if (f.open && name.size() <= 20 && name.find_first_of(" `\t") == name.npos && line != s.npos)
            f.language = name, f.body = line + 1;
    }
    return f;
}

bool cut_at(string_view s, size_t at, size_t limit, Cut &out)
{
    if (!at || inside(s, at))
        return false;
    const Fence f = fence(s, at);
    if (f.open)
    {
        if (trim(s.substr(f.body < at ? f.body : at, f.body < at ? at - f.body : 0)).empty()) // nothing in the block yet
            return f.at && !trim(s.substr(0, f.at)).empty() && cut_at(s, f.at, limit, out);
        string_view head = s.substr(0, at), tail = s.substr(at);
        if (tail[0] == '\n')
            tail.remove_prefix(1);
        else if (head.back() == '\n')
            head.remove_suffix(1);
        if (string_view end = trim(tail); end == "```") // only the end of the block would be left
            tail = {};
        out.piece = string(head) + "\n```";
        out.rest = tail.empty() ? string() : tail.starts_with("```") ? string(trim(tail.substr(3))) : "```" + string(f.language) + "\n" + string(tail);
        if (risky(out.rest))
            return false;
    }
    else
    {
        string_view tail = s.substr(at);
        while (tail.starts_with(' ')) // between two words. After the end of a line, the spaces of the next one stay
            tail.remove_prefix(1);
        out.piece = trim(s.substr(0, at)), out.rest = trim(tail);
        if (risky(out.rest))
            return false;
    }
    return !out.piece.empty() && units(out.piece) <= limit && out.rest.size() < s.size();
}

// ---- the text box

struct Refusal // from Discord
{
    uint64_t length, limit;
};
struct Text // a String of Rust. No room of its own: Discord copies it and has nothing to free
{
    uint64_t room;
    const char *data;
    uint64_t size;
};

constexpr size_t kMaxPaste = 40000; // units: beyond that, a file is better than twenty messages

bp::Offsets g_o;
uint64_t g_base;
std::atomic<int> g_count;
// interface thread only
bool g_sending, g_refused;
uint64_t g_channel; // where a text was left in the box, and its end: the next pieces are sent one by one
string g_end;

template <class F>
F fn(uint32_t rva) { return (F)(g_base + rva); }
template <class T>
T load(const void *p, size_t off = 0)
{
    T v;
    memcpy(&v, (const uint8_t *)p + off, sizeof v);
    return v;
}

string box_text(const uint8_t *pane, uint8_t *app)
{
    const uint8_t *box = pane + g_o.split_editor;
    const uint8_t *state = fn<const uint8_t *(*)(void *, uint32_t, uint32_t)>(g_o.split_read)(app + 0x28, load<uint32_t>(box), load<uint32_t>(box, 4));
    if (!state)
        return {};
    return string(load<const char *>(state, g_o.split_text), load<uint64_t>(state, g_o.split_text + 8));
}
void set_box(uint8_t *pane, uint8_t *app, const string &text)
{
    Text t{0, text.data(), text.size()};
    uint8_t *box = pane + g_o.split_editor, done = 0;
    const void *closure[3] = {&t, box, &done};
    fn<void (*)(void *, void *, uint64_t, uint64_t, const void *, uint64_t)>(g_o.split_update)(app, box, g_base + g_o.split_type, 54, closure, g_base + g_o.split_change);
}

// False: nothing was sent, and Discord has not said why
bool send(uint8_t *pane, size_t limit, void **context, void *window, int count)
{
    uint8_t *app = (uint8_t *)context[0];
    const string text = box_text(pane, app);
    const uint64_t channel = load<uint64_t>(pane, 8);
    if (risky(text)) // a command
        return false;
    const bool next = !g_end.empty() && g_channel == channel && text.ends_with(g_end);
    if (next)
        count = 1;
    string rest = text;
    bool sent = false, kept = false;
    for (int tries = 0; count && !rest.empty();)
    {
        const Cut c = split_text(rest, limit);
        if (c.piece.empty())
            break;
        set_box(pane, app, c.piece);
        g_refused = false;
        fn<void (*)(uint8_t *, bool, void *, void **)>(g_o.split_submit)(pane, false, window, context);
        if (g_refused) // mentions and emoji are longer once they are sent
        {
            if (limit = limit * 3 / 4; limit < 200 || ++tries > 8)
                break;
            continue;
        }
        if (!box_text(pane, app).empty()) // slow mode, or a question
        {
            kept = true;
            break;
        }
        rest = c.rest, sent = true, count--;
    }
    if (!rest.empty())
        set_box(pane, app, rest);
    g_channel = channel;
    g_end = (sent || next) && !rest.empty() ? rest.substr(rest.size() - std::min<size_t>(rest.size(), 40)) : string();
    return sent || kept;
}

// Instead of the function that opens "Your message is too long". The last argument comes from our relay.
void hook_refuse(uint8_t *pane, const Refusal *r, void **context, void *window)
{
    if (g_sending)
    {
        g_refused = true;
        return;
    }
    const int count = g_count.load(std::memory_order_relaxed);
    if (count > 0 && r->limit >= 1000 && r->limit <= 100000 && r->length > r->limit && load<uint8_t>(pane) == 1)
    {
        g_sending = true;
        const bool done = send(pane, r->limit, context, window, count);
        g_sending = false;
        if (done)
            return;
    }
    fn<void (*)(uint8_t *, const Refusal *, void **)>(g_o.split_refuse)(pane, r, context);
}

// When a text is pasted, instead of the function that says whether it is too long for the box.
bool hook_paste(const char *text, size_t size)
{
    const bool file = fn<bool (*)(const char *, size_t)>(g_o.split_long)(text, size);
    return file && !(g_count.load(std::memory_order_relaxed) > 0 && units({text, size}) <= kMaxPaste);
}
} // namespace

Cut split_text(string_view text, size_t limit)
{
    Cut out;
    const string_view s = trim(text);
    if (units(s) <= limit)
    {
        out.piece = s;
        return out;
    }
    // first the end of a paragraph, then of a line, of a sentence, of a word. Each one must leave a piece that is not too short
    for (const size_t room : {limit, limit - 4}) // 4: the end of a block of code
    {
        const size_t end = prefix(s, room);
        const auto look = [&](size_t least, auto good)
        {
            for (size_t i = end; i > least; i--)
                if (good(i) && cut_at(s, i, limit, out))
                    return true;
            return false;
        };
        if (look(end * 2 / 3, [&](size_t i) { return s[i] == '\n' && s[i - 1] == '\n'; }) || look(end / 2, [&](size_t i) { return s[i] == '\n'; }) ||
            look(end * 2 / 3, [&](size_t i) { return s[i] == ' ' && strchr(".!?", s[i - 1]); }) || look(end / 4, [&](size_t i) { return blank(s[i]); }) ||
            look(end - end / 8, [&](size_t i) { return (s[i] & 0xc0) != 0x80; }))
            return out;
    }
    return {};
}

uint64_t split_hook(const bp::Offsets &o, uint64_t base)
{
    g_o = o, g_base = base;
    return o.split_call ? (uint64_t)&hook_refuse : 0;
}
uint64_t paste_hook() { return g_o.split_call ? (uint64_t)&hook_paste : 0; }
void split_set(int count) { g_count.store(count, std::memory_order_relaxed); }
