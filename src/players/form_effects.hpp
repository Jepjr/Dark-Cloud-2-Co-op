// form_effects.hpp: whose a monster form's effect is (form_effects.cpp). Internal to players. Jep, 2026-12-23.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

// In the player's pass, after its form's script ran: the effects it made are the player's.
void MarkFormEffects(PlayerNo player);
// ... and after that, whoever's body it is now: the player's step, and are left out of the floor's step.
void StepFormEffects(PlayerNo player);
// How many effects the player's form made run now (the row lines read it).
int FormEffectsOf(PlayerNo player);
// Once, at the copy's start: what the shot keeps of a body (form_shot.hpp FormShotKept) is each player's own on a floor.
void FormEffectsStart();

} // namespace coop
