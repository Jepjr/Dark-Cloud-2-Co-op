// port_check.hpp: whether a friend reaches a host's port from the internet, from what was seen alone, and DC1's words for it
// (coop_lobby_net.ipp PortCheck, coop_lobby_draw.ipp RouterLines). Jep, 2026-12-15 (s7-internet-door). "Closed" only where it was
// detected closed (the router changed the port and nothing opened it, the provider's NAT, a router in front); unknown is never
// called closed, and only a datagram from an address this socket had never sent to proves the port open.
#pragma once

#include <optional>
#include <string>

#include "coop/transport/socket.hpp"

namespace coop::session {

struct PortSeen {
    int                               port = 0;             // the host's own
    std::optional<transport::Address> outside;              // STUN's answer
    std::optional<transport::Address> fresh;                // the last address heard that this socket had never sent to
    bool                              upnp_on = true;       // the router is asked (the setting)
    int                               upnp = 0;             // transport UpnpState
    bool                              upnp_known = false;   // the router gave an outside address
    bool                              upnp_public = false;  // ... and it is one on the internet
    double                            seconds = 0;          // since the host listens
};

struct PortSays {
    std::string state; // "open (proven)", "open (likely)", "closed", "closed (carrier NAT)", "unknown (...)"
    std::string from;  // what it was seen by (never an address: a log goes to the other players)
    std::string line;  // for the screen: whether friends reach this PC
    std::string can;   // ... and what friends can do, or the player
};
PortSays PortCheck(const PortSeen &seen);

} // namespace coop::session
