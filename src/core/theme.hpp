// Custom themes: Discord reads its colours from our copy of its theme table.
// theme_init, theme_scan: any thread but the interface one. theme_start, theme_refresh: Discord's interface thread.
#pragma once
#include "../common/patch.hpp"
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

struct ThemeInfo
{
    std::string file, name, version, author;
    bool enabled = true; // false: the name of the file starts with "_"
    int direct = 0, mapped = 0; // colours changed, see Css::Result
    uint32_t accent = 0x5865f2, background = 0x1a1a1e, text = 0xdfe0e2; // 0xRRGGBB, with Discord's dark theme
    std::string picture;        // what became of its picture, for the user; empty without one
};

// false when this version of Discord has no known theme code: nothing is patched there
bool theme_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave, std::string &why);
// Reads folder/*.css again if something changed there, true when it did: theme_refresh must follow.
// Files are applied in alphabetical order. Those whose name starts with "_" are listed but not applied.
bool theme_scan(const std::filesystem::path &folder, std::vector<ThemeInfo> &found, const std::function<void(const std::string &)> &log);
// Picture to show behind Discord, from the last theme_scan. Empty without one. Same thread as theme_scan.
std::filesystem::path theme_picture();
// Makes Discord compute its themes again. false: not possible right now, `why` says it, try again later.
// glass: the picture is there, use the translucent colours made for it
bool theme_refresh(std::string &why, bool glass = false);
// Is one of Discord's gradient themes active? They compute their own colours. -1: cannot tell right now
int theme_gradient();
