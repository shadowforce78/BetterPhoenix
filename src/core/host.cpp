#include "host.hpp"
extern "C"
{
#include "../../third_party/quickjs/quickjs.h"
}
#include "prelude.inc" // kPreludeBytes, genere depuis prelude.js
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace
{
constexpr size_t kMemory = 64 << 20, kStack = 256 << 10, kStoreMax = 1 << 20, kFileMax = 8 << 20;
constexpr auto kMaxRun = std::chrono::seconds(2);
constexpr int kMaxTimers = 1000;
constexpr size_t kMaxPanelText = 300;                   // bytes, the rest is cut
constexpr size_t kMaxDetails = 10, kMaxDetailText = 60; // per mod, bytes per line

Platform P;
fs::path g_mods, g_data;
std::mutex g_mutex;
std::condition_variable g_wake;
std::deque<uint32_t> g_clicks;
std::deque<std::pair<std::string, bool>> g_switches; // host_enable
int g_activity = -1; // last value given by host_activity
std::deque<int> g_marked; // host_marked
std::vector<Player> g_players; // last answer of host_players, and how many there were
int g_players_version;
std::string g_marking;    // id of the mod that waits for it, mod thread
Clock::time_point g_marked_at; // last request
bool g_stop;

std::string utf8(const fs::path &p)
{
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}
bool read_file(const fs::path &p, std::string &out, size_t max = kFileMax)
{
    std::error_code ec;
    auto n = fs::file_size(p, ec);
    if (ec || n > max || !fs::is_regular_file(p, ec))
        return false;
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    out = s.str();
    return f.good() || f.eof();
}
bool write_file(const fs::path &p, const std::string &s)
{
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f << s;
        f.flush();
        if (!f.good())
            return false;
    }
    std::error_code ec;
    fs::rename(tmp, p, ec); // remplace d'un coup : jamais de fichier a moitie ecrit
    return !ec;
}
bool valid_id(const std::string &s)
{
    if (s.empty() || s.size() > 40)
        return false;
    for (char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || (c == '_' && &c != &s[0])))
            return false;
    return true;
}
// chemin relatif, sans remontee, et qui reste dans le dossier meme a travers un lien
bool inside(const fs::path &dir, const std::string &rel, fs::path &out)
{
    if (rel.empty() || rel.find('\0') != std::string::npos || rel.find(':') != std::string::npos ||
        rel.find('\\') != std::string::npos)
        return false;
    fs::path r(std::u8string(rel.begin(), rel.end()));
    if (r.is_absolute() || r.has_root_path())
        return false;
    for (const auto &part : r)
        if (part == "..")
            return false;
    std::error_code ec;
    fs::path root = fs::weakly_canonical(dir, ec), full = fs::weakly_canonical(dir / r, ec);
    if (ec)
        return false;
    auto [a, b] = std::mismatch(root.begin(), root.end(), full.begin(), full.end());
    if (a != root.end())
        return false;
    out = full;
    return true;
}

struct Mod
{
    std::string id, name, version, author, description;
    fs::path dir;
    JSRuntime *rt = nullptr;
    JSContext *ctx = nullptr;
    JSValue api = JS_UNDEFINED;
    std::set<uint32_t> buttons, panels;
    bool owns(uint32_t button) const // one of its buttons, or of the buttons of its panels
    {
        auto it = panels.lower_bound(button); // the first panel that is not before it: its own one comes just before that
        return buttons.count(button) || (it != panels.begin() && button - *--it <= kMaxPanelButtons);
    }
    std::map<int, Clock::time_point> timers;
    std::vector<std::pair<JSValue, JSValue>> rejected; // promesses rejetees que personne n'a encore traitees
    Clock::time_point deadline;
    bool dead = false; // arrete apres un depassement de temps
    bool quiet = false; // hides the typing notices
    int split = 0;      // messages that one press of Enter may send when the text is too long, 0: does not ask for it
    bool clicked = false; // the user has just clicked one of its buttons: the only time it may mark servers as read

    void log(const char *level, const std::string &s) { P.log("[" + id + "] " + level + " : " + s); }
};

