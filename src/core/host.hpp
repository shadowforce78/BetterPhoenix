// Le moteur des mods : un environnement QuickJS isole par mod, tous sur un meme thread. Portable.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

struct ModInfo
{
    std::string id, name, version, author, description; // id: name of the folder, "_" included when the mod is disabled
    bool running = false, enabled = true;
    bool operator==(const ModInfo &) const = default;
};

// A line in the tooltip of a server: some text around a value that the mod never sees.
enum class DetailKind : uint8_t { kOwner, kCreated, kJoined, kMembers, kChannels, kRoles, kBoosts, kLanguage, kCount };
constexpr const char *kDetailNames[] = {"owner", "created", "joined", "members", "channels", "roles", "boosts", "language"};
static_assert(sizeof kDetailNames / sizeof *kDetailNames == (size_t)DetailKind::kCount);
struct Detail
{
    DetailKind kind;
    std::string before, after;
};

struct Platform
{
    std::function<void(const std::string &)> log;
    std::function<uint32_t(const std::string &label, uint16_t icon)> add_button;
    std::function<bool(uint32_t, const std::string &label, uint16_t icon)> update_button;
    std::function<void(uint32_t)> remove_button;
    // next to the microphone; their ids have the highest bit set. All empty when this version of Discord has no such place
    std::function<uint32_t(const std::string &label, uint16_t icon, bool danger)> add_account_button, add_top_button; // empty: not available
    std::function<bool(uint32_t, const std::string &label, uint16_t icon, bool danger)> update_account_button;
    std::function<void(uint32_t)> remove_account_button;
    // "Share my activity"; empty when it is not available. The answer comes back through host_activity
    std::function<void(bool shared)> set_activity;
    // marks every server as read; empty when it is not available. Must not block: the answer comes back through host_marked
    std::function<void()> mark_read;
    // hides "X is typing..." from the others, or not; empty when it is not available. Must not block
    std::function<void(bool hidden)> hide_typing;
    // lines of all the mods in the tooltips of the servers; empty when it is not available. Must not block
    std::function<void(const std::vector<Detail> &)> set_details;
    std::function<void(const std::filesystem::path &image, int count, int size)> rain;
    std::function<void(const std::vector<ModInfo> &)> mods_changed; // optional, called on the mod thread
    std::function<void(const std::string &)> mods_switched; // optional: answer to host_enable, empty when it worked
    std::vector<std::string> icons;
    std::string discord_version;
};

// charge tous les mods, puis on_ready, puis boucle jusqu'a host_stop. A lancer sur son propre thread.
void host_run(const std::filesystem::path &mods, const std::filesystem::path &data, Platform platform,
              const std::function<void()> &on_ready);
void host_click(uint32_t button); // depuis n'importe quel thread, ne bloque pas
void host_marked(int count); // answer to mark_read: how many things were unread, -1 when it failed. Any thread, does not block
void host_activity(int state); // 1 shared, 0 hidden, -1 unknown. Any thread, does not block
// Enables or disables a mod, by renaming its folder: "_" in front means disabled. Any thread, does not block
void host_enable(const std::string &id, bool on);
void host_stop();
