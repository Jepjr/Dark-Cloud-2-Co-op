// local_play.hpp: the players on this PC past the first, between the lobby that seats them (lobby\local_seats.cpp), the link that starts the
// game and the module that opens their windows (present\hand_over.cpp). Jep, 2026-12-28. DC1's SplitStartSession and
// NetplayLocalSpawnWindowPc, asked by its lobby (coop_lobby_net.ipp HandOffLocalSeats, PickScreen). No game in it.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "coop/split/panes.hpp"

namespace coop::split {

// A player on this PC as the lobby has them: the seat, its choices, the controller that holds it (its device path, "" none).
struct LocalPlayer {
    int         seat = 0;
    std::string profile;
    int         hero = -1;
    std::string pad;
    std::uint64_t who = 0; // the player's own number, by which the host knows its seat (session LobbySay::who)
};

// The host's Start with players on Split Screen: a game for each and the one window, all joining `join`.
struct SplitAsk {
    std::string              join; // the game as a copy on this PC reaches it: this copy's own ("127.0.0.1:<port>"), or the host this copy joined, as it joined it
    bool                     by_code = false; // ... a code
    bool                     elsewhere = false; // another PC's game, which this copy joined
    int                      asker_port = 0; // ... by this port of its own, where theirs say their way through the routers (link outside_door.cpp)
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
void                    SetHandOver(HandOver now); // (kFailed, kNone: what was asked and has not begun is asked no more)
// The split window this copy hands its picture to is one it started itself (present hand_over.cpp): it seats players here, in that window too.
void SetOwnSplit(bool own);
bool OwnSplit();

// Multiwindow: the player's own window is asked for at once (DC1 PickScreen).
void                    AskOwnWindow(SplitAsk ask);
std::optional<SplitAsk> TakeOwnWindowAsk(); // (once)
// How far the own window of the player with this controller is: started once its game runs, as that game says (SayOwnWindowRuns, each frame of its own; the
// PC's table). Nothing: it did not start, or it ended before it said so.
enum class OwnWindow { kAsked, kStarted };
std::optional<OwnWindow> OwnWindowNow(const std::string &pad);
void                     SayOwnWindowRuns(std::uint32_t pid);

// The games started here for those players, each from its ask till its process is gone: the one owner of a player's controller past the lobby
// (DC1 DCO-609: free once its copy is gone). `ends`: its session is over here, so it is closed (hand_over.cpp).
struct LocalGame {
    int           seat = 0;
    bool          window = false; // a window of its own; else a pane
    std::string   pad;
    std::uint32_t pid = 0; // 0: asked, not started
    bool          ends = false;
    bool          stays = false; // it goes on whatever becomes of this copy (KeepGamesPlaying)
};
const std::vector<LocalGame> &LocalGames();
void                          GameStarted(int seat, bool window, std::uint32_t pid); // (0: it did not start)
void                          GameGone(std::uint32_t pid);
bool                          PaneGameThere(int seat); // the pane of the player in this seat: asked, starting or playing
bool                          AnyGameEnds();           // (the next ones wait till these are gone)
void                          EndGames(bool windows_too);
void                          EndPaneGame(int seat); // (one that did not get in)
// The one end of what this copy started for players here: the lobby's or the session's, however it came (lobby local_seats.cpp LocalSeatsEnd).
void EndLocalPlay();

// A joining PC's first player quits: the others here play on, each game with its own way to the host, and this copy closes if they share its window
// (DC1 DCO-586: it does not matter which one quits). At the host's PC everybody's session ends with the host's.
void KeepGamesPlaying();

// This copy was started for a seat and that seat is given up: it closes, its pane leaving the window (DC1 SplitViewQuits, DCO-314).
void EndThisCopy();
bool ThisCopyEnds();
// The game's ending begins here. It plays once on a PC, in its first player's game, which makes the one save, everyone's things in it: a game that was
// started for another seat closes instead (DC1 DCO-298, netplay_loads.ipp: each seat window of the host's PC). True: it plays here.
bool EndingPlaysHere();

// The controllers players past the first hold here, in the lobby or by their games: this copy's own player opens none of them (DC1's claims, one controller one seat).
bool HoldPad(const std::string &path); // (false: another window of this PC has it)
void LetPadGo(const std::string &path);
bool PadHeld(const std::string &path);
// The same over every window of the game on this PC: the table all copies share that one started (panes.hpp PcClaims), a controller its process'. A game started
// here has its player's from its start on. OwnPad: this copy's own player's, "" none known; PadElsewhere: another copy's.
PcClaims &PadClaims();
std::uint32_t OwnPid();
void      OwnPad(const std::string &path);
bool      PadElsewhere(const std::string &path);

// The save folder of a game that starts for a player past the first: "local-p<seat>" in `beside`, or, while another running game has that one (a Multiwindow
// window, whose seat was given back and is another player's now), the first free one past the seats' own. Claimed for `pid`; nothing when all are in use.
// No folder is ever moved or emptied: seat_saves.cpp lists the saves of each, 2 to kSeatFolders.
inline constexpr int kSeatFolders = 2 * kMaxPlayers;
std::string                          FolderKey(const std::filesystem::path &folder); // one key however the path is spelled
std::optional<std::filesystem::path> TakeSeatFolder(PcClaims &claims, const std::filesystem::path &beside, int seat, std::uint32_t pid);

// This copy's number among those of its folder (view window_copies.cpp), by which its display settings are kept.
void SetCopyNumber(int number);
int  CopyNumber();

// This copy is a game the host's copy started for a player of a split screen (present local_games.cpp StartPlayerGame): nobody sees its boot.
bool HandedSeat();
// Somebody looks at this copy's half of the window: it was started for a seat by a copy with a window of its own (DC2_LOCAL_SEEN), not by a test's.
bool PaneSeen();
// This copy is a player's own window, opened from the lobby of this PC's host (StartOwnWindow).
bool OwnWindowSeat();

} // namespace coop::split
