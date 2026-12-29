// The music and videos that Windows knows about: what its own volume panel shows, and the same buttons.
// Works with any player that tells Windows what it plays: Spotify, browsers... No account and no network here.
#pragma once
#include "host.hpp"

// Starts watching, on a thread of its own. changed is called from it with every player, each time something changes.
void media_start(void (*changed)(const std::vector<Player> &));
void media_command(const std::string &app, MediaCommand what); // any thread, does not block
