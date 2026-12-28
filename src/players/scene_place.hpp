// scene_place.hpp: a scene of everyone's that moved its player leaves nobody behind (s11-scene-place; DC1 DCO-64, DCO-234). Jep, 2026-12-26.
// A script puts "the player" alone on the spot where play goes on (a boss's arena, the town's gate). As such a scene ends, whoever then
// stands far from that player is put on the ground beside them, before anyone has control. A scene that moved nobody moves nobody, and an
// event of one player's moves its player alone.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop::scene_place {

// One step of the world, before the bodies' own and outside every pass: on a floor and in a town (passes.cpp).
void Step();

// The record registry's lines (start.cpp), and the module's start.
void ResetStood(PlayerNo player);
void ResetScene();
void Start();

} // namespace coop::scene_place
