// ground_under.hpp: the ground under a point, by the game's own look (mg_math GetFootPoly): from a player's eye height down. One for who
// asks whether there is ground (bodies.cpp) and who asks how high it is (ground_carry.cpp). Jep, 2026-12-29.
#pragma once

#include <optional>

#include "coop/players/game_api.hpp"

namespace coop {

inline constexpr float kGroundEye = 12.0f; // (above the feet)

// The box the polygons of that look lie in: so wide round the point, from drop under the feet to the eye.
inline mgVu0FBOX BoxUnder(const float *at, float round, float drop) {
    mgVu0FBOX box{};
    for (int axis = 0; axis < 3; ++axis) {
        box.min[axis] = at[axis] - (axis == 1 ? drop : round);
        box.max[axis] = at[axis] + (axis == 1 ? kGroundEye : round);
    }
    box.min[3] = box.max[3] = 1.0f;
    return box;
}

// The height of the ground under the point among these polygons.
inline std::optional<float> HeightUnder(const float *at, float drop, CCPoly *polys, int count) {
    sceVu0FVECTOR from = {at[0], at[1] + kGroundEye, at[2], 1.0f}, ground{};
    CCPoly        found{};
    if (count <= 0 || GetFootPoly(from, kGroundEye + drop, &found, ground, polys, count, 1) == 0) {
        return std::nullopt;
    }
    return ground[1];
}

} // namespace coop
