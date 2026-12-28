// outside_door.cpp: the way in for a friend on another network (outside_door.hpp). Jep, 2026-12-15.
#include "coop/link/outside_door.hpp"

#include <algorithm>
#include <cstdlib>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/link/punch_log.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/local_seats.hpp"
#include "coop/lobby/room.hpp"
#include "coop/session/join_code.hpp"
#include "coop/session/lobby_wire.hpp"
#include "coop/session/port_check.hpp"
#include "coop/session/punch_list.hpp"
#include "coop/transport/upnp.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/writer.hpp"

namespace coop::link {
namespace {

constexpr long long kPunchEveryMs = session::PunchList::kEveryMs; // (DC1's)
constexpr int       kDoorEvery = 8; // frames between a copy's words of its own door to the copy that started it (said again: UDP keeps no promise)

// LOCAL, lifetime: process. The host's door from its listening to its session's end, the joiner's while it asks, and a test's STUN server.
struct HostDoor {
    bool                              open = false;
    transport::Address                home;
    long long                         since_ms = 0;
    std::string                       code;       // as last said to the lobby
    std::string                       port_state; // as last logged
    std::optional<transport::Address> friend_at;
    long long                         friend_ms = 0;
    long long                         punch_ms = 0; // the next punch
    PunchLog                          log;
    session::PunchList                heard;  // Steam friends, and the further players' own copies at a joining PC
};
struct JoinDoor {
    bool     open = false;
    bool     lan = false;
    long     frames = 0;
    PunchLog log;
};
HostDoor    g_host_door;
JoinDoor    g_join_door;   // LOCAL, lifetime: process
std::string g_stun_choice; // LOCAL, lifetime: process

std::string StunServer() {
    return g_stun_choice.empty() ? std::string(transport::kStunServer) : g_stun_choice;
}

// Whether an Endpoint's way to the internet is asked for at all.
bool Asks(bool loopback_only) {
    return !loopback_only || !g_stun_choice.empty();
}

// Which address the host's code holds (DC1 NatOwnCode): the one its router opened by UPnP, for this very port (the router is
// asked once a run: a hosting on another port of the range has STUN's), when the internet reaches it; else STUN's.
std::optional<transport::Address> OutsideOf(const transport::Endpoint &endpoint) {
    int               port = 0;
    const std::string upnp = transport::UpnpOutside(port);
    if (!upnp.empty() && transport::UpnpPublic() && transport::UpnpPort() == endpoint.port()) {
        return transport::Address::Parse(upnp.c_str(), static_cast<std::uint16_t>(port));
    }
    return endpoint.Outside();
}

void SayCode(const transport::Endpoint &endpoint) {
    HostDoor                               &d = g_host_door;
    const std::optional<transport::Address> outside = OutsideOf(endpoint);
    const bool                              asking = !outside && endpoint.stun() == transport::Stun::kAsking;
    const transport::Address                at = outside ? *outside : d.home;
    const std::string                       code = asking ? std::string() : session::JoinCode(at);
    lobby::OwnCodeKnown(asking, code, code.empty() ? std::string() : at.Text(), endpoint.StrictNat());
    if (code == d.code) {
        return;
    }
    d.code = code;
    if (lobby::HostWanted()) { // (the lobby's word ends at Start; the code stays own_code's)
        lobby::HostOpened(asking ? std::string() : at.Text(), code);
    }
    if (outside) { // (the code is the address: neither is written)
        lobby::SessionLine(std::string("the code holds this PC's internet address, by ") + (endpoint.Outside() == outside ? "STUN" : "UPnP"));
    }
}

void SayPort(const transport::Endpoint &endpoint) {
    HostDoor               &d = g_host_door;
    const transport::Counts counts = endpoint.counts();
    int                     outside_port = 0;
    session::PortSeen       seen;
    seen.port = endpoint.port();
    seen.outside = endpoint.Outside();
    if (counts.udp_fresh > 0) {
        seen.fresh = counts.fresh_from;
    }
    seen.upnp_on = lobby::OwnInternetSettings().upnp;
    seen.upnp = transport::UpnpState();
    seen.upnp_known = transport::UpnpOutside(outside_port)[0] != '\0';
    seen.upnp_public = transport::UpnpPublic();
    seen.seconds = static_cast<double>(transport::Endpoint::NowMs() - d.since_ms) / 1000.0;
    const session::PortSays says = session::PortCheck(seen);
    lobby::PortLines(says.line, says.can, endpoint.port());
    if (says.state != d.port_state) {
        d.port_state = says.state;
        coop::LogLine("lobby: port forward %s (%s)\n", says.state.c_str(), says.from.c_str());
    }
}

// A seat but the host's taken: a friend is in.
bool FriendIn() {
    const auto &seats = lobby::Room().room.seats;
    return std::any_of(seats.begin() + 1, seats.end(), [](const session::LobbySeat &seat) { return seat.state != session::SeatState::kOpen; });
}

// The friend's code: read once given, then punched until the link is `up` (DC1: the first as it is taken, so this router lets the
// friend's asks in before the socket's next read). `in`: a friend is in.
void Friend(transport::Endpoint &endpoint, bool up, bool in) {
    HostDoor       &d = g_host_door;
    const long long now = transport::Endpoint::NowMs();
    if (const std::optional<std::string> typed = lobby::FriendCodeTyped()) {
        const std::optional<transport::Address> at = session::ReadJoinCode(*typed);
        lobby::FriendCodeRead(at ? session::JoinCode(*at) : std::string());
        if (at) {
            d.friend_at = at;
            d.friend_ms = now;
            d.punch_ms = now + kPunchEveryMs;
            d.log = PunchLog{};
            endpoint.Punch(*at);
            lobby::SessionLine("the friend's code taken: punching towards " + at->LogText());
        }
    }
    if (!d.friend_at) {
        return;
    }
    if (!up && now >= d.punch_ms) {
        d.punch_ms = now + kPunchEveryMs;
        endpoint.Punch(*d.friend_at);
    }
    const transport::Counts counts = endpoint.counts();
    lobby::FriendAt(in ? lobby::FriendStage::kJoined : counts.last_from.ip == d.friend_at->ip ? lobby::FriendStage::kAnswered : lobby::FriendStage::kConnecting,
                    static_cast<long>((now - d.friend_ms) / 1000));
    PunchLogFrame(d.log, endpoint, *d.friend_at, true, in ? std::optional<transport::Address>(counts.last_from) : std::nullopt, false);
}

// Everybody heard of within the last minute, punched towards (a router that lets in only those written to lets them in then).
void PunchHeard(transport::Endpoint &endpoint) {
    g_host_door.heard.Frame(transport::Endpoint::NowMs(), [&](const transport::Address &at) { endpoint.Punch(at); });
}

// This copy was started for a player beside another at a joining PC: its own door, once STUN has told it, goes to that copy, whose link takes it to
// the host (DC1 WindowPunchTick, NetSocketTellWindowCode). It has no seat yet, so the host hears nothing of it.
void SayDoor(transport::Endpoint &endpoint, const transport::Address &outside) {
    static const int asker = [] { // CONST: that copy's port
        const char *port = std::getenv("DC2_LOCAL_ASKER");
        return port != nullptr ? std::atoi(port) : 0;
    }();
    if (asker <= 0 || asker > 0xFFFF || g_join_door.frames % kDoorEvery != 0) {
        return;
    }
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    session::WriteLobbySay(w, {.who = lobby::OwnWho(), .door = outside.port});
    if (const auto d = w.ok() ? wire::Datagram::Build(wire::Kind::kLobbySay, std::nullopt, wire::PlayerSet(), w.data(), w.size()) : std::nullopt) {
        endpoint.SendToAddress(transport::Address{.ip = 0x7F000001u, .port = static_cast<std::uint16_t>(asker)}, *d);
    }
}

} // namespace

void DoorFor(const transport::Address &at, const char *who) {
    HostDoor &d = g_host_door;
    if (d.open && d.heard.Heard(at, transport::Endpoint::NowMs())) {
        lobby::SessionLine(std::string(who) + ": punching towards " + at.LogText());
    }
}

void DoorSteamCodes(const std::vector<std::string> &codes) {
    for (const std::string &code : codes) {
        if (const std::optional<transport::Address> at = session::ReadJoinCode(code)) {
            DoorFor(*at, "a Steam friend's code came");
        }
    }
}

void DoorHostOpened(transport::Endpoint &endpoint, const transport::Address &home, bool loopback_only) {
    DoorHostClosed(); // (a session's, hosting again at once)
    g_host_door.open = true;
    g_host_door.home = home;
    g_host_door.since_ms = transport::Endpoint::NowMs();
    const lobby::InternetSettings &settings = lobby::OwnInternetSettings();
    const bool                     stun = Asks(loopback_only) && settings.wan_lookup;
    const bool                     upnp = Asks(loopback_only) && settings.upnp;
    if (stun) {
        endpoint.StunStart(StunServer());
    }
    if (upnp) {
        transport::UpnpStart(endpoint.port());
    }
    coop::LogLine("lobby: listening on UDP port %d (STUN %s, UPnP %s)\n", endpoint.port(), stun ? "asked" : "off", upnp ? "asked" : "off");
    SayCode(endpoint);
}

void DoorHostFrame(transport::Endpoint &endpoint) {
    if (!g_host_door.open) {
        return;
    }
    SayCode(endpoint);
    SayPort(endpoint);
    Friend(endpoint, false, FriendIn());
    PunchHeard(endpoint);
}

void DoorPlayFrame(transport::Endpoint &endpoint, bool up) {
    if (!g_host_door.open) {
        return;
    }
    SayCode(endpoint);
    SayPort(endpoint);
    Friend(endpoint, up, up);
    PunchHeard(endpoint);
}

void DoorHostClosed() {
    if (g_host_door.open) {
        g_host_door = HostDoor{};
        lobby::InternetEnd();
    }
}

void DoorJoinOpened(HelloAsk &ask, bool by_code, bool loopback_only) {
    g_join_door = JoinDoor{};
    g_join_door.open = by_code;
    if (by_code && Asks(loopback_only) && lobby::OwnInternetSettings().wan_lookup) {
        ask.endpoint().StunStart(StunServer());
    }
}

void DoorJoinFrame(HelloAsk &ask, bool in) {
    JoinDoor &d = g_join_door;
    if (!d.open) {
        return;
    }
    const std::optional<transport::Address> outside = ask.endpoint().Outside();
    lobby::OwnCodeKnown(ask.endpoint().stun() == transport::Stun::kAsking, outside ? session::JoinCode(*outside) : std::string(),
                        outside ? outside->Text() : std::string(),
                        ask.endpoint().StrictNat());
    if (!d.lan && outside && outside->ip == ask.host().ip) {
        // The host is in this same home (DC1 netplay_link.cpp): many a router does not send a home's own datagrams back in.
        d.lan = true;
        ask.SearchLan();
        coop::LogLine("punch: the host's code has this PC's internet address: looking on the LAN too\n");
    }
    if (outside && !in) {
        SayDoor(ask.endpoint(), *outside);
    }
    ++d.frames;
    const bool lan = in && !(ask.answered_from() == ask.host());
    PunchLogFrame(d.log, ask.endpoint(), ask.host(), false, in ? std::optional<transport::Address>(ask.answered_from()) : std::nullopt, lan);
}

void DoorJoinClosed() {
    if (g_join_door.open) {
        g_join_door = JoinDoor{};
        lobby::InternetEnd();
    }
}

void SetStunServerChoice(const std::string &server) {
    g_stun_choice = server;
}

} // namespace coop::link
