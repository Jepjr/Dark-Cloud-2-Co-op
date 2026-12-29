// local_games.hpp: the processes co-op starts on this PC: a game for each of a split screen's players, the split window, a player's own
// window. Jep, 2026-12-28 (out of split_window.cpp, s11-split-window; DC1 netplay_local.cpp SpawnWindow, coop_split.cpp:642).
#pragma once

#include <filesystem>
#include <string>

#include <windows.h>

#include "coop/split/local_play.hpp"

namespace coop {

// The save folder of a pane's seat (DC1's DCO-292): the first pane's is the window's, where its player's saves are already; every other
// seat's is "local-p<seat>" beside it, so nothing one pane writes there (its log, caches, album and quick loadouts, its saves until a lobby
// names its profile: lobby\seat_saves.hpp) takes the place of another's; another one while a running game has that (split TakeSeatFolder).
// The settings stay one for all: their files are in the folder above, the same one for every seat.
// Taken before a start, for CopyArguments and StartOwnWindow to name (false: none free, nothing is started); then its game's, or free again (nullptr).
bool TakeSeatFolder(int view);
void SeatFolderGoesTo(HANDLE process);
// This copy's own save folder is its own while it runs (each copy's start).
void KeepOwnFolder();
std::wstring          Quoted(const std::wstring &text); // as CommandLineToArgvW reads it back
// This process' own arguments, less its window's, for an offscreen game of that size: a copy's data folder is the window's, its save folder
// its seat's (the last --save holds). script: with this process' input script.
std::wstring CopyArguments(int view, int width, int height, bool script);

// The game of a player who picked everything in this copy's lobby (link local_players.cpp HandedSeatStart), a view of the session's ring; the
// split window of that session, where this copy's own window stands (views: those it waits for, a bit each); and a player's own window,
// which joins this lobby from its title. The process, nullptr when it did not start.
HANDLE StartPlayerGame(const std::string &session, const split::SplitAsk &ask, const split::LocalPlayer &player, int panes); // (as large as one of so many)
HANDLE StartSplitWindow(const std::string &session, unsigned views);
HANDLE StartOwnWindow(const split::SplitAsk &ask, const split::LocalPlayer &player);

// This copy's turn into the first view of a split window it starts itself (hand_over.cpp), a step each pump of the clock.
void HandOverStep();
// Its own window still stands: it is not made its pane's size yet.
bool OwnWindowStands();

} // namespace coop