// Typing notices are hidden as long as one mod asks for it. Mod thread only.
void set_quiet(Mod &m, bool quiet)
{
    static int mods;
    if (m.quiet == quiet)
        return;
    m.quiet = quiet;
    mods += quiet ? 1 : -1;
    P.hide_typing(mods > 0);
}
// Long messages: the lowest number that a mod asks for. Mod thread only.
void set_split(Mod &m, int count)
{
    static std::map<const Mod *, int> all;
    if (m.split == count)
        return;
    if ((m.split = count))
        all[&m] = count;
    else
        all.erase(&m);
    int least = 0;
    for (auto &[mod, n] : all)
        least = least ? std::min(least, n) : n;
    P.set_split(least);
}
// The tooltip of a server shows the lines of every mod, first come first served. Mod thread only.
void set_details(Mod &m, std::vector<Detail> lines)
{
    static std::vector<std::pair<const Mod *, std::vector<Detail>>> all;
    auto it = std::find_if(all.begin(), all.end(), [&](auto &x) { return x.first == &m; });
    if (it == all.end() && lines.empty())
        return;
    if (it == all.end())
        it = all.insert(it, {&m, {}});
    it->second = std::move(lines);
    if (it->second.empty())
        all.erase(it);
    std::vector<Detail> shown;
    for (auto &x : all)
        shown.insert(shown.end(), x.second.begin(), x.second.end());
    P.set_details(shown);
}
// The menu of a member belongs to one mod at a time. False: another one has it. Mod thread only.
bool set_permissions(Mod &m, const PermissionsMenu *menu)
{
    static const Mod *owner;
    if (owner && owner != &m)
        return !menu;
    if (owner || menu)
        P.set_permissions(menu);
    owner = menu ? &m : nullptr;
    return true;
}
Mod &mod(JSContext *c) { return *(Mod *)JS_GetContextOpaque(c); }
std::string to_str(JSContext *c, JSValueConst v)
{
    size_t n = 0;
    const char *s = JS_ToCStringLen(c, &n, v);
    std::string r = s ? std::string(s, n) : "";
    if (s)
        JS_FreeCString(c, s);
    else
        JS_FreeValue(c, JS_GetException(c));
    return r;
}
std::string error_text(JSContext *c, JSValueConst e)
{
    std::string s = to_str(c, e);
    if (JS_IsError(e))
    {
        JSValue st = JS_GetPropertyStr(c, e, "stack");
        if (JS_IsString(st))
            s += "\n" + to_str(c, st);
        JS_FreeValue(c, st);
    }
    while (!s.empty() && s.back() == '\n')
        s.pop_back();
    return s;
}
void report(Mod &m)
{
    JSValue e = JS_GetException(m.ctx);
    if (!m.dead)
        m.log("erreur", error_text(m.ctx, e));
    JS_FreeValue(m.ctx, e);
}

// ---- fonctions natives visibles par le prelude
bool account_button(uint32_t b) { return b >> 31; } // the two kinds of ids never overlap
void remove_button(uint32_t b) { account_button(b) ? P.remove_account_button(b) : P.remove_button(b); }
// Never JS_ThrowInternalError: QuickJS keeps it for a mod that runs for too long, and try/catch does not see it.
#define NATIVE(name) JSValue name(JSContext *c, JSValueConst, int, [[maybe_unused]] JSValueConst *a)

