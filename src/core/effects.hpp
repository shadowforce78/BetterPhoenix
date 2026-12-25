#pragma once
#include <filesystem>
#include <windows.h>
void effects_start(HWND discord);
void effects_rain(const std::filesystem::path &image, int count, int size); // depuis n'importe quel thread
