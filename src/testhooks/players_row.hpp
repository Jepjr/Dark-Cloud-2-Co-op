// players_row.hpp: two pads in one copy for the players rows (players_row.cpp). Called by moment.cpp's seams. Jep, 2026-12-08.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "coop/testhooks/row_seats.hpp"

struct INIT_LOOP_ARG;
struct InputScript;

namespace coop::testhooks {

// MainLoop's start (CoopSeamStart): seats DC2_LOCAL_PLAYERS players on this PC's pads, then the language row's start (below).
void LocalPlayersStart();
// Each frame's end (CoopSeamFrameEnd): the language data row's compare (below), then joins the seated players to the place and writes the row lines. row_tick: ticks after the
// moment's tick on a copy loading one (below 1 before it), else unused.
void LocalPlayersFrame(long long frame, long long row_tick);
// The floor list's lines ("row: event menu ...", "row: floor list ...") on a copy that seats nobody, as a join row's (DC2_LINK_JOIN), where
// LocalPlayersFrame says nothing: in LinkRowFrame. Nothing on a copy with its players seated.
void ListLinesUnseated(long long row_tick);
// The copy this process is in a row (its row log is ...\<copy>\row.log), or 0.
int ThisCopy();
// Whether this copy plays the player, by the row's seats (row_seats.hpp, DC2_LINK_SEATS), seated yet or not; and its first player.
inline bool PlaysHere(PlayerNo player) {
    return LinkSeats().CopyOf(player) == ThisCopy();
}
inline std::optional<PlayerNo> FirstHere() {
    return LinkSeats().FirstOf(ThisCopy());
}
// A row's copies on one PC tell each other their ports (s7-pt1-crash; DC1 netplay_socket.cpp: a copy takes the next free port
// of its range when another copy holds its first): RowPortSay writes the port this copy's Endpoint bound as port.txt in its
// folder (beside its row log); RowPortOf reads copy c's (nothing until that copy said it). No row log: nothing.
void RowPortSay(int port);
std::optional<int> RowPortOf(int copy);
// The chest DC2_ROW_OWN means from here (players_own_event.ipp), stood by in another row file (link_kept.ipp ChestCase).
void RowStoodAtChest(int chest);
// A one-line note a copy leaves in its own folder for the others to read (written whole, as the port is): RowNote writes `name`,
// RowNoteOf reads copy c's (nothing until that copy wrote it). The hello rows' joiner says its pid and its answer so.
void RowNote(const char *name, const std::string &text);
std::optional<std::string> RowNoteOf(int copy, const char *name);
// ... and that their moments are made (harness-start-together; link_row.cpp's meet): RowMetSay writes met.txt in this copy's
// folder; RowMetBy: copy c has written it (true with no row log).
void RowMetSay();
bool RowMetBy(int copy);

// The link rows (link_row.cpp). LinkRow: DC2_LINK_ROW is set (each copy seats its own players alone: row_seats.hpp). LinkRowFrame: each frame's
// end on a copy loading a moment, from the anchor (row_tick as above): the link opens at -1, then the row's lines. LinkRowEnd:
// before the copy ends. LinkRowFrameEnds: as a frame's end begins, before any row line of it.
bool LinkRow();
void LinkRowFrameEnds();
void LinkRowFrame(long long row_tick);
void LinkRowEnd(long long row_tick);
// Whether a linked copy has taken its link's frame `frames` (a copy whose own menu runs at the menu's pace runs more loop
// frames than world frames, so every copy of a link row ends at one frame, never at one count of its own frames); true unlinked.
bool LinkRowEnds(long long frames);
// The link's lines a row reads (link_row.cpp): each frame summed, the first desync, the leader's offers and anchors, an
// arriver's arrival and its end; said by `say` (the link rows' and the lobby rows' logs), `tick` the row's own.
void LinkLines(long long tick, void (*say)(const std::string &));
// The join row (DC2_LINK_JOIN, s8-join): whether this copy arrives from its boot; and its arrival (CoopSeamStart, in place of its
// moment's load): go.txt waited for, its link opened, its leader's offer taken (link::TakeOffer). True: this copy arrives.
bool LinkJoinsHere();
// A join row (DC2_LINK_JOIN): its copies' row ticks count from different areas' starts, so each ends at the group's frame the row
// names (LinkRowEnds), not at its own tick count.
bool LinkJoinRow();
// A join row's other copies open their link at their moment's area start (moment.cpp CoopSeamAreaStart, before the link's own
// AreaStart makes the anchor of it).
void LinkJoinLeadAtArea();
bool LinkJoinAtBoot(int *loop_no, INIT_LOOP_ARG *arg);

// The Hello rows (hello_row.cpp): DC2_HELLO_ROW set, copy 1 hosts and copy 2 asks from the row's first tick, each frame's end on a
// copy loading a moment; HelloRowEnd: before the copy ends (before LinkRowEnd closes the host's link).
void HelloRowFrame(long long row_tick);
// The lobby rows (lobby_row.cpp): each frame, DC2_LOBBY_ROW set, what the title and the lobby showed, said when it changes.
void LobbyRowFrame(long long frame);
// The opening cards' row (boot_row.cpp): each frame (from LobbyRowFrame), DC2_BOOT_ROW set, the boot's mode and the cards' press,
// until the title shows.
void BootRowFrame(long long frame);
// The Steam row (steam_row.cpp): each frame (from LobbyRowFrame), DC2_LOBBY_STEAM set, what this copy's Steam says.
void SteamRowFrame(long long frame);
// The lost card row (card_row.cpp): at the end of frame DC2_ROW_CARD_LOST, the renderer is handed a lost device once.
void CardRowFrame(long long frame);
// ... and before LocalPlayersStart seats players: DC2_LOBBY_ROOM's room seated and its profiles named, as the lobby's Start
// names them before anyone joins.
void LobbyRowStart();
void HelloRowEnd(long long row_tick);
// Whether this copy of a Hello row may end now: the host (copy 1) not before its joiner's answer is in or its copy is gone, since a
// host that ends on its own tick count can end before a late joiner has asked (s7-hello-host-waits); true for any other copy.
bool HelloRowEnds();
// Its scripts mode, copy 2: the game takes its scripts from a folder of this copy's own from here on, one changed; the line's words.
std::string HelloRowOwnScripts();
// The Hello's pack rows (hello_row.cpp): this copy's own row-pack, made as the mode says, mounted and told as the game's loader does; said in
// one line's words. RowTellPack: any folder or archive so.
std::string HelloRowPack(const std::string &mode);
bool        RowTellPack(const std::filesystem::path &pack);

// The voice row (av_row.cpp): DC2_ROW_PLAYER_CLOCK makes one copy a windowed player's before the link opens, DC2_ROW_VOICE plays
// a voice line on every copy from a row tick and says the frame its state first reads END. Each frame's end on a copy loading a
// moment, before LinkRowFrame.
void AvRowFrame(long long row_tick);

// A frame's time by part, work and wait apart (frame_parts.cpp; DC2_ROW_PARTS_SAY), at a frame's end, before LinkRowFrame.
void FramePartsFrame(long long row_tick);

// The fishing start's parts and frames timed (fish_load.cpp; DC2_ROW_FISH_SAY), at a frame's end.
void FishLoadFrame(long long row_tick);

// The split ring's row (split_row.cpp; DC2_ROW_SPLIT, DC2_ROW_SPLIT_KILL): each frame, the reader in copy 1, a copy's kill.
void SplitRowFrame(long long frame);

// The sound row (sound_row.cpp; DC2_ROW_SOUND): each frame, what this copy's mixer was asked to play. Before SplitRowFrame: a copy's last frame is said before its kill.
void SoundRowFrame(long long frame);

// The camera's line (camera_row.cpp; DC2_ROW_CAMTICK): each frame, the camera this copy's picture was drawn from. Before SplitRowFrame, as SoundRowFrame.
void CameraRowFrame(long long tick);

// The math row (math_row.cpp): DC2_ROW_MATH=<c> probes every math function the exe links at the row's first tick, then copy c
// plays on the system runtime's plain path (its FMA3 switch off). Each frame's end on a copy loading a moment.
void MathRowFrame(long long row_tick);

// The rand-caller probe (rand_row.cpp): DC2_ROW_RAND=<from>:<to>, each read or write of the world's random stream in those row
// ticks said with its callers at the frame's end. Each frame's end on a link row's copy, first in LinkRowFrame.
void RandRowFrame(long long row_tick);

// The log rows (log_row.cpp): DC2_LOG_ROW=held:<ms> holds stderr's writes <ms> every 2 s while the game thread says 4 lines of
// ours a frame; DC2_LOG_ROW=race:<rounds>, two threads say lines of ours as fast as they can; DC2_LOG_ROW=make:<c>:<ms>, copy c's
// partner-log.txt takes <ms> more to make; DC2_LOG_ROW=stand:<c>:<ms>, copy c's game thread stands <ms> twice. Each frame's end on a link row's copy, in LinkRowFrame after RandRowFrame.
void LogRowFrame(long long row_tick);

// A row's pad script read at the link's first delay (script_reads.cpp, DC1 coop-loadcause): ScriptReadsKeep, the moment's pad
// script as LoadAnchor installs it; ScriptReadsFrame, each frame's end on a copy loading a moment (after the link's frame).
void ScriptReadsKeep(const InputScript &script);
void ScriptReadsFrame(int frame);
// A row's presses that wait for a line of its copy's log (script_reads.cpp, DC2_ROW_PRESSES<copy>): each frame's end, by ScriptReadsFrame.
void RowPressesFrame(int frame);
// A setup's or a cable's wait for a line of a copy's row log, written where its tick stands (script_reads.cpp). RowWaitRead: text at '@', moved
// past the wait's ':'; own_copy 0 for a setup (every copy's), else the cable's copy. RowWaitDue: whether it is over, at this clock. RowWaitsNever:
// the ones not over, said once.
int  RowWaitRead(const char *&text, const char *list, int own_copy);
bool RowWaitDue(int id, long long now);
void RowWaitsNever();

// The language rows (text_row.cpp; DCO2-NEW-coop-s7-pal-lang): DC2_ROW_LANGUAGE sets a copy's language at its start (in
// LocalPlayersStart, before a moment's anchor or a join); a link row's copy says its language and the message windows the step reads each frame.
void RowLanguageAtStart();
void TextLines(long long row_tick, void (*say)(const std::string &));
// The language data row (lang_data_row.cpp, DC2_ROW_LANGDATA): PAL's per-language step data compared, once, at the copy's first
// row tick (in LocalPlayersFrame: a moment's copy holds the switches until then, and the row's twin is one).
void RowLanguageDataFrame(long long row_tick);
// The number of the player's own monster form as it holds it now, or -1 (players_lines.ipp MonsterOf): for the link row's body lines.
int MonsterHeld(PlayerNo player);
// The seated players stand by another live monster than the row's: a copy's world parts from the others' (snapshot_trip.cpp).
void PlacePlayersApart(long long row_tick);
// The state's round trip (snapshot_trip.cpp, DC2_SNAPSHOT_TRIP=T,K): each frame's end on a copy loading a moment, last.
void SnapshotTripFrame(long long row_tick, void (*say)(const char *));
// A take's preparation beside blocks mapped anew (snapshot_race.cpp, DC2_SNAPSHOT_PREP_RACE=N): at the same place.
void SnapshotRaceFrame(long long row_tick, void (*say)(const char *));

// The scripts' state count (script_state.cpp; stage 8, debug\test\measure\script_state.py): DC2_SCRIPT_STATE=<file>, each frame's
// suspended script coroutines and their stacks. Read only. Each frame's end (in LocalPlayersFrame); unset, nothing runs.
void ScriptStateFrame(long long frame, long long row_tick);

// The event script's variables (script_vars.cpp; s10-own-event), DC2_ROW_SCRIPT_VARS=<tick>;...: which changed between two looks. Read only.
void ScriptVarsFrame(long long at, void (*say)(const char *));
// One sum of all of them as they stand, and how many (link_notes.ipp FightLine). Read only.
std::uint64_t ScriptVarsSum(int &values);

// The heap count (heap_count.cpp; stage 8's first measurement, debug\test\measure\heap_count.py): DC2_HEAP_COUNT=<file>, at a
// quiet frame and 600 later, which words of the game's globals and arenas point into the heap. Read only. Each frame's end (in
// LocalPlayersFrame, so a copy from the lobby counts too); unset, nothing runs.
void HeapCountFrame(long long frame);

// The mod door's row (mod_row.cpp, DC2_ROW_MOD): its mod registered in LocalPlayersStart; its acts and lines, each frame of a linked copy.
void ModRowStart();
void ModRowAlone(long long row_tick);
void FormRowAlone(long long row_tick); // (DC2_ROW_FORM_ALONE, mod_row.cpp)
void ModRowFrame(void (*say)(const std::string &));
// The row of what a mod keeps with the save (mod_save_row.cpp, DC2_ROW_MOD_SAVE): the same, each tick of a row that seats players.
void ModSaveRowStart();
void ModSaveRowFrame(long long row_tick, void (*say)(const std::string &));

} // namespace coop::testhooks
