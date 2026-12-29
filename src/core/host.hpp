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

// Permissions in the menu of a right click on a member or a channel. The mod gives the texts, and never sees the answers.
constexpr const char *kPermissionNames[] = {"CREATE_INSTANT_INVITE", "KICK_MEMBERS", "BAN_MEMBERS", "ADMINISTRATOR", "MANAGE_CHANNELS", "MANAGE_GUILD",
    "ADD_REACTIONS", "VIEW_AUDIT_LOG", "PRIORITY_SPEAKER", "STREAM", "VIEW_CHANNEL", "SEND_MESSAGES", "SEND_TTS_MESSAGES", "MANAGE_MESSAGES",
    "EMBED_LINKS", "ATTACH_FILES", "READ_MESSAGE_HISTORY", "MENTION_EVERYONE", "USE_EXTERNAL_EMOJIS", "VIEW_GUILD_INSIGHTS", "CONNECT", "SPEAK",
    "MUTE_MEMBERS", "DEAFEN_MEMBERS", "MOVE_MEMBERS", "USE_VAD", "CHANGE_NICKNAME", "MANAGE_NICKNAMES", "MANAGE_ROLES", "MANAGE_WEBHOOKS",
    "MANAGE_GUILD_EXPRESSIONS", "USE_APPLICATION_COMMANDS", "REQUEST_TO_SPEAK", "MANAGE_EVENTS", "MANAGE_THREADS", "CREATE_PUBLIC_THREADS",
    "CREATE_PRIVATE_THREADS", "USE_EXTERNAL_STICKERS", "SEND_MESSAGES_IN_THREADS", "USE_EMBEDDED_ACTIVITIES", "MODERATE_MEMBERS",
    "VIEW_CREATOR_MONETIZATION_ANALYTICS", "USE_SOUNDBOARD", "CREATE_GUILD_EXPRESSIONS", "CREATE_EVENTS", "USE_EXTERNAL_SOUNDS", "SEND_VOICE_MESSAGES",
    "", "SET_VOICE_CHANNEL_STATUS", "SEND_POLLS", "USE_EXTERNAL_APPS", "PIN_MESSAGES", "BYPASS_SLOWMODE"}; // Discord's numbers; 47 is not used
static_assert(sizeof kPermissionNames / sizeof *kPermissionNames == 53);
struct PermissionGroup
{
    std::string label;
    std::vector<std::pair<uint8_t, std::string>> names; // number of a permission, and how to write it
};
struct PermissionsMenu
{
    std::string label, owner, administrator, unknown, none, roles, allowed, denied, same;
    std::vector<PermissionGroup> groups;
};

// Something that plays music or a video on this computer, as Windows describes it.
struct Player
{
    std::string app; // Windows' name for the program: "Spotify.exe"
    std::string title, artist;
    bool playing, can_toggle, can_next, can_previous;
    bool operator==(const Player &) const = default;
};
enum class MediaCommand : uint8_t { kToggle, kNext, kPrevious };

// A small line of text with buttons, above the microphone.
constexpr size_t kMaxPanels = 3, kMaxPanelButtons = 5; // panels in total, buttons for each
constexpr int kMaxSplit = 5; // messages that one press of Enter may send
struct PanelButton
{
    std::string label;
    uint16_t icon;
    bool danger;
};
struct Panel
{
    std::string title, text;
    std::vector<PanelButton> buttons;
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
    // the menu of a member; empty when it is not available. Null removes it. Must not block
    std::function<void(const PermissionsMenu *)> set_permissions;
    // a text that is too long is sent in several messages, count at most; 0: off. Empty when it is not available. Must not block
    std::function<void(int count)> set_split;
    // panels; both empty when this version of Discord has no place for them. id 0 adds one: the answer is its id, 0 when there is
    // no room. The buttons of a panel have the numbers that follow its id. No panel: removes it
    std::function<uint32_t(uint32_t id, const Panel *)> set_panel;
    // music and videos; empty when not available. The first call starts watching: the answers come through host_players
    std::function<void()> watch_media;
    std::function<void(const std::string &app, MediaCommand)> media_command; // must not block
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
void host_players(const std::vector<Player> &all); // answer to watch_media, each time something changes. Any thread, does not block
void host_activity(int state); // 1 shared, 0 hidden, -1 unknown. Any thread, does not block
// Enables or disables a mod, by renaming its folder: "_" in front means disabled. Any thread, does not block
void host_enable(const std::string &id, bool on);
void host_stop();
