#include "setup.hpp"
#include <bcrypt.h>
#include <shellapi.h>
#include <shlobj.h>
#include <vector>

namespace fs = std::filesystem;
namespace
{
#ifndef BP_MODS // names of the mods of the archive, set by tools/build.py
#define BP_MODS ""
#endif
    constexpr const wchar_t *kExe = L"BetterPhoenix.exe", *kDll = L"betterphoenix.dll", *kVersion = L"version.txt";
    constexpr const wchar_t *kFiles[] = {kExe, kDll, L"phoenix.d.ts", L"README.md", L"LICENSE"};
    constexpr const wchar_t *kFolders[] = {L"docs", L"licenses"};
    constexpr const wchar_t *kUser[] = {L"mods", L"themes", L"data"};

    std::string u8(const fs::path &p)
    {
        const std::u8string s = p.u8string();
        return {s.begin(), s.end()};
    }
    bool official(const std::wstring &mod)
    {
        const std::string all = "," BP_MODS ",";
        return all.find("," + u8(mod) + ",") != all.npos;
    }
    fs::path aside(const fs::path &p)
    {
        static unsigned n = 0;
        return fs::path(p) += L".old-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(n++);
    }
    // Windows lets a program or a DLL in use be renamed, not replaced
    bool put(const fs::path &from, const fs::path &to)
    {
        std::string now, before;
        std::error_code ec;
        if (!setup::read_file(from, now))
            return false;
        if (setup::read_file(to, before) && before == now)
            return true; // left alone, so that a mod which did not change is not reloaded
        if (setup::write_file(to, now))
            return true;
        const fs::path old = aside(to);
        if (!MoveFileExW(to.c_str(), old.c_str(), 0))
            return false;
        if (setup::write_file(to, now))
            return true;
        MoveFileExW(old.c_str(), to.c_str(), 0);
        return false;
    }
    bool put_folder(const fs::path &from, const fs::path &to)
    {
        std::error_code ec;
        for (fs::recursive_directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && !put(it->path(), to / it->path().lexically_relative(from)))
                return false;
        return !ec;
    }
    // Both names of a mod or of a theme: with "_" in front, it is disabled
    std::wstring enabled(const std::wstring &name) { return name.substr(name.starts_with(L'_')); }
    fs::path present(const fs::path &folder, const std::wstring &name)
    {
        std::error_code ec;
        for (const std::wstring &n : {enabled(name), L"_" + enabled(name)})
            if (fs::exists(folder / n, ec))
                return folder / n;
        return {};
    }
    bool put_mods(const fs::path &from, const fs::path &to, bool ours) // the mods of the archive, or the others
    {
        std::error_code ec;
        for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec))
        {
            const std::wstring name = it->path().filename().wstring();
            const fs::path there = present(to, name);
            if (!it->is_directory(ec) || official(enabled(name)) != ours || (!ours && !there.empty()))
                continue;
            if (!put_folder(it->path(), there.empty() ? to / name : there))
                return false;
        }
        return !ec;
    }
    bool bring(const fs::path &from, const fs::path &to) // only what is not there yet
    {
        std::error_code ec;
        for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && present(to, it->path().filename().wstring()).empty() && !put(it->path(), to / it->path().filename()))
                return false;
        return true;
    }

    bool set_run(const setup::Places &p)
    {
        const std::wstring line = L"\"" + (p.home / kExe).wstring() + L"\" --watch";
        return !RegSetKeyValueW(HKEY_CURRENT_USER, p.run_key.c_str(), p.run_name.c_str(), REG_SZ, line.c_str(), (DWORD)((line.size() + 1) * sizeof(wchar_t)));
    }
    bool make_shortcut(const setup::Places &p)
    {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IShellLinkW *link = nullptr;
        IPersistFile *file = nullptr;
        std::error_code ec;
        fs::create_directories(p.shortcut.parent_path(), ec);
        const bool ok = SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void **)&link)) &&
                        SUCCEEDED(link->SetPath((p.home / kExe).c_str())) && SUCCEEDED(link->SetWorkingDirectory(p.home.c_str())) &&
                        SUCCEEDED(link->SetDescription(L"Install, update or remove BetterPhoenix")) &&
                        SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void **)&file)) && SUCCEEDED(file->Save(p.shortcut.c_str(), TRUE));
        if (file)
            file->Release();
        if (link)
            link->Release();
        if (SUCCEEDED(com))
            CoUninitialize();
        return ok;
    }

    bool remove_file(const fs::path &p) // a file in use goes to the temporary folder, which Windows cleans
    {
        std::error_code ec;
        if (!fs::exists(p, ec) || DeleteFileW(p.c_str()))
            return true;
        wchar_t temp[MAX_PATH + 1] = L"";
        GetTempPathW(MAX_PATH + 1, temp);
        return MoveFileExW(p.c_str(), aside(fs::path(temp) / p.filename()).c_str(), 0);
    }
    bool recycle(const fs::path &p)
    {
        std::error_code ec;
        if (!fs::exists(p, ec))
            return true;
        std::wstring from = p.wstring();
        from.push_back(0); // a list, ended by an empty name
        SHFILEOPSTRUCTW o{};
        o.wFunc = FO_DELETE, o.pFrom = from.c_str(), o.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
        return !SHFileOperationW(&o) && !o.fAnyOperationsAborted;
    }
} // namespace

