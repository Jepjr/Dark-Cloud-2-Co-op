// outside_door.hpp: the way in for a friend on another network, on the lobby's own sockets (s7-internet-door; DC1 netplay_title.cpp
// NetplayLobbyListen, NatOwnCode, NetplayLobbyFriendCode, netplay_tick.ipp's punch). Jep, 2026-12-15. The host's Endpoint asks a
// STUN server which address the internet sees it at and its router, by UPnP, to open its port, each as the player's settings say
// (lobby OwnInternetSettings: both on); its code is then that address (UPnP's when the router opened the port, else STUN's, else
// the home address, as a host with no internet has). The friend's code, once given (lobby TakeFriendCode), is punched at once
// and every 250 ms until the link is up: in the lobby until Start, and in play while no other copy is in the session (a friend who
// comes while the host already plays, or comes back: DC1's net tick runs alike at both). The joiner's Endpoint, asking by a code,
// asks STUN too: its own code for the host, and whether the host is in this same home (the code's address is this PC's own: then
// its asks go out on the home network too).
// What a host listens on for loopback alone (a test's copies) asks nobody, unless the row gives it a mock server on this PC.
#pragma once

#include <string>
#include <vector>

#include "coop/link/hello_ask.hpp"
#include "coop/transport/socket.hpp"

namespace coop::link {

// The host's: its Endpoint opened (`home`: its address without the internet's word); once a frame until Start; once a frame from
// Start on, the same Endpoint the link's now (`up`: another copy's player is in the session; nothing on a copy that hosts none);
// and closed, as the hosting ends before Start or the session after it.
void DoorHostOpened(transport::Endpoint &endpoint, const transport::Address &home, bool loopback_only);
void DoorHostFrame(transport::Endpoint &endpoint);
void DoorPlayFrame(transport::Endpoint &endpoint, bool up);
void DoorHostClosed();
// The codes this copy's Steam friends sent while it hosts (steam_link.cpp; DC1 NatLaterTick): each punched towards every 250 ms
// for a minute since it was last heard, beside the typed one, in the lobby and in play; never kept, shown or written.
void DoorSteamCodes(const std::vector<std::string> &codes);
// The same for one address: a further player's own copy at a joining PC, whose door the copy that started it said (lobby_talk.cpp; DC1 DCO-4231).
// `who`: whose it is, for the log.
void DoorFor(const transport::Address &at, const char *who);

// The joiner's: its ask opened, once a frame while it asks (`in`: the host's Hello came and is this copy's own), and over.
void DoorJoinOpened(HelloAsk &ask, bool by_code, bool loopback_only);
void DoorJoinFrame(HelloAsk &ask, bool in);
void DoorJoinClosed();

// A test's STUN server ("127.0.0.1:port"), asked though the row's copies listen on loopback alone.
void SetStunServerChoice(const std::string &server);

} // namespace coop::link
