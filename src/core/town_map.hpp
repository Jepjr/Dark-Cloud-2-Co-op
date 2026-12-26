// town_map.hpp: the one name of a town's map (s10-part-given). Jep, 2026-12-25.
// Palm Brinks (map 10) reads a part of itself (11 to 14) over its map as a player walks near one, and has one at a time (mapjump.cpp LoadSubMap):
// the town is the same place whichever it has, so the part is a value beside the name (PlayerAway::part), never in it. Its houses are maps of
// their own, read in the part's place, and those are other places. Every compare of two places in a town goes by this name. Game-free.
#pragma once

#include "coop/core/switches.hpp"

namespace coop {

inline constexpr int kTownOfParts = 10, kFirstPart = 11, kLastPart = 14;

constexpr bool IsTownPart(int map_no) {
    return map_no >= kFirstPart && map_no <= kLastPart;
}
// main: the town's main map, or a map a load is given (a part's number loads the town with it). sub: the map read over it (-1: none). house: whether
// that is a house its players are in. Twin part-in-name: the part is the name, as before.
inline int TownMap(int main, int sub, bool house) {
    if (main == kTownOfParts && sub >= 0 && (house || SwitchOn(TestSwitch::kPartInName))) {
        return sub;
    }
    return IsTownPart(main) && !SwitchOn(TestSwitch::kPartInName) ? kTownOfParts : main;
}

} // namespace coop
