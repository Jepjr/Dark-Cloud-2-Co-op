// local_seats.hpp: the players on this PC past the first, in the host's lobby (local-seats). Jep, 2026-12-28. DC1's local players
// (coop_lobby_net.ipp StepLocalPads, PickScreen, HandOffLocalSeats): Start on a controller nobody plays with takes the lowest open seat;
// its line asks Split Screen or Multiwindow (Left, Right, Up, Down; Cross; Circle gives the seat back). Split Screen: that controller
// then picks its profile, hero and Ready here, and the game splits as the host starts it. Multiwindow: that player's own window opens at
// once and joins this lobby, its controller with it. Each copy's own (LOCAL): the room has the seats, as it has a friend's.
// In play the same, on the game menu's Multiplayer page alone, the host's or a joiner's (DC1 coop_lobby_playing.ipp StepPlayingSeats,
// StepPlayingGuestSeats, HandOffPlaying): once every new player here is ready their games start and join the game under way as a friend's does; the page closed before that, their seats are free.
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop/session/lobby_wire.hpp"
#include "coop/split/ring.hpp"

namespace coop::lobby {

enum class LocalStage { kNone, kAsks, kChooses };
struct LocalSeatNow {
    LocalStage        stage = LocalStage::kNone;
    bool              split = true; // the card's pick (it opens on Split Screen)
    int               row = 0;      // of its own picks: 0 the profile, 1 the hero, then its hero's boxes (core may_play.hpp OutfitOf)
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

// View, each frame: the Multiplayer page is up in play, its rows on the screen.
void LocalSeatsPage(bool open);
// In play: the new players' games are in their seats and do not play yet (the page stays up till they do).
bool LocalJoining();
// Link: this seat is a new player's here whose game has not come for it yet (nobody's to free).
bool LocalSeatWaits(int seat);

// The host's Start: with players on Split Screen their games start first (true), and the room starts once each is in its seat. At a joining PC, once
// the host's Start is heard: theirs start, into the game under way.
bool LocalStart();
bool LocalStarting();
// Link: the seat held here for the game of this player (LobbySay::who), and that it has it.
std::optional<int> LocalSeatFor(std::uint64_t who);
void               LocalSeatCame(int seat);


// At a joining PC: the lowest seat here whose game is on its way in and finds no way to the host yet (view says so in the window).
std::optional<int> LocalNoWay();
// This copy was started for a seat and asks the host for it: whether it has no way to the host yet (DC1 WindowPunchTick: its own internet address not
// known in 4 s, or no answer in 20 s). It goes on asking; in its seat, it has one.
inline constexpr std::chrono::seconds kOwnCodeWait{4}, kHostWait{20};
constexpr bool NoWayYet(bool seated, bool wants_own_code, std::chrono::steady_clock::duration asking) {
    return !seated && asking > (wants_own_code ? kOwnCodeWait : kHostWait);
}
// This copy's own words for its game started once more after it ended by itself (split AgainWords), its player in that hero; none at the host's own.
split::AgainWords AgainAs(int hero);

// At a joining PC the same, in its lobby (DC1 coop_lobby_seats.ipp StepGuestLocalPads): the seat is the host's to give, so this copy asks for it, and
// goes on asking till that player's own copy is there. Their games start as the host starts (HandOffGuestLocals), and join its game as this copy did.
// This copy's own player's number; a game started for a seat has its seat's.
std::uint64_t OwnWho();
// Link: this copy's own port at the host it joined, by which the games it starts say their way in (split SplitAsk::asker_port).
void AskerPortIs(int port);
// Link, each frame: what to say to the host for the players beside this copy's; `again`: all of it, else what changed. A seat given back is a bye, once.
std::vector<session::LobbySay> LocalAsks(bool again);
// Room: the host's room was heard: the seats it gave to those asked for.
void LocalSeatsHeard();

} // namespace coop::lobby
