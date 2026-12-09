// lobby.hpp: the join's game side before a session, nothing drawn (s7-hello; design-principles C5; plan.md 8.1, stage 3 item 8,
// stage 7 task 3). Jep, 2026-12-09. This copy's Hello from the game (hello_fill.cpp: the one place its game-side values are
// read; session never reads the game) and the joiner's refusal by its reason codes (hello_refusal.cpp). Each copy's own: what
// it reads is this copy's install and settings as it starts (LOCAL), for link's answer and ask, never the step's (replaylint
// reads core, state, players, sync-*); its window is view's (the lobby, mockup 6, later).
#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "coop/session/hello.hpp"

namespace coop::lobby {

// This copy's Hello as the game stands now:
//   release, build   core\build_id.hpp (kRelease, kBuildCommit: build.ps1 writes the commit into each export)
//   region           data.json's source_sha256 (Kazarov's fingerprint of the disc image the data came from): the PAL and the
//                    USA disc install.ps1 accepts (debug\build\disc.sha256); any other image: Region::kUnknown
//   language         LanguageCode, as the title's select (or the USA disc's English) left it
//   data             data.json's output_sha256 (the extracted data by content: equal on every PC for one disc)
//   mods             the packs the game mounted, in load order (CoopSeamDataPack): their count and one SHA-256 over each
//                    pack's SHA-256 (an archive by its bytes; a folder by each file's path, size and SHA-256, in path order)
//   math             the game's own math library, src\fixmath (MathMode::kFixed1): every math function the step calls is
//                    linked from it (dllshape's runtime_math refuses an exe that imports one), so no CPU or Windows build
//                    changes it; the system's FMA3 switch is no longer read
//   settings         config.json's game.* settings the step reads (ConfigGet)
//   scripts          every Luau script the game runs, by name and text (core\sha256.hpp ReadScriptSet), from the folder the game itself
//                    takes them from (CoopSeamScripts: its own index)
//   game_mods        the MoonFactory mods it runs that change the game (hello_mods.ipp); none in a build without MoonFactory
// The packs are read once a process, at the first call (a mod's big texture pack takes its read then, never during play);
// data.json once too. A value the game cannot give (no data.json: a bare extract) is left as its "unknown", which differs.
// Nothing while the scripts are still being read: once a process, by a thread of its own, begun by the first call or, sooner, by
// HelloReadAhead (link's frame, once the title's Multiplayer page opened: host.hpp). An ask or an answer waits for it and no frame does.
std::optional<session::Hello> OwnHello();
void                          HelloReadAhead();
// Whether the mods are other than the last OwnHello said: a mod's setting was changed since (the host's Hello is then filled again).
bool GameModsChanged();
// A test's: this copy's scripts stay unread for its Hello until let go (a slow disk's order, no load).
void HoldScriptsForTest(bool held);

// The joiner's verdict on the host's Hello (link\hello_ask.hpp), handed here once heard: a refusal's reason codes, one per axis
// that differs (an unreadable Hello: the release), kept for the lobby's refusal window (view, later; nothing draws them yet).
// HelloRefusalShown: what this copy holds, for the rows' numbers.
struct HelloRefusal {
    long verdicts = 0;                                     // verdicts handed since the copy started
    long refusals = 0;                                     // ... of them refusals
    bool axes[static_cast<int>(session::Axis::kCount)]{}; // the last refusal's reason codes, by session::Axis
};
void                HelloRefused(const session::Verdict &verdict);
const HelloRefusal &HelloRefusalShown();

// One line of the session's own story in the game's log (its file and stderr, the port's main category, "coop: " first): hosting
// and its code, a join asked and its answer, the room begun, the menu's lobby page opened and closed, a player in or gone.
// Once an event, never a frame's: playtest triage reads them (DCO2-NEW-coop-s7-menu-mp-page).
void SessionLine(const std::string &line);

// This copy's log, the file a player sends: the game's own logger's session file (log\log.hpp LogFilePath), which has every line
// of ours and the game's (log_sink.cpp). Empty when its config keeps no file. The game thread's (the settings page may change it).
std::filesystem::path SessionLogFile();

} // namespace coop::lobby
