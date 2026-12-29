// body_rooms.hpp: in which room of a place each player's body lies, for any number of players: the rule alone, no game in it (bodies.cpp and
// body_as_giver.ipp do as it says; players-selftest-rooms.ipp plays it for as many as the count). Jep, 2026-12-28.
// A place has the game's own body's room (kGameRoom), one more for every player but one, and one more again: with all in, a body is built there beside
// its player's old one (body_build.ipp). Every copy of a group has every body in the same
// room, and the same player as the one whose the game's own body was: else a state of one does not go in on another, and the next to
// come goes into different rooms. A copy that takes a state has bodies of its own by then, loaded in a group of its own: they move.
#pragma once

#include <array>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "coop/core/player_types.hpp"

namespace coop::rooms {

inline constexpr int kGameRoom = -1, kNoRoom = -2, kRooms = kMaxPlayers;

struct Rooms {
    std::array<int, kMaxPlayers> of = [] {
        std::array<int, kMaxPlayers> none{};
        none.fill(kNoRoom);
        return none;
    }();
    int game = -1; // the row of the player whose body the game's own was as the place began; it keeps that room for its return
    int &Of(PlayerNo player) { return of[static_cast<std::size_t>(player.row())]; }
    int  Of(PlayerNo player) const { return of[static_cast<std::size_t>(player.row())]; }
    friend bool operator==(const Rooms &, const Rooms &) = default;
};

inline std::optional<PlayerNo> WhoIn(const Rooms &rooms, int room) {
    for (PlayerNo player : AllPlayers()) {
        if (room != kNoRoom && rooms.Of(player) == room) {
            return player;
        }
    }
    return std::nullopt;
}

// The game's own room, looked at each step: whether what lies there is to go, as from any other room. A body was in it (`had`, kept from step to step) and
// none is now, whichever way it went; it goes once `may`: nothing else has that memory. Left there, whoever joined was refused for good.
inline bool GameRoomToEmpty(bool &had, const Rooms &rooms, bool may) {
    if (WhoIn(rooms, kGameRoom)) {
        had = true;
        return false;
    }
    return had && may && std::exchange(had, false);
}

// The room of a player's further body, by the two numbers alone (DC1 coop_party_gapstandin.ipp:8 BodyBlockPair): player k's is the k-th but one, and
// player 1's is the one of whoever the game's own body is, which needs none.
constexpr int RoomOf(PlayerNo player, int game) {
    return (player.row() == 0 && game >= 0 ? game : player.row()) - 1;
}

// Where a body goes that comes in beside others: the game's own room if it is that player's and empty, else its own number's, else the first empty one.
inline int RoomForComer(const Rooms &rooms, PlayerNo player) {
    if (rooms.game == player.row() && !WhoIn(rooms, kGameRoom)) {
        return kGameRoom;
    }
    if (const int own = RoomOf(player, rooms.game); own >= 0 && own < kRooms && !WhoIn(rooms, own)) {
        return own;
    }
    for (int room = 0; room < kRooms; ++room) {
        if (!WhoIn(rooms, room)) {
            return room;
        }
    }
    return kNoRoom;
}

// Where every body here is to lie for the giver's state: each the giver has, where it has it; `comers`, the players of the copy that takes the state,
// where the giver's copies put them as they come in; then any other the giver has not (one that left since), where there is room. No two in one room.
inline Rooms AsGiver(const Rooms &here, const Rooms &giver, std::span<const PlayerNo> comers) {
    Rooms to = giver;
    for (PlayerNo comer : comers) {
        if (to.Of(comer) == kNoRoom) {
            to.Of(comer) = RoomForComer(to, comer);
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (here.Of(player) != kNoRoom && to.Of(player) == kNoRoom) {
            to.Of(player) = RoomForComer(to, player);
        }
    }
    return to;
}

// The moves that bring the bodies here there, in their order: a body into an empty room, or two that change places. Each puts one where it stays.
struct Move {
    PlayerNo                player;
    int                     room = kNoRoom;
    std::optional<PlayerNo> with; // who lies there now
};
inline std::vector<Move> MovesTo(Rooms here, const Rooms &to) {
    std::vector<Move> moves;
    for (PlayerNo player : AllPlayers()) {
        const int was = here.Of(player), room = to.Of(player);
        if (was == kNoRoom || room == kNoRoom || was == room) {
            continue;
        }
        const std::optional<PlayerNo> with = WhoIn(here, room);
        if (with) {
            here.Of(*with) = was;
        }
        here.Of(player) = room;
        moves.push_back(Move{player, room, with});
    }
    return moves;
}

} // namespace coop::rooms
