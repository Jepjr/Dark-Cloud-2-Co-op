// state/script_files.hpp: the scripts of places read from disk ahead, on a thread. Jep, 2026-12-17.
// The game loads a script the first time something asks it, on its own thread, from two files; a file's first open takes Windows
// some ms (DC1's DCO-246: 9 ms cold, 0.1 ms after). Whether a story scene waits behind a way out (players\story_place.cpp) is asked
// in the one frame of every copy in which players part, also on the copy that stays: five scripts then, 8 to 24 ms of a frame.
// DC1's answer, for the menu's files (recipe 0024, DataReadPrefetch): a thread reads them, the game's own load takes the bytes.
// Which files: every script under map\ and lib\, the two folders a way out's question can reach (a place's script and what it
// requires). No list of places: a folder's whole content, as the port itself does for a fight's scripts on its Switch build.
// The thread reads bytes and checks their header against the source, as the port does. The load into the script machine stays on the
// game's thread, call for call the port's own, so the machine's memory is the same on every copy whether a file was read ahead or
// not. Only time hangs on it: what the thread has not read yet the game reads, as before, and the log says which.
#pragma once

namespace coop::state {

// Scripts under those folders the game's thread has read from disk itself, since the process's start (the row's count).
int ScriptsReadInPlay();

// From now on this copy's game reads each of them itself, whatever the thread has (a test hook's: one copy reads so, the other does not).
void ScriptsUnreadForTest();

} // namespace coop::state
