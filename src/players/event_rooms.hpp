// event_rooms.hpp: where each player's own event lies on a floor, in numbers alone (event_slot.cpp; s10-own-event). No game header: the selftest
// rooms-selftest.cpp builds it for 2, 4 and 8 players. Jep, 2026-12-24.
// Memory: what the floor's stack 4 leaves is one room a row, then the rest, which is the place's own stack 5 (a floor's fishing, the item page, an
// event of everyone's). Texture blocks: row 0's event has the game's own; the later rows' lie past the table's end as the game made it.
#pragma once

#include <algorithm>

#include "coop/core/player_types.hpp"

namespace coop::rooms {

inline constexpr int kCharaBlocks = 12, kImageBlocks = 3, kBlocks = kCharaBlocks + kImageBlocks; // one event's: one a character (12 to 23), and its images and effects
inline constexpr int kGameCharaBlock = 28; // of character 12 (dng_main.cpp SetVillagerTexb(24, 16), counted from character 8)
inline constexpr int kGameImageBlock = 0x51; // (dng_main.cpp SetEventTexb(0x51, 3))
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

constexpr int BlocksPast() {
    return (kMaxPlayers - 1) * kBlocks;
}
// `past`: the first block past the game's table.
constexpr int CharaBlock(int past, int row) {
    return row == 0 ? kGameCharaBlock : past + (row - 1) * kBlocks;
}
constexpr int ImageBlock(int past, int row) {
    return row == 0 ? kGameImageBlock : CharaBlock(past, row) + kCharaBlocks;
}
// Whose event's block it is; -1: none's.
constexpr int RowOfBlock(int past, int block) {
    for (int row = 0; row < (past > 0 ? kMaxPlayers : 1); ++row) {
        if ((block >= CharaBlock(past, row) && block < CharaBlock(past, row) + kCharaBlocks) ||
            (block >= ImageBlock(past, row) && block < ImageBlock(past, row) + kImageBlocks)) {
            return row;
        }
    }
    return -1;
}

// Whether a texture found by its name alone is passed by, for its block is another own event's. `course`: the block of the Spheda course's picture (-1: no
// course). `in`: the row whose event's room is in the scene, -1 none; `first_runs`: row 0's player has an own event.
constexpr bool Elsewhere(int past, int block, int course, int in, bool first_runs) {
    const int whose = RowOfBlock(past, block);
    if (whose < 0 || block == course) { // (the clear event's script has the picture in row 0's first image block, and it is the floor's from there)
        return false;
    }
    return in >= 0 ? whose != in : whose > 0 || first_runs; // (row 0's blocks are an event of everyone's too)
}

} // namespace coop::rooms
