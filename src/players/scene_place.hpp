// scene_place.hpp: a scene of everyone's that moved its player leaves nobody behind (s11-scene-place; DC1 DCO-64, DCO-234). Jep, 2026-12-26.
// A script puts "the player" alone on the spot where play goes on (a boss's arena, the town's gate). As such a scene ends, whoever then
// stands far from that player is put on the ground beside them, before anyone has control. A scene that moved nobody moves nobody, and an
// event of one player's moves its player alone.
#pragma once

#include <array>
#include <optional>

#include "coop/core/player_types.hpp"

namespace coop::scene_place {

// One step of the world, before the bodies' own and outside every pass: on a floor and in a town (passes.cpp).
void Step();

// Where the floor's own opening left the player it moved, by the game's script (map\d\d0N\*.luau: each dungeon walks them out ahead of the way in);
// on a floor with no opening, where the game stood them. Who comes to the floor later comes in there (bodies.cpp). Nothing before play began on it.
struct WayIn {
    std::array<float, 3> at{};
    float                yaw = 0.0f;
};
std::optional<WayIn> FloorsWayIn();

// The record registry's lines (start.cpp), and the module's start.
void ResetStood(PlayerNo player);
void ResetScene();
void ResetWayIn();
void Start();

} // namespace coop::scene_place
