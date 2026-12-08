// upnp.hpp: a host asks its router to forward the link's UDP port to this PC by UPnP (an Internet Gateway Device's
// WANIPConnection or WANPPPConnection service), so a friend outside the network can join by address with no manual port
// forward. Jep, 2026-12-08. DC1's netplay_upnp.* (reuse.md: take, renamed).
// On by default, as DC1 ships it (the owner, 2026-10-28: asking the router is part of Host > IP; confirmed for this game by the owner,
// 2026-12-15): it runs only while this copy hosts (link outside_door.cpp DoorHostOpened, the one caller), and the setting
// netplay_upnp false (lobby internet.hpp) asks nobody. The mapping goes as the copy quits.
// A port already forwarded to this PC by hand (the router's table says so) is left as it is. Standard SSDP (a multicast
// M-SEARCH to 239.255.255.250:1900) finds the router; SOAP over HTTP asks it. Everything runs on a thread of its own and
// logs "transport: upnp: ..." lines; nothing waits on it but the removal at exit (about a second at most).
// The mapping is leased (an hour, renewed at half of that) so a crashed copy's mapping lapses by itself; a router that
// takes only permanent leases (error 725) gets one, re-added every half hour, and the copy removes it when it quits.
#pragma once

#include <string>

namespace coop::transport {

struct UpnpOptions {
    std::string ssdp;           // a test's router: "address:port" the M-SEARCH goes to instead of the multicast group
    int         lease_s = 3600; // the lease asked for
};

// Starts the mapping of UDP port (this PC's) once, in the background; a second call does nothing. A test's copy asks no router but a
// mock on this PC (socket.hpp MayAskOutside): failed, at once.
void UpnpStart(int port, const UpnpOptions &options = {});
// The port it was started for (0 never): a copy that hosts again on another port of its range has no mapping for that one.
int  UpnpPort();

// Once mapped, or found already forwarded: the router's outside address and the outside port ("" before, or when it failed).
const char *UpnpOutside(int &port);

// Where it is: not asked, asking, mapped (ours, renewed, removed at exit), already forwarded to this PC (left alone),
// failed (UpnpWhy: a few words for the waiting line, "no UPnP router" ...).
enum { kUpnpIdle, kUpnpTrying, kUpnpMapped, kUpnpForwarded, kUpnpFailed };
int         UpnpState();
const char *UpnpWhy();

// Whether the mapping's outside address is a public one: not 10/8, 172.16/12, 192.168/16, 100.64/10 or 127/8 (a router
// behind another NAT or a carrier's, where the mapping does not reach the internet).
bool UpnpPublic();

// Removes the mapping now (the exit's handler calls it too).
void UpnpStop();

} // namespace coop::transport
