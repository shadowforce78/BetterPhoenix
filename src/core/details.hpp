// Text that mods add to the tooltip of a server: its owner, its age, its members...
// Mods only choose the lines. The values are read and drawn here, on the interface thread, and never reach JavaScript.
#pragma once
#include "../common/patch.hpp"
#include "host.hpp"

struct DetailFormat // how the user's Windows writes them; an empty answer leaves the line out
{
    std::string (*number)(uint64_t);
    std::string (*date)(int64_t milliseconds); // since 1970
    std::string (*language)(const std::string &code); // "fr" -> "French"
};
void details_init(const bp::Offsets &o, uint64_t base, bp::Cave *cave, const DetailFormat &format);
// The entry of a server in the table of the locked state, or null. Its fields are the srv_ ones of the offsets
const uint8_t *server_entry(const bp::Offsets &o, const uint8_t *state, uint64_t id);
// Name of someone Discord already knows, or empty: nothing is asked to the network
std::string user_name(const bp::Offsets &o, uint64_t base, const uint8_t *state, uint64_t id);
bool details_known();                               // false: not possible in this version of Discord. Else Cave::tooltip is ready
void details_set(const std::vector<Detail> &lines); // mod thread, does not block. Seen the next time a tooltip is drawn
