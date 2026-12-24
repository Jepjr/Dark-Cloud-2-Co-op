// event_rooms.hpp: where each player's own event lies on a floor, in numbers alone (event_slot.cpp; s10-event-stack). No game header.
// Jep, 2026-12-24.
// Memory: what the floor's stack 4 leaves is one room a row, then the rest, which is the place's own stack 5 (a floor's fishing, the item page, an
// event of everyone's).
#pragma once

#include <algorithm>

#include "coop/core/player_types.hpp"

namespace coop::rooms {

// 4 MB in quadwords. The largest own event measured, a clown's chest, takes 640 KB; a floor leaves some 78 MB.
inline constexpr int kMostQuadwords = 4 * 1024 * 1024 / 16;

// A room's size where `rest` quadwords are free: at most half of them for all the rooms. Each begins on 64 bytes, as the game's stacks do.
constexpr int RoomSize(int rest) {
    return std::min(kMostQuadwords, rest / 2 / kMaxPlayers) / 4 * 4;
}
constexpr int RoomAt(int rest, int row) {
    return row * RoomSize(rest);
}
// Where the place's own stack begins: behind every row's room, whether an event runs in it or not, so neither ever lies on the other.
constexpr int PlaceAt(int rest) {
    return RoomAt(rest, kMaxPlayers);
}

} // namespace coop::rooms
