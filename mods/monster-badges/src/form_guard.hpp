// form_guard.hpp: a monster form blocks with R1 as Max and Monica do (form_guard.cpp). Jep, 2026-12-22.
#pragma once

class CActionChara;

namespace badges {

// Round the run of a form's script.
void FormGuardBefore(CActionChara &body);
void FormGuardAfter(CActionChara &body);
// Whether it blocks in the run that goes on now; and the effect its strike made goes.
bool FormBlocks();
void EndFormStrike();

} // namespace badges
