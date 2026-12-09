// punch_log.cpp: a join by code's story in the log (punch_log.hpp). Jep, 2026-12-15.
#include "coop/link/punch_log.hpp"

#include "coop/core/log_line.hpp"

namespace coop::link {

void PunchLogFrame(PunchLog &p, const transport::Endpoint &endpoint, const transport::Address &target, bool host,
                   const std::optional<transport::Address> &peer, bool lan) {
    if (p.done) {
        return;
    }
    const long long                         now = transport::Endpoint::NowMs();
    const transport::Counts                 counts = endpoint.counts();
    const std::optional<transport::Address> outside = endpoint.Outside();
    if (!p.on) {
        p.on = true;
        p.at_ms = now;
        p.next_ms = now + 3000;
        p.sent0 = counts.udp_sent;
        p.heard0 = counts.udp_heard;
        p.outside_said = outside.has_value();
        coop::LogLine("punch: start towards %s, this side's outside address %s (%s)\n", target.LogText().c_str(),
                      outside ? outside->LogText().c_str() : "not known yet", host ? "punches 4 a second" : "an ask every 20 frames");
    }
    const double seconds = static_cast<double>(now - p.at_ms) / 1000.0;
    if (!p.outside_said && outside) {
        p.outside_said = true;
        coop::LogLine("punch: this side's outside address %s (STUN)\n", outside->LogText().c_str());
    }
    if (!p.heard && counts.udp_heard > p.heard0) {
        p.heard = true;
        coop::LogLine("punch: first datagram heard from %s after %.1f s\n", counts.last_from.LogText().c_str(), seconds);
    }
    if (peer) {
        p.done = true;
        coop::LogLine("punch: direct link in %.1f s with %s%s\n", seconds, peer->LogText().c_str(), lan ? " (found on the LAN)" : "");
        coop::LogLine("punch: path = %s, join time %.1f s\n", lan ? "direct-lan" : "direct-punch", seconds);
        return;
    }
    if (now >= p.next_ms) {
        p.next_ms = now + 3000;
        coop::LogLine("punch: %.0f s: %lld probes sent, %lld datagrams heard\n", seconds, counts.udp_sent - p.sent0, counts.udp_heard - p.heard0);
    }
    if (!p.late && now - p.at_ms >= 15000) {
        p.late = true;
        if (counts.udp_heard == p.heard0) {
            coop::LogLine("punch: no answer after %.0f s (%lld probes sent); still punching\n", seconds, counts.udp_sent - p.sent0);
        } else {
            coop::LogLine("punch: %lld datagrams heard but no link after %.0f s (%lld probes sent); still punching\n", counts.udp_heard - p.heard0,
                          seconds, counts.udp_sent - p.sent0);
        }
    }
}

} // namespace coop::link
