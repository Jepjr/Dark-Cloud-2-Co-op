// own_marks.hpp: two small marks of the save that are each player's own, though the save has one byte for each: whether the Ridepod's voice is on
// (ROBO_DATA::voice_flag) and whether a photo of the shared album is new (USER_PICTURE_INFO::is_new) (own-small-things). Jep, 2026-12-28.
// The byte holds a set of players, a bit by the player's row, so it goes with the save, to a joiner and through the album's sort as it is. The game
// writes 1 for "on" and "new" and 0 for not, and asks only "not 0": 1 is everybody, 0 nobody, and player 1 alone, whose bit 1 is, is said by 0xFF.
// DC1 has neither mark; its way is a menu's write told as an act (DCO-182): acts.cpp kRidepodVoice, kPhotosSeen.
#pragma once

#include <algorithm>

#include "coop/core/player_types.hpp"

namespace coop::marks {

// The save's byte has eight bits, a player each for eight, as many as the game has free body slots for (bodies.cpp), and is never made wider: past
// them the last players share the eighth, so one's mark is the other's too. Whoever gives the game more bodies keeps those players' marks beside the
// save, on our side.
inline constexpr int      kBits = std::min(kMaxPlayers, 8);
inline constexpr unsigned kEverybody = (1u << kBits) - 1u;
constexpr unsigned BitOf(PlayerNo player) {
    return 1u << std::min(player.row(), kBits - 1);
}

constexpr unsigned SetOf(signed char byte) {
    const auto bits = static_cast<unsigned char>(byte);
    return bits == 1 ? kEverybody : bits == 0xFF ? 1u : bits & kEverybody;
}
constexpr signed char ByteOf(unsigned set) {
    return static_cast<signed char>(set == kEverybody ? 1u : set == 1u ? 0xFFu : set);
}
constexpr bool Has(signed char byte, PlayerNo player) {
    return (SetOf(byte) & BitOf(player)) != 0;
}
// The player's own mark put on or taken off; everybody else's stays.
constexpr signed char Put(signed char byte, PlayerNo player, bool on) {
    const unsigned bit = BitOf(player);
    return ByteOf(on ? SetOf(byte) | bit : SetOf(byte) & ~bit);
}
// A photo the player looked at: new to the others here still. Once nobody who is here (in: a bit by row) finds it new it is new to nobody, so a save
// played alone, or a player who comes later, does not find a whole album of old photos new.
constexpr signed char Looked(signed char byte, PlayerNo player, unsigned in) {
    const signed char now = Put(byte, player, false);
    return (SetOf(now) & in) != 0 ? now : static_cast<signed char>(0);
}

} // namespace coop::marks
