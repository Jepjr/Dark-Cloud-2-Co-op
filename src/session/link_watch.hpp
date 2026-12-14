// link_watch.hpp: a quiet link's watch, never silence alone (s7-lobby-leave; design-principles C6; the net memory "probe, back
// off, ask the transport"). Jep, 2026-12-14. The lockstep's gone rule (lockstep.hpp, Lockstep::Judge and Closed: DC1's
// check-in, coop-falsedrop, DCO-877) as a value its holder keeps for one link, for a caller with no lockstep: the lobby's
// joiner watching its host, the host watching each seated joiner (DC1 coop_lobby_messages.ipp kSilence: "The host's
// connection was lost", "X lost connection"). A link that heard nothing (no datagram, no probe's answer: the far reader thread
// answers a probe while its game thread is busy, so a slow PC or a long frame is never taken for a gone one) for kQuietMs is
// probed, then twice as far apart each time; it is gone only when the system says no one is at its port (its link's
// resets grown since its probes began: a closed or crashed copy; Steam's session closed or failed) or nothing at all came from
// it for the caller's `unheard_ms` (a frozen copy or a pulled cable: UDP cannot tell more). Heard again, its probes start
// afresh. A link never heard counts its quiet from the watch's first frame. Game-free; LOCAL to its holder.
// The lockstep keeps its own copy of the rule for now (its probes ride its wait): folding it onto this is named open in
// DCO2-NEW-coop-s7-lobby-leave. Header-only (as pace.hpp): no unit of its own.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include "coop/core/player_types.hpp"
#include "coop/session/lockstep.hpp" // kQuietMs: the one quiet the session probes from
#include "coop/transport/socket.hpp"

namespace coop::session {

class LinkWatch {
public:
    // Once a frame (the caller's): the link's verdict now. Empty: not gone (heard within kQuietMs, or quiet and probed); else
    // why it is gone, in plain words.
    std::string Frame(transport::Endpoint &endpoint, PeerIx link, long long unheard_ms) {
        const long long now = endpoint.Now();
        since_ms_ = since_ms_ < 0 ? now : since_ms_;
        const transport::LinkStatus status = endpoint.Status(link);
        quiet_ms_ = now - std::max(status.last_heard_ms, since_ms_);
        if (quiet_ms_ < kQuietMs) {
            gap_ms_ = 0; // (heard again: the next quiet starts its probes afresh)
            quiet_ms_ = 0;
            return {};
        }
        if (gap_ms_ == 0 || now >= next_ms_) { // ask before deciding: its reader thread answers a probe
            if (gap_ms_ == 0) {
                resets_ = status.resets; // (the check's start: a port's reset after it is its link's word)
            }
            gap_ms_ = gap_ms_ == 0 ? kQuietMs : gap_ms_ * 2;
            next_ms_ = now + gap_ms_;
            endpoint.Probe(link, ++nonce_);
            ++probes_;
        }
        if (status.steam_session == 4 || status.steam_session == 5) { // (Steam's ClosedByPeer, ProblemDetectedLocally: DC1's)
            return status.steam_session == 4 ? "Steam says its copy closed the session" : "Steam says the session failed";
        }
        if (status.steam_session < 0 && status.resets > resets_) {
            return "the system says no one is at its port";
        }
        if (quiet_ms_ >= unheard_ms && gap_ms_ > kQuietMs) { // (its first probe had kQuietMs to be answered: this copy itself may have stood still)
            return "nothing at all heard from it for " + std::to_string(quiet_ms_) + " ms";
        }
        return {};
    }
    long long probes() const {
        return probes_;
    }
    long long quiet_ms() const { // the quiet the last frame judged (0: heard within kQuietMs)
        return quiet_ms_;
    }

private:
    long long     since_ms_ = -1; // the watch's first frame (a link never heard counts its quiet from it)
    long long     gap_ms_ = 0;    // the gap to the next probe (0: not probing: heard)
    long long     next_ms_ = 0;
    long long     resets_ = 0;    // its link's resets when its probes began
    long long     probes_ = 0;
    long long     quiet_ms_ = 0;
    std::uint32_t nonce_ = 0;
};

} // namespace coop::session
