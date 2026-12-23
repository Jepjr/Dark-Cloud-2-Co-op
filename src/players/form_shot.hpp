// form_shot.hpp: a monster form shoots with L1 and Cross and strikes with Cross (form_shot.cpp). The badge mod's: it knows one body, the one whose
// script runs, by the game's own globals, and no player, session or link. What of co-op it uses is named in its ledger. Jep, 2026-12-23.
#pragma once

class CActionChara;
class CEffectScriptMan;

namespace coop {

inline constexpr int kFormEffectBlock = 0xAB; // the texture block every form's effects lie in: the one after the menus' (menuchr.hpp MONSTER_EFFECT_TEX_BLOCK)

// Every form's effects built with the dungeon, kept aside from the floor's own list.
void LoadFormEffects(CEffectScriptMan &floor);

// Round the run of a form's script. before: blocks: something else has this run (a block); end_strike: the effect its strike made goes.
void FormShotBefore(CActionChara &body, bool blocks, void (*end_strike)());
void FormShotAfter(CActionChara &body);

// The one thing kept of a body between its runs, and its size: with more than one player each has its own, exchanged as the game's globals are.
void *FormShotKept(int *size);
void  ResetFormShot();

// The game with no session: off, unless a row turns it on (the mod's own setting is to come).
void SetFormShotAlone(bool on);
bool FormShotAlone();

} // namespace coop
