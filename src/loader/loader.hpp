// Shared by main.cpp (command line, watcher, update) and window.cpp.
#pragma once
#include <filesystem>
#include <string>
#include <windows.h>

struct Target
{
    HWND window = nullptr;
    DWORD pid = 0;
    std::filesystem::path exe;
};
Target find();                    // the Discord that is open, if any
std::filesystem::path installed(); // Discord.exe of the newest version on this computer
bool already(DWORD pid);          // the mods are in this Discord

std::string utf8(const std::wstring &);
std::wstring wide(const std::string &);

// Looks for a newer release. False: `why` says what went wrong. `version` stays empty when there is nothing newer.
bool check_update(std::string &version, std::string &why);
// Downloads the newest release, checks it, installs it. `version` is the installed one afterwards.
bool install_newest(std::string &version, std::string &why);

extern const char *const kVersion; // "dev" unless built with tools/build.py --package
int window_main(bool updated); // true: opened by the version that was just replaced, or by the installer
