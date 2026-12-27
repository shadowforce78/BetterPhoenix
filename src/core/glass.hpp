// The picture of a theme, behind Discord.
// Discord draws its window on a transparent surface when its own setting says so. Two steps:
//  1. themes thread: our DirectComposition layer, with the picture, goes under Discord's in the same window
//  2. Discord's interface thread: its window becomes transparent, and the theme with translucent colours is published
// Going back is the same in reverse.
#pragma once
#include "../common/locate.hpp"
#include <filesystem>
#include <functional>
#include <string>
#include <windows.h>

// ---- themes thread, which must handle its window messages (glass_wait does)
// `changed` is called when Discord's windows need step 2: always on this thread
void glass_start(const bp::Offsets &o, HWND discord, std::function<void(const std::string &)> log, std::function<void()> changed);
// Shows this picture, or none when the path is empty. false: not possible, the log says why.
bool glass_show(const std::filesystem::path &picture);
// Waits for the handle (may be null), the time in ms, or a message
DWORD glass_wait(HANDLE h, DWORD ms);

// ---- Discord's interface thread
// Makes the windows that have a picture transparent. true when the main one is.
bool glass_open(uint64_t base);
// Makes them opaque again
void glass_close(uint64_t base);
