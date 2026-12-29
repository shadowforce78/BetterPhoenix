// The Themes tab: what it shows, and what its buttons do.
// The buttons only change files of the themes folder; the hot reload does the rest. Everything slow (windows, downloads)
// runs on the manager's own thread.
#pragma once
#include "page.hpp"
#include "theme.hpp"
#include <windows.h>

// changed: the tab must be drawn again. Called on the manager's thread.
void manager_start(const std::filesystem::path &folder, HWND discord, void (*changed)(), void (*log)(const std::string &));
void manager_click(const std::string &action, const std::string &argument); // interface thread
// Content of the tab. note: result of the last reload. gradient: a Discord theme that hides ours is active
std::vector<PageLine> manager_page(const std::vector<ThemeInfo> &themes, const std::string &note, bool gradient);
