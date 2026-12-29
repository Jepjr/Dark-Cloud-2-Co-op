// host.hpp: this copy as a host before the link: Host New Game and Host Continue (s7-lobby; mockup 6 frames 02, 05, 08). Jep,
// 2026-12-09. Each copy's own (LOCAL). view's title rows ask to host (HostStart); link's frame seam opens the host's Endpoint
// with this copy's Hello on it (its reader thread answers every joiner's ask: no refused joiner makes a host deaf) and says
// where it listens (HostOpened), or why it cannot (HostFailed). The code a host gives its friends is its address's join code
// (session::JoinCode, made by link: lobby holds text alone): its internet address when there is one (link outside_door.cpp: its
// router's by UPnP, else STUN's; no code while it is asked), else its LAN address (transport LocalAddress), or 127.0.0.1 when it
// listens on loopback alone (a test's copies, SetHostLoopbackChoice).
#pragma once

#include <optional>
#include <string>

namespace coop::lobby {

struct HostNow {
    bool                              wanted = false;   // Host New Game or Host Continue chosen, not ended
    bool                              new_game = true;  // New Game (false: Continue)
    std::string                       at;               // where it listens, as friends reach it (empty: not open yet)
    std::string                       code;             // at's join code
    int                               port = 0;         // the port it listens on, on this PC (at's is its router's, once the internet's address is known)
    std::string                       why_not;          // the Endpoint's failure, when it could not open (the log's)
    std::string                       words;            // ... as the lobby's window says it, for as long as this hosting lasts: nobody can come in
};

// The title's Multiplayer page opened: a host or a join comes next, so link's next frame begins this copy's Hello (lobby.hpp
// HelloReadAhead) while the player chooses. TakeMultiplayerOpened: once for each opening.
void           MultiplayerOpened();
bool           TakeMultiplayerOpened();
void           HostStart(bool new_game);
void           HostEnd();
const HostNow &Host();

// Link's side: whether the Endpoint is wanted, on loopback alone, and where it opened (its port and the address its code holds,
// again when that changes) or why it did not.
bool HostWanted();
bool HostLoopback();
void HostOpened(const std::string &at, const std::string &code);
void HostListening(int port);
int  HostPort(); // ... still the game's once Start opened its link there, 0 before any
void HostFailed(const std::string &why);

// A test's choice: the host listens on loopback alone (two copies on one PC, no firewall question). Unset: every network.
void SetHostLoopbackChoice(bool loopback);

} // namespace coop::lobby
