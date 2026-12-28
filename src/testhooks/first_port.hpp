// first_port.hpp: a test pair's own ports. DC2_ROW_FIRST_PORT=<port> (the runner's, one block a pair: dcq.game) moves where this copy's
// ranges start (transport PortsOfCopy); no player's build is given it, so a player's stay at kFirstPort. The test PC runs pairs of several
// jobs at once, and the eight ports of one range were all of theirs. Jep, 2026-12-28.
#pragma once

#include <cstdlib>

#include "coop/transport/socket.hpp"

namespace coop::testhooks {

inline void RowFirstPort() {
    if (const char *first = std::getenv("DC2_ROW_FIRST_PORT"); first != nullptr && *first != 0) {
        transport::g_first_port = std::atoi(first);
    }
}

} // namespace coop::testhooks
