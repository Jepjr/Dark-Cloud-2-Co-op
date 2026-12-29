// link_watch.hpp: who is gone, never by silence alone (design-principles C6; the net memory "probe, back off, ask the transport").
// Jep, 2026-12-14; the one rule for the lockstep and the lobby since 2026-12-29. DC1's check-in (netplay_hold.cpp:351-435
// LinkedCheckIn, DCO-168, DCO-334) as a value its holder keeps for one link: the lockstep for each member (Lockstep::Judge) and for
// the host of a copy apart from it (HostGone), the lobby's joiner for its host, the host for each seated joiner. A link that heard
// nothing (no datagram, no probe's answer: the far reader thread answers a probe while its game thread is busy, so a slow PC or a
// long frame is never taken for a gone one) for kQuietMs is asked five times, kAskGapMs apart. Any word of it, and it is there: the
// next quiet starts anew. All five unanswered, it is gone if the system said since the first that no one is at its port (a closed or
// crashed copy), or Steam that the session closed or failed. Before, one such word was enough: a router that restarts, or forgets
// the way for a moment, had its player named gone within a second. Where nothing says so, it is asked five more, and so on, and gone once nothing at
// all came for the caller's `unheard_ms` (a frozen copy or a pulled cable: UDP cannot tell more). Game-free; LOCAL to its holder.
// Header-only (as pace.hpp): no unit of its own.
#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>

#include "coop/core/player_types.hpp"
#include "coop/transport/socket.hpp"

namespace coop::session {

inline constexpr long long kQuietMs = 500; // the quiet a link is asked from
// The wait for each question's answer (DC1 kCheckGapMs): five in 9.5 s.
inline constexpr long long kAskGapMs[] = {500, 1000, 2000, 4000, 2000};
inline constexpr int       kAsks = static_cast<int>(std::size(kAskGapMs));
inline constexpr long long kAgainGapMs = kAskGapMs[kAsks - 2]; // ... and the first's of each round of five after that (DC1's: the longest)

class LinkWatch {
public:
    // The link's verdict now, asked again and again while it is quiet. Empty: not gone (heard, or asked and not decided); else why it
    // is gone, in plain words. `probe`: sends one question to it.
    template <typename Probe>
    std::string Judge(const transport::LinkStatus &status, long long quiet_ms, long long now, long long unheard_ms, Probe &&probe) {
        quiet_ms_ = quiet_ms;
        if (quiet_ms < kQuietMs || (asked_ > 0 && status.heard != heard_)) { // (a word of it since the first question)
            asked_ = 0;
        }
        if (quiet_ms < kQuietMs) {
            quiet_ms_ = 0;
            return {};
        }
        const bool round_over = asked_ > 0 && asked_ % kAsks == 0 && now >= next_ms_;
        if (asked_ == 0) {
            resets_ = status.resets; // (a port's word from here on is this quiet's)
            heard_ = status.heard;
        }
        if (round_over) { // (none of five answered: what the transport says)
            if (status.steam_session == 4 || status.steam_session == 5) { // (Steam's ClosedByPeer, ProblemDetectedLocally: DC1's)
                return status.steam_session == 4 ? "Steam says its copy closed the session" : "Steam says the session failed";
            }
            if (status.steam_session < 0 && status.resets > resets_) {
                return "the system says no one is at its port";
            }
        }
        if (asked_ == 0 || now >= next_ms_) {
            next_ms_ = now + (round_over ? kAgainGapMs : kAskGapMs[asked_ % kAsks]);
            ++asked_;
            ++probes_;
            probe();
        }
        if (quiet_ms >= unheard_ms && asked_ > 1) { // (its first question had its time to be answered: this copy itself may have stood still)
            return "nothing at all heard from it for " + std::to_string(quiet_ms) + " ms";
        }
        return {};
    }
    // The same once a frame for a caller with no lockstep. A link never heard counts its quiet from the watch's first frame.
    std::string Frame(transport::Endpoint &endpoint, PeerIx link, long long unheard_ms) {
        const long long now = endpoint.Now();
        since_ms_ = since_ms_ < 0 ? now : since_ms_;
        const transport::LinkStatus status = endpoint.Status(link);
        return Judge(status, now - std::max(status.last_heard_ms, since_ms_), now, unheard_ms, [&] { endpoint.Probe(link, static_cast<std::uint32_t>(probes_)); });
    }
    int asked() const { // the questions of this quiet (0: none)
        return asked_;
    }
    long long probes() const {
        return probes_;
    }
    long long quiet_ms() const { // the quiet last judged (0: heard within kQuietMs)
        return quiet_ms_;
    }

private:
    long long since_ms_ = -1; // the watch's first frame
    int       asked_ = 0;
    long long next_ms_ = 0;   // when the last question's time is over
    long long resets_ = 0;    // its link's resets at the first question
    long long heard_ = 0;     // ... and what it had heard
    long long probes_ = 0;    // every question since the watch began
    long long quiet_ms_ = 0;
};

} // namespace coop::session