NATIVE(n_log)
{
    mod(c).log(to_str(c, a[0]).c_str(), to_str(c, a[1]).substr(0, 4000));
    return JS_UNDEFINED;
}
bool button_args(JSContext *c, JSValueConst label, JSValueConst icon, std::string &l, uint16_t &i)
{
    l = to_str(c, label);
    std::string name = to_str(c, icon);
    if (l.empty() || l.size() > 100)
        return JS_ThrowRangeError(c, "le libelle doit faire entre 1 et 100 octets"), false;
    for (size_t k = 0; k < P.icons.size(); k++)
        if (P.icons[k] == name)
            return i = (uint16_t)k, true;
    return JS_ThrowRangeError(c, "icone inconnue : %s (voir phoenix.ui.icons)", name.c_str()), false;
}
NATIVE(n_add)
{
    std::string l;
    uint16_t i;
    if (!button_args(c, a[0], a[1], l, i))
        return JS_EXCEPTION;
    int place = 0; // 0: bottom of the server list, 1: next to the microphone, 2: above the server list
    JS_ToInt32(c, &place, a[2]);
    if (const auto &add = place == 2 ? P.add_top_button : P.add_account_button; place && add) // without it, the server list is the next best place
    {
        const uint32_t b = add(l, i, JS_ToBool(c, a[3]));
        if (!b)
            return JS_ThrowRangeError(c, place == 2 ? "no room left above the server list (4 buttons in total)"
                                                    : "no room left next to the microphone (8 buttons in total)");
        mod(c).buttons.insert(b);
        return JS_NewUint32(c, b);
    }
    uint32_t b = P.add_button(l, i);
    if (!b)
        return JS_ThrowRangeError(c, "plus de place dans la barre (32 boutons au total)");
    mod(c).buttons.insert(b);
    return JS_NewUint32(c, b);
}
NATIVE(n_update)
{
    std::string l;
    uint16_t i;
    uint32_t b = 0;
    JS_ToUint32(c, &b, a[0]);
    if (!button_args(c, a[1], a[2], l, i))
        return JS_EXCEPTION;
    if (!mod(c).buttons.count(b) || !(account_button(b) ? P.update_account_button(b, l, i, JS_ToBool(c, a[3])) : P.update_button(b, l, i)))
        return JS_ThrowPlainError(c, "bouton introuvable");
    return JS_UNDEFINED;
}
NATIVE(n_remove)
{
    uint32_t b = 0;
    JS_ToUint32(c, &b, a[0]);
    if (mod(c).buttons.erase(b))
        remove_button(b);
    return JS_UNDEFINED;
}
NATIVE(n_activity)
{
    if (!P.set_activity)
        return JS_NULL;
    std::lock_guard l(g_mutex);
    return g_activity < 0 ? JS_NULL : JS_NewBool(c, g_activity == 1);
}
NATIVE(n_set_activity)
{
    if (!P.set_activity)
        return JS_ThrowPlainError(c, "the activity setting is not available for this version of Discord");
    P.set_activity(JS_ToBool(c, a[0]));
    return JS_UNDEFINED;
}
// It cannot be undone, so a mod cannot do it by itself: only while it handles a click, and not in a loop.
NATIVE(n_mark_read)
{
    if (!P.mark_read)
        return JS_ThrowPlainError(c, "servers cannot be marked as read in this version of Discord");
    if (!mod(c).clicked)
        return JS_ThrowPlainError(c, "servers can only be marked as read when the user clicks: call this first in onClick");
    if (g_marked_at != Clock::time_point() && Clock::now() - g_marked_at < std::chrono::seconds(5))
        return JS_ThrowPlainError(c, "servers were marked as read less than 5 seconds ago");
    g_marked_at = Clock::now(), g_marking = mod(c).id;
    P.mark_read();
    return JS_UNDEFINED;
}
NATIVE(n_typing)
{
    return P.hide_typing ? JS_NewBool(c, mod(c).quiet) : JS_NULL;
}
NATIVE(n_hide_typing)
{
    if (!P.hide_typing)
        return JS_ThrowPlainError(c, "typing notices cannot be hidden in this version of Discord");
    set_quiet(mod(c), JS_ToBool(c, a[0]));
    return JS_UNDEFINED;
}
NATIVE(n_split)
{
    return P.set_split ? JS_NewInt32(c, mod(c).split) : JS_NULL;
}
NATIVE(n_set_split)
{
    double count = 0; // not an integer: a huge number would become a small one
    if (!P.set_split)
        return JS_ThrowPlainError(c, "long messages cannot be split in this version of Discord");
    if (JS_ToFloat64(c, &count, a[0]))
        return JS_EXCEPTION;
    if (!(count >= 0 && count <= kMaxSplit))
        return JS_ThrowRangeError(c, "setSplit needs a number from 1 to %d, or null", kMaxSplit);
    set_split(mod(c), (int)count);
    return JS_UNDEFINED;
}
NATIVE(n_has_details) { return JS_NewBool(c, !!P.set_details); }
// kind, text before the value, text after it, and so on for each line
NATIVE(n_set_details)
{
    if (!P.set_details)
        return JS_ThrowPlainError(c, "nothing can be added to the tooltips of the servers in this version of Discord");
    std::vector<Detail> lines;
    int64_t n = 0;
    if (JS_GetLength(c, a[0], &n) < 0)
        return JS_EXCEPTION;
    if (n > (int64_t)kMaxDetails * 3)
        return JS_ThrowRangeError(c, "setDetails: %d lines at most", (int)kMaxDetails);
    for (uint32_t i = 0; i + 2 < n; i += 3)
    {
        std::string s[3];
        for (uint32_t k = 0; k < 3; k++)
        {
            JSValue v = JS_GetPropertyUint32(c, a[0], i + k);
            s[k] = to_str(c, v);
            JS_FreeValue(c, v);
        }
        const auto kind = std::find(std::begin(kDetailNames), std::end(kDetailNames), s[0]) - std::begin(kDetailNames);
        if (kind == (int)DetailKind::kCount)
            return JS_ThrowTypeError(c, "setDetails: unknown detail: %s", s[0].c_str());
        if (s[1].size() + s[2].size() > kMaxDetailText)
            return JS_ThrowRangeError(c, "setDetails: text too long, %d bytes at most", (int)kMaxDetailText);
        lines.push_back({(DetailKind)kind, s[1], s[2]});
    }
    set_details(mod(c), std::move(lines));
    return JS_UNDEFINED;
}
NATIVE(n_has_permissions) { return JS_NewBool(c, !!P.set_permissions); }
// nothing, or a flat list: the nine texts, then for each group its name, how many permissions, and two texts for each one
NATIVE(n_set_permissions)
{
    if (!P.set_permissions)
        return JS_ThrowPlainError(c, "nothing can be added to the menu of a member in this version of Discord");
    if (JS_IsNull(a[0]))
        return set_permissions(mod(c), nullptr), JS_UNDEFINED;
    std::vector<std::string> all;
    int64_t n = 0;
    if (JS_GetLength(c, a[0], &n) < 0)
        return JS_EXCEPTION;
    if (n > 300)
        return JS_ThrowRangeError(c, "setPermissionsMenu: too many texts");
    for (uint32_t i = 0; i < n; i++)
    {
        JSValue v = JS_GetPropertyUint32(c, a[0], i);
        all.push_back(to_str(c, v));
        JS_FreeValue(c, v);
        if (all.back().empty() || all.back().size() > kMaxDetailText)
            return JS_ThrowRangeError(c, "setPermissionsMenu: a text is empty or too long, %d bytes at most", (int)kMaxDetailText);
    }
    if (all.size() < 9)
        return JS_ThrowTypeError(c, "setPermissionsMenu: missing texts");
    PermissionsMenu m{all[0], all[1], all[2], all[3], all[4], all[5], all[6], all[7], all[8], {}};
    for (size_t i = 9; i + 1 < all.size();)
    {
        PermissionGroup g{all[i], {}};
        const size_t end = i + 2 + 2 * strtoul(all[i + 1].c_str(), nullptr, 10);
        for (i += 2; i + 1 < all.size() && i < end; i += 2)
        {
            const auto bit = std::find(std::begin(kPermissionNames), std::end(kPermissionNames), all[i]) - std::begin(kPermissionNames);
            if (bit == std::size(kPermissionNames))
                return JS_ThrowTypeError(c, "setPermissionsMenu: unknown permission: %s", all[i].c_str());
            g.names.push_back({(uint8_t)bit, all[i + 1]});
        }
        m.groups.push_back(std::move(g));
    }
    if (!set_permissions(mod(c), &m))
        return JS_ThrowPlainError(c, "another mod already has the menu of the members");
    return JS_UNDEFINED;
}
NATIVE(n_has_panels) { return JS_NewBool(c, !!P.set_panel); }
// id or 0, title, text, then label, icon and danger of each button in one list. Gives the id
NATIVE(n_set_panel)
{
    if (!P.set_panel)
        return JS_ThrowPlainError(c, "there is no place for panels in this version of Discord");
    uint32_t id = 0;
    JS_ToUint32(c, &id, a[0]);
    if (id && !mod(c).panels.count(id))
        return JS_ThrowPlainError(c, "this panel was removed");
    Panel p{to_str(c, a[1]).substr(0, kMaxPanelText), to_str(c, a[2]).substr(0, kMaxPanelText), {}};
    int64_t n = 0;
    if (JS_GetLength(c, a[3], &n) < 0)
        return JS_EXCEPTION;
    if (n > (int64_t)kMaxPanelButtons * 3)
        return JS_ThrowRangeError(c, "a panel has %d buttons at most", (int)kMaxPanelButtons);
    for (uint32_t i = 0; i + 2 < n; i += 3)
    {
        JSValue v[3];
        for (uint32_t k = 0; k < 3; k++)
            v[k] = JS_GetPropertyUint32(c, a[3], i + k);
        PanelButton b{};
        const bool ok = button_args(c, v[0], v[1], b.label, b.icon);
        b.danger = JS_ToBool(c, v[2]);
        for (JSValue x : v)
            JS_FreeValue(c, x);
        if (!ok)
            return JS_EXCEPTION;
        p.buttons.push_back(b);
    }
    if (!(id = P.set_panel(id, &p)))
        return JS_ThrowRangeError(c, "no room left above the microphone (%d panels in total)", (int)kMaxPanels);
    mod(c).panels.insert(id);
    return JS_NewUint32(c, id);
}
NATIVE(n_remove_panel)
{
    uint32_t id = 0;
    JS_ToUint32(c, &id, a[0]);
    if (mod(c).panels.erase(id))
        P.set_panel(id, nullptr);
    return JS_UNDEFINED;
}
// Every player in one list: app, title, artist, playing, can be paused, has a next one, has a previous one. null: not available
NATIVE(n_players)
{
    static bool watching;
    if (!P.watch_media)
        return JS_NULL;
    if (!watching) // only once a mod is interested
        watching = true, P.watch_media();
    std::vector<Player> all;
    {
        std::lock_guard l(g_mutex);
        all = g_players;
    }
    JSValue r = JS_NewArray(c);
    uint32_t n = 0;
    for (const Player &p : all)
        for (JSValue v : {JS_NewStringLen(c, p.app.data(), p.app.size()), JS_NewStringLen(c, p.title.data(), p.title.size()), JS_NewStringLen(c, p.artist.data(), p.artist.size()),
                          JS_NewBool(c, p.playing), JS_NewBool(c, p.can_toggle), JS_NewBool(c, p.can_next), JS_NewBool(c, p.can_previous)})
            JS_SetPropertyUint32(c, r, n++, v);
    return r;
}
NATIVE(n_media)
{
    int what = 0;
    JS_ToInt32(c, &what, a[1]);
    if (P.media_command && what >= 0 && what <= (int)MediaCommand::kPrevious)
        P.media_command(to_str(c, a[0]), (MediaCommand)what);
    return JS_UNDEFINED;
}
NATIVE(n_rain)
{
    int count = 0, size = 0;
    JS_ToInt32(c, &count, a[1]);
    JS_ToInt32(c, &size, a[2]);
    fs::path p;
    std::string name = to_str(c, a[0]);
    std::error_code ec;
    if (!inside(mod(c).dir, name, p) || !fs::is_regular_file(p, ec))
        return JS_ThrowReferenceError(c, "image introuvable dans le dossier du mod : %s", name.c_str());
    P.rain(p, std::clamp(count, 1, 400), std::clamp(size, 8, 256));
    return JS_UNDEFINED;
}
NATIVE(n_set_timer)
{
    int id = 0;
    double ms = 0;
    JS_ToInt32(c, &id, a[0]);
    JS_ToFloat64(c, &ms, a[1]);
    Mod &m = mod(c);
    if (m.timers.size() >= kMaxTimers)
        return JS_ThrowRangeError(c, "trop de minuteries");
    ms = ms >= 0 && ms < 2e9 ? ms : 2e9;
    m.timers[id] = Clock::now() + std::chrono::microseconds((int64_t)(ms * 1000));
    return JS_UNDEFINED;
}
NATIVE(n_clear_timer)
{
    int id = 0;
    JS_ToInt32(c, &id, a[0]);
    mod(c).timers.erase(id);
    return JS_UNDEFINED;
}
NATIVE(n_read_store)
{
    std::string s;
    read_file(g_data / (mod(c).id + ".json"), s, kStoreMax);
    return JS_NewStringLen(c, s.data(), s.size());
}
NATIVE(n_write_store)
{
    std::string s = to_str(c, a[0]);
    if (s.size() > kStoreMax)
        return JS_ThrowRangeError(c, "stockage limite a 1 Mo par mod");
    if (!write_file(g_data / (mod(c).id + ".json"), s))
        return JS_ThrowPlainError(c, "ecriture impossible");
    return JS_UNDEFINED;
}

