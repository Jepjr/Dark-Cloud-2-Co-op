// transitions.hpp: Transitions: Fast (coop_settings.hpp FastTransitions; DC1 coop_transitions.hpp): a way to another place shows its black
// screen's fades in 10 frames each at most; Normal, the default: at the game's own length. Jep, 2026-12-26. The setting is the
// session's, so every copy steps one length (the fade is summed: state world_parts.cpp SceneFadePart); single player by its own file.
// Which fades: a town door's (editevent.cpp), a town's start (editloop.cpp EditInit), and what the script of an arrival with no story scene
// fades (the event a place starts by itself, 100). Never a story scene's, a talk's, a menu's, a white or a cross-fade, and never an
// animation: the walk to a floor's gate and a floor's opening keep their length (DC1: "the characters' and the world's animations").
#pragma once

namespace coop {

inline constexpr int kFastFadeFrames = 10; // (DC1 coop_transitions.hpp kFastFadeFrames)

// The game starts an event of the place's (taker.cpp, every RunEvent outside a pass, before its script runs).
void NoteArrival(int event_no);
// The record registry's line (start.cpp).
void ResetPlainArrival();

} // namespace coop
