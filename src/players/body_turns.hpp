// body_turns.hpp: whose body is looked at and whose is loaded next as several are loaded for a giver's state, one look and one load a frame: the rule
// alone, no game in it (body_as_giver.ipp does as it says; players-selftest-turns.ipp plays it). Jep, 2026-12-29.
#pragma once

#include <array>
#include <optional>

#include "coop/core/player_types.hpp"

namespace coop::turns {

struct Turn {
    bool due = false;  // not the giver's yet
    bool look = false; // loaded, and not looked at yet
    int  loads = 0;
};
using Turns = std::array<Turn, kMaxPlayers>;

inline std::optional<PlayerNo> Fewest(const Turns &turns, bool look) {
    std::optional<PlayerNo> next;
    for (PlayerNo player : AllPlayers()) {
        const Turn &turn = turns[static_cast<std::size_t>(player.row())];
        if (turn.due && turn.look == look && (!next || turn.loads < turns[static_cast<std::size_t>(next->row())].loads)) {
            next = player;
        }
    }
    return next;
}

// The next to look at.
inline std::optional<PlayerNo> NextToLook(const Turns &turns) {
    return Fewest(turns, true);
}

// The next to load, none whose last load is not looked at.
inline std::optional<PlayerNo> NextToLoad(const Turns &turns) {
    return Fewest(turns, false);
}

} // namespace coop::turns