// ---- modules : seulement des fichiers du dossier du mod
char *normalize(JSContext *c, const char *from, const char *name, void *)
{
    std::string n = name;
    fs::path p;
    if (n.rfind("./", 0) != 0 && n.rfind("../", 0) != 0)
        return JS_ThrowReferenceError(c, "import refuse : %s (seulement ./fichier.js)", name), nullptr;
    std::string r = utf8((fs::path(from).parent_path() / n).lexically_normal().generic_string());
    if (!inside(mod(c).dir, r, p))
        return JS_ThrowReferenceError(c, "import hors du dossier du mod : %s", name), nullptr;
    return js_strdup(c, r.c_str());
}
JSModuleDef *load_module(JSContext *c, const char *name, void *)
{
    std::string s;
    fs::path p;
    if (!inside(mod(c).dir, name, p) || !read_file(p, s))
        return JS_ThrowReferenceError(c, "module introuvable : %s", name), nullptr;
    JSValue f = JS_Eval(c, s.c_str(), s.size(), name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(f))
        return nullptr;
    auto *m = (JSModuleDef *)JS_VALUE_GET_PTR(f);
    JS_FreeValue(c, f);
    return m;
}
void rejection(JSContext *c, JSValueConst promise, JSValueConst reason, bool handled, void *)
{
    auto &v = mod(c).rejected;
    if (!handled)
        return v.push_back({JS_DupValue(c, promise), JS_DupValue(c, reason)});
    for (size_t i = 0; i < v.size(); i++)
        if (JS_IsStrictEqual(c, v[i].first, promise))
        {
            JS_FreeValue(c, v[i].first);
            JS_FreeValue(c, v[i].second);
            v.erase(v.begin() + (long)i);
            return;
        }
}
int interrupt(JSContext *, void *p)
{
    Mod &m = *(Mod *)p;
    if (Clock::now() < m.deadline)
        return 0;
    m.dead = true;
    return 1;
}

