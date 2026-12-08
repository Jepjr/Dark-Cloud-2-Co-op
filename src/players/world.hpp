// world.hpp: the floor's things that name a player, internal to players (world.cpp; plan.md stage 6 tasks 6-7). Jep, 2026-12-08.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

// The game marks a collision prim "the player's" by owner 0 and "has hit the player" by hit bit 0: whoever's pass runs. Between
// passes each member's prims and hit bits sit under its alias slot (ids, not slots); around a member's step pass they are put
// under 0 and taken back, so the game's own routines (CActionChara::CheckDamage, CColPrimMan::Delete(0), SetDamage(name, 0))
// act on that member's alone. Nothing happens for a player with no alias (a town, single player).
void PrimsEnter(PlayerNo player);
void PrimsLeave(PlayerNo player);

// While monsters check the hits of the member whose pass runs (CMonsterMan::CheckDamage, once per member), the prims of every
// other member cannot hit a monster: Hide takes their monster-target bit off, Show puts it back.
void HideForeignPrims();
void ShowForeignPrims();

// The record registry's lines (records.hpp): the pickups the player is the taker of are nobody's; no prim is hidden.
void ResetTakes(PlayerNo player);
// The copy's start: the checksum part "takes".
void WorldStart();
void ResetHiddenPrims(PlayerNo player);

} // namespace coop
