// Teste le moteur des mods sans Discord : isolation, erreurs, minuteries, stockage, rechargement.
#include "../src/core/host.hpp"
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
static int rains;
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
    mk("_off", "console.log('JAMAIS')");
    mk("Majuscule", "console.log('JAMAIS')");
    Platform p;
    uint32_t next = 0;
    p.log = [](const std::string &s) { std::lock_guard l(mx); logs += s + "\n"; };
    p.add_button = [&](const std::string &l, uint16_t i) { std::lock_guard g(mx); btn[++next] = l + "/" + std::to_string(i); return next; };
    p.update_button = [](uint32_t b, const std::string &l, uint16_t i) { std::lock_guard g(mx); btn[b] = l + "/" + std::to_string(i); return true; };
    p.remove_button = [](uint32_t b) { std::lock_guard g(mx); btn.erase(b); };
    p.rain = [](const fs::path &, int, int) { rains++; };
    p.mods_changed = [](const std::vector<ModInfo> &m) { std::lock_guard l(mx); mods = m; };
    p.icons = {"PuzzlePiece", "Star"};
    p.discord_version = "2.0.1";
    std::thread t([&] { host_run(m, d / "data", p, [] { std::lock_guard l(mx); logs += "PRET\n"; }); });
    CHECK(has("PRET"));
    CHECK(has("[ok] info : await ok ok 2") && has("timeout ok") && has("interval ok") && has("[ok] charge : T 1.0"));
    CHECK(has("[boucle] erreur : bloque") && !find("mort"));
    CHECK(has("[memoire] erreur : InternalError: out of memory") && has("[recursion] erreur : RangeError") && has("[syntaxe] erreur : SyntaxError"));
    { std::lock_guard l(mx); for (auto x : {"[syntaxe] charge", "[memoire] charge", "[recursion] charge", "[boucle] charge", "[api2] charge"}) if (logs.find(x) != std::string::npos) { std::cout << x << std::endl; _Exit(1); } }
    CHECK(has("REFUS1") && has("REFUS2") && has("REFUS3") && has("GLOB undefined undefined undefined undefined") && has("GEL ok") && has("ICONE"));
    CHECK(has("[rejet] erreur : Error: oups") && has("dans timer") && has("\"api\": 1 attendu") && has("nom de dossier invalide"));
    CHECK(running("ok", true) && running("boucle", false) && running("api2", false));
    { std::lock_guard l(mx); for (auto &x : mods) { CHECK_LOCKED(x.id != "_off"); if (x.id == "ok") CHECK_LOCKED(x.name == "T" && x.version == "1.0" && x.author.empty()); } }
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
    fs::remove_all(m / "ok");
    CHECK(has("[ok] retire") && !find("n=2"));
    for (int i = 0; i < 30; i++) { { std::lock_guard l(mx); if (std::none_of(mods.begin(), mods.end(), [](auto &x) { return x.id == "ok"; })) break; } std::this_thread::sleep_for(std::chrono::milliseconds(100)); CHECK(i < 29); }
    { std::lock_guard l(mx); CHECK(logs.find("JAMAIS") == std::string::npos); }
    host_stop();
    t.join();
    std::cout << "moteur des mods : OK\n";
}
