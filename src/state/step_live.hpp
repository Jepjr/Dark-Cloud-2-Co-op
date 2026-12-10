// step_live.hpp: what the world's step sees as live (step_live.cpp; s7-villager). Jep, 2026-12-10.
// The seams CoopSeamStepDraw and CoopSeamStepLive (CObject::CheckDraw) answer here: in the world's step an object is live when
// it is shown and not switched off, whatever this copy's camera, and a character a script fades out is live while the script's
// fade lasts (CoopSeamScriptFade, CoopSeamCharaStepped); a copy's own draw asks the game's rule, by its camera.
#pragma once

#include "coop/state/checksum.hpp"

namespace coop {

// Whether CObject::CheckDraw is asked by the world's step now (outside every own scope), so the step's answer, never this
// copy's camera, is given. False with the twin step-camera.
bool StepAsksLive();

// The step's alpha of a script's fade-out on the event scene's character slot `slot`: false when none runs there (row hooks).
bool ScriptFadeAlpha(int slot, float *alpha);

// The record registry's line (link leave_release.cpp RecordsStart; a place's start): no script fade-out runs.
void ResetScriptFades();

} // namespace coop

namespace coop::state {

// The checksum's part "fades" (world_parts.cpp): each script fade-out the step runs, its slot and its alpha.
void FadesPart(Fields &fields);

} // namespace coop::state
