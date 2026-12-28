// port_check.cpp: whether a friend reaches a host's port from the internet (port_check.hpp). Jep, 2026-12-15.
#include "coop/session/port_check.hpp"

#include "coop/transport/upnp.hpp"

namespace coop::session {
namespace {

// What was seen, in DC1's order: the proof first, then what closes it, then what opens it.
PortSays State(const PortSeen &seen) {
    const bool carrier = seen.outside && (seen.outside->ip >> 22) == (0x64400000u >> 22); // 100.64.0.0/10
    const bool opened = seen.upnp == transport::kUpnpMapped || seen.upnp == transport::kUpnpForwarded;
    if (seen.fresh && !seen.fresh->home()) {
        return {"open (proven)", "a datagram from an address not written to", "", ""};
    }
    if (carrier || (seen.upnp_known && !seen.upnp_public)) {
        return {"closed (carrier NAT)", carrier ? "STUN" : "UPnP outside address", "", ""};
    }
    if (opened && seen.upnp_public) {
        return {"open (likely)", seen.upnp == transport::kUpnpMapped ? "UPnP mapped" : "UPnP: forwarded by hand", "", ""};
    }
    if (seen.outside && seen.outside->port == seen.port && !seen.outside->home()) {
        return {"open (likely)", "STUN kept the port", "", ""};
    }
    if (seen.outside && seen.outside->port != seen.port) {
        if (seen.upnp == transport::kUpnpFailed) {
            return {"closed", "STUN changed the port and UPnP failed", "", ""};
        }
        return {"unknown (port changed)", std::string("STUN changed the port, UPnP ") + (seen.upnp == transport::kUpnpTrying ? "asking" : "off"), "", ""};
    }
    if (seen.seconds > 10.0) {
        return {"unknown (no STUN answer)", "10 s without STUN", "", ""};
    }
    return {"unknown (checking)", "STUN asked", "", ""};
}

void Words(const PortSeen &seen, PortSays &says) {
    const std::string &st = says.state;
    const char *const  forward = "Port forward, or [select] Friend's code.";
    const char *const  either = "Friends can join by address or code.";
    const auto         put = [&](const std::string &line, const char *can) {
        says.line = line;
        says.can = can;
    };
    if (st == "open (proven)") {
        put("Port reachable (a friend got in)", either);
    } else if (st == "open (likely)" && says.from == "UPnP mapped") {
        put("Port reachable (UPnP opened it)", either);
    } else if (st == "open (likely)" && says.from.rfind("UPnP", 0) == 0) {
        put("Port reachable (forwarded)", either);
    } else if (st == "open (likely)") {
        put("Port may be reachable", "Friends can try your address or code.");
    } else if (st == "closed (carrier NAT)" && says.from == "STUN") {
        put("Port not reachable (your ISP's NAT)", "[select] Friend's code.");
    } else if (st == "closed (carrier NAT)") {
        put("Port not reachable (a router in front)", forward);
    } else if (st == "closed") {
        put(seen.upnp_on ? "Port not reachable (UPnP failed)" : "Port not reachable (UPnP off)", forward);
    } else if (st == "unknown (port changed)" && !seen.upnp_on) { // (the port changed and nothing asked to open it)
        put("Port not reachable (UPnP off)", forward);
    } else if (st == "unknown (port changed)") {
        put("Checking your router...", "");
    } else if (st == "unknown (no STUN answer)") {
        put("Port unknown (no internet answer)", "");
    } else {
        put("Checking your port...", "");
    }
}

} // namespace

PortSays PortCheck(const PortSeen &seen) {
    PortSays says = State(seen);
    Words(seen, says);
    return says;
}

} // namespace coop::session
