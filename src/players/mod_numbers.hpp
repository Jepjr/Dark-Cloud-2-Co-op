// mod_numbers.hpp: the numbers a mod may change, for everybody or for one player (design-principles A4; debug\notes\mod-door.md, "Named
// numbers", says it for a mod's writer). The second public header of the mod door's (state mod_door.hpp). Jep, 2026-12-23.
// A number is a factor on the game's own, in thousandths: 1000 leaves the game's value bit for bit. Each player may have one of its own; 0:
// none, everybody's counts (DC1 coop_move.cpp g_run_scale, MoveRunScale). The game's own routine reads the number of the player whose turn
// it is (ResidentRunScale there), by one seam beside its literal. Both blocks go through the mod door, so they are exchanged, summed,
// given to a joiner, told between groups apart and reset by the lists that are there; with no mod that uses them nothing is registered.
// A third number: a line of Number, its line of kNumbers (mod_numbers.cpp), and one seam where the game reads its own.
#pragma once

#include <cstdint>

#include "coop/core/player_types.hpp"

namespace coop {

namespace mods {

enum class Number : int { kWalkSpeed, kDamageTaken, kCount };
inline constexpr std::int32_t kUntouched = 1000;

// At the mod's start, before the first place: it will use the numbers. Without it SetNumber is refused.
void UseNumbers();
// Everybody's. Before the first place: the start value, the same on every PC (it is compared as every start value of the door's). In play:
// from the game's step alone, or from an act's routine, where every PC runs it; from a menu or a draw it is refused, said once.
// Out of its bounds it is held at the bound, said once. False: refused.
bool SetNumber(Number number, std::int32_t thousandths);
// One player's own, in play; 0: none of its own again. The player is in the session (or nobody is: single player).
bool SetNumber(PlayerNo player, Number number, std::int32_t thousandths);
// The number that counts for the player now.
std::int32_t NumberOf(PlayerNo player, Number number);
// Whether the player leads the session (single player: yes). A setting one person picks is the host's: an act's routine asks this first.
bool Leads(PlayerNo player);

} // namespace mods

// A player's own numbers (0: none), in Number's order.
struct PlayerRules {
    std::int32_t own[static_cast<int>(mods::Number::kCount)]{};
};
PlayerRules RulesOf(PlayerNo player);

namespace numbers {
// Registers both blocks with the door where a mod uses them; swap ModDoorShut calls it, once, before the door shuts.
void Register();
} // namespace numbers

} // namespace coop
