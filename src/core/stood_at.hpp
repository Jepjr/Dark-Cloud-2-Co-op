// stood_at.hpp: where a player who comes to their friends stands already. Jep, 2026-12-30.
// The friends' world came late, or something of its own went first, and its player walked about the place meanwhile: it keeps standing there as the groups
// meet, and is not put back at the door. Its copy says it with its ask, the leader's In says it on, so every copy stands it there on one frame. DC1's
// answer: HelloStand (netplay_link.cpp), by the Hello's stand_pos. Outdoors in a town or in a house: on a floor who comes stands at its start, as in DC1,
// but for one back after its copy was gone there: its In says where the leader's player stands, and it stands beside that spot (DC1 netplay_join.cpp:411).
#pragma once

#include <cmath>

namespace coop {

struct StoodAt {
    float at[3] = {};
    float yaw = 0.0f;

    static constexpr float kFar = 100000.0f; // (past any town's edge)
    bool                   Sound() const { // (as it came over the wire: any bytes at all)
        for (const float value : {at[0], at[1], at[2], yaw}) {
            if (!std::isfinite(value) || std::fabs(value) > kFar) {
                return false;
            }
        }
        return true;
    }
    friend bool operator==(const StoodAt &, const StoodAt &) = default;
};

} // namespace coop