void unload(Mod &m)
{
    for (uint32_t b : m.buttons)
        remove_button(b);
    m.buttons.clear();
    for (uint32_t p : m.panels)
        P.set_panel(p, nullptr);
    m.panels.clear();
    set_quiet(m, false);
    set_split(m, 0);
    if (P.set_details)
        set_details(m, {});
    if (P.set_permissions)
        set_permissions(m, nullptr);
    m.timers.clear();
    if (m.ctx)
    {
        for (auto &r : m.rejected)
        {
            JS_FreeValue(m.ctx, r.first);
            JS_FreeValue(m.ctx, r.second);
        }
        JS_FreeValue(m.ctx, m.api);
        JS_FreeContext(m.ctx);
    }
    if (m.rt)
        JS_FreeRuntime(m.rt);
    m.rejected.clear();
    m.ctx = nullptr, m.rt = nullptr, m.api = JS_UNDEFINED;
}
// apres chaque passage dans le mod : promesses en attente, erreurs, arret si bloque. Faux si r est un echec.
bool settle(Mod &m, JSValue r)
{
    bool ok = !JS_IsException(r);
    if (!ok)
        report(m);
    JSContext *c;
    for (int e = 1; e > 0 && !m.dead;)
        if ((e = JS_ExecutePendingJob(m.rt, &c)) < 0)
            report(m);
    if (m.dead)
    {
        m.log("erreur", "bloque depuis plus de 2 secondes, mod arrete");
        JS_FreeValue(m.ctx, r);
        unload(m);
        return false;
    }
    if (ok && JS_IsPromise(r) && JS_PromiseState(m.ctx, r) == JS_PROMISE_REJECTED)
        ok = false;
    std::string last; // une meme erreur peut rejeter plusieurs promesses d'affilee
    for (auto &x : m.rejected)
    {
        std::string t = error_text(m.ctx, x.second);
        if (t != last)
            m.log("erreur", t);
        last = t;
        JS_FreeValue(m.ctx, x.first);
        JS_FreeValue(m.ctx, x.second);
    }
    m.rejected.clear();
    JS_FreeValue(m.ctx, r);
    return ok;
}
void call(Mod &m, const char *what, uint32_t id)
{
    if (!m.ctx)
        return;
    m.deadline = Clock::now() + kMaxRun;
    JSValue f = JS_GetPropertyStr(m.ctx, m.api, what), arg = JS_NewUint32(m.ctx, id);
    JSValue r = JS_Call(m.ctx, f, JS_UNDEFINED, 1, &arg);
    JS_FreeValue(m.ctx, f);
    settle(m, r);
}

