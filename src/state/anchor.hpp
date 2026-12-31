// anchor.hpp: the state a place began from, made and taken by one function (s8-join; plan.md stage 8 tasks 2-3; setup-decisions
// 89: a join, and a test's saved moment, are anchor and replay). Jep, 2026-12-10. The M4 probe (debug\scratch\m4-replay) found
// what an anchor holds: the game's own save document as an area begins (SaveSlotWriteAutosave's document, not the floor-entry
// one, which replays the entry twice), the world's random state, the mode and its argument, DebugFlag (outside the save) and
// the pad object's input state (it keeps the last press across an area's load); and, as the lobby's join found (s8-join), the
// play-time count and the port's play-time credit, which the step's ticks read as DebugFlag is read. From it the area's start runs as it ran, and
// the frames from it replay to any later frame.
//   - MakeAnchor, at an area's start (CoopSeamAreaStart, before the mode's LoopInit): the document built by the game's own
//     SaveSlotWriteAutosave and taken by the seam CoopSeamAnchorDocument as its text (no file is written: the player's autosave
//     stays the game's; no save is read: the document's number is the highest, which no save has), then the rest read as they stand;
//   - TakeAnchorMode, before the mode starts (a copy's boot, or its next mode change: the link's arrival, a moment's load): the
//     document loaded by the game's own CMemoryCardManager::LoadFromMc (through a file of its own in this copy's saves, removed
//     after), but this copy's own options (its save's SV_CONFIG_OPTION, Time Speed aside: the session's), the mode, its argument,
//     DebugFlag, the play-time count and credit (the load resets the credit);
//   - TakeAnchorArea, at that area's start (CoopSeamAreaStart): the random state, the pad object and the scene's block.
// The bytes a join sends (AnchorBytes) are read back through the checked reader (C3). `coop` is co-op's own carried part: the
// link's (the Roster's rows), opaque here.
// The scene's block (AnchorScene; s7-continue-music): the main scene's values the area's LoopInit and the step read that no
// area start sets anew, which a copy's way to the area set: its music's two keep flags (an arriver's own New Game set one,
// title.cpp's New Game exit, while a Host Continue's leader had the save's) and the map numbers the scripts read (Continue's
// exit sets them, title.cpp; a dungeon's start neither). A saved moment's anchor.txt does not carry it yet (testhooks
// moment.cpp, a sweep's change): a moment's loader starts its area from its own, as before. With it go the maps jumped to last
// (map_numbers.hpp: mapjump.cpp's own statics, which its next jump writes into the save; s8-state-town).
// The spot a loaded town autosave puts its player at once the town's first frame can be walked (AnchorSpot; s7-autosave-spot): the
// game's loader reads it from a row marked autosave alone, which the anchor's document is not.
// Each player's bag beside the document and every profile's kept bag ride in the link's part (players BagsCarried,
// DCO2-NEW-coop-s7-profile-bags). Not carried yet (named, s8-join's ledger): the other SHARED
// statics of lifetime session (the state set's carry, a later stage), and the game's own statics outside the save that no
// part sums (stage 8's link-map census): the lobby's join found two (the play-time credit and its clock) only by the save.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "coop/state/map_numbers.hpp"
#include "coop/state/mod_values.hpp"

struct INIT_LOOP_ARG; // (the game's mode argument)

