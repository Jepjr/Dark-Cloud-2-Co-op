// town_map.hpp: the one name of a town's map (s10-part-given). Jep, 2026-12-25.
// Palm Brinks (map 10) reads a part of itself (11 to 14) over its map as a player walks near one, and has one at a time (mapjump.cpp LoadSubMap):
// the town is the same place whichever it has, so the part is a value beside the name (PlayerAway::part), never in it. Its houses are maps of
// their own, read in the part's place, and those are other places. Every compare of two places in a town goes by this name. Game-free.
#pragma once

#include <cstdint>
#include <optional>

namespace coop {

inline constexpr int kTownOfParts = 10, kFirstPart = 11, kLastPart = 14;

constexpr bool IsTownPart(int map_no) {
    return map_no >= kFirstPart && map_no <= kLastPart;
}
// main: the town's main map, or a map a load is given (a part's number loads the town with it). sub: the map read over it (-1: none). house: whether
// that is a house its players are in.
inline int TownMap(int main, int sub, bool house) {
    if (main == kTownOfParts && sub >= 0 && house) {
        return sub;
    }
    return IsTownPart(main) ? kTownOfParts : main;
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
// The parts to load for who comes to the town by any way (a load, or out of a house), a friend outdoors holding these: the friend's, each in its slot, or
// the friend's world does not go in here; and the one the comer stands in (none: 0 or less), where the friend's copy has not read it yet, in the first free
// slot, as that copy reads it at the comer's word. Nothing: no slot is free for that one (four players in four parts).
inline std::optional<TownRooms> RoomsWithOwn(TownRooms friends, int own) {
    if (!IsTownPart(own) || friends.Holds(own)) {
        return friends;
    }
    for (int &one : friends.part) {
        if (one == 0) {
            one = own;
            return friends;
        }
    }
    return std::nullopt;
}
// The part a load of the town beside that friend is asked with, for who stands in own: that one, whose ground it stands on, wherever it can come along;
// else the friend's first.
inline int PartToAsk(const TownRooms &friends, int own) {
    return IsTownPart(own) && RoomsWithOwn(friends, own) ? own : friends.part[0] != 0 ? friends.part[0] : kTownOfParts;
}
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
// Which villagers a copy has loaded in a town (PlayerAway::villagers): the main map's, and by slot a part's of Palm Brinks, or a house's in slot 1; each 0
// none, 1 the day's, 2 the night's. Two parts read at different hours have each their own.
struct HoursWord {
    std::uint32_t main = 0, slot[kTownRooms] = {};
    std::uint32_t Word() const {
        std::uint32_t word = 0;
        for (int at = kTownRooms; at-- > 0;) {
            word = word << 2 | slot[at];
        }
        return word << 2 | main;
    }
    static HoursWord From(std::uint32_t word) {
        HoursWord hours{word & 3};
        for (std::uint32_t &one : hours.slot) {
            one = (word >>= 2) & 3;
        }
        return hours;
    }
    static bool Fits(std::uint32_t word) {
        return word >> 2 * (kTownRooms + 1) == 0 && (word & word >> 1 & 0x55) == 0; // (no place says 3)
    }
    // Those a load brings beside a friend who has these and holds those parts; 0: it says none, by the clock. sub: a part's or a house's; part: which (0: a house).
    std::uint32_t Of(const TownRooms &held, bool sub, int part) const {
        if (!sub || part == 0) {
            return sub ? slot[0] : main;
        }
        for (int at = 0; at < kTownRooms; ++at) {
            if (held.part[at] == part) {
                return slot[at];
            }
        }
        return 0;
    }
};

} // namespace coop
