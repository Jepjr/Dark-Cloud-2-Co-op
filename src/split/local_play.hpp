// local_play.hpp: the players on this PC past the first, between the lobby that seats them (lobby\local_seats.cpp), the link that starts the
// game and the module that opens their windows (present\hand_over.cpp). Jep, 2026-12-28. DC1's SplitStartSession and
// NetplayLocalSpawnWindowPc, asked by its lobby (coop_lobby_net.ipp HandOffLocalSeats, PickScreen). No game in it.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace coop::split {

// A player on this PC as the lobby has them: the seat, its choices, the controller that holds it (its device path, "" none).
struct LocalPlayer {
    int         seat = 0;
    std::string profile;
    int         hero = -1;
    std::string pad;
};

// The host's Start with players on Split Screen: a game for each and the one window, all joining `join`.
struct SplitAsk {
    std::string              join; // this copy's game as a copy on this PC reaches it ("127.0.0.1:<port>")
    std::vector<LocalPlayer> players;
    int                      language = 0; // this copy's: the language theirs start in
};

enum class HandOver {
    kNone,
    kAsked,    // asked, not begun
    kStarting, // the window and the players' games start; this copy keeps its own window
    kBegun,    // the session began: this copy's picture goes to the split window
    kFailed,   // one of them did not start or ended before the session: DC1's refused split
};
void                    AskSplit(SplitAsk ask);
std::optional<SplitAsk> TakeSplitAsk(); // (once)
HandOver                HandOverNow();
void                    SetHandOver(HandOver now);

// Multiwindow: the player's own window is asked for at once (DC1 PickScreen).
void                    AskOwnWindow(SplitAsk ask);
std::optional<SplitAsk> TakeOwnWindowAsk(); // (once)

// The controllers players past the first hold here: this copy's own player opens none of them (DC1's claims, one controller one seat).
void HoldPad(const std::string &path);
void LetPadGo(const std::string &path);
bool PadHeld(const std::string &path);

// This copy's number among those of its folder (view window_copies.cpp), by which its display settings are kept.
void SetCopyNumber(int number);
int  CopyNumber();

// This copy is a game the host's copy started for a player of a split screen (present local_games.cpp StartPlayerGame): nobody sees its boot.
bool HandedSeat();

} // namespace coop::split
