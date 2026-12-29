// Teste le moteur des mods sans Discord : isolation, erreurs, minuteries, stockage, rechargement.
#include "../src/core/host.hpp"
#include <atomic>
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <thread>
namespace fs = std::filesystem;
static std::mutex mx;
static std::string logs;
static std::map<uint32_t, std::string> btn;
static std::atomic<int> reads, tops, watched;
static int drawn;
static std::map<uint32_t, std::string> panels;
static std::string orders;
static int rains, asked = -1, hidden = -1, split = -1;
static std::string problem = "?", details = "?", rights = "?";
static std::vector<ModInfo> mods;
static bool running(const std::string &id, bool want)
{
    for (int i = 0; i < 60; i++, std::this_thread::sleep_for(std::chrono::milliseconds(100)))
    {
        std::lock_guard l(mx);
        for (auto &m : mods)
            if (m.id == id && m.running == want)
                return true;
    }
    return false;
}
static void put(const fs::path &p, const std::string &s)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p) << s;
}
static bool has(const std::string &s)
{
    for (int i = 0; i < 60; i++)
    {
        {
            std::lock_guard l(mx);
            if (logs.find(s) != std::string::npos)
                return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}
#define CHECK(x) \
    do { if (!(x)) { std::lock_guard l(mx); std::cout << logs << "\nECHEC ligne " << __LINE__ << " : " #x << std::endl; _Exit(1); } } while (0)
#define CHECK_LOCKED(x) \
    do { if (!(x)) { std::cout << logs << "\nECHEC ligne " << __LINE__ << " : " #x << std::endl; _Exit(1); } } while (0)
static uint32_t find(const std::string &l)
{
    std::lock_guard g(mx);
    for (auto &b : btn)
        if (b.second.rfind(l + "/", 0) == 0)
            return b.first;
    return 0;
}
int main()
{
    fs::path d = fs::temp_directory_path() / "bp-host-test", m = d / "mods";
    fs::remove_all(d);
    auto mk = [&](const char *id, const std::string &js, const char *man = R"({"name":"T","version":"1.0","api":1})")
    { put(m / id / "mod.json", man); put(m / id / "index.js", js); };
    mk("ok", "import {x} from './lib/a.js'; let n=phoenix.storage.get('n',0);"
             "const b=phoenix.ui.addServerButton({label:'Été '+x,icon:'Star',onClick:()=>{n++;phoenix.storage.set('n',n);b.label='n='+n;phoenix.effects.rain({image:'i.png'});console.log('clic',n)}});"
             "setTimeout(()=>console.log('timeout ok'),50); let k=0; const t=setInterval(()=>{if(++k==3){clearInterval(t);console.log('interval ok')}},20);"
             "await null; console.log('await ok', phoenix.mod.id, phoenix.ui.icons.length)");
    put(m / "ok/lib/a.js", "export {x} from './b.js'");
    put(m / "ok/lib/b.js", "export const x='X'");
    put(m / "ok/i.png", "x");
    mk("boucle", "phoenix.ui.addServerButton({label:'mort',onClick(){}}); while(true);");
    mk("memoire", "const a=[]; while(true) a.push(new Array(1e5).fill(1));");
    mk("recursion", "const f=()=>f()+1; f();");
    mk("syntaxe", "let = ;");
    mk("evade", "try{phoenix.effects.rain({image:'../ok/i.png'})}catch(e){console.log('REFUS1',e.message)} try{await import('../ok/lib/b.js')}catch(e){console.log('REFUS2',e.message)}"
                "try{await import('fs')}catch(e){console.log('REFUS3',e.message)} console.log('GLOB',typeof std,typeof os,typeof require,typeof fetch);"
                "try{phoenix.ui=1}catch(e){console.log('GEL ok')} try{phoenix.ui.addServerButton({label:'x',icon:'Nope',onClick(){}})}catch(e){console.log('ICONE',e.message)}");
    mk("rejet", "Promise.reject(new Error('oups')); setTimeout(()=>{throw new Error('dans timer')},10)");
    mk("api2", "", R"({"api":2})");
    fs::create_directories(m);
    fs::copy("mods/game-activity-toggle", m / "game-activity-toggle", fs::copy_options::recursive);
    fs::copy("mods/invisible-typing", m / "invisible-typing", fs::copy_options::recursive);
    fs::copy("mods/split-large-messages", m / "split-large-messages", fs::copy_options::recursive);
    fs::copy("mods/read-all", m / "read-all", fs::copy_options::recursive);
    fs::copy("mods/server-details", m / "server-details", fs::copy_options::recursive);
    fs::copy("mods/permissions-viewer", m / "permissions-viewer", fs::copy_options::recursive);
    fs::copy("mods/music-controls", m / "music-controls", fs::copy_options::recursive);
    mk("panneau", "const u=phoenix.ui, no=(n,f)=>{try{f();console.log('ACCEPTE',n)}catch(e){console.log('PAN'+n,e.name)}}; const b=n=>({label:'l'+n,icon:'Star',onClick(p){console.log('PANCLIC',n,p===q);p.remove()}});"
                  "no(1,()=>u.addPanel({buttons:[{label:'x',icon:'Nope',onClick(){}}]})); no(2,()=>u.addPanel({buttons:[{label:'x'}]})); no(3,()=>u.addPanel({buttons:[1,2,3,4,5,6].map(b)})); no(4,()=>phoenix.media.onChange(1));"
                  "const q=u.addPanel({title:'Q',buttons:[b(1),b(2)]}); q.update({text:'t'}); q.update({text:'t'}); console.log('PANNEAU',u.hasPanels,q.title,q.text,q.buttons.length);"
                  "phoenix.ui.addServerButton({label:'pan',onClick(){no(5,()=>q.update({title:'z'}))}})");
    mk("infos", "const s=phoenix.servers; const no=(n,x)=>{try{s.setDetails(x);console.log('ACCEPTE',n)}catch(e){console.log('INFO'+n,e.name,e.message)}};"
                "no(1,[{show:'token'}]); no(2,'owner'); no(3,[{show:'owner',text:'x'}]); no(4,[{show:'owner',text:'{}'+'x'.repeat(61)}]); no(5,Array(11).fill({show:'owner'})); no(6,[null]);"
                "console.log('INFOS',s.hasDetails); s.setDetails([{show:'roles',text:'\xe2\x9c\xa8 {} r'},{show:'boosts'}]);"
                "phoenix.ui.addServerButton({label:'moins',onClick(){s.setDetails([])}})");
    mk("menu", "const s=phoenix.servers; const no=(n,x)=>{try{s.setPermissionsMenu(x);console.log('ACCEPTE',n)}catch(e){console.log('MENU'+n,e.name,e.message)}};"
               "no(1,{}); no(2,undefined); no(3,{groups:[{label:'a',permissions:{FLY:'x'}}]}); no(4,{groups:[{label:'x'.repeat(61),permissions:{}}]}); no(5,{groups:[{label:'',permissions:{}}]}); no(6,{label:'',groups:[]});"
               "console.log('MENU',s.hasPermissionsMenu); s.setPermissionsMenu(null);"
               "phoenix.ui.addServerButton({label:'prend',onClick(){s.setPermissionsMenu({roles:'R',groups:[{label:'G',permissions:{SPEAK:'s',BYPASS_SLOWMODE:'b'}},{label:'V',permissions:{}}]})}});"
               "phoenix.ui.addServerButton({label:'vole',onClick(){no(7,{groups:[]})}}); phoenix.ui.addServerButton({label:'rend',onClick(){s.setPermissionsMenu(null)}})");
    mk("lu", "const s=phoenix.servers; await s.markAllRead().catch(e=>console.log('SANS CLIC',e.message)); setTimeout(()=>s.markAllRead().catch(e=>console.log('MINUTEUR',e.message)),1);"
             "phoenix.ui.addServerButton({label:'tard',async onClick(){await new Promise(r=>setTimeout(r,20)); s.markAllRead().catch(e=>console.log('TROP TARD',e.message))}});"
             "phoenix.ui.addServerButton({label:'vite',onClick(){s.markAllRead().catch(e=>console.log('VITE',e.message))}})");
    mk("attrape", "phoenix.ui.addServerButton({label:'attrape',async onClick(){try{await phoenix.servers.markAllRead()}catch(e){console.warn('ATTRAPE',e.message)}}});");
    mk("discret", "const t=phoenix.typing; console.log('CACHE',t.hidden); t.setHidden(true); t.setHidden(true); console.log('CACHE',t.hidden); try{t.setHidden(1)}catch(e){console.log('REFUS5',e.name)}"
                  "setTimeout(()=>{throw new Error('rate')},0)");
    mk("coupe", "const s=phoenix.messages; console.log('COUPE',s.canSplit,s.split); s.setSplit(5); s.setSplit(2); console.log('COUPE',s.split);"
                "for (const x of [0,-1,1.5,'2',undefined,6,2**40]) try{s.setSplit(x);console.log('ACCEPTE',x)}catch(e){console.log('REFUS6',e.name)}");
    mk("rate", "phoenix.typing.setHidden(true); throw new Error('non')");
    mk("activite", "const a=phoenix.activity; console.log('AVANT',a.shared); try{a.setShared('x')}catch(e){console.log('REFUS4',e.name)}"
                   "a.onChange(()=>{throw new Error('premier')}); const stop=a.onChange(s=>{console.log('APRES',s,a.shared); stop()});"
                   "const b=phoenix.ui.addServerButton({label:'liste',onClick(){}}); b.danger=true; console.log('ROUGE',b.danger)");
    mk("_off", "console.log('JAMAIS')");
    mk("_veille", "phoenix.ui.addServerButton({label:'reveil',onClick(){}}); phoenix.storage.set('n',phoenix.storage.get('n',0)+1); console.log('REVEIL',phoenix.mod.id,phoenix.storage.get('n'))",
       R"({"name":"Veille","version":"2.0","author":"A","description":"D","api":1})");
    fs::create_directories(m / "_notes"); // no mod.json: not a mod
    mk("Majuscule", "console.log('JAMAIS')");
    Platform p;
    uint32_t next = 0;
    p.log = [](const std::string &s) { std::lock_guard l(mx); logs += s + "\n"; };
    p.add_button = [&](const std::string &l, uint16_t i) { std::lock_guard g(mx); btn[++next] = l + "/" + std::to_string(i); return next; };
    p.update_button = [](uint32_t b, const std::string &l, uint16_t i) { std::lock_guard g(mx); btn[b] = l + "/" + std::to_string(i); return true; };
    p.remove_button = [](uint32_t b) { std::lock_guard g(mx); btn.erase(b); };
    p.rain = [](const fs::path &, int, int) { rains++; };
    p.mods_changed = [](const std::vector<ModInfo> &m) { std::lock_guard l(mx); mods = m; };
    p.add_account_button = [&](const std::string &l, uint16_t i, bool d) { std::lock_guard g(mx); const uint32_t b = ++next | 0x80000000u; btn[b] = l + "/" + std::to_string(i) + (d ? "/rouge" : ""); return b; };
    p.add_top_button = [&](const std::string &l, uint16_t i, bool d) { const uint32_t b = p.add_account_button("haut " + l, i, d); return tops++, b; };
    p.update_account_button = [](uint32_t b, const std::string &l, uint16_t i, bool d) { std::lock_guard g(mx); btn[b] = l + "/" + std::to_string(i) + (d ? "/rouge" : ""); return true; };
    p.remove_account_button = [](uint32_t b) { std::lock_guard g(mx); btn.erase(b); };
    p.set_activity = [](bool s) { std::lock_guard g(mx); asked = s; };
    p.mark_read = [] { reads++; };
    p.set_panel = [&](uint32_t id, const Panel *x)
    {
        std::lock_guard g(mx);
        if (!id)
            id = 0x90000000u + ++next * 16;
        if (!x)
            return panels.erase(id), id;
        std::string s = x->title + "/" + x->text;
        for (auto &b : x->buttons)
            s += "/" + b.label + ":" + p.icons[b.icon];
        return drawn++, panels[id] = s, id;
    };
    p.watch_media = [] { watched++; host_players({{"opera", "Vid\xc3\xa9o", "Someone", true, true, false, false}, {"Spotify.exe", "Song", "Singer", true, true, true, true}}); };
    p.media_command = [](const std::string &app, MediaCommand c) { std::lock_guard g(mx); orders += app + std::to_string((int)c) + " "; };
    p.set_details = [](const std::vector<Detail> &l) { std::lock_guard g(mx); details.clear(); for (auto &x : l) details += x.before + "<" + kDetailNames[(int)x.kind] + ">" + x.after + "|"; };
    p.set_permissions = [](const PermissionsMenu *x)
    {
        std::lock_guard g(mx);
        rights = !x ? "" : x->label + "/" + x->owner + "/" + x->administrator + "/" + x->unknown + "/" + x->none + "/" + x->roles + "/" + x->allowed + x->denied + x->same;
        for (size_t i = 0; x && i < x->groups.size(); i++)
        {
            rights += "|" + x->groups[i].label;
            for (auto &[bit, name] : x->groups[i].names)
                rights += "," + std::to_string(bit) + name;
        }
    };
    p.hide_typing = [](bool h) { std::lock_guard g(mx); hidden = h; };
    p.set_split = [](int n) { std::lock_guard g(mx); split = n; };
    p.mods_switched = [](const std::string &s) { std::lock_guard l(mx); problem = s; };
    p.icons = {"PuzzlePiece", "Star", "GameController", "Keyboard", "DoubleCheckmark", "CircleQuestion", "CheckmarkLarge", "Warning", "DoubleChevronSmallLeft", "Pause", "Play", "DoubleChevronSmallRight"};
    p.discord_version = "2.0.1";
    std::thread t([&] { host_run(m, d / "data", p, [] { std::lock_guard l(mx); logs += "PRET\n"; }); });
    CHECK(has("PRET"));
    CHECK(has("[ok] info : await ok ok 12") && has("timeout ok") && has("interval ok") && has("[ok] charge : T 1.0"));
    CHECK(has("[boucle] erreur : bloque") && !find("mort"));
    CHECK(has("[memoire] erreur : InternalError: out of memory") && has("[recursion] erreur : RangeError") && has("[syntaxe] erreur : SyntaxError"));
    { std::lock_guard l(mx); for (auto x : {"[syntaxe] charge", "[memoire] charge", "[recursion] charge", "[boucle] charge", "[api2] charge"}) if (logs.find(x) != std::string::npos) { std::cout << x << std::endl; _Exit(1); } }
    CHECK(has("REFUS1") && has("REFUS2") && has("REFUS3") && has("GLOB undefined undefined undefined undefined") && has("GEL ok") && has("ICONE"));
    CHECK(has("[rejet] erreur : Error: oups") && has("dans timer") && has("\"api\": 1 attendu") && has("nom de dossier invalide"));
    CHECK(running("ok", true) && running("boucle", false) && running("api2", false));
    { std::lock_guard l(mx); for (auto &x : mods) { CHECK_LOCKED(x.id != "_notes"); if (x.id == "_off") CHECK_LOCKED(!x.enabled && !x.running && x.name == "T"); if (x.id == "ok") CHECK_LOCKED(x.name == "T" && x.version == "1.0" && x.author.empty()); } }
    uint32_t b = find("Été X");
    CHECK(b);
    host_click(b);
    CHECK(has("clic 1") && find("n=1") == b && rains == 1);
    put(m / "ok/lib/b.js", "export const x='Nouveau'");
    CHECK(has("[ok] rechargement"));
    for (int i = 0; i < 30 && !find("Été Nouveau"); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    uint32_t b2 = find("Été Nouveau");
    CHECK(b2 && b2 != b && !find("n=1"));
    host_click(b);
    host_click(b2);
    CHECK(has("clic 2"));
    // enable and disable, from the settings tab
    auto state = [&](const std::string &id, bool enabled) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); for (auto &x : mods) if (x.id == id) return x.enabled == enabled && x.running == enabled && x.name == "Veille" && x.author == "A" && x.description == "D"; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return false; };
    auto place = [&](const std::string &id) { std::lock_guard l(mx); for (size_t i = 0; i < mods.size(); i++) if (mods[i].id == id) return (int)i; return -1; };
    auto said = [&](const std::string &s) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); if (problem.find(s) != std::string::npos && (!s.empty() || problem.empty())) return true; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return false; };
    CHECK(state("_veille", false) && !find("reveil"));
    const int at = place("_veille");
    host_enable("_veille", true);
    CHECK(said("") && state("veille", true) && has("REVEIL veille 1") && find("reveil") && place("veille") == at && fs::exists(m / "veille/index.js") && !fs::exists(m / "_veille"));
    host_enable("veille", false);
    CHECK(state("_veille", false) && !find("reveil") && place("_veille") == at && fs::exists(m / "_veille/index.js") && !fs::exists(m / "veille"));
    host_enable("_veille", true); // its data is kept
    CHECK(has("REVEIL veille 2") && state("veille", true));
    fs::create_directories(m / "_veille");
    host_enable("veille", false);
    CHECK(said("already called") && running("veille", true) && find("reveil"));
    host_enable("nulle-part", false);
    CHECK(said("not there any more"));
    host_enable("../ok", false);
    CHECK(running("ok", true) && fs::exists(m / "ok"));
    // the real mod: nothing before Discord tells the setting, then the button follows it
    const uint32_t toggle = find("Hide my game activity");
    CHECK(toggle >> 31 && running("game-activity-toggle", true) && has("AVANT null") && has("REFUS4 TypeError") && has("ROUGE true"));
    host_click(toggle);
    CHECK(has("Discord has not told us") && asked == -1);
    auto wait = [&](const std::string &label) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); if (btn[toggle] == label) return true; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return false; };
    auto wait_asked = [&](int v) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); if (asked == v) return true; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return false; };
    host_activity(0);
    CHECK(wait("Show my game activity/2/rouge") && has("APRES false false") && has("Error: premier"));
    host_click(toggle);
    CHECK(wait_asked(1));
    host_activity(1);
    CHECK(wait("Hide my game activity/2"));
    host_click(toggle);
    CHECK(wait_asked(0));
    { std::lock_guard l(mx); CHECK_LOCKED(logs.find("APRES true") == std::string::npos); } // stopped after the first one
    fs::remove_all(m / "game-activity-toggle");
    CHECK(has("[game-activity-toggle] retire") && !find("Hide my game activity"));
    auto has_button = [&](uint32_t b, const std::string &end) { std::lock_guard g(mx); return btn[b].ends_with(end); };
    // servers marked as read: only during a click, and not twice in a row
    auto look = [&](const std::string &l) { for (int i = 0; i < 70; i++) { if (uint32_t b = find(l)) return b; std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return 0u; };
    CHECK(has("SANS CLIC servers can only") && has("MINUTEUR servers can only") && reads == 0);
    host_click(find("tard"));
    CHECK(has("TROP TARD servers can only") && reads == 0);
    const uint32_t all = look("haut Mark all servers as read"); // above the server list
    CHECK(all >> 31 && tops == 1);
    host_click(all); // first click: a question, which goes away
    CHECK(look("Click again to mark ALL servers as read") == all && has_button(all, "/rouge") && look("Mark all servers as read") == all && reads == 0);
    host_click(all);
    CHECK(look("Click again to mark ALL servers as read") == all);
    host_click(all);
    CHECK(look("Mark all servers as read") == all);
    for (int i = 0; i < 50 && !reads; i++) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    host_click(all); // busy: ignored
    host_click(find("vite"));
    CHECK(has("VITE servers were marked as read less than 5 seconds ago") && reads == 1);
    host_click(find("attrape")); // an error that the mod handles is not reported as one of ours
    CHECK(has("[attrape] attention : ATTRAPE servers were marked as read less than") && !has("[attrape] erreur"));
    host_marked(42);
    CHECK(look("Marked as read: 42") == all);
    host_click(all), host_click(all); // too early: ignored, and not an error
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(find("Marked as read: 42") == all && !has("[read-all] erreur") && !has("[read-all] attention") && has("42 channels and events") && look("Mark all servers as read") == all && reads == 1);
    host_click(all), host_click(all);
    for (int i = 0; i < 50 && reads < 2; i++) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    host_marked(-1);
    CHECK(look("Discord did not let us mark the servers as read") == all && reads == 2 && has("[read-all] attention : Discord did not let us"));
    // typing notices: hidden while one mod asks for it. A mod that failed to start does not count
    auto shown = [&](const std::string &label) { uint32_t b = 0; for (int i = 0; i < 50 && !(b = find(label)); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100)); return b; };
    const uint32_t keys = find("Show when I am typing");
    CHECK(keys >> 31 && btn[keys] == "Show when I am typing/3/rouge" && has("CACHE false") && has("CACHE true") && has("REFUS5 TypeError") && running("rate", false));
    auto quiet = [&](bool v) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); if (hidden == v) return true; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return false; };
    CHECK(quiet(true));
    host_click(keys);
    CHECK(shown("Hide when I am typing") == keys && quiet(true)); // "discret" still asks
    fs::remove_all(m / "discret");
    CHECK(has("[discret] retire") && quiet(false));
    host_click(keys);
    CHECK(quiet(true) && shown("Show when I am typing") == keys);
    host_click(keys);
    CHECK(quiet(false));
    host_enable("invisible-typing", false);
    CHECK(has("[invisible-typing] retire") && !find("Hide when I am typing"));
    host_enable("_invisible-typing", true); // the choice is kept
    CHECK(shown("Hide when I am typing") && quiet(false));
    host_click(find("Hide when I am typing"));
    CHECK(shown("Show when I am typing") && quiet(true));
    host_enable("invisible-typing", false);
    CHECK(quiet(false));
    // long messages: the lowest number that a mod asks for, 0 when none does
    auto cut = [&](int v) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); if (split == v) return true; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return false; };
    CHECK(cut(2) && has("COUPE true null") && has("COUPE 2") && has("REFUS6 TypeError") && has("REFUS6 RangeError"));
    fs::remove_all(m / "coupe");
    CHECK(cut(5));
    host_enable("split-large-messages", false);
    CHECK(cut(0));
    // server details: the lines of every mod, one after the other, and nothing left behind
    auto lines = [&](const std::string &mine, const std::string &theirs) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); if (details == mine + theirs || details == theirs + mine) return true; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return false; };
    const std::string two = "✨ <roles> r|<boosts>|", all8 = "Owner: <owner>|Created: <created>|Joined: <joined>|Members: <members>|Channels: <channels>|Roles: <roles>|Boosts: <boosts>|Language: <language>|";
    CHECK(has("INFO1 TypeError") && has("INFO2 TypeError") && has("INFO3 TypeError") && has("INFO4 RangeError") && has("INFO5 RangeError") && has("INFO6 TypeError") && has("INFOS true") && lines(two, all8));
    host_click(find("moins"));
    CHECK(lines("", all8));
    host_enable("server-details", false);
    CHECK(has("[server-details] retire") && lines("", ""));
    { std::lock_guard l(mx); CHECK_LOCKED(logs.find("ACCEPTE") == std::string::npos); }
    // the menu of a member: one mod at a time, and the texts reach the right permission
    auto menu = [&](auto ok) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); if (ok(rights)) return true; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return false; };
    CHECK(has("MENU1 TypeError") && has("MENU2 TypeError") && has("MENU3 TypeError") && has("MENU4 RangeError") && has("MENU5 RangeError") && has("MENU6 RangeError") && has("MENU true"));
    CHECK(menu([](auto &s) { return s.starts_with("Permissions/Owner: can") && s.find("|Moderation,1Kick Members,2Ban Members,40Time Out Members,13Manage") != s.npos && s.find(",52Bypass Slowmode") != s.npos && std::count(s.begin(), s.end(), ',') == 51; }));
    host_click(find("vole"));
    CHECK(has("MENU7 Error"));
    host_enable("permissions-viewer", false);
    CHECK(menu([](auto &s) { return s.empty(); }));
    host_click(find("prend"));
    CHECK(menu([](auto &s) { return s == "Permissions/Owner: everything/Administrator: everything/Not known/Nothing/R/\xe2\x9c\x93\xe2\x9c\x95Same as the server|G,21s,52b|V"; }));
    host_click(find("rend"));
    CHECK(menu([](auto &s) { return s.empty(); }));
    // panels and music: the favourite player first, commands for the right one, nothing left behind
    auto panel = [&](const std::string &want) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); for (auto &[id, s] : panels) if (s == want) return id; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); } return 0u; };
    auto done = [&](const std::string &want) { for (int i = 0; i < 50; i++) { { std::lock_guard l(mx); if (orders == want) return orders.clear(), true; } std::this_thread::sleep_for(std::chrono::milliseconds(20)); } return false; };
    CHECK(has("PAN1 RangeError") && has("PAN2 TypeError") && has("PAN3 RangeError") && has("PAN4 TypeError") && has("PANNEAU true Q t 2") && watched == 1);
    const uint32_t mine = panel("Q/t/l1:Star/l2:Star"), song = panel("Song/Singer/Previous track:DoubleChevronSmallLeft/Pause:Pause/Next track:DoubleChevronSmallRight");
    CHECK(mine && song);
    host_click(song + 1), host_click(song + 2), host_click(song + 3), host_click(song + 4);
    CHECK(done("Spotify.exe2 Spotify.exe0 Spotify.exe1 "));
    int before = drawn;
    host_players({{"Spotify.exe", "Song", "Singer", false, true, true, true}, {"opera", "x", "", true, true, false, false}});
    CHECK(panel("Song/Singer/Previous track:DoubleChevronSmallLeft/Play:Play/Next track:DoubleChevronSmallRight") == song && drawn == before + 1);
    host_players({{"opera", "Vid\xc3\xa9o", "", true, true, false, false}});
    CHECK(panel("Vid\xc3\xa9o//Pause:Pause") == song);
    host_players({{"opera", "Vid\xc3\xa9o", "", false, true, false, false}});
    CHECK(panel("Vid\xc3\xa9o//Play:Play") == song);
    host_click(song + 1);
    CHECK(done("opera0 "));
    host_players({});
    for (int i = 0; i < 50 && drawn; i++) { { std::lock_guard l(mx); if (panels.size() == 1) break; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); CHECK(i < 49); }
    host_players({{"Spotify.exe", "Again", "", true, false, false, false}});
    CHECK(panel("Again/"));
    host_click(mine + 2);
    CHECK(has("PANCLIC 2 true"));
    host_click(find("pan"));
    CHECK(has("PAN5 Error"));
    host_enable("music-controls", false);
    CHECK(has("[music-controls] retire"));
    { std::lock_guard l(mx); CHECK_LOCKED(panels.empty() && logs.find("[music-controls] erreur") == std::string::npos); }
    fs::remove_all(m / "ok");
    CHECK(has("[ok] retire") && !find("n=2"));
    for (int i = 0; i < 30; i++) { { std::lock_guard l(mx); if (std::none_of(mods.begin(), mods.end(), [](auto &x) { return x.id == "ok"; })) break; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); CHECK(i < 29); }
    { std::lock_guard l(mx); CHECK(logs.find("JAMAIS") == std::string::npos); }
    host_stop();
    t.join();
    std::cout << "moteur des mods : OK\n";
}
