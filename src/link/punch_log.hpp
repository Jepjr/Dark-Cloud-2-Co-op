// punch_log.hpp: a join by code's story in the log (DC1 netplay_title.cpp PunchLog, PunchSay, PunchLogTick, its direct leg). Jep,
// 2026-12-15 (s7-internet-door). Either side, once a frame: "punch: start ...", this side's internet address once it is known,
// the first datagram heard, a count every 3 s, 15 s with no answer, then the link and the way it took. An address on the internet
// is never written (transport Address::LogText).
#pragma once

#include "coop/transport/socket.hpp"

namespace coop::link {

struct PunchLog {
    bool      on = false;
    bool      outside_said = false;
    bool      heard = false;
    bool      late = false; // the 15 s said
    bool      done = false;
    long long at_ms = 0;
    long long next_ms = 0;
    long long sent0 = 0;
    long long heard0 = 0;
};

// `target`: the friend's address (a host's punches) or the host's (a joiner's asks). `peer`: whom the friend's join came in from, once
// it is in; `lan`: found on the home network.
void PunchLogFrame(PunchLog &log, const transport::Endpoint &endpoint, const transport::Address &target, bool host,
                   const std::optional<transport::Address> &peer, bool lan);

} // namespace coop::link
