// comes_in.hpp: whether a player taken in while a place goes on waits outside it, decided once a frame, at the frame's end, for every player
// alike: whether their body is loaded here already or not. A frame is the step, then the joins (link JoinTaken), then the frame's end, where
// a body loads. A copy that has the body (the player's own) meets the join alone; were the wait asked there again, a rod put away in the step
// would let the player in one frame earlier on that copy than on one that loads the body first (review of 12-23). Game-free (players-selftest.cpp
// ComesInSelftest). Jep, 2026-12-23.
#pragma once

#include <array>
#include <cstddef>

#include "coop/core/player_types.hpp"
#include "coop/core/switches.hpp"

namespace coop {

class ComesIn {
public:
    // At the frame's end, before any body loads.
    void FrameEnd(PlayerNo player, bool waits) { waits_[static_cast<std::size_t>(player.row())] = waits; }
    // As the player would join, after the next step: the frame's end said it. asked_now: what the same question says at this moment.
    [[nodiscard]] bool Waits(PlayerNo player, bool asked_now) const {
        return SwitchOn(TestSwitch::kRodAskedAtJoin) ? asked_now : waits_[static_cast<std::size_t>(player.row())];
    }

private:
    std::array<bool, kMaxPlayers> waits_{};
};

} // namespace coop
