// join_ask.hpp: the joiner's ask on the game's frame (s7-lobby; join_ask.cpp). Jep, 2026-12-09.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "coop/session/lobby_wire.hpp"
#include "coop/transport/socket.hpp"

namespace coop::link {

// Once a frame, from the frame's pad seam, linked or not: the lobby module's ask, asked and judged (join_ask.cpp).
void JoinAskFrame();
// Once a frame, the same: the host's Endpoint before the link, while the lobby module wants this copy to host (host_listen.cpp).
void HostListenFrame();
// This copy's Hello on its Endpoint, filled from the settings in force (host_listen.cpp): put as the Endpoint opens, and again
// by HelloFrame, once a frame, when a step setting in force changed, so every ask is told today's (DC1 fills its Hello anew for
// each it sends: NetplayHelloMake). The answer stays the reader thread's: a host in a load answers all the same.
void PutHello(transport::Endpoint &endpoint);
void HelloFrame(transport::Endpoint &endpoint);
// The Hello last put, as one number (session HelloFit; 0: none whole yet): whom this host gives a seat to.
std::uint64_t HelloFitSaid();

// The lobby's messages (lobby_talk.cpp). The joiner's: the ask's Endpoint taken over once the Hello is the same, then once a
// frame. The host's: once a frame on its listening Endpoint, given back (nothing once Start opened the link on its port).
// Whether Start opened the link (the title takes New Game: view).
void                                 JoinerTalkTake(std::unique_ptr<transport::Endpoint> endpoint, const transport::Address &host);
void                                 JoinerTalkFrame();
// The host this copy sits with in its lobby (nothing: in no lobby, or not seated there yet).
std::optional<transport::Address>    JoinedHost();
std::unique_ptr<transport::Endpoint> HostTalkFrame(std::unique_ptr<transport::Endpoint> endpoint);
// The host's room in its game under way (s8-drop-in; DC1 FEATURES.md:66 "the lobby shows up on the joiner's screen only. The host
// keeps playing", coop_lobby_step.ipp PlayingReceive): a friend's say as the session's lockstep reads it (HostPlayHeard, on the
// game thread), and once a frame on the link's Endpoint (HostPlayFrame): the friend seated, its choice taken, the room said to
// it; once ready, it is the session's (link TakeArriver) and the room says it start: it begins as a joiner at Start does.
void                                 HostPlayHeard(const transport::Received &received);
void                                 HostPlayFrame(transport::Endpoint &endpoint);
// The joiner's side of it, for the players beside it (a second controller on the Multiplayer page, or one whose game starts at the host's Start): the
// host's room and their games' doors as the lockstep reads them, and once a frame what this copy asks for them (DC1 StepPlayingGuestSeats).
void                                 JoinerPlayHeard(transport::Endpoint &endpoint, const transport::Received &received);
void                                 JoinerPlayFrame(transport::Endpoint &endpoint);
// The host left its lobby before Start (host_listen.cpp, before its Endpoint closes): its room closed, said kEndSays times to
// every seated joiner (DC1 kTableClosed), and its seats forgotten.
void                                 HostTalkClose(transport::Endpoint &endpoint);
// The session the lobby began ended (link Close): the room emptied (lobby RoomSessionEnded), the start's profile names
// forgotten (players ForgetProfiles), the talk's own state with them (DC1 coop_lobby_step.ipp SessionEnded, DCO-715).
void                                 LobbySessionEnded(const char *why);
bool                                 LobbyBegun();
// A join given up (link GiveUpJoin, s7-join-edges): the lobby's talk and its room end on this copy, as the lobby page's own
// leave ends them, so its title is a booted copy's (DC1 coop-quittitle); the join's words stay for the title's join window.
void                                 LobbyTalkEnd();
// The room's profiles to players (NameProfiles), seat p's for player p, as Start leaves the room: a seat's profile is new
// when the room's list (the host's save's profiles) does not hold it. Start calls it before it opens the link, so each
// player joins under its profile; alike on every copy, which all hold the room the host decided.
void NameRoomProfiles(const session::LobbyRoom &room);

} // namespace coop::link