namespace coop::state {

inline constexpr std::size_t kAnchorArgBytes = 128; // INIT_LOOP_ARG's room (0x50 bytes; its size checked in anchor.cpp)

// The main scene's values its area start reads (scenesnd.hpp CScene), as the leader's stood before its LoopInit.
struct AnchorScene {
    int skip_load_bgm = 0;  // keep the song: the area start's LoadBGM loads none, so it plays none (scenesnd.cpp LoadBGM)
    int skip_play_bgm = 0;  // the next PlayBGM plays none (scenesnd.cpp PlayBGM)
    int now_map_no = -1;    // the main map's number (the scripts' event_func.cpp now map; a town's start sets it, a dungeon's not)
    int old_map_no = -1;    // the one before (the scripts' event_func.cpp old map; SetNowMapNo sets it from now_map_no)
    int bgm_vol = 0;        // the music's volume, which the scripts read (world_parts.cpp MusicPart): the last song's till the area plays one
    friend bool operator==(const AnchorScene &, const AnchorScene &) = default;
};

// The game's AutosaveSpawn (save_json.hpp) without its counter: where the leader's load left it waiting (save_slots.cpp pending_spawn).
struct AnchorSpot {
    int   map_no = -1;
    float position[4] = {};
    float rotation[4] = {};
    float camera_pos[4] = {};
    float camera_ref[4] = {};
    friend bool operator==(const AnchorSpot &, const AnchorSpot &) = default;
};

// What an anchor's coop part may be: the bags (as many bytes as a bags file: players bags.cpp), what other mods keep with the save, and the
// rest (the Roster's rows, the things, the story).
inline constexpr std::size_t kMostCarriedBags = 32u << 20;
inline constexpr std::size_t kMostCoop = kMostCarriedBags + mods::kMostKept + (1u << 20);

struct Anchor {
    std::string                document;          // the save document's text (save_json's, as a save file holds it)
    std::uint32_t              rand = 0;          // the world stream's state, its low 31 bits (all the port's generator reads)
    int                        loop = -1;         // the area's mode (PortLoopNo)
    std::vector<unsigned char> arg;               // its argument (InitArg's bytes)
    int                        debug = 0;         // DebugFlag
    int                        count = 0;         // the play-time count (GetPlayTimeCountFlag: whether the world's ticks count it)
    int                        credit = 0;        // the port's play-time credit (play_time.cpp: sixths of a unit not yet made)
    std::string                pad;               // the pad object's input state and its locks: hex "<state>:<lock>:<lock2>"
    std::optional<AnchorScene> scene;             // the scene's block (none: a saved moment's, not carried yet)
    MapNumbers                 maps;              // the maps jumped to last (with the scene's block: s8-state-town)
    std::optional<AnchorSpot>  spot;              // the kept spot still waiting (none: no town autosave was loaded, or it was taken)
    std::vector<unsigned char> coop;              // co-op's own carried part (the link's)
    friend bool operator==(const Anchor &, const Anchor &) = default;
};

// At an area's start (CoopSeamAreaStart: a dungeon's or a town's, before its LoopInit). Nothing (why said) when the game wrote no
// document (no saves folder could be made).
std::optional<Anchor> MakeAnchor(std::string *why);
// The game as it stands now, between two steps, for a friend who starts from it in a town (s8-drop-in): the same document, and that
// town's start as the game's own Continue makes it from a save (title.cpp: its mode's argument, the maps the scripts read).
std::optional<Anchor> MakeTownAnchor(int town, std::string *why);
// The same for one who comes back to its friends on a dungeon's floor: that save, begun on the floor as the world map's jump there begins it.
std::optional<Anchor> MakeFloorAnchor(int stage, int floor, std::string *why);
bool                  StartsOnFloor(const Anchor &anchor);

// The document, mode, argument and DebugFlag, before the mode starts: what the copy's main loop takes as its next mode. False (why
// said; nothing changed) when the document does not load.
bool TakeAnchorMode(const Anchor &anchor, int *loop_no, INIT_LOOP_ARG *arg, std::string *why);
// The session's end on this copy (link's close): its own Time Speed, as its save held it before the session's first take, back in
// its save (TakeAnchorMode keeps every other option of its own through a take: DCO2-NEW-coop-s7-host-settings); or `changed`,
// the one this copy's player set itself in the session, as its leader then (players SessionSettingsEnded): the changer keeps its
// change (DC1's file rule, DCO-26).
void OwnOptionsEnded(std::optional<int> changed);
// Whether a mode is an area's (a town's or a dungeon's): an anchor is made and taken only there.
bool AreaMode(int loop_no);
// The title as the next mode (its argument the game's own for it: map 0), for a copy whose arrival was given up (s7-join-edges:
// the game's own title, as DC1's session end returns every copy to its title, coop-quittitle; it may join again), and for a
// copy whose session ended (s7-leave-release: its Quit Game, its host's). Called by link SessionForget alone. The retail debug
// mode, which MainLoop's mode exit turned on, is off again.
void TitleMode(int *loop_no, INIT_LOOP_ARG *arg);
// The next mode of a copy whose session another player's ending ended while it was in another place (s10-ending): the first ending's own house
// and event (i04h01, 530: it sets the clear itself), or the last one's movie, still image and end, which map s60's event 500 has by itself.
void EndingMode(int *loop_no, INIT_LOOP_ARG *arg, bool first);
// This copy's own options across a put of another copy's state (state_carry.hpp), as across an anchor's document: kept before it,
// back after, but Time Speed, the session's (its own kept for the session's end).
void OwnOptionsKeep();
void OwnOptionsBack();
// A pad block's text (PadFits) into the pad object.
void PutPad(const std::string &text);
// The random state, the pad object and the scene's block, at the anchor's area start (CoopSeamAreaStart, before its LoopInit).
void TakeAnchorArea(const Anchor &anchor);

// The anchor as a join sends it, packed (SnapshotPack: DC1 DCO-257, DCO-673); on the taker unpacked to its form (a thread of its
// own: false, not this build's packing) and that read through the checked reader (nothing: refused whole, said).
std::vector<unsigned char> AnchorBytes(const Anchor &anchor);
bool                       AnchorUnpack(const std::vector<unsigned char> &bytes, std::vector<unsigned char> &form);
std::optional<Anchor>      AnchorFromBytes(const std::vector<unsigned char> &form);

// The pad object's block as an anchor holds it (a moment's anchor.txt writes it), and whether a text is this build's.
std::string PadText();
bool        PadFits(const std::string &text);

// This copy's saves folder (the game's save slots' root, where the anchor's document goes): a desync's files go to its `desync\`
// when stderr goes to no file (session desync_files.hpp; DCO2-NEW-coop-s7-desync-files). The game thread's.
std::filesystem::path SaveFolder();

} // namespace coop::state