// only_info: a disabled mod, whose mod.json is read but whose code never runs
bool load(Mod &m, bool only_info = false)
{
    std::string manifest, code;
    if (!read_file(m.dir / "mod.json", manifest))
        return m.log("erreur", "mod.json absent ou illisible"), false;
    m.rt = JS_NewRuntime();
    if (!m.rt)
        return false;
    JS_SetMemoryLimit(m.rt, kMemory);
    JS_SetMaxStackSize(m.rt, kStack);
    JS_SetInterruptHandler(m.rt, interrupt, &m);
    JS_SetModuleLoaderFunc(m.rt, normalize, load_module, nullptr);
    JS_SetHostPromiseRejectionTracker(m.rt, rejection, nullptr);
    m.ctx = JS_NewContext(m.rt);
    if (!m.ctx)
        return unload(m), false;
    JSContext *c = m.ctx;
    JS_SetContextOpaque(c, &m);
    m.deadline = Clock::now() + kMaxRun;

    JSValue info = JS_ParseJSON(c, manifest.c_str(), manifest.size(), "mod.json");
    if (!JS_IsObject(info))
    {
        if (JS_IsException(info))
            report(m);
        else
            m.log("erreur", "mod.json doit contenir un objet");
        JS_FreeValue(c, info);
        return unload(m), false;
    }
    auto field = [&](const char *k)
    {
        JSValue v = JS_GetPropertyStr(c, info, k);
        std::string s = JS_IsUndefined(v) ? "" : to_str(c, v);
        JS_FreeValue(c, v);
        return s;
    };
    std::string api = field("api"), main = field("main"), name = field("name"), version = field("version");
    m.name = name, m.version = version, m.author = field("author"), m.description = field("description");
    if (only_info)
    {
        JS_FreeValue(c, info);
        return unload(m), true;
    }
    if (main.empty())
        main = "index.js";
    fs::path entry;
    if (api != "1" || !inside(m.dir, main, entry) || !read_file(entry, code))
    {
        m.log("erreur", api != "1" ? "\"api\": 1 attendu dans mod.json" : "fichier principal introuvable : " + main);
        JS_FreeValue(c, info);
        return unload(m), false;
    }

    static const struct
    {
        const char *name;
        JSCFunction *fn;
        int args;
    } natives[] = {{"log", n_log, 2},           {"addButton", n_add, 4},     {"updateButton", n_update, 4},
                   {"removeButton", n_remove, 1}, {"rain", n_rain, 3},         {"setTimer", n_set_timer, 2},
                   {"clearTimer", n_clear_timer, 1}, {"readStore", n_read_store, 0}, {"writeStore", n_write_store, 1},
                   {"activity", n_activity, 0}, {"setActivity", n_set_activity, 1},
                   {"typing", n_typing, 0}, {"hideTyping", n_hide_typing, 1}, {"split", n_split, 0}, {"setSplit", n_set_split, 1},
                   {"markRead", n_mark_read, 0}, {"hasDetails", n_has_details, 0}, {"setDetails", n_set_details, 1},
                   {"hasPermissions", n_has_permissions, 0}, {"setPermissions", n_set_permissions, 1},
                   {"hasPanels", n_has_panels, 0}, {"setPanel", n_set_panel, 4}, {"removePanel", n_remove_panel, 1}, {"players", n_players, 0}, {"media", n_media, 2}};
    JSValue N = JS_NewObject(c), I = JS_NewObject(c), icons = JS_NewArray(c);
    for (auto &f : natives)
        JS_SetPropertyStr(c, N, f.name, JS_NewCFunction(c, f.fn, f.name, f.args));
    for (size_t i = 0; i < P.icons.size(); i++)
        JS_SetPropertyUint32(c, icons, (uint32_t)i, JS_NewString(c, P.icons[i].c_str()));
    JS_SetPropertyStr(c, info, "id", JS_NewString(c, m.id.c_str()));
    JS_SetPropertyStr(c, I, "mod", info);
    JS_SetPropertyStr(c, I, "icons", icons);
    JS_SetPropertyStr(c, I, "discord", JS_NewString(c, P.discord_version.c_str()));
    JSValue f = JS_Eval(c, (const char *)kPreludeBytes, sizeof kPreludeBytes - 1, "phoenix", JS_EVAL_TYPE_GLOBAL);
    JSValue args[2] = {N, I};
    m.api = JS_IsException(f) ? JS_EXCEPTION : JS_Call(c, f, JS_UNDEFINED, 2, args);
    JS_FreeValue(c, f);
    JS_FreeValue(c, N);
    JS_FreeValue(c, I);
    if (JS_IsException(m.api))
    {
        m.api = JS_UNDEFINED;
        return report(m), unload(m), false;
    }
    if (!settle(m, JS_Eval(c, code.c_str(), code.size(), main.c_str(), JS_EVAL_TYPE_MODULE)))
        unload(m); // un mod qui echoue au demarrage ne reste pas a moitie charge
    if (m.ctx)
        P.log("[" + m.id + "] charge" + (name.empty() ? "" : " : " + name) + (version.empty() ? "" : " " + version));
    return m.ctx != nullptr;
}

