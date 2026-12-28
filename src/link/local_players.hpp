// local_players.hpp: the players on this PC past the first, on the link's frame (local-seats). Jep, 2026-12-28.
#pragma once

struct INIT_LOOP_ARG;

namespace coop::link {

// Once a frame (CoopSeamFramePads): the lobby's own players, each controller by itself.
void LocalPlayersFrame();

// This copy is the game of a player who picked everything in the host's lobby on this PC (DC1 SplitStartSession's view): no logos, no title.
// It says those picks to the host, sits, and arrives with the host's Start. False: a copy like any other. DC2_LOCAL_JOIN, _PROFILE, _HERO
// and _LANGUAGE are the host copy's word to it (present\local_games.cpp).
bool HandedSeatStart(int *loop_no, INIT_LOOP_ARG *arg);

} // namespace coop::link
