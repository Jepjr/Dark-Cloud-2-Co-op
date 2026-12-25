// hero_effects.hpp: whose an effect made in a hero's name is (hero_effects.cpp). Internal to players. Jep, 2026-12-25.
#pragma once

#include "coop/core/player_types.hpp"

struct _EFF_SCRIPT;

namespace coop {

// Round every pass of the step (passes.cpp): what is made between the two in the hero's name is the player's.
void EffectsEnter(PlayerNo player);
void EffectsLeave(PlayerNo player);
// The player leaves the place: its effects go, with their hits (bodies.cpp LeaveBody, while its body is here).
void EndEffectsOf(PlayerNo player);
// Each player's effects step, in its pass, and stand still for the floor's step that follows.
void StepHeroEffects();
inline constexpr int kMonsterEffects = 3; // the level of a monster's effects (runscript_opcodes.cpp _LOAD_EFFECT_SCRIPT), a form's among them
// How many effects of the player's run now; level: only those of that level (the row lines read it: a form's; not by their texture block, a wild
// monster of its kind loads the same ones into another, froggy.luau).
int EffectsOf(PlayerNo player, int level = -1);

// Whether that effect is the player's.
bool MadeBy(const _EFF_SCRIPT &effect, PlayerNo player);

} // namespace coop