// empreinte d'un dossier : change des qu'un fichier est ajoute, retire ou modifie
uint64_t fingerprint(const fs::path &dir)
{
    uint64_t h = 1469598103934665603ull;
    std::error_code ec;
    int n = 0;
    for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end && n < 2000; it.increment(ec), n++)
        if (it->is_regular_file(ec))
        {
            uint64_t x = std::hash<std::string>()(utf8(it->path())) ^ (uint64_t)it->file_size(ec) * 31 ^
                         (uint64_t)it->last_write_time(ec).time_since_epoch().count();
            h += x * 1099511628211ull ^ (x >> 29); // independant de l'ordre de parcours
        }
    return h;
}

struct Slot
{
    std::unique_ptr<Mod> mod;
    uint64_t print = 0, seen = 0;
};
std::map<std::string, Slot> g_slots;
std::vector<ModInfo> g_known; // last list given to mods_changed

bool disabled(const std::string &id) { return id[0] == '_'; }
std::string plain(const std::string &id) { return id.substr(std::min(id.find_first_not_of('_'), id.size())); }

// settled: a folder that does not need to be watched any longer before it is loaded
void refresh(bool first, const std::string &settled = "")
{
    std::set<std::string> present;
    std::error_code ec;
    for (fs::directory_iterator it(g_mods, ec), end; !ec && it != end; it.increment(ec))
    {
        std::string id = utf8(it->path().filename());
        const bool off = disabled(id);
        if (!it->is_directory(ec) || id[0] == '.' || (off && !fs::exists(it->path() / "mod.json", ec)))
            continue;
        uint64_t p = fingerprint(it->path());
        bool known = g_slots.count(id);
        Slot &s = g_slots[id];
        present.insert(id);
        if (known && p == s.print)
            continue;
        // attendre que le dossier ne bouge plus entre deux passages : un editeur ecrit parfois en plusieurs fois
        if (!first && id != settled && p != s.seen)
        {
            s.seen = p;
            continue;
        }
        if (s.mod)
        {
            unload(*s.mod);
            if (!off)
                P.log("[" + id + "] rechargement");
        }
        s.print = s.seen = p;
        s.mod = std::make_unique<Mod>();
        s.mod->id = id;
        s.mod->dir = it->path();
        if (off)
            load(*s.mod, true);
        else if (!valid_id(id))
            s.mod->log("erreur", "nom de dossier invalide (minuscules, chiffres, - et _)");
        else
            load(*s.mod);
    }
    for (auto it = g_slots.begin(); it != g_slots.end();)
        if (present.count(it->first))
            ++it;
        else
        {
            if (it->second.mod)
            {
                unload(*it->second.mod);
                if (!disabled(it->first))
                    P.log("[" + it->first + "] retire");
            }
            it = g_slots.erase(it);
        }
    // compared at every pass: a mod can also be stopped between two passes
    std::vector<ModInfo> now;
    for (auto &[id, s] : g_slots)
        if (s.mod)
            now.push_back({id, s.mod->name, s.mod->version, s.mod->author, s.mod->description, s.mod->ctx && !s.mod->dead, !disabled(id)});
    // a mod keeps its place in the list when it is disabled
    std::sort(now.begin(), now.end(), [](const ModInfo &a, const ModInfo &b) { return std::pair(plain(a.id), a.id) < std::pair(plain(b.id), b.id); });
    if (P.mods_changed && (first || now != g_known))
        P.mods_changed(now);
    g_known = std::move(now);
}

