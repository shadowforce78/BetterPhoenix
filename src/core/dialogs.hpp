// Small windows of the theme manager. They run on the calling thread, which must not be Discord's.
#pragma once
#include <functional>
#include <string>
#include <windows.h>

// false when the user gives up. text: what is shown at first, then what was typed (UTF-8)
bool ask_text(HWND discord, const wchar_t *title, const wchar_t *question, const wchar_t *button, std::string &text);
// live: called when another colour is shown, before the user accepts it. 0xRRGGBB
bool ask_color(HWND discord, uint32_t &rgb, const std::function<void(uint32_t)> &live);
// filter: as GetOpenFileName wants it
bool ask_file(const wchar_t *title, const wchar_t *filter, std::wstring &path);
std::string clipboard_text(); // UTF-8, empty without text
