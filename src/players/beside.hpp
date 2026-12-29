// beside.hpp: the ways round a body in which a free spot by it is sought, in their order, by the way it faces (DC1 coop_town.cpp
// TownSecondSpot): one side, the other side, behind it, ahead of it, then the four between, those ahead first. For every player alike: who comes
// second finds the first side taken and gets the other (bodies.cpp FreeSpotBeside). Game-free (players-selftest.cpp BesideSelftest). Jep, 2026-12-23.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>

#include "coop/core/max_players.hpp"

namespace coop {

inline constexpr int kBesideWays = 8;

// Way `way` (0..kBesideWays - 1) round a body that faces yaw, as x and z of length 1 (yaw 0 faces +z, as the game's).
inline std::array<float, 2> BesideWay(int way, float yaw) {
    constexpr float kEighth = 0.78539816f;
    constexpr int   kTurns[kBesideWays] = {2, -2, 4, 0, 1, -1, 3, -3}; // (eighths of a turn from ahead)
    const float angle = yaw + kEighth * static_cast<float>(kTurns[way]);
    return {std::sin(angle), std::cos(angle)};
}

// What one player holds of a place: where its body stands, and the spot that body still walks to (entrance.hpp HeadsFor).
struct Standing {
    std::optional<std::array<float, 3>> body{};
    std::optional<std::array<float, 3>> heads_for{};
};

// Nearer than kBesideClear two bodies stand in one another.
inline bool StandsIn(const float *point, const std::array<float, 3> &there) {
    constexpr float kBesideClear = 24.0f;
    const float     dx = there[0] - point[0], dz = there[2] - point[2];
    return dx * dx + dz * dz < kBesideClear * kBesideClear && std::fabs(there[1] - point[1]) < 3.0f * kBesideClear;
}

// Whether one of the holders has this point: its body stands there, or walks there.
inline bool SpotHeld(const float *point, std::span<const Standing> holders) {
    return std::ranges::any_of(holders, [&](const Standing &holder) {
        return (holder.body && StandsIn(point, *holder.body)) ||
               (holder.heads_for && StandsIn(point, *holder.heads_for));
    });
}

// Rings enough for everybody in a passage one body wide: two spots a ring, before and behind, and a ring to spare for a way out.
inline constexpr int   kBesideRings = std::max(4, kMaxPlayers / 2 + 1);
inline constexpr float kBesideStep = 30.0f; // (the step apart the place's start gives its members)
inline constexpr float kBesideFar = kBesideStep * static_cast<float>(kBesideRings); // the furthest spot given

// The first free spot round `at`: rings of the eight ways, the nearest first. free(point): whether a body can stand there; it may set
// the point's height. False: none, spot untouched.
template <class Free> bool FindBeside(const float *at, float yaw, Free &&free, float *spot) {
    for (int ring = 1; ring <= kBesideRings; ++ring) {
        for (int way = 0; way < kBesideWays; ++way) {
            const std::array<float, 2> turn = BesideWay(way, yaw);
            const float                out = kBesideStep * static_cast<float>(ring);
            float                      point[3] = {at[0] + turn[0] * out, at[1], at[2] + turn[1] * out};
            if (free(point)) {
                std::copy(point, point + 3, spot);
                return true;
            }
        }
    }
    return false;
}

// What is asked of a spot, each a call with the point: whether a body can stand there (it sets the point's height), whether somebody or
// something has it, and whether an event starts by touch there (a town's way out would start for whoever is stood in it).
template <class Ground, class Taken, class StartsEvent> struct SpotAsks {
    Ground      ground;
    Taken       taken;
    StartsEvent starts_event;
};

template <class Ground, class Taken, class StartsEvent>
bool FindFreeBeside(const float *at, float yaw, SpotAsks<Ground, Taken, StartsEvent> asks, float *spot) {
    return FindBeside(at, yaw, [&](float *point) { return asks.ground(point) && !asks.taken(point) && !asks.starts_event(point); }, spot);
}

// Whoever stands at `spot` stays there when that is a spot to stand on; else the first free one round `at` (false: none).
template <class Ground, class Taken, class StartsEvent>
bool StayOrFindBeside(const float *at, float yaw, SpotAsks<Ground, Taken, StartsEvent> asks, float *spot) {
    float stands[3] = {spot[0], spot[1], spot[2]};
    return (asks.ground(stands) && !asks.taken(stands) && !asks.starts_event(stands)) || FindFreeBeside(at, yaw, asks, spot);
}

} // namespace coop