// The name of the folder is what counts, as when it is renamed by hand: nothing else has to be saved.
std::string enable(const std::string &id, bool on)
{
    const std::string to = on ? plain(id) : "_" + plain(id);
    if (!g_slots.count(id)) // a click may be older than the folder
        return "This mod is not there any more.";
    if (to == id)
        return "";
    if (on && !valid_id(to))
        return "The folder \"" + to + "\" must be renamed first: lowercase letters, digits, - and _ only.";
    std::error_code ec;
    const fs::path from = g_mods / fs::path(std::u8string(id.begin(), id.end())), dest = g_mods / fs::path(std::u8string(to.begin(), to.end()));
    if (fs::exists(dest, ec))
        return "Another folder is already called \"" + to + "\".";
    for (int i = 0; i < 10; i++, std::this_thread::sleep_for(std::chrono::milliseconds(50)))
        if (fs::rename(from, dest, ec); !ec)
        {
            P.log("[" + plain(id) + "] " + (on ? "enabled" : "disabled"));
            refresh(false, to);
            return "";
        }
    P.log("[" + plain(id) + "] cannot rename the folder: " + ec.message());
    return "Cannot rename the folder \"" + id + "\": is a file of this mod open in another program?";
}
} // namespace

void host_run(const fs::path &mods, const fs::path &data, Platform platform, const std::function<void()> &on_ready)
{
    P = std::move(platform);
    g_mods = mods, g_data = data;
    std::error_code ec;
    fs::create_directories(mods, ec);
    fs::create_directories(data, ec);
    refresh(true);
    on_ready();
    int players = 0;   // version already told to the mods
    int activity = -1; // what the mods just loaded may have seen: tell them if it is known since
    auto next_scan = Clock::now() + std::chrono::seconds(1);
    for (;;)
    {
        auto until = next_scan;
        for (auto &[id, s] : g_slots)
            if (s.mod)
                for (auto &t : s.mod->timers)
                    until = std::min(until, t.second);
        std::deque<uint32_t> clicks;
        std::deque<std::pair<std::string, bool>> switches;
        bool changed, played;
        std::deque<int> marked;
        {
            std::unique_lock l(g_mutex);
            g_wake.wait_until(l, until, [&] { return g_stop || !g_clicks.empty() || !g_switches.empty() || !g_marked.empty() || g_activity != activity || g_players_version != players; });
            if (g_stop)
                break;
            clicks.swap(g_clicks);
            switches.swap(g_switches);
            marked.swap(g_marked);
            changed = g_activity != activity;
            activity = g_activity;
            played = g_players_version != players;
            players = g_players_version;
        }
        for (auto &[id, on] : switches)
        {
            const std::string why = enable(id, on);
            if (P.mods_switched)
                P.mods_switched(why);
        }
        if (changed)
            for (auto &[id, s] : g_slots)
                if (s.mod)
                    call(*s.mod, "activity", 0);
        if (played)
            for (auto &[id, s] : g_slots)
                if (s.mod)
                    call(*s.mod, "players", 0);
        for (int n : marked)
            if (const auto s = g_slots.find(g_marking); s != g_slots.end() && s->second.mod)
                call(*s->second.mod, "marked", (uint32_t)n);
        for (uint32_t b : clicks)
            for (auto &[id, s] : g_slots)
                if (s.mod && s.mod->owns(b))
                {
                    s.mod->clicked = true;
                    call(*s.mod, "click", b);
                    if (s.mod)
                        s.mod->clicked = false;
                    break;
                }
        auto now = Clock::now();
        for (auto &[id, s] : g_slots)
        {
            if (!s.mod)
                continue;
            std::vector<std::pair<Clock::time_point, int>> due;
            for (auto &t : s.mod->timers)
                if (t.second <= now)
                    due.push_back({t.second, t.first});
            std::sort(due.begin(), due.end());
            for (auto &d : due)
                if (s.mod->timers.erase(d.second))
                    call(*s.mod, "timer", (uint32_t)d.second);
        }
        if (now >= next_scan)
        {
            refresh(false);
            next_scan = Clock::now() + std::chrono::seconds(1);
        }
    }
    for (auto &[id, s] : g_slots)
        if (s.mod)
            unload(*s.mod);
    g_slots.clear();
}
void host_click(uint32_t button)
{
    {
        std::lock_guard l(g_mutex);
        if (g_clicks.size() < 256)
            g_clicks.push_back(button);
    }
    g_wake.notify_one();
}
void host_enable(const std::string &id, bool on)
{
    {
        std::lock_guard l(g_mutex);
        if (g_switches.size() < 16)
            g_switches.emplace_back(id, on);
    }
    g_wake.notify_one();
}
void host_marked(int count)
{
    {
        std::lock_guard l(g_mutex);
        if (g_marked.size() < 16)
            g_marked.push_back(count);
    }
    g_wake.notify_one();
}
void host_players(const std::vector<Player> &all)
{
    {
        std::lock_guard l(g_mutex);
        g_players = all;
        g_players_version++;
    }
    g_wake.notify_one();
}
void host_activity(int state)
{
    {
        std::lock_guard l(g_mutex);
        g_activity = state;
    }
    g_wake.notify_one();
}
void host_stop()
{
    {
        std::lock_guard l(g_mutex);
        g_stop = true;
    }
    g_wake.notify_one();
}
