helper: dc2steam.exe, the Steam helper; includes core, wire; never in the game (plan.md 8.1 R5; build.ps1 stages it outside
the game's glob and builds it from this folder, wire and core alone, static).
- main.cpp: its main: the two pipes to the game (its standard input and output), the reader of the game's frames, the one
  writer to the game, the loop (the game's requests, Steam's callbacks, what arrived, state sent when it changes). It exits
  when the game says quit or its pipe from the game ends: no timer, no keepalive.
- steam_api.hpp: steam_api64.dll through its flat C API (LoadLibrary, AppID 480), the one place Steam is loaded and its
  structs read: the door (a friends-only lobby of kMaxPlayers while listening, the friends hosting, a pick or an accepted
  invite joining), sessions (a friend's while hosting, or the host this copy joined); a lobby Steam refused or lost is asked for again.
- log_pipe.hpp: its standard output and error, and the Steam library's, to a pipe whose lines go to the game as kLog frames.
- Guards: modlint (core and wire only, no game header); netlint (one pipe write, the game's pipe and the log pipe its two
  reads; one Steam send and receive, in steam_api.cpp; raw copies only in steam_api.cpp and log_pipe.cpp); build-selftest
  builds it alone at kMaxPlayers 2, 4 and 8 and runs it with no Steam (steam-selftest.cpp "helper"); fast.py steam-api runs steam_api.cpp against a made-up Steam.
- From DC1 (debug\notes\reuse.md): dcsteam.cpp and netplay_steam_core, with names changed; Steam Input, the in-process mode,
  the lobby for two and DC1's test switches left out.
