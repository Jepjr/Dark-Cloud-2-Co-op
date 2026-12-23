// form_guard.hpp: a monster form blocks with R1 as Max and Monica do (form_guard.cpp). Internal to players. Jep, 2026-12-22.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

// The effect a form blocks behind, by the game's own name for it: giltoni_shield (effscript.cpp). Each floor loads it (downs.cpp).
inline constexpr char kFormShield[] = "\x83\x4D\x83\x8B\x83\x67\x81\x5B\x83\x6A\x83\x56\x81\x5B\x83\x8B\x83\x68";
// Whether the player's shield stands in the floor's effects now (the row lines read it).
bool FormShields(PlayerNo player);
// How many such shields stand there, whoever's.
int FormShieldsUp();
// How many effects the player's own strikes made run there now, and the level of the first shield that is (or is not) a player's, -1 none.
int FormStrikesUp(PlayerNo player);
int FormShieldLevel(bool own);
// The player's shield gone from the floor's effects, if it has one (the leave runs it).
void EndFormShield(PlayerNo player);
// Every player's: an event begins (taker.cpp AsEventBegins), and no form's pass runs in it.
void EndFormShields();
// The record registry's line (start.cpp) and the checksum's part.
void ResetFormGuard(PlayerNo player);
void FormGuardStart();

} // namespace coop
