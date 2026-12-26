// stream_channels.hpp: whose each of the port's stream channels is (ezbgm.cpp has 16; the game itself opens channel 1 alone). Jep, 2026-12-20.
//   1                  the world's: an event's voice
//   2 + row            the player's Ridepod's voice on a floor (players ridepod_voice.cpp); in a town, where no Ridepod speaks, its own talk's
//   the top ones down  a stream of a player's own menu (view own_sound.cpp), one a player row; past four players the rows share what is left
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

inline constexpr int kStreamChannels = 16;
inline constexpr int kWorldStream = 1;
inline constexpr int kFirstRidepodStream = 2;
inline constexpr int kOwnStreams = kStreamChannels - kFirstRidepodStream - kMaxPlayers;
static_assert(kOwnStreams > 0, "every player's Ridepod has a channel, and an own menu one beside them");

constexpr int RidepodStreamOf(PlayerNo player) {
    return kFirstRidepodStream + player.row();
}
constexpr int TalkStreamOf(PlayerNo player) {
    return RidepodStreamOf(player);
}
constexpr int OwnStreamOf(PlayerNo player) {
    return kStreamChannels - 1 - player.row() % kOwnStreams;
}

} // namespace coop
