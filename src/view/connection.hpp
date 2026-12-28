// connection.hpp: the host's Connection panel and its friend's code, on the lobby's screen before and during the game
// (s7-friend-code-ui; mockup 9 frames 07 to 09, 13, 15 to 19, 22, 23; DC1 coop_lobby_connection.ipp StepConnection, OpenCodeEntry,
// StepCodeEntry, coop_lobby_draw.ipp FriendValue, RouterLines). Jep, 2026-12-15. Each copy's own (LOCAL): the host's alone, as DC1's.
//   Triangle     opens and closes the panel: IP address and Steam stand in the places of Profile and Hero; Circle closes it
//   Up, Down     move in it; Cross acts: shows or hides this PC's address (kept for next time), and turns Steam on or off for friends (lobby steam.hpp)
//   Select       the friend's code, from the lobby, the panel or the page in play: the game's name entry screen (name_code.cpp)
// The lobby's own keys are off while it is open. The places and the drawing are lobby_screen.cpp's.
#pragma once

#include <string>

namespace coop {

inline constexpr int kConnectionRows = 2; // IP address, Steam

// Whether this copy has the panel: it hosts (a joiner's lobby does not change).
bool ConnectionOffered();
bool ConnectionOpen();
int  ConnectionRow();
// The screen opened or ended: the panel is shut, and what was not taken before is no news.
void ConnectionReset();

// The frame's keys (the menus' select keys and pushed buttons), before the screen's own.
enum class ConnectionKey {
    kNone,       // not the panel's: the screen's own keys run
    kTaken,      // the panel's
    kFriendCode, // Select: the screen turns to the friend's code entry
};
ConnectionKey ConnectionKeys(int keys, int push);

// The text the entry was answered with (the turn back is the screen's): link reads it at its next frame. ConnectionFrame, once a
// frame of the screen's: true the moment it was read as no code (the refusal's sound is the screen's).
void FriendCodeGiven(const std::string &typed);
bool ConnectionFrame();

// What is drawn. The header's second line: the keys, or the port's state while the panel is open. A row's tab and value. The
// message window's words around `own`, the screen's own line: the panel's two lines while it is open; else the refusal for a while, or where
// the friend's join stands, over `own` (which gives way to "No answer yet..." when that is due).
std::string ConnectionHeader();
const char *ConnectionTab(int row);
std::string ConnectionValue(int row);
std::string ConnectionWords(const std::string &own);

} // namespace coop
