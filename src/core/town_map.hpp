// town_map.hpp: the one name of a town's map (s10-part-given). Jep, 2026-12-25.
// Palm Brinks (map 10) reads a part of itself (11 to 14) over its map as a player walks near one, and has one at a time (mapjump.cpp LoadSubMap):
// the town is the same place whichever it has, so the part is a value beside the name (PlayerAway::part), never in it. Its houses are maps of
// their own, read in the part's place, and those are other places. Every compare of two places in a town goes by this name. Game-free.
#pragma once

#include <cstdint>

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

// The parts a copy holds of it, one for each of the scene's further map slots, 1 to 3 (0: none in it): players town_parts.hpp.
inline constexpr int kTownRooms = 3;
struct TownRooms {
    int  part[kTownRooms] = {};
    bool Holds(int which) const {
        return which != 0 && (part[0] == which || part[1] == which || part[2] == which);
    }
    // One number for them (0: none; below kRoomCodes), and the parts of it.
    std::uint32_t Code() const {
        std::uint32_t code = 0;
        for (int slot = kTownRooms; slot-- > 0;) {
            code = code * kPartKinds + static_cast<std::uint32_t>(IsTownPart(part[slot]) ? part[slot] - kTownOfParts : 0);
        }
        return code;
    }
    static TownRooms From(std::uint32_t code) {
        TownRooms rooms;
        for (int &one : rooms.part) {
            one = code % kPartKinds != 0 ? kTownOfParts + static_cast<int>(code % kPartKinds) : 0;
            code /= kPartKinds;
        }
        return rooms;
    }
    static constexpr std::uint32_t kPartKinds = kLastPart - kTownOfParts + 1, kRoomCodes = kPartKinds * kPartKinds * kPartKinds;
};
// What a player's word says of the town (PlayerAway::part): its own part (kTownOfParts: none; 0: elsewhere) and the parts its copy holds.
struct PartsWord {
    int           own = 0;
    TownRooms     rooms;
    std::uint32_t Word() const {
        return static_cast<std::uint32_t>(own) | rooms.Code() << 8;
    }
    static PartsWord From(std::uint32_t word) {
        return {static_cast<int>(word & 0xFF), TownRooms::From(word >> 8)};
    }
    static bool Fits(std::uint32_t word) {
        const std::uint32_t own = word & 0xFF;
        return word >> 8 < TownRooms::kRoomCodes && (word == 0 || own == static_cast<std::uint32_t>(kTownOfParts) || IsTownPart(static_cast<int>(own)));
    }
};

} // namespace coop
