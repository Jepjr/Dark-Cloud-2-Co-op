// target_rule.hpp: whom a monster goes after (plan.md stage 6 task 6). Jep, 2026-12-08. The rule is Dark Cloud Co-op's, read
// from its code (coop_target.cpp TargetOf at v0.4): the nearest player it can go after; the one it holds stays until another
// is nearer by more than the switch margin (a monster standing between two players does not turn every tick) or can no longer
// be gone after; with nobody to go after the answer is nothing and the caller leaves the monster as it is.
// One function for players 1 to kMaxPlayers; it reads no game state (the players' distances come in), so every copy answers alike.
#pragma once

#include <array>
#include <optional>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"

namespace coop {

// How much nearer a player has to be than the one a monster holds before the monster turns to it (DC1's kSwitchMargin).
inline constexpr float kTargetSwitchMargin = 15.0f;

// One player as a monster sees it: whether it can be gone after (in the place, standing) and how far it is.
struct TargetCandidate {
    bool  can = false;
    float distance = 0.0f;
};

constexpr std::optional<PlayerNo> ChooseTarget(const std::array<TargetCandidate, kMaxPlayers> &players, std::optional<PlayerNo> held) {
    std::optional<PlayerNo> nearest;
    for (PlayerNo player : AllPlayers()) {
        const TargetCandidate &one = players[static_cast<std::size_t>(player.row())];
        if (one.can && (!nearest || one.distance < players[static_cast<std::size_t>(nearest->row())].distance)) {
            nearest = player;
        }
    }
    if (!nearest) {
        return std::nullopt;
    }
    if (held && players[static_cast<std::size_t>(held->row())].can &&
        !(players[static_cast<std::size_t>(nearest->row())].distance + kTargetSwitchMargin < players[static_cast<std::size_t>(held->row())].distance)) {
        return held;
    }
    return nearest;
}

} // namespace coop
