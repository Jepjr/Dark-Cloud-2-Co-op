// internet.hpp: the door to a friend on another network, as a screen reads and sets it (s7-internet-door; DC1
// coop_lobby_connection.ipp TakeFriendCode, OpenCodeEntry, coop_lobby_draw.ipp FriendValue, RouterLines, netplay_title.cpp
// NatOwnCode, NetplayLobbyFriendCode). Jep, 2026-12-15. Each copy's own (LOCAL). A host whose router lets in only those it wrote to,
// with no UPnP and no port forwarded by hand, is reached one way: its friend's code is given here, and link sends that friend's
// address four bytes a quarter second (the punch) until the session's link is up, so the friend's asks come in: in the lobby, and in
// play while the host plays alone (DC1's in-game Multiplayer has the same two rows, NAT CODE and FRIEND'S CODE). The friend
// reads its own code off its join (own_code). The host's screen is the lobby's Connection panel and its friend's code entry (view
// connection.hpp, mockup 9), in the lobby and on the game menu's Multiplayer page. Text alone: link reads a code and makes one (session JoinCode), so lobby
// and view never reach transport. The friend's code taken last is kept for next time (join.hpp, coop_join.json "friend").
#pragma once

#include <optional>
#include <string>

namespace coop::lobby {

// Where the friend's join by that code stands (DC1 FriendValue).
enum class FriendStage {
    kNone,       // no friend's code taken
    kConnecting, // taken: this copy punches towards it
    kAnswered,   // a datagram came from that friend's address
    kJoined,     // a friend is in the room, or in the session in play
};

struct InternetNow {
    bool        asking = false; // this copy's internet address is being asked for (DC1: "Finding your internet address...")
    // This copy's code by its internet address ("" none known). A host's is its whole code, by its home address with no internet's:
    // Host().code too until Start, here alone in play.
    std::string own_code;
    std::string address;        // the address that code holds, as friends type it ("203.0.113.25:47620"; "" none known)
    bool        strict = false; // ... and its router is strict: a friend may not reach it by that code
    std::string friend_code;    // the host's: the friend's code taken, as a code is shown ("K3F9-Q2XY"; "" none)
    FriendStage friend_stage = FriendStage::kNone;
    long        friend_seconds = 0; // since it was taken
    std::string refused;            // why the text given last was not taken ("" it was)
    long        read = 0;           // the texts link has read so far, taken or refused: a screen's own answer is in once it grew
    std::string port_line, port_can; // the host's: whether a friend reaches this PC's port, and what to do (session PortCheck)
    int         port = 0;            // the host's own UDP port, what a player forwards by hand (its router may show the internet another; 0 none)
};

const InternetNow &Internet();
// DC1's words for it: "Your code for the host: K3F9-Q2XY" under a join by code, "Finding your internet address..." until it is
// known, "" when neither.
std::string OwnCodeLine();
// "K3F9-Q2XY  connecting... 4 s", "...  answered", "...  joined"; "" with no friend's code.
std::string FriendLine();
// The host's word, in its lobby or in play: the friend's code as typed. Link reads it at its next frame: taken (kept
// for next time), or refused says "A code is 8 or 10 letters and digits." and the one before stays.
void TakeFriendCode(const std::string &typed);
// No friend's code has been answered for kNoAnswerSeconds, and the word that says so is due: it stands kNoAnswerShown seconds,
// then again each minute while the punch goes on (DC1 NatCodeWaitTick: 20 s, then every 60 s, a notice's 6 s).
inline constexpr long kNoAnswerSeconds = 20, kNoAnswerAgain = 60, kNoAnswerShown = 6;
bool NoAnswerDue();
// Whether the panel shows this PC's address, hidden until the player asks, the choice kept for next time (DC1 lobby_show_ip).
bool AddressShown();
void ShowAddress(bool shown);
// What a friend's code entry starts with: the code taken while this copy hosts, else the last one taken ("" none).
std::string LastFriendCode();

// Link's side: the text given, once; what it read (the code as shown, or nothing: no code); the rest as it changes; all of it
// forgotten when the hosting, the session Start made of it, or the ask ends.
std::optional<std::string> FriendCodeTyped();
void                       FriendCodeRead(const std::string &code);
void                       OwnCodeKnown(bool asking, const std::string &code, const std::string &address, bool strict);
void                       FriendAt(FriendStage stage, long seconds);
void                       PortLines(const std::string &line, const std::string &can, int port);
void                       InternetEnd();

// This copy's own settings, in co-op's own file (coop_settings.json beside the port's config.json: view settings_page.cpp keeps
// the keys it does not know), both on when the file does not say (DC1's, FEATURES.md "Settings"): "netplay_upnp", a host asks
// its router to open its port; "netplay_wan_lookup", a STUN server is asked for this PC's internet address. Read once.
struct InternetSettings {
    bool upnp = true;
    bool wan_lookup = true;
};
const InternetSettings &OwnInternetSettings();

} // namespace coop::lobby
