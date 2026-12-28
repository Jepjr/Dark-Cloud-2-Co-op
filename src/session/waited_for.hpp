// waited_for.hpp: whom a copy waits for now, everybody it is, for the word on its screen (link leave_release.cpp WaitingWord; DC1's StallNotice named
// one alone). Game-free: session-selftest-count.ipp asks it of any count. Jep, 2026-12-28.
#pragma once

#include <optional>

#include "coop/session/lockstep.hpp"

namespace coop::session {

// Each player of another copy held for its silence, and the leader of a copy apart from it (`apart`), that nothing was heard of for `quiet_ms`. Not one
// that quit, or was named gone, while this copy was apart: nobody to wait for (DC1 DCO-999).
inline wire::PlayerSet WaitedFor(const Lockstep &lockstep, std::optional<PlayerNo> apart, long long quiet_ms) {
    wire::PlayerSet waited;
    for (PlayerNo player : AllPlayers()) {
        if (lockstep.settings().own.Has(player) || !(lockstep.SilenceHeld(player) || apart == player) || !lockstep.ComesBack(player)) {
            continue;
        }
        if (const std::optional<long long> quiet = lockstep.QuietMs(player); quiet && *quiet >= quiet_ms) {
            waited = waited.With(wire::PlayerSet::Of(player));
        }
    }
    return waited;
}

} // namespace coop::session