namespace setup
{
    bool read_file(const fs::path &p, std::string &s)
    {
        s.clear();
        FILE *f = _wfopen(p.c_str(), L"rb");
        if (!f)
            return false;
        char b[16384];
        for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;)
            s.append(b, n);
        const bool ok = !ferror(f);
        fclose(f);
        return ok;
    }
    bool write_file(const fs::path &p, const std::string &s) // written next to its place, then renamed: never half a file
    {
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
        const fs::path tmp = fs::path(p) += L".tmp";
        FILE *f = _wfopen(tmp.c_str(), L"wb");
        bool ok = f && fwrite(s.data(), 1, s.size(), f) == s.size();
        ok = f && !fclose(f) && ok;
        if (ok && MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING))
            return true;
        DeleteFileW(tmp.c_str());
        return false;
    }

    Places places()
    {
#ifdef BP_TEST // never set by tools/build.py: tries the window without installing anything
        if (const wchar_t *home = _wgetenv(L"BP_TEST_HOME"))
            return {home, fs::path(home).parent_path() / L"menu" / L"BetterPhoenix.lnk", L"Software\\BetterPhoenixTest", L"BetterPhoenix", L"Local\\BetterPhoenixTest", false};
#endif
        auto folder = [](REFKNOWNFOLDERID id)
        {
            PWSTR p = nullptr;
            fs::path r;
            if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)))
                r = p;
            CoTaskMemFree(p);
            return r;
        };
        return {folder(FOLDERID_LocalAppData) / L"BetterPhoenix", folder(FOLDERID_Programs) / L"BetterPhoenix.lnk",
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", L"BetterPhoenix", L"Local\\BetterPhoenix_watcher"};
    }
    std::string installed_version(const Places &p)
    {
        std::string v;
        std::error_code ec;
        if (!fs::exists(p.home / kExe, ec) || !read_file(p.home / kVersion, v))
            return "";
        return v.substr(0, std::min<size_t>(v.find_first_of("\r\n"), 40));
    }

    Watcher::Watcher(const Places &p)
    {
        mutex_ = CreateMutexW(nullptr, FALSE, p.watcher.c_str());
        if (mutex_ && GetLastError() != ERROR_ALREADY_EXISTS)
            stop_ = CreateEventW(nullptr, TRUE, FALSE, (p.watcher + L"_stop").c_str());
        if (stop_)
            ResetEvent(stop_);
    }
    Watcher::~Watcher()
    {
        for (HANDLE h : {stop_, mutex_})
            if (h)
                CloseHandle(h);
    }
    bool watching(const Places &p)
    {
        HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, p.watcher.c_str());
        if (m)
            CloseHandle(m);
        return m != nullptr;
    }
    bool stop_watcher(const Places &p)
    {
        for (int i = 0; i < 450; i++, Sleep(100)) // it may be starting the mods of a Discord that just opened
        {
            if (!watching(p))
                return true;
            if (HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, (p.watcher + L"_stop").c_str()))
                SetEvent(e), CloseHandle(e);
        }
        return false;
    }
    bool run(const fs::path &exe, const std::wstring &arguments, DWORD wait, DWORD &code)
    {
        std::wstring line = L"\"" + exe.wstring() + L"\" " + arguments;
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, exe.parent_path().c_str(), &si, &pi))
            return false;
        const bool ok = !wait || (WaitForSingleObject(pi.hProcess, wait) == WAIT_OBJECT_0 && GetExitCodeProcess(pi.hProcess, &code));
        CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
        return ok;
    }
    bool start_watcher(const Places &p)
    {
        DWORD code = 0;
        return !p.start || run(p.home / kExe, L"--watch", 0, code);
    }
    void clean(const Places &p)
    {
        std::error_code ec;
        std::vector<fs::path> old;
        for (fs::directory_iterator it(p.home, ec), end; !ec && it != end; it.increment(ec))
            if (it->path().filename().wstring().find(L".old-") != std::wstring::npos)
                old.push_back(it->path());
        for (auto &o : old)
            DeleteFileW(o.c_str()); // still in use: next time
    }

    bool install(const Places &p, const fs::path &from, const std::string &version, std::string &why)
    {
        std::error_code ec;
        if (p.home.empty() || p.home.is_relative())
            return why = "Windows did not say where to install.", false;
        if (!fs::exists(from / kExe, ec) || !fs::exists(from / kDll, ec) || !fs::is_directory(from / L"mods", ec))
            return why = "Some files are missing next to BetterPhoenix.exe. Extract the whole zip first, then run it from there.", false;
        const bool first = installed_version(p).empty(), same = fs::equivalent(from, p.home, ec);
        if (!stop_watcher(p))
            return why = "BetterPhoenix is busy. Try again in a moment.", false;
        bool ok = true;
        if (!same)
        {
            for (const wchar_t *f : kFiles)
                ok = ok && (!fs::exists(from / f, ec) || put(from / f, p.home / f));
            for (const wchar_t *f : kFolders)
                ok = ok && (!fs::is_directory(from / f, ec) || put_folder(from / f, p.home / f));
            ok = ok && put_mods(from / L"mods", p.home / L"mods", true) && (!first || bring_user_files(p, from));
        }
        if (!ok || !write_file(p.home / kVersion, version + "\n"))
            why = "Cannot write in " + u8(p.home) + ". An antivirus may be blocking it.";
        else if (!set_run(p))
            why = "Windows refused to start BetterPhoenix with your session.", ok = false;
        else if (!make_shortcut(p))
            why = "Cannot create the shortcut in the Start menu.", ok = false;
        clean(p);
        if (!installed_version(p).empty() && !start_watcher(p) && ok)
            why = "BetterPhoenix is installed but did not start. An antivirus may be blocking it.", ok = false;
        return ok && why.empty();
    }

    bool bring_user_files(const Places &p, const fs::path &from)
    {
        std::error_code ec;
        if (!fs::exists(from / kDll, ec) || fs::equivalent(from, p.home, ec)) // not a folder of BetterPhoenix: "mods" may be something else
            return true;
        return put_mods(from / L"mods", p.home / L"mods", false) && bring(from / L"themes", p.home / L"themes") && bring(from / L"data", p.home / L"data");
    }

    bool uninstall(const Places &p, bool user_files, std::string &why)
    {
        std::error_code ec;
        if (installed_version(p).empty())
            return why = "BetterPhoenix is not installed.", false;
        RegDeleteKeyValueW(HKEY_CURRENT_USER, p.run_key.c_str(), p.run_name.c_str()); // first: whatever happens, it no longer starts
        if (!stop_watcher(p))
            return why = "BetterPhoenix is busy. Try again in a moment.", false;
        SetCurrentDirectoryW(p.home.root_path().c_str()); // a current folder cannot be removed
        clean(p);
        bool ok = remove_file(p.shortcut);
        std::vector<fs::path> files; // only what BetterPhoenix wrote: the user may have put something else here
        for (const wchar_t *f : kFiles)
            files.push_back(p.home / f);
        files.push_back(p.home / L"betterphoenix.log");
        for (fs::directory_iterator it(p.home, ec), end; !ec && it != end; it.increment(ec))
            if (it->path().filename().wstring().find(L".old-") != std::wstring::npos)
                files.push_back(it->path());
        for (auto &f : files)
            ok = remove_file(f) && ok;
        for (const wchar_t *f : {L"docs", L"licenses", L"offsets", L"update"})
            fs::remove_all(p.home / f, ec), ok = ok && !ec;
        if (user_files)
            for (const wchar_t *f : kUser)
                ok = recycle(p.home / f) && ok;
        ok = remove_file(p.home / kVersion) && ok;
        fs::remove(p.home, ec); // only if it is empty
        if (!ok)
            why = "Some files could not be removed. Delete this folder after closing Discord: " + u8(p.home);
        return ok;
    }

    std::string sha256(const std::string &s)
    {
        UCHAR h[32];
        if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)s.data(), (ULONG)s.size(), h, sizeof h))
            return "";
        std::string r;
        for (UCHAR c : h)
            r += "0123456789abcdef"[c >> 4], r += "0123456789abcdef"[c & 15];
        return r;
    }
    bool unzip(const fs::path &zip, const fs::path &to) // tar comes with Windows 10; it refuses to write outside of the folder
    {
        wchar_t system[MAX_PATH] = L"";
        GetSystemDirectoryW(system, MAX_PATH);
        std::error_code ec;
        fs::create_directories(to, ec);
        DWORD code = 1;
        return run(fs::path(system) / L"tar.exe", L"-xf \"" + zip.wstring() + L"\" -C \"" + to.wstring() + L"\"", 60000, code) && !code;
    }
} // namespace setup
