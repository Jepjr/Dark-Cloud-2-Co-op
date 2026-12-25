// form_guard.hpp: a monster form blocks with R1 as Max and Monica do (form_guard.cpp). Internal to players. Jep, 2026-12-22.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

// How many effects the player's own strikes made run in the floor now (the row lines read it).
int FormStrikesUp(PlayerNo player);
// The record registry's line (start.cpp) and the checksum's part.
void ResetFormGuard(PlayerNo player);
void FormGuardStart();

} // namespace coop
