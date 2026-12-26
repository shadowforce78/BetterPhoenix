// Le moteur des mods : un environnement QuickJS isole par mod, tous sur un meme thread. Portable.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

struct ModInfo
{
    std::string id, name, version, author;
    bool running = false;
    bool operator==(const ModInfo &) const = default;
};

struct Platform
{
    std::function<void(const std::string &)> log;
    std::function<uint32_t(const std::string &label, uint16_t icon)> add_button;
    std::function<bool(uint32_t, const std::string &label, uint16_t icon)> update_button;
    std::function<void(uint32_t)> remove_button;
    std::function<void(const std::filesystem::path &image, int count, int size)> rain;
    std::function<void(const std::vector<ModInfo> &)> mods_changed; // optional, called on the mod thread
    std::vector<std::string> icons;
    std::string discord_version;
};

// charge tous les mods, puis on_ready, puis boucle jusqu'a host_stop. A lancer sur son propre thread.
void host_run(const std::filesystem::path &mods, const std::filesystem::path &data, Platform platform,
              const std::function<void()> &on_ready);
void host_click(uint32_t button); // depuis n'importe quel thread, ne bloque pas
void host_stop();
