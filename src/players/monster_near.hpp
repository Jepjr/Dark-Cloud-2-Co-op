// monster_near.hpp: how near each monster is to the player who asks (monster_near.cpp; s10-monster-near), internal to players.
// Jep, 2026-12-23.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

// The game keeps one distance per monster (CActiveMonster::target_dist: to the player it goes after) and its rank by it, and reads
// both for two things: what the monster does (its think, outside any pass) and what "the player" may do (a chest, a talk, the
// lock-on, the battle stance, the lock-on's mark). NearEnter puts the player's own in for its step pass or its copy's HUD, NearLeave
// the monsters' own back. They nest: the outer player's stay in. Nothing happens in a town or with no player joined.
void NearEnter(PlayerNo player);
void NearLeave();

// The record registry's lines (records.hpp).
void ResetNear(PlayerNo player);
void ResetNearHeld();
// The copy's start: the checksum part "near".
void NearStart();

} // namespace coop
