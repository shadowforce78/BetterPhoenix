// Installs, updates and removes in a temporary folder, with its own registry key: the real BetterPhoenix is left alone. Windows only.
//   setup_test --watcher <name>   is started by the test: stands for BetterPhoenix.exe --watch
#include "../src/loader/setup.hpp"
#include <cstdio>
#include <map>
#include <string>

namespace fs = std::filesystem;
int g_bad = 0;
#define CHECK(x) ((x) ? (void)0 : (void)(printf("%s:%d: %s\n", __FILE__, __LINE__, #x), g_bad++))

std::string read(const fs::path &p)
{
    std::string s;
    return setup::read_file(p, s) ? s : "(none)";
}
std::wstring run_line(const setup::Places &p)
{
    wchar_t b[600] = L"";
    DWORD n = sizeof b;
    return RegGetValueW(HKEY_CURRENT_USER, p.run_key.c_str(), p.run_name.c_str(), RRF_RT_REG_SZ, nullptr, b, &n) ? L"" : b;
}

int wmain(int argc, wchar_t **argv)
{
    setup::Places p;
    if (argc == 3)
    {
        p.watcher = argv[2];
        setup::Watcher me(p);
        return !me.alone() ? 3 : WaitForSingleObject(me.stop(), 20000) == WAIT_OBJECT_0 ? 0 : 4;
    }
    wchar_t temp[MAX_PATH] = L"", self[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, temp);
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const std::wstring id = std::to_wstring(GetCurrentProcessId());
    const fs::path root = fs::path(temp) / (L"BetterPhoenix test \u00e9 " + id), zip = root / L"zip", v2 = root / L"v2";
    p = {root / L"home", root / L"menu" / L"BetterPhoenix.lnk", L"Software\\BetterPhoenixTest" + id, L"BetterPhoenix", L"Local\\BetterPhoenixTest" + id, false};
    auto put = [](const fs::path &f, const std::string &s) { CHECK(setup::write_file(f, s)); };
    std::string why;
    std::error_code ec;

    // the zip opened without being extracted: only the exe is there
    put(zip / "BetterPhoenix.exe", "exe 1");
    CHECK(!setup::install(p, zip, "1.0.0", why) && why.find("Extract the whole zip") != why.npos && !fs::exists(p.home));
    CHECK(!setup::uninstall(p, true, why));

    // first install: what the user made next to the exe comes along
    for (auto &[f, s] : std::map<std::string, std::string>{{"betterphoenix.dll", "dll 1"}, {"README.md", "r"}, {"docs/a.md", "a"}, {"mods/one/index.js", "one 1"}, {"mods/_two/index.js", "two 1"},
                                                            {"mods/mine/index.js", "mine"}, {"themes/t.css", "t"}, {"data/one.json", "{}"}, {"secret.txt", "not ours"}})
        put(zip / f, s);
    why.clear();
    CHECK(setup::install(p, zip, "1.0.0-beta.1", why) && why.empty());
    CHECK(setup::installed_version(p) == "1.0.0-beta.1" && read(p.home / "BetterPhoenix.exe") == "exe 1" && read(p.home / "docs/a.md") == "a");
    CHECK(read(p.home / "mods/mine/index.js") == "mine" && read(p.home / "mods/_two/index.js") == "two 1" && read(p.home / "themes/t.css") == "t" && read(p.home / "data/one.json") == "{}");
    CHECK(!fs::exists(p.home / "secret.txt") && fs::exists(p.shortcut));
    CHECK(run_line(p) == L"\"" + (p.home / "BetterPhoenix.exe").wstring() + L"\" --watch");

    // update, with the exe running and the DLL loaded; one mod disabled, one changed by the user, one of theirs
    fs::remove(p.home / "BetterPhoenix.exe"), fs::copy_file(self, p.home / "BetterPhoenix.exe", ec);
    fs::remove(p.home / "betterphoenix.dll"), fs::copy_file(L"C:\\Windows\\System32\\version.dll", p.home / "betterphoenix.dll", ec);
    std::wstring line = L"x --watcher " + p.watcher;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW((p.home / "BetterPhoenix.exe").c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
    HMODULE dll = LoadLibraryW((p.home / "betterphoenix.dll").c_str());
    CHECK(dll);
    for (int i = 0; i < 100 && !setup::watching(p); i++)
        Sleep(50);
    CHECK(setup::watching(p) && !setup::Watcher(p).alone());
    fs::rename(p.home / "mods/one", p.home / "mods/_one");
    put(p.home / "themes/t.css", "changed"), put(p.home / "data/one.json", "{1}");
    for (auto &[f, s] : std::map<std::string, std::string>{{"BetterPhoenix.exe", "exe 2"}, {"betterphoenix.dll", "dll 2"}, {"mods/one/index.js", "one 2"}, {"mods/one/new.js", "new"},
                                                            {"mods/two/index.js", "two 2"}, {"mods/mine/index.js", "not mine"}, {"mods/other/index.js", "other"}, {"themes/t.css", "t2"}, {"themes/u.css", "u"}})
        put(v2 / f, s);
    CHECK(setup::install(p, v2, "1.0.0-beta.2", why) && why.empty());
    DWORD code = 9;
    CHECK(WaitForSingleObject(pi.hProcess, 5000) == WAIT_OBJECT_0 && GetExitCodeProcess(pi.hProcess, &code) && code == 0); // it was asked to stop
    CHECK(!setup::watching(p) && setup::installed_version(p) == "1.0.0-beta.2");
    CHECK(read(p.home / "BetterPhoenix.exe") == "exe 2" && read(p.home / "betterphoenix.dll") == "dll 2");
    CHECK(read(p.home / "mods/_one/index.js") == "one 2" && read(p.home / "mods/_one/new.js") == "new" && !fs::exists(p.home / "mods/one"));
    CHECK(read(p.home / "mods/_two/index.js") == "two 2" && !fs::exists(p.home / "mods/two"));
    CHECK(read(p.home / "mods/mine/index.js") == "mine" && !fs::exists(p.home / "mods/other"));
    CHECK(read(p.home / "themes/t.css") == "changed" && !fs::exists(p.home / "themes/u.css") && read(p.home / "data/one.json") == "{1}");
    auto old = [&]
    {
        int n = 0;
        for (auto &e : fs::directory_iterator(p.home))
            n += e.path().filename().wstring().find(L".old-") != std::wstring::npos;
        return n;
    };
    CHECK(old() == 1); // the DLL, still loaded
    FreeLibrary(dll);
    setup::clean(p);
    CHECK(old() == 0);

    // from its own folder, then removed while keeping the user's files
    CHECK(setup::install(p, p.home, "1.0.0-beta.2", why) && read(p.home / "BetterPhoenix.exe") == "exe 2");
    put(p.home / "offsets/x.txt", "x"), put(p.home / "betterphoenix.log", "l"), put(p.home / "notes.txt", "the user's");
    CHECK(setup::uninstall(p, false, why) && why.empty());
    CHECK(setup::installed_version(p).empty() && run_line(p).empty() && !fs::exists(p.shortcut));
    int left = 0;
    for (auto &e : fs::directory_iterator(p.home))
        left += e.path().filename() != "mods" && e.path().filename() != "themes" && e.path().filename() != "data" && e.path().filename() != "notes.txt";
    CHECK(left == 0 && read(p.home / "mods/mine/index.js") == "mine" && read(p.home / "notes.txt") == "the user's");
    // installed again: the kept files are used
    CHECK(setup::install(p, v2, "1.0.0-beta.2", why) && read(p.home / "mods/mine/index.js") == "mine" && read(p.home / "themes/t.css") == "changed");
    fs::remove(p.home / "notes.txt");
    for (const char *f : {"mods", "themes", "data"}) // this test does not fill the recycle bin
        fs::remove_all(p.home / f);
    CHECK(setup::uninstall(p, true, why) && !fs::exists(p.home));

    // SHA-256 of FIPS 180-2, extraction
    CHECK(setup::sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    code = 1;
    CHECK(setup::run(L"C:\\Windows\\System32\\tar.exe", L"-a -cf \"" + (root / "x.zip").wstring() + L"\" -C \"" + v2.wstring() + L"\" mods", 20000, code) && !code);
    CHECK(setup::unzip(root / "x.zip", root / "out") && read(root / "out/mods/one/index.js") == "one 2");
    put(root / "bad.zip", "not a zip");
    CHECK(!setup::unzip(root / "bad.zip", root / "out2"));

    CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
    RegDeleteTreeW(HKEY_CURRENT_USER, p.run_key.c_str());
    fs::remove_all(root, ec);
    puts(g_bad ? "setup_test: ECHEC" : "setup_test: OK");
    return g_bad != 0;
}
