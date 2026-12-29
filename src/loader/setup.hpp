// Puts BetterPhoenix in the user's own folder and starts it with Windows, or removes it. Never needs administrator rights
// and never writes in Discord's folder.
#pragma once
#include <filesystem>
#include <string>
#include <windows.h>

namespace setup
{
    struct Places // everything that is written on the computer; the tests use others
    {
        std::filesystem::path home, shortcut;
        std::wstring run_key, run_name; // under HKEY_CURRENT_USER: what Windows starts with the session
        std::wstring watcher;           // name of the mutex held by BetterPhoenix.exe --watch
        bool start = true;
    };
    Places places();

    std::string installed_version(const Places &); // empty: not installed
    // Copies the files that are in `from`. The user's mods, themes and settings already in place are never replaced, and a
    // disabled mod stays disabled.
    bool install(const Places &, const std::filesystem::path &from, const std::string &version, std::string &why);
    // First install only: the mods, themes and settings of a copy that was used from its own folder until now
    bool bring_user_files(const Places &, const std::filesystem::path &from);
    // user_files: also puts the mods, themes and settings in the recycle bin
    bool uninstall(const Places &, bool user_files, std::string &why);

    // The watcher is alone, and stops when it is asked to.
    class Watcher
    {
        HANDLE mutex_ = nullptr, stop_ = nullptr;

      public:
        explicit Watcher(const Places &);
        ~Watcher();
        bool alone() const { return stop_ != nullptr; }
        HANDLE stop() const { return stop_; }
    };
    bool watching(const Places &);
    bool stop_watcher(const Places &);
    bool start_watcher(const Places &);
    void clean(const Places &); // files replaced while they were in use

    std::string sha256(const std::string &);
    bool unzip(const std::filesystem::path &zip, const std::filesystem::path &to);
    bool run(const std::filesystem::path &exe, const std::wstring &arguments, DWORD wait, DWORD &code); // without a window
    bool read_file(const std::filesystem::path &, std::string &);
    bool write_file(const std::filesystem::path &, const std::string &);
} // namespace setup
