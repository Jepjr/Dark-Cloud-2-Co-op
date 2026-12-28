// form_shot.hpp: a monster form shoots with L1 and Cross and strikes with Cross (form_shot.cpp). Jep, 2026-12-23.
#pragma once

class CActionChara;
class CEffectScriptMan;

namespace badges {

inline constexpr int kFormEffectBlock = 0xAB; // the texture block every form's effects lie in: the one after the menus' (menuchr.hpp MONSTER_EFFECT_TEX_BLOCK)

// Every form's effects built with the dungeon, kept aside from the floor's own list.
void LoadFormEffects(CEffectScriptMan &floor);

// Round the run of a form's script. before: blocks: something else has this run (a block); end_strike: the effect its strike made goes.
void FormShotBefore(CActionChara &body, bool blocks, void (*end_strike)());
void FormShotAfter(CActionChara &body);

} // namespace badges
