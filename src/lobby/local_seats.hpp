// local_seats.hpp: the players on this PC past the first, in the host's lobby (local-seats). Jep, 2026-12-28. DC1's local players
// (coop_lobby_net.ipp StepLocalPads, PickScreen, HandOffLocalSeats): Start on a controller nobody plays with takes the lowest open seat;
// its line asks Split Screen or Multiwindow (Left, Right, Up, Down; Cross; Circle gives the seat back). Split Screen: that controller
// then picks its profile, hero and Ready here, and the game splits as the host starts it. Multiwindow: that player's own window opens at
// once and joins this lobby, its controller with it. Each copy's own (LOCAL): the room has the seats, as it has a friend's.
#pragma once

#include <optional>
#include <string>

#include "coop/session/lobby_wire.hpp"

namespace coop::lobby {

enum class LocalStage { kNone, kAsks, kChooses };
struct LocalSeatNow {
    LocalStage        stage = LocalStage::kNone;
    bool              split = true; // the card's pick (it opens on Split Screen)
    int               row = 0;      // of its own picks: 0 the profile, 1 the hero
    session::LobbySay say;
};
const LocalSeatNow &LocalSeat(int seat);

// Once a frame (link), at the title and in the lobby: every controller read by itself.
void LocalSeatsFrame();
// Every seat here given back, its controller with it, and the games started for them closed: the room's end calls it, whichever way the
// lobby or its session ended (room.cpp Emptied; DC1 SessionEnded, DCO-715).
void LocalSeatsEnd();
// What the last frame's presses sound like (view plays it, once).
enum class LocalSound { kNone, kCursor, kDecide, kCancel, kRefused };
LocalSound TakeLocalSound();
// A controller that is not the host's holds Start: the game's own reading of every controller is not the host's Start.
bool LocalStartHeld();

// The host's Start: with players on Split Screen their games start first (true), and the room starts once each is in its seat.
bool LocalStart();
bool LocalStarting();
// Link: the seat held here for the game that says this profile, and that it has it.
std::optional<int> LocalSeatFor(const std::string &profile);
void               LocalSeatCame(int seat);

} // namespace coop::lobby
