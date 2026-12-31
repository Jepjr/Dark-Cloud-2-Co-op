// swap_set.cpp: the swap set (swap_set.hpp). Jep, 2026-12-08. From M2's probe (debug\wt\m2-swap\src\testhooks\m2probe.cpp:
// Enter, Leave, the round trip; 0 faults in 21,136 passes on the dev PC and the test PC), with the kept values in their own buffer instead
// of the first player's copy, so every player's copy is its own.
#include "coop/players/swap_set.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/mod_numbers.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/support.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/mod_values.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/state/state_heap.hpp"

namespace coop::swap {
namespace {

// What a player who comes to where others stand begins the line with, having no value of its own of it (CopyLive). Every line says it, or the
// table does not compile (AllSay): the resident's was taken for every line, whatever the resident was doing (DCO2-NEW-coop-s9-comer-own-start).
enum class Comes : unsigned char {
    kUnsaid,
    kPlaces,  // the resident's: it is the place's, or the routine that reads it has set it first
    kBodys,   // the resident's until its body, its pad or its own record gives the player's, on the way in (bodies.cpp FieldsOfBody, JoinPlace)
    kZero,    // zero, as the game's own start of it is (EditInit, EditControlInit, InitTakePhoto, InitDungeon): it does nothing yet
    kNone,    // -1 in every byte: the game's "none"
    kAsFirst, // as this process first had it (first): the Georama editor as InitEditFlag leaves it, closed and with no part in hand
};

// A line of the table: a field by the name its seam (or bodies.cpp) hands in, the place it lives in (kNone: the session),
// what its bytes are, whether a drawing pass exchanges it too, whether it is a pad field (Hold puts the holder's in), whether
// its binding starts it at zero for everyone (fresh: a routine's static whose value from before the session is this copy's
// own history, which no other copy has; zero is the game's own start value of it), whether its binding starts it as this process first
// had it (first: the Georama editor's statics, of which the game's InitEditFlag starts some anew at a town's start and leaves others as
// the last editor left them, and whose start values are not all zero: SysMesNo, UndoData).
struct Line {
    const char *name;
    Place       place;
    Kind        kind;
    Comes       comes = Comes::kUnsaid;
    bool        draw = false;
    bool        pad = false;
    bool        fresh = false;
    bool        first = false;
    bool        any_place = false; // (a mod's alone: it ends with every place, a floor or a town)
};
constexpr Place kSession = Place::kNone, kFloor = Place::kDungeon, kTown = Place::kTown;
constexpr Kind  kV = Kind::kValue, kA = Kind::kAddress, kW = Kind::kView;
constexpr bool  kFresh = true, kFirst = true;
using enum Comes;

// The swap set, in the one order every copy exchanges and sums it in (census 1; the names the recipes' seam calls give).
// A new per-actor field is a new line here and nowhere else.
constexpr Line kTable[] = {
    // every place: the user data's per-player part, the battle view, the pads, the action script's current body
    {"BattleParamater", kSession, kA, kBodys}, // (an object with pointers; its hit points are summed by name: SwapPart)
    {"active_chr_no", kSession, kV, kBodys},
    {"monster_id", kSession, kV, kBodys},
    {"used_data", kSession, kV, kBodys},
    {"money", kSession, kV, kBodys},
    {"aquarium", kSession, kV, kBodys}, // (a profile's own, beside its bag, while the aquarium is not shared: bags.cpp AddBagFields)
    {"GamePad__2", kSession, kA, kBodys, false, true},
    {"PadCtrl", kSession, kA, kBodys, false, true},
    {"action_info", kSession, kA, kPlaces},
    {"nowScene__2", kSession, kA, kPlaces},
    // the camera item's mode, zoom and counts (photo.cpp): step state its user's pass writes from its pad
    {"TakePhotoMode", kSession, kV, kZero},
    {"AddProj", kSession, kV, kZero},
    {"CameraTexb", kSession, kV, kPlaces},
    {"ShutterAnmCnt", kSession, kV, kZero},
    {"ShowTakePhotoCnt", kSession, kV, kZero},
    {"OpenMenu", kSession, kV, kZero},
    {"water_cnt", kSession, kV, kZero},
    {"npc_heal_cnt", kSession, kV, kZero, false, false, kFresh},
    // the routines' own per-actor statics (CoopSeamActorStatic, CoopSeamActorAddress), by file. Fresh where a session's first use finds only what
    // this copy left there; not where that is the world's (ActiveCharaNo, OldPos: written before the seam, or in the house the session began in)
    // or the start is not zero ("shot sw" 1, change_fx_loop and kept_target -1): a joiner has those by the anchor (ValuesCarried)
    {"old_angle", kSession, kV, kZero, false, false, kFresh},
    // (a function's own static is history by construction, its function its only writer: fresh; "shot sw" starts at one,
    // which a fresh line cannot give: DCO2-NEW-coop-s7-return-replay, Left open)
    {"RunScript ang", kSession, kV, kZero, false, false, kFresh},
    {"shot canon_slot", kSession, kV, kZero, false, false, kFresh},
    {"shot sw", kSession, kV, kPlaces},
    {"machine gun cnt", kSession, kV, kZero, false, false, kFresh},
    // the low-life warning's steps to its next look (dng_event.cpp counter_1489): counted in each member's pass (CoopSeamLowLife)
    {"StatusWarningSnd counter", kSession, kV, kZero, false, false, kFresh},
    // the battle view's time statics (userdata.cpp: SetChrNo and RefreshParamater, both from the seam, write them from the
    // scene; zero is the game's start value and SetChrNo's): a copy's from before the session are its own history
    {"BattleParamater_Time", kSession, kV, kZero, false, false, kFresh},
    {"BattleParamater_TimeBand", kSession, kV, kZero, false, false, kFresh},
    {"FishGamePreEquip", kSession, kA, kZero},
    // a town's walk: the town's own start sets each (editloop.cpp EditInit, editctrl.cpp EditControlInit) before its routine's seam binds it, or
    // it is fresh; so none outlives its town (as a session's, an arriver's floor anchor gave them and its next town's start was undone)
    {"ActiveCharaNo", kTown, kV, kPlaces},
    {"CharaAngleTarget", kTown, kV, kZero},
    {"CharaAngleTargetFlag", kTown, kV, kZero},
    {"CharaOldPos", kTown, kV, kZero, false, false, kFresh}, // (where it stood a step ago, for the lines of Palm Brinks' walk: town_parts.hpp; no town's start sets it)
    {"CharaFallFlag", kTown, kV, kZero},
    {"CharaMotionMode", kTown, kV, kZero},
    {"CharaMotionModeCnt", kTown, kV, kZero},
    {"ControlCharaID", kTown, kV, kPlaces},
    {"HamonCnt", kSession, kV, kZero, false, false, kFresh}, // (the walk's ripple count, its function's own static: fishing walks a floor by it too, fishing.cpp:2100)
    {"LadderData", kTown, kV, kZero, false, false, kFresh},
    {"LadderMode", kTown, kV, kZero},
    {"LadderStep", kTown, kV, kZero, false, false, kFresh},
    {"LastCInfo2", kSession, kA, kPlaces}, // (an ACTION_DAMAGE *)
    {"LdrBottomPos", kTown, kV, kZero, false, false, kFresh},
    {"LdrBtmFoot", kTown, kV, kZero, false, false, kFresh},
    {"LdrNext", kTown, kV, kZero, false, false, kFresh},
    {"LdrPos", kTown, kV, kZero, false, false, kFresh},
    {"LdrRot", kTown, kV, kZero, false, false, kFresh},
    {"LdrSound", kTown, kV, kZero, false, false, kFresh},
    {"LdrTopFoot", kTown, kV, kZero, false, false, kFresh},
    {"LdrTopPos", kTown, kV, kZero, false, false, kFresh},
    {"LdrTopWalk", kTown, kV, kZero, false, false, kFresh},
    {"LockChara", kTown, kV, kZero},
    {"MoveInfo", kTown, kV, kZero},
    {"OldMtnRate", kTown, kV, kZero, false, false, kFresh},
    {"StdPos", kTown, kV, kZero, false, false, kFresh},
    {"ViewMode", kTown, kV, kZero},
    {"WalkChara", kSession, kA, kPlaces},  // (a CCharacter2 *: two copies of one game differed in it)
    {"OldPos", kSession, kV, kPlaces},     // a door's arrival (mapjump.cpp): where the member stood before an interior, to come back to
    {"OldRot", kSession, kV, kPlaces},
    // the town's eye view (editctrl.cpp): its heading turns the keyboard walk (first_person_walk.cpp TownFirstPersonWalk), and
    // its start is refused for a member the town's line cancels it for; the mouse eye's once-a-read count
    {"EyeViewCancelOnce", kTown, kV, kZero},
    {"viewAngleH", kTown, kV, kZero},
    {"viewAngleV", kTown, kV, kZero},
    {"TownMouseEyeAfterControl consumed_read", kTown, kV, kZero, false, false, kFresh},
    // the hero change's flash and stars (menuchr.cpp): the step's (ChangeSetUnit refuses a change while its own plays), stepped
    // and drawn by the frame's effect pass for each member (CoopSeamQuickChangeEffect)
    {"change_fx_pending", kSession, kV, kZero},
    {"change_fx_loop", kSession, kV, kNone},
    {"change_fade_frames", kSession, kV, kZero},
    {"change_spark_frames", kSession, kV, kZero},
    {"change_spark_count", kSession, kV, kZero},
    {"change_sparks", kSession, kV, kZero},
    // the port's quick loadout (quick_loadout.cpp): its panel is its player's own (view lines: exchanged, never summed), the
    // reload its equip started and the lock-on it gives back after are the step's (CoopSeamPlayerLoadoutKey, KeptTargetBack)
    {"quick_loadout panel_open", kSession, kW, kZero},
    {"quick_loadout fade", kSession, kW, kZero},
    {"quick_loadout request_slot", kSession, kW, kNone},
    {"quick_loadout reloading", kSession, kV, kZero},
    {"quick_loadout kept_target", kSession, kV, kZero},
    // a dungeon floor
    {"MainChara__2", kFloor, kA, kBodys, true},
    {"floor player_chara", kFloor, kV, kBodys},
    {"DngStatus.active_item", kFloor, kV, kZero},
    {"DngStatus.eye_view", kFloor, kV, kZero},
    {"DngStatus.status_count", kFloor, kV, kZero},
    // (these four fresh: the floor's start sets none, or the phase alone, so the rest is what an earlier floor left on this copy)
    {"viewAngleH__2", kFloor, kV, kZero, false, false, kFresh},
    {"viewAngleV__2", kFloor, kV, kZero, false, false, kFresh},
    // the floor's eye step (cameracontrol.cpp CCameraControl::Step, first_person_walk.cpp): its once-a-read count and the walk's
    // own body, scene and read (a walk goes on while its body runs it)
    {"CCameraControl::Step consumed_eye_read", kFloor, kV, kZero, false, false, kFresh},
    {"walking_chara", kFloor, kA, kZero, false, false, kFresh},
    {"walking_scene", kFloor, kA, kZero, false, false, kFresh},
    {"walking_read", kFloor, kV, kZero, false, false, kFresh},
    {"LevelupInfo", kFloor, kV, kZero, false, false, kFresh},
    {"DamageScore2", kFloor, kV, kZero, false, false, kFresh},
    {"VoiceUnit", kFloor, kV, kZero, false, false, kFresh}, // the voice of the Ridepod the player rides (ridepod_voice.hpp); it draws the world's numbers
    {"MsgTaskMan", kFloor, kW, kPlaces},            // the message strip: stepped by the draw of the copy that shows the player
    {"DngStatus.cursor_fade", kFloor, kW, kPlaces}, // the active item cursor's opacity: moved by the status board's draw
    // the "!" over the head, asked by the player's own event check and taken by the draw (dng_main.cpp; passes.cpp CoopSeamFloorMarks)
    {"RedMarkModel draw_request", kFloor, kW, kZero, true, false, kFresh},
    {"BTsubo", kFloor, kA, kPlaces},
    {"BTsubo2", kFloor, kA, kPlaces},
    {"BTsuboCol", kFloor, kA, kZero},
    {"floor scene slot 0", kFloor, kA, kBodys, true},
    {"floor scene slot 1", kFloor, kA, kBodys, true},
    {"floor scene slot 2", kFloor, kA, kBodys, true},
    {"floor scene slot 3", kFloor, kA, kBodys, true},
    {"floor scene slot 4", kFloor, kA, kBodys, true},
    {"floor scene slot 5", kFloor, kA, kBodys, true},
    // a town
    {"town player_chara", kTown, kV, kBodys, true},
    // what the walk's event check found where the player stands (sceneevent.cpp CScene::GetMapEvent), for the mark the draw puts over it
    {"town map_event_no", kTown, kV, kZero, true, false, kFresh},
    {"town scene slot 0", kTown, kA, kBodys, true},
    {"town scene slot 1", kTown, kA, kBodys, true},
    {"town scene slot 2", kTown, kA, kBodys, true},
    {"town scene slot 3", kTown, kA, kBodys, true},
    {"town scene slot 4", kTown, kA, kBodys, true},
    {"town scene slot 5", kTown, kA, kBodys, true},
    // a player's own Georama editor (georama_own.cpp; editmode.cpp's statics, bound as the town starts): its mode, cursor, part in
    // hand, undo and edit camera; what only its draw reads or counts is the view kind
    {"georama builder", kTown, kV, kZero, false, false, kFresh},
    {"georama camera", kTown, kA, kPlaces},
    {"EditModeNo", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"MagnetEnable", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"HighSpeedMoveCnt", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PutSideMode", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PuuSideRotCameraFlag", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PlacePartsNo", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PartsInfoID", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"RemainPartsNum", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PlacePartsFlag", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PartsHeight", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"MagnetPartsFlag", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PaintItemNo", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"CursorLockCnt", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PlaceRiverCnt", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"RemoveMtnCnt", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"eDirCurLen", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"NowSelectWallParts", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"SelectWallGroup", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"CtrlLockFlag", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"eCameraDist", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"eCurRot", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"SysMesCnt", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"SysMesNo", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"UndoData", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PaintColor", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"eCurPos", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"eCurNowPos", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"ePartsCurPos", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"ePartsCurNowPos", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"ePartsCurRot", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"ePartsCurNowRot", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"PlaceRiverPos", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"RemoveMtnPos", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"RemoveMtnCurPos", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"eDirCurRot", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"WallPutPos", kTown, kV, kAsFirst, false, false, false, kFirst},
    {"WallInfo", kTown, kV, kAsFirst, false, false, false, kFirst},
    // a fishing (fishing.cpp): what its routines count in statics of their own; the file's are each fisher's by its slot (fishing_words.ipp)
    {"fishing hamon_count", kSession, kV, kZero, false, false, kFresh},
    {"fishing boze_cnt", kSession, kV, kZero, false, false, kFresh},
    {"fishing pull_uki_cnt", kSession, kV, kZero, false, false, kFresh},
    {"fishing act_count", kSession, kV, kZero, false, false, kFresh},
    {"fishing charge_point", kSession, kV, kZero, false, false, kFresh},
    {"fishing act_interval", kSession, kV, kZero, false, false, kFresh},
    {"fishing snd_cnt battle", kSession, kV, kZero, false, false, kFresh},
    {"fishing font_h", kSession, kV, kZero, false, false, kFresh},
    {"fishing snd_cnt tension", kSession, kV, kZero, false, false, kFresh},
    {"GeoramaMouseCamera consumed_read", kTown, kV, kZero, false, false, kFresh},
    {"CharaStatus", kTown, kV, kZero, false, false, kFresh}, // (the buggy chase: what the player does with the bomb, pbuggy.cpp)
    {"PreMenuCount", kTown, kW, kZero},
    {"PreMenuMaxCount", kTown, kW, kZero},
    {"EditHelpMesNo", kTown, kW, kNone},
    {"EditHelpMesParam", kTown, kW, kZero},
    {"EditHelpMesParam2", kTown, kW, kZero},
    {"now_balance_h", kTown, kW, kZero},
    {"DrawEditCursorParts cnt", kTown, kW, kZero}, // (the pulse of a builder's part in hand: each builder's own, on the copy that draws it)
};
constexpr int kLines = static_cast<int>(std::size(kTable));

consteval bool AllSay() {
    for (const Line &line : kTable) {
        // (one that starts at zero, or as first had, for everyone at its binding starts so for a comer too)
        if (line.comes == kUnsaid || (line.fresh && line.comes != kZero) || line.first != (line.comes == kAsFirst)) {
            return false;
        }
    }
    return true;
}
static_assert(AllSay(), "a line of kTable does not say what a comer starts from (Comes), or says another start than its binding's");
constexpr int kMostLines = kLines + mods::kMostHere;

// CONST: the table's lines, then one a per-player value a mod registered or the build found (state mod_door.hpp, mod_values.hpp), written once as the door shuts
// (ModDoorShut), the same on every copy with the same mods.
struct AllLines {
    Line                    lines[kMostLines]{};
    int                     count = kLines;
    const mods::Registered *mod[mods::kMostHere]{};
};
consteval AllLines TableLines() {
    AllLines all;
    for (int i = 0; i < kLines; ++i) {
        all.lines[i] = kTable[i];
    }
    return all;
}
constinit AllLines g_lines = TableLines();

using FieldBytes = std::vector<unsigned char, state::StateMemory<unsigned char>>; // (carried with the state: src\state\snapshot.hpp)

// A line's field in this copy: where it is (nullptr: its seam has not handed it in yet, or its place ended), each player's
// value of it, the live values kept aside while another player's pass runs.
struct Field {
    unsigned char             *address = nullptr;
    int                        size = 0;
    FieldBytes                 copy[kMaxPlayers]; // each player's value (the holder's: as its last pass left it)
    Store                      store = nullptr;   // a kept field: each player's value is its own record's bytes
    Apart                      apart = nullptr;   // a kept field exchanged only while this says so (nullptr: always)
    unsigned char             *aside = nullptr;   // ... and where the value the globals would hold is while it does not
    FieldBytes                 kept;              // the live values while another player's pass runs
    bool                       own[kMaxPlayers]{}; // the player's copy holds its own value (CopyLive leaves it)
};

// PER_ACTOR, lifetime: session. The swap set: each line's field, each player's copy, the kept live values, whose values the
// globals hold; a place's fields are unbound as the next one starts (PlaceStarts). Only a kValue field is summed.
struct SwapSet {
    Field                   fields[kMostLines];
    FieldBytes              carried[mods::kMostHere]; // a mod's: every player's value an anchor gave before the place's bind (TakeModValues)
    FieldBytes              everyones[mods::kMostHere]; // one the build found: what was last written of it outside every player's turn, each number (SpreadFound)
    bool                    holder_runs = false; // the holder's own pass runs (Hold to Keep): what is written is the holder's
    FieldBytes              given[kLines]; // a value line no routine of this copy has bound yet: every player's value, as an anchor gave it (TakeValues)
    bool                    given_own[kLines][kMaxPlayers]{};
    FieldBytes              saved[mods::kMostValues][kMaxPlayers]; // a mod's kept with the save: each player's record of it, as its bag's (empty: at its start)
    std::optional<PlayerNo> holder; // whose values the game's globals hold between passes (Handover sets it, and nothing else)
    std::optional<PlayerNo> last;   // with no holder: who held them last, whose values they still are
    Place                   place = Place::kNone; // the place whose fields are bound (none yet: a session's start)
    std::optional<PlayerNo> rests;  // with no holder: whose value each kept field has there (Resting), which a give or an anchor says too
    std::optional<PlayerNo> entered; // whose copy an exchange put in now (Enter, EnterView to Leave); nothing between passes
    bool                    entered_draw = false; // that exchange's draw (which fields it put in: Exchanged)
    unsigned                party_bits[kMaxPlayers]{};
    bool                    party_own[kMaxPlayers]{};
    unsigned                party_kept = 0;
    float                   yaw_kept = 0.0f;
    float                  *yaw_at = nullptr; // the camera angle the exchange wrote, or nullptr
    signed char             eye_kept = 0;
    signed char            *eye_at = nullptr; // the eye_reverse option the exchange wrote, or nullptr
    int                   unlisted = 0;     // names handed in that the table has no line for (0: the table is the census)
};
SwapSet g_swap;

// SHARED, lifetime: process. The bytes each `first` line's static had as its seam first handed it in, in a session or not (NoteFirst): a
// town's start as a game just opened has it, the same on every copy whatever was built on it before. It goes with the state: the put
// gives a copy that saw no town yet the giver's statics too, which would be its first sight of them.
struct FirstBytes {
    int           size = 0; // 0: not seen yet
    unsigned char bytes[64]{};
};
FirstBytes g_first[kLines];

const Line &LineOf(const Field &field) {
    return g_lines.lines[&field - g_swap.fields];
}

// The line's own start for a comer, its size bytes; empty: the resident's value is the start.
std::vector<unsigned char> OwnStart(int line, std::size_t size) {
    const Comes comes = kTable[line].comes;
    if (comes == kPlaces || comes == kBodys) {
        return {};
    }
    if (const FirstBytes &first = g_first[line]; comes == kAsFirst && first.size == static_cast<int>(size)) {
        return {first.bytes, first.bytes + size};
    }
    return std::vector<unsigned char>(size, static_cast<unsigned char>(comes == kNone ? 0xFF : 0x00));
}

// Every line's field: the table's, then the mods'.
std::span<Field> Fields() {
    return {g_swap.fields, static_cast<std::size_t>(g_lines.count)};
}
std::span<Field> ModFields() {
    return Fields().subspan(kLines);
}
// A mod's field's registration (nullptr: a line of the table), and what an anchor gave for it.
const mods::Registered *ModOf(const Field &field) {
    const auto line = &field - g_swap.fields;
    return line < kLines ? nullptr : g_lines.mod[line - kLines];
}
FieldBytes &CarriedOf(const Field &field) {
    return g_swap.carried[&field - g_swap.fields - kLines];
}

// A mod's per-player value kept with the save (players mod_saved.hpp): each player's record of it. It is a kept field as the bag's are, so
// its record outlives a place and a leave, and the variable is the same player's as the game's record of the bag.
bool IsSaved(const mods::Registered &mod) {
    return mod.lasts == mods::Lasts::kSave;
}
FieldBytes &SavedOf(const Field &field, PlayerNo player) {
    return g_swap.saved[&field - g_swap.fields - kLines][player.row()];
}
// (a record's store takes the player alone, so each place of the list has its own routine; its bytes are there from the bind on)
template <int kWhich> unsigned char *SavedStore(PlayerNo player) {
    return g_swap.saved[kWhich][player.row()].data();
}
template <int... kWhich> constexpr std::array<Store, sizeof...(kWhich)> SavedStores(std::integer_sequence<int, kWhich...>) {
    return {SavedStore<kWhich>...};
}
constexpr auto kSavedStores = SavedStores(std::make_integer_sequence<int, mods::kMostValues>());

// A mod's variable the build found (state mod_values.hpp Registered::found). What an anchor gave of it has a row after the players': everyone's.
constexpr int kEveryonesRow = kMaxPlayers, kFoundRows = kMaxPlayers + 1;
bool IsFound(const Field &field) {
    const mods::Registered *mod = ModOf(field);
    return mod != nullptr && mod->found();
}
FieldBytes &EveryonesOf(const Field &field) {
    return g_swap.everyones[&field - g_swap.fields - kLines];
}
std::size_t RowsCarried(const mods::Registered &mod) {
    return static_cast<std::size_t>(mod.found() ? kFoundRows : kMaxPlayers);
}

// The player's value of the field: its own record's bytes for a kept field, else the swap set's copy.
unsigned char *Copy(Field &field, PlayerNo player) {
    return field.store != nullptr ? field.store(player) : field.copy[player.row()].data();
}
const unsigned char *Copy(const Field &field, PlayerNo player) {
    return field.store != nullptr ? field.store(player) : field.copy[player.row()].data();
}

Field *Find(const void *address) {
    for (Field &field : Fields()) {
        if (field.address == address) {
            return &field;
        }
    }
    return nullptr;
}

Field *Named(const char *name) {
    for (int i = 0; i < kLines; ++i) {
        if (std::strcmp(kTable[i].name, name) == 0) {
            return &g_swap.fields[i];
        }
    }
    return nullptr;
}

// Whether a kept field with an apart rule is apart now (BindKept): its players' values are exchanged in the globals.
bool IsApart(const Field &field) {
    return field.apart == nullptr || field.apart();
}
// Where the value the globals hold between passes is: the field's own place, or its aside while it is not apart (BindKept).
unsigned char *LiveAt(const Field &field) {
    return IsApart(field) ? field.address : field.aside;
}

// Whether the pass exchanges the field: a bound one, and for a drawing pass only a field its line marks.
bool Exchanged(const Field &field, bool draw) {
    return field.address != nullptr && (!draw || LineOf(field).draw) && IsApart(field);
}

// The player's value of a line that is not bound here, as an anchor gave it; nullptr: none given.
unsigned char *Given(const Field &field, PlayerNo player) {
    const auto line = &field - g_swap.fields;
    if (line >= kLines || field.address != nullptr || g_swap.given[line].empty()) {
        return nullptr;
    }
    return g_swap.given[line].data() + static_cast<std::size_t>(player.row()) * (g_swap.given[line].size() / kMaxPlayers);
}
std::size_t SizeNow(const Field &field) {
    return field.address != nullptr ? static_cast<std::size_t>(field.size) : g_swap.given[&field - g_swap.fields].size() / kMaxPlayers;
}

// Where the player's value of the field is now (ValueAt), or an anchor's of a line no routine here has bound.
const unsigned char *Now(const Field &field, PlayerNo player) {
    if (field.address == nullptr) {
        return Given(field, player);
    }
    const bool in = g_swap.entered && Exchanged(field, g_swap.entered_draw); // (another player's copy is in this field)
    if (in && *g_swap.entered == player) {
        return field.address;
    }
    if (g_swap.holder == player) {
        return in ? field.kept.data() : LiveAt(field);
    }
    return Copy(field, player);
}

// The player's party bits now, as Now answers for a field (an exchange that is no draw's puts them in too).
unsigned PartyBitsNow(PlayerNo player) {
    const bool in = g_swap.entered && !g_swap.entered_draw;
    if (in && *g_swap.entered == player) {
        return LivePartyBits();
    }
    if (g_swap.holder == player) {
        return in ? g_swap.party_kept : LivePartyBits();
    }
    return g_swap.party_bits[player.row()];
}

// A townsperson picked holds the pick alone, or with its house (SetPartyCharaStatus, userdata.cpp): that it joined is told by the pick. So
// where the pick goes out for a player who has another, it is put as the game's own puts the one before: in its house, else joined
// (DCO2-NEW-coop-s10-support-pick: with the bit alone cleared it had never joined for every other player).
void PutPartyBits(unsigned bits) {
    CUserDataManager *user = GetUserDataMan();
    for (int i = 0; i < 32 && user != nullptr; ++i) {
        u16       &status = user->party_chara[i].status;
        const bool picked = ((bits >> i) & 1u) != 0;
        if (picked == ((status & PARTY_CHARA_STATUS_IN_PARTY) != 0)) {
            continue;
        }
        status = static_cast<u16>(picked ? (status & PARTY_CHARA_STATUS_IN_HOUSE) | PARTY_CHARA_STATUS_IN_PARTY : UnpickedStatus(status));
    }
}

// The checksum's per-player part "swap" (state\checksum.hpp), for a player in (the Roster's; nothing for anyone else): each
// bound value field's bytes in the table's order as the player holds them now (Now: the globals' for the player whose values
// they hold, the kept ones for the holder while another's copy is in, its copy for anyone else), its hit points out of its
// battle view (an object with addresses, never summed whole), then its party bits. A line no routine of this copy has bound is
// summed from what an anchor gave, as the giver sums it (DCO2-NEW-coop-s10-list-desync).
void SwapPart(PlayerNo player, state::Fields &fields) {
    if (!roster::In(player)) {
        return;
    }
    for (const Field &field : std::span(g_swap.fields, kLines)) { // (a mod's value is a part of its own: ModPart)
        if (const unsigned char *now = LineOf(field).kind == Kind::kValue ? Now(field, player) : nullptr; now != nullptr) {
            fields.Field(LineOf(field).name, now, SizeNow(field));
        }
    }
    if (const Field *view = Find(&BattleParamater)) {
        // (the game's own reader of the record, on the player's bytes of it: it only reads them)
        auto     *info = reinterpret_cast<CBattleCharaInfo *>(const_cast<unsigned char *>(Now(*view, player)));
        const int hp[2] = {info->GetNowHp_i(), info->GetMaxHp_i()};
        fields.Field("hit points", hp, sizeof hp);
    }
    const unsigned bits = PartyBitsNow(player);
    fields.Field("party bits", &bits, sizeof bits);
}

// The numbers of a found variable that are not as they were in `was`: act(where in it, its size) for each.
template <class Act> void EachChanged(const mods::Registered &mod, const unsigned char *now, const unsigned char *was, Act act) {
    std::size_t at = 0;
    for (const unsigned char size : mod.numbers) {
        if (std::memcmp(now + at, was + at, size) != 0) {
            act(at, static_cast<std::size_t>(size));
        }
        at += size;
    }
}

// What the last turn left in a found variable, bound: the holder's, or whose values they still are, or, before anybody's, everyone's.
const unsigned char *LeftIn(const Field &field) {
    const std::optional<PlayerNo> whose = g_swap.holder ? g_swap.holder : g_swap.last;
    return whose ? field.copy[whose->row()].data() : EveryonesOf(field).data();
}
// A found variable, bound, as the player has it (nobody: everyone's), with what was written outside every turn since the last one, which is
// everyone's from the next turn on (SpreadFound): so it is summed and given to an arriver alike before that turn and after it.
std::vector<unsigned char> FoundNow(const Field &field, std::optional<PlayerNo> player) {
    const unsigned char *const from = player ? Now(field, *player) : EveryonesOf(field).data();
    std::vector<unsigned char> now(from, from + field.size);
    if (!g_swap.holder_runs && !g_swap.entered) {
        EachChanged(*ModOf(field), field.address, LeftIn(field), [&](std::size_t at, std::size_t size) { std::memcpy(now.data() + at, field.address + at, size); });
    }
    return now;
}

// Every variable the build found, one part a player: a mod may have more of them than there are parts to give.
void FoundPart(PlayerNo player, state::Fields &fields) {
    if (!roster::In(player)) {
        return;
    }
    for (const Field &field : ModFields()) {
        if (field.address != nullptr && IsFound(field)) {
            fields.Field(ModOf(field)->name, FoundNow(field, player).data(), static_cast<std::size_t>(field.size));
            fields.Field("everyone's", FoundNow(field, std::nullopt).data(), static_cast<std::size_t>(field.size));
        }
    }
}

// A number of a found variable is everyone's from here: each player's value of it, and what one who comes later begins with.
void PutEveryones(Field &field, std::size_t at, const unsigned char *from, std::size_t size) {
    std::memcpy(EveryonesOf(field).data() + at, from, size);
    for (PlayerNo player : AllPlayers()) {
        std::memcpy(field.copy[player.row()].data() + at, from, size);
    }
    std::memcpy(field.kept.data() + at, from, size);
    std::memmove(field.address + at, from, size);
}

// A mod's variable written outside every player's turn (a monster's death counted in the world's step) is everyone's: the mod knows one
// player, and what it wrote holds for whoever plays. Seen by the number, before the next turn begins, against what the last turn left:
// one written as it was cannot be seen (debug\notes\mod-door.md). Never from a copy's own scope: nothing written there is the step's.
void SpreadFound() {
    if (g_swap.holder_runs || g_swap.entered || InOwnScope()) {
        return;
    }
    for (Field &field : ModFields()) {
        if (field.address == nullptr || !IsFound(field)) {
            continue;
        }
        const std::vector<unsigned char> was(LeftIn(field), LeftIn(field) + field.size); // (it changes as they are put)
        EachChanged(*ModOf(field), field.address, was.data(), [&](std::size_t at, std::size_t size) { PutEveryones(field, at, field.address + at, size); });
    }
}

// What this copy's own drawing and menus wrote in the mods' found variables, for each player whose values were in
// (and nobody's, last): a drawing's counter goes on here and the step never sees it. A number the step changed since is the step's again.
struct OwnNumber {
    unsigned char mine[16]{}, step[16]{};
};
struct OwnWrites {
    std::vector<OwnNumber>                  numbers[kMaxPlayers + 1];
    std::vector<std::vector<unsigned char>> before; // as the variables were where each scope that is open began, innermost last
};
// LOCAL, lifetime: session. This copy's own such writes.
OwnWrites g_own_writes;

std::vector<unsigned char> FoundLive() {
    std::vector<unsigned char> all;
    for (const Field &field : ModFields()) {
        if (field.address != nullptr && IsFound(field)) {
            all.insert(all.end(), field.address, field.address + field.size);
        }
    }
    return all;
}
template <class Act> void EachOwnNumber(Act act) { // act(the number's place, its size, its place in FoundLive's bytes, its own writes)
    const std::optional<PlayerNo> whose = g_swap.entered ? g_swap.entered : g_swap.holder;
    std::vector<OwnNumber>       &mine = g_own_writes.numbers[whose ? whose->row() : kMaxPlayers];
    std::size_t                   which = 0, all = 0;
    for (const Field &field : ModFields()) {
        if (field.address == nullptr || !IsFound(field)) {
            continue;
        }
        std::size_t at = 0;
        for (const unsigned char size : ModOf(field)->numbers) {
            if (which == mine.size()) {
                OwnNumber &one = mine.emplace_back();
                std::memcpy(one.mine, field.address + at, size);
                std::memcpy(one.step, field.address + at, size);
            }
            act(field.address + at, static_cast<std::size_t>(size), all, mine[which++]);
            at += size, all += size;
        }
    }
}
// A scope of this copy's own begins, or a player's values are put in inside one: its own numbers in. And its end: the step's back.
void OwnIn() {
    g_own_writes.before.push_back(FoundLive());
    EachOwnNumber([](unsigned char *at, std::size_t size, std::size_t, OwnNumber &own) {
        if (std::memcmp(at, own.step, size) == 0) {
            std::memcpy(at, own.mine, size);
        }
    });
}
void OwnOut() {
    if (g_own_writes.before.empty()) {
        return;
    }
    const std::vector<unsigned char> before = std::move(g_own_writes.before.back());
    g_own_writes.before.pop_back();
    if (before.size() != FoundLive().size()) {
        return; // (a place began in it: its variables are bound anew)
    }
    EachOwnNumber([&](unsigned char *at, std::size_t size, std::size_t all, OwnNumber &own) {
        std::memcpy(own.mine, at, size);
        std::memcpy(own.step, before.data() + all, size);
        std::memcpy(at, before.data() + all, size);
    });
}

// A mod's per-player value's own part, "mod <name> p<n>" (a part takes no argument: one routine a place of the list).
template <int kWhich> void ModPart(PlayerNo player, state::Fields &fields) {
    const Field &field = g_swap.fields[kLines + kWhich];
    if (roster::In(player) && field.address != nullptr) {
        fields.Field("value", Now(field, player), static_cast<std::size_t>(field.size));
    }
}
template <int... kWhich> constexpr std::array<state::PlayerPart, sizeof...(kWhich)> ModParts(std::integer_sequence<int, kWhich...>) {
    return {ModPart<kWhich>...};
}
constexpr auto kModParts = ModParts(std::make_integer_sequence<int, mods::kMostValues>());

} // namespace

unsigned PartyBitsOf(PlayerNo player) {
    return PartyBitsNow(player);
}

void PutLivePartyBits(unsigned bits) {
    PutPartyBits(bits);
}

namespace {

// Whether a line's binding starts its field at zero, the live value and every player's copy (Line::fresh): a routine's static
// is bound at its routine's first run in a session, and its value then is what this copy last left in it (an earlier session
// of a copy that comes back, a host's play before it hosted, nothing on a fresh joiner), which every player not holding the
// globals takes as its copy, summed until its join (DCO2-NEW-coop-s7-return-replay: a return's player 2 summed the earlier
// session's time of day, its leader's player 2 the leader's start value).
bool Fresh(const Line &line) {
    return line.fresh;
}

// A line an anchor gave values of, bound here now: each player's is its own as given, in the globals and kept aside too.
void TakeGiven(Field &field) {
    const auto line = &field - g_swap.fields;
    if (line >= kLines || g_swap.given[line].empty()) {
        return;
    }
    const FieldBytes given = std::exchange(g_swap.given[line], FieldBytes{});
    const auto       size = static_cast<std::size_t>(field.size);
    if (given.size() != size * kMaxPlayers) {
        LogLine("players: FAULT: %s is %zu bytes here and %zu in the anchor: its values are this copy's own\n", kTable[line].name, size, given.size() / kMaxPlayers);
        return;
    }
    const auto row = [&](PlayerNo player) { return given.data() + static_cast<std::size_t>(player.row()) * size; };
    for (PlayerNo player : AllPlayers()) {
        field.copy[player.row()].assign(row(player), row(player) + size);
        field.own[player.row()] = g_swap.given_own[line][player.row()];
    }
    if (g_swap.holder) {
        field.kept.assign(row(*g_swap.holder), row(*g_swap.holder) + size);
    }
    const bool in = g_swap.entered && Exchanged(field, g_swap.entered_draw); // (another player's pass is the first to run the routine)
    if (const std::optional<PlayerNo> live = in ? g_swap.entered : g_swap.holder) {
        std::memcpy(field.address, row(*live), size);
    }
}

// The one binding. kind: the kind the caller says the field is, refused (counted with the unlisted) when its line says
// another; nothing: the line's own.
bool BindAs(void *address, int size, const char *name, std::optional<Kind> kind) {
    Field *field = Named(name);
    if (field == nullptr || (kind && LineOf(*field).kind != *kind)) {
        ++g_swap.unlisted;
        return false;
    }
    if (field->address == address) {
        return true;
    }
    field->address = static_cast<unsigned char *>(address);
    field->size = size;
    field->store = nullptr;
    field->apart = nullptr;
    field->aside = nullptr;
    if (Fresh(LineOf(*field))) {
        std::memset(field->address, 0, static_cast<std::size_t>(size));
    }
    if (const FirstBytes &first = g_first[field - g_swap.fields]; first.size == size) {
        std::memcpy(field->address, first.bytes, static_cast<std::size_t>(size));
    }
    for (int row = 0; row < kMaxPlayers; ++row) {
        field->copy[row].assign(field->address, field->address + size);
        field->own[row] = false;
    }
    field->kept.assign(field->address, field->address + size);
    TakeGiven(*field);
    return true;
}

} // namespace

void Start() {
    state::AddPlayerPart("swap", SwapPart);
    WatchOwnScopes([](bool begins) { begins ? OwnIn() : OwnOut(); });
}

void ModDoorShut() {
    numbers::Register(); // (the numbers a mod may change, registered with their start values as any mod's)
    if (!mods::Shut()) {
        return;
    }
    bool found = false;
    for (int i = 0; i < mods::Count(); ++i) {
        if (const mods::Registered &value = mods::At(i); value.whose == mods::Whose::kPlayer) {
            const int which = g_lines.count++ - kLines;
            g_lines.mod[which] = &value;
            if (value.found()) { // (after every registered one: mod_door.cpp Shut's order)
                g_lines.lines[kLines + which] = Line{.name = value.name, .place = Place::kNone, .kind = Kind::kValue, .draw = true};
                found = true;
                continue;
            }
            g_lines.lines[kLines + which] = Line{.name = value.name, .place = Place::kNone, .kind = Kind::kValue, .any_place = value.lasts == mods::Lasts::kPlace};
            state::AddPlayerPart(value.part, kModParts[static_cast<std::size_t>(which)]);
        }
    }
    if (found) {
        state::AddPlayerPart("mods' own", FoundPart);
    }
}

// (With nobody holding the globals what the variable holds becomes the first holder's, as every line's: no player's copy is its own
// until it stands in a place, unless an anchor gave it.)
void BindModValues() {
    for (Field &field : ModFields()) {
        const mods::Registered &mod = *ModOf(field);
        if (field.address != nullptr) {
            continue;
        }
        if (Has(mod.at)) {
            LogLine("mods: %s: the game's own variable, exchanged by its own line already: left to it\n", mod.name);
            mods::Leave(mod);
            continue;
        }
        field.address = mod.at;
        field.size = static_cast<int>(mod.bytes);
        field.kept.assign(mod.start, mod.start + mod.bytes);
        if (mod.found()) {
            FieldBytes &carried = CarriedOf(field);
            const auto  row = [&](int which) { return !carried.empty() ? carried.data() + static_cast<std::size_t>(which) * mod.bytes : mod.start; };
            for (PlayerNo player : AllPlayers()) {
                field.copy[player.row()].assign(row(player.row()), row(player.row()) + mod.bytes);
                field.own[player.row()] = !carried.empty();
            }
            EveryonesOf(field).assign(row(kEveryonesRow), row(kEveryonesRow) + mod.bytes);
            if (!carried.empty()) { // (no write of anybody's: as the last turn left it)
                field.kept.assign(LeftIn(field), LeftIn(field) + mod.bytes);
                std::memcpy(field.address, field.kept.data(), mod.bytes);
            }
            carried.clear();
            continue;
        }
        if (IsSaved(mod)) { // (as BindKept: the variable stays as it is, the value of whose bag the game's record holds)
            for (PlayerNo player : AllPlayers()) {
                if (FieldBytes &saved = SavedOf(field, player); saved.empty()) {
                    saved.assign(mod.start, mod.start + mod.bytes);
                }
                field.own[player.row()] = true;
            }
            field.store = kSavedStores[static_cast<std::size_t>(&field - g_swap.fields - kLines)];
            continue;
        }
        FieldBytes &carried = CarriedOf(field);
        for (PlayerNo player : AllPlayers()) {
            const auto row = static_cast<std::size_t>(player.row());
            field.own[row] = !carried.empty();
            const unsigned char *from = field.own[row] ? carried.data() + row * mod.bytes : mod.start;
            field.copy[row].assign(from, from + mod.bytes);
        }
        if (!carried.empty() && g_swap.holder) { // (an arriver, its globals the holder's from its anchor on: so is this variable, as on the giver)
            field.kept = field.copy[g_swap.holder->row()];
            std::memcpy(field.address, field.kept.data(), mod.bytes);
        }
        carried.clear();
    }
}

namespace {
// The player's value of a mod's field, wherever it is now: bound, or an anchor's before the place's bind; nullptr: neither yet.
unsigned char *ModValueNow(Field &field, PlayerNo player) {
    const mods::Registered &mod = *ModOf(field);
    FieldBytes             &carried = CarriedOf(field);
    const std::size_t       at = static_cast<std::size_t>(player.row()) * mod.bytes;
    if (field.address == nullptr && IsSaved(mod)) {
        FieldBytes &saved = SavedOf(field, player);
        return saved.empty() ? nullptr : saved.data();
    }
    return field.address != nullptr ? const_cast<unsigned char *>(Now(field, player)) : carried.empty() ? nullptr : carried.data() + at;
}
// Everyone's of a found one, bound or as an anchor gave it (nullptr: neither yet).
unsigned char *EveryonesNow(Field &field) {
    FieldBytes &carried = CarriedOf(field);
    return field.address != nullptr ? EveryonesOf(field).data() : carried.empty() ? nullptr : carried.data() + kEveryonesRow * ModOf(field)->bytes;
}
void PutModValue(Field &field, PlayerNo player, const unsigned char *from) {
    const mods::Registered &mod = *ModOf(field);
    if (IsSaved(mod)) {
        PutSavedMod(player, mod, from);
        if (!g_swap.holder && BagInGame() == player) { // (nobody holds the globals: the variable is the resting player's, as its bag is the record's)
            std::memcpy(mod.at, from, mod.bytes);
        }
        return;
    }
    if (field.address == nullptr && CarriedOf(field).empty()) {
        for (std::size_t row = 0; row < RowsCarried(mod); ++row) {
            CarriedOf(field).insert(CarriedOf(field).end(), mod.start, mod.start + mod.bytes);
        }
    }
    std::memcpy(ModValueNow(field, player), from, mod.bytes);
    if (mod.found() && field.address != nullptr) { // (put, not written by the step: no change for SpreadFound to see)
        field.copy[player.row()].assign(from, from + mod.bytes);
        if (!g_swap.holder && g_swap.last == player) {
            std::memcpy(field.address, from, mod.bytes);
        }
    }
    field.own[player.row()] = field.own[player.row()] || field.address != nullptr;
}
std::size_t CellBytes(const mods::Registered &mod) {
    return (mod.bytes + 3) / 4 * 4;
}
// The value that lasts the session with this cell of four bytes, in name order: the world's, or a player's own.
struct ModCell {
    const mods::Registered *mod = nullptr;
    Field                  *field = nullptr; // (a player's)
    std::size_t             at = 0;          // the cell's first byte in the value
};
ModCell ModCellAt(bool own, std::size_t cell) {
    std::size_t at = cell * 4;
    int         fields = 0;
    for (int i = 0; i < mods::Count(); ++i) {
        const mods::Registered &mod = mods::At(i);
        const bool              its = mod.whose == mods::Whose::kPlayer;
        Field *const            field = its ? &ModFields()[static_cast<std::size_t>(fields++)] : nullptr;
        if ((its != own && !mod.found()) || mod.lasts == mods::Lasts::kPlace) { // (a found one is in both: each player's, and everyone's)
            continue;
        }
        if (at < CellBytes(mod)) {
            return ModCell{&mod, field, at};
        }
        at -= CellBytes(mod);
    }
    return {};
}
} // namespace

std::vector<unsigned char> ModCells(std::optional<PlayerNo> player) {
    std::vector<unsigned char> cells;
    int                        fields = 0;
    for (int i = 0; i < mods::Count(); ++i) {
        const mods::Registered &mod = mods::At(i);
        const bool              its = mod.whose == mods::Whose::kPlayer;
        Field *const            field = its ? &ModFields()[static_cast<std::size_t>(fields++)] : nullptr;
        if ((its != player.has_value() && !mod.found()) || mod.lasts == mods::Lasts::kPlace) {
            continue;
        }
        const unsigned char *const held = player ? ModValueNow(*field, *player) : !its ? mod.at : EveryonesNow(*field);
        const unsigned char *const from = held != nullptr ? held : mod.start;
        cells.insert(cells.end(), from, from + mod.bytes);
        cells.resize(cells.size() + CellBytes(mod) - mod.bytes);
    }
    return cells;
}

std::vector<ModCellSaid> ModCellsUnlike(std::optional<PlayerNo> player, const std::vector<unsigned char> &was) {
    const std::vector<unsigned char> now = ModCells(player);
    std::vector<ModCellSaid>         unlike;
    for (std::size_t at = 0; at < now.size() && was.size() == now.size(); at += 4) {
        if (std::memcmp(now.data() + at, was.data() + at, 4) != 0) {
            ModCellSaid &one = unlike.emplace_back(ModCellSaid{static_cast<int>(at / 4), 0});
            std::memcpy(&one.value, now.data() + at, 4);
        }
    }
    return unlike;
}

// (A value kept with the save is not put to its start where its player was given up: it stands there as it was last heard, so every cell of
// it is said, and those of the others that are not at their start.)
std::vector<ModCellSaid> ModCellsWhole(PlayerNo player) {
    std::vector<unsigned char> unlike = ModCells(player);
    std::size_t                at = 0;
    for (int i = 0; i < mods::Count(); ++i) {
        if (const mods::Registered &mod = mods::At(i); mod.whose == mods::Whose::kPlayer && mod.lasts != mods::Lasts::kPlace) {
            for (std::size_t byte = 0; byte < CellBytes(mod); ++byte) {
                unlike[at + byte] = IsSaved(mod) ? static_cast<unsigned char>(~unlike[at + byte]) : byte < mod.bytes ? mod.start[byte] : 0;
            }
            at += CellBytes(mod);
        }
    }
    return ModCellsUnlike(player, unlike);
}

std::vector<unsigned char> SavedMod(PlayerNo player, const mods::Registered &mod) {
    for (Field &field : ModFields()) {
        if (const unsigned char *now = ModOf(field) == &mod ? ModValueNow(field, player) : nullptr; now != nullptr) {
            return {now, now + mod.bytes};
        }
    }
    return {mod.start, mod.start + mod.bytes};
}

void PutSavedMod(PlayerNo player, const mods::Registered &mod, const unsigned char *from) {
    for (Field &field : ModFields()) {
        if (ModOf(field) == &mod) {
            SavedOf(field, player).assign(from, from + mod.bytes);
            if (field.address != nullptr) { // (the holder's is the variable, or kept aside in another's pass)
                std::memcpy(ModValueNow(field, player), from, mod.bytes);
            }
        }
    }
}

void ResetSavedMods(PlayerNo player) {
    for (Field &field : ModFields()) {
        if (const mods::Registered &mod = *ModOf(field); IsSaved(mod)) { // (the record alone: the variable is the game's record's)
            SavedOf(field, player).assign(mod.start, mod.start + mod.bytes);
        }
    }
}

bool ModCellFits(bool own, int cell, std::uint32_t value) {
    const ModCell at = ModCellAt(own, static_cast<std::size_t>(cell));
    const auto    left = at.mod != nullptr ? at.mod->bytes - at.at : 0;
    return at.mod != nullptr && (left >= 4 || value >> (8 * left) == 0); // (past the value's end: zeros)
}

void PutModCell(std::optional<PlayerNo> player, int cell, std::uint32_t value, coop::Apart state) {
    const ModCell at = ModCellAt(player.has_value(), static_cast<std::size_t>(cell));
    if (at.mod == nullptr || (player && state == coop::Apart::kQuit)) { // (its values ended with it: a word of its still on its way is nobody's)
        return;
    }
    const std::size_t size = std::min<std::size_t>(at.mod->bytes - at.at, 4);
    if (!player && at.field == nullptr) {
        std::memcpy(at.mod->at + at.at, &value, size);
        return;
    }
    if (!player) { // (what another group's world step wrote: for whoever plays here too)
        if (at.field->address != nullptr) {
            SpreadFound();
            PutEveryones(*at.field, at.at, reinterpret_cast<const unsigned char *>(&value), size);
        } else if (FieldBytes &carried = CarriedOf(*at.field); !carried.empty()) {
            for (std::size_t row = 0; row < RowsCarried(*at.mod); ++row) {
                std::memcpy(carried.data() + row * at.mod->bytes + at.at, &value, size);
            }
        }
        return;
    }
    const unsigned char *const held = ModValueNow(*at.field, *player);
    const unsigned char *const from = held != nullptr ? held : at.mod->start;
    std::vector<unsigned char> whole(from, from + at.mod->bytes);
    std::memcpy(whole.data() + at.at, &value, size);
    PutModValue(*at.field, *player, whole.data());
}

bool PutModOwn(PlayerNo player, const void *address, const void *from) {
    for (Field &field : ModFields()) {
        if (ModOf(field)->at == address) {
            PutModValue(field, player, static_cast<const unsigned char *>(from));
            return true;
        }
    }
    return false;
}

void ModPlaceValuesOver(PlayerNo player) {
    for (Field &field : ModFields()) {
        if (const mods::Registered &mod = *ModOf(field); field.address != nullptr && mod.lasts == mods::Lasts::kPlace) {
            PutModValue(field, player, mod.start);
        }
    }
}

void ModValuesOver(PlayerNo player) {
    for (Field &field : ModFields()) {
        const mods::Registered &mod = *ModOf(field);
        if (IsSaved(mod)) { // (its profile's, as its bag: it stays in the row until the bags are given again)
            continue;
        }
        if (const unsigned char *const everyones = mod.found() ? EveryonesNow(field) : nullptr; everyones != nullptr) {
            const std::vector<unsigned char> as(everyones, everyones + mod.bytes); // (what holds for whoever plays holds for the next one here)
            PutModValue(field, player, as.data());
            field.own[player.row()] = false;
            continue;
        }
        if (field.address != nullptr) {
            field.copy[player.row()].assign(mod.start, mod.start + mod.bytes);
            if (InGlobals(player)) { // (nobody took them over: the next first holder's are what the variable holds)
                std::memcpy(field.address, mod.start, mod.bytes);
            }
        }
        if (FieldBytes &carried = CarriedOf(field); !carried.empty()) { // (an anchor's, for a place that has not begun)
            std::memcpy(carried.data() + static_cast<std::size_t>(player.row()) * mod.bytes, mod.start, mod.bytes);
        }
    }
}

// What is registered here (its size before it, four bytes low first), then each value that outlives a place, in name order: the world's,
// then each per-player one's, every player's (but those kept with the save: they go with the bags, bags.cpp BagsCarried).
std::vector<unsigned char> ModValuesCarried() {
    std::vector<unsigned char> bytes;
    const auto                 put = [&](const void *from, std::size_t size) {
        const auto *at = static_cast<const unsigned char *>(from);
        bytes.insert(bytes.end(), at, at + size);
    };
    const std::string listed = mods::Listed();
    if (listed.empty()) {
        return bytes;
    }
    const auto size = static_cast<std::uint32_t>(listed.size());
    put(&size, sizeof size);
    put(listed.data(), size);
    for (int i = 0; i < mods::Count(); ++i) {
        if (const mods::Registered &value = mods::At(i); value.lasts != mods::Lasts::kPlace && value.whose == mods::Whose::kWorld) {
            put(value.at, value.bytes);
        }
    }
    for (const Field &field : ModFields()) {
        const mods::Registered &mod = *ModOf(field);
        for (PlayerNo player : AllPlayers()) {
            const unsigned char *now = Now(field, player);
            const FieldBytes    &carried = CarriedOf(field);
            if (mod.found()) {
                put(now != nullptr ? FoundNow(field, player).data() : !carried.empty() ? carried.data() + static_cast<std::size_t>(player.row()) * mod.bytes : mod.start, mod.bytes);
                continue;
            }
            if (mod.lasts != mods::Lasts::kPlace && !IsSaved(mod)) {
                put(now != nullptr ? now : !carried.empty() ? carried.data() + static_cast<std::size_t>(player.row()) * mod.bytes : mod.start, mod.bytes);
            }
        }
        if (mod.found()) {
            const FieldBytes &carried = CarriedOf(field);
            put(field.address != nullptr ? FoundNow(field, std::nullopt).data() : !carried.empty() ? carried.data() + kEveryonesRow * mod.bytes : mod.start, mod.bytes);
        }
    }
    return bytes;
}

bool ModValuesFit(const unsigned char *data, std::size_t size) {
    std::uint32_t listed = 0;
    if (size >= sizeof listed) {
        std::memcpy(&listed, data, sizeof listed);
    }
    const bool        cut = size != 0 && (size < sizeof listed || listed > size - sizeof listed);
    const std::string unlike = cut ? "its bytes are cut" : mods::Unlike(size == 0 ? std::string_view() : std::string_view(reinterpret_cast<const char *>(data) + sizeof listed, listed));
    if (!unlike.empty()) {
        LogLine("mods: the session's mods are not this copy's: %s\n", unlike.c_str());
    }
    return unlike.empty() && size == ModValuesCarried().size();
}

void TakeModValues(const unsigned char *data, std::size_t size) {
    if (size == 0 || !ModValuesFit(data, size)) {
        return;
    }
    data += sizeof(std::uint32_t) + mods::Listed().size();
    for (int i = 0; i < mods::Count(); ++i) {
        if (const mods::Registered &value = mods::At(i); value.lasts != mods::Lasts::kPlace && value.whose == mods::Whose::kWorld) {
            std::memcpy(value.at, data, value.bytes);
            data += value.bytes;
        }
    }
    for (Field &field : ModFields()) {
        if (const mods::Registered &mod = *ModOf(field); mod.lasts != mods::Lasts::kPlace && !IsSaved(mod)) {
            const std::size_t all = mod.bytes * RowsCarried(mod);
            CarriedOf(field).assign(data, data + all); // (the arriver's place begins after this: BindModValues)
            data += all;
        }
    }
}

namespace {
// The value lines an anchor carries: every one the part "swap" sums that outlives a place, from the one table, but the kept ones (a player's
// own record: BagsCarried). A place's own are not: the giver lets them go as the place after the anchor starts.
bool IsCarried(const Field &field) {
    return LineOf(field).kind == Kind::kValue && LineOf(field).place == kSession && field.store == nullptr;
}
constexpr std::size_t kMostCarriedValue = 64 * 1024;           // (a line's, a player: more than any)
constexpr std::size_t kPartyBytes = 5;                         // a player's party bits, and whether they are its own
constexpr std::size_t kCarriedEnd = kMaxPlayers * kPartyBytes + 2; // the party's, whose values the globals hold (0: nobody's), the place they are of

struct CarriedValue {
    int                  line = 0;
    std::size_t          size = 0;
    const unsigned char *own = nullptr;  // a byte a player
    const unsigned char *rows = nullptr; // size bytes a player
};
// Each value of ValuesCarried's bytes in turn, then the end's (`end`). false: they are cut, or no such bytes, or of another size than here.
template <class Act> bool EachCarried(const unsigned char *data, std::size_t size, const unsigned char *&end, Act act) {
    std::size_t at = 0;
    const auto  number = [&](std::uint32_t &into) {
        if (size - at < sizeof into) {
            return false;
        }
        std::memcpy(&into, data + at, sizeof into);
        at += sizeof into;
        return true;
    };
    std::uint32_t count = 0;
    int           before = -1;
    if (!number(count) || count > static_cast<std::uint32_t>(kLines)) {
        return false;
    }
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t line = 0, bytes = 0;
        if (!number(line) || !number(bytes) || line >= static_cast<std::uint32_t>(kLines) || static_cast<int>(line) <= before || bytes == 0 || bytes > kMostCarriedValue ||
            size - at < kMaxPlayers * (std::size_t{1} + bytes)) {
            return false;
        }
        const Field &field = g_swap.fields[line];
        if (!IsCarried(field) || (field.address != nullptr && static_cast<std::size_t>(field.size) != bytes) ||
            std::any_of(data + at, data + at + kMaxPlayers, [](unsigned char own) { return own > 1; })) {
            return false;
        }
        before = static_cast<int>(line);
        act(CarriedValue{before, bytes, data + at, data + at + kMaxPlayers});
        at += kMaxPlayers * (std::size_t{1} + bytes);
    }
    end = data + at;
    if (size - at != kCarriedEnd || end[kCarriedEnd - 2] > kMaxPlayers || end[kCarriedEnd - 1] > static_cast<unsigned char>(Place::kTown)) {
        return false;
    }
    for (std::size_t row = 0; row < kMaxPlayers; ++row) {
        if (end[row * kPartyBytes + kPartyBytes - 1] > 1) {
            return false;
        }
    }
    return true;
}
} // namespace

std::vector<unsigned char> ValuesCarried() {
    std::vector<unsigned char> bytes;
    const auto                 put = [&](const void *from, std::size_t size) {
        const auto *at = static_cast<const unsigned char *>(from);
        bytes.insert(bytes.end(), at, at + size);
    };
    std::uint32_t count = 0;
    put(&count, sizeof count);
    for (int i = 0; i < kLines; ++i) {
        const Field &field = g_swap.fields[i];
        if (!IsCarried(field) || Now(field, *PlayerNo::FromNumber(1)) == nullptr) {
            continue;
        }
        const auto line = static_cast<std::uint32_t>(i), size = static_cast<std::uint32_t>(SizeNow(field));
        put(&line, sizeof line);
        put(&size, sizeof size);
        for (PlayerNo player : AllPlayers()) {
            bytes.push_back((field.address != nullptr ? field.own : g_swap.given_own[i])[player.row()] ? 1 : 0);
        }
        for (PlayerNo player : AllPlayers()) {
            put(Now(field, player), size);
        }
        ++count;
    }
    std::memcpy(bytes.data(), &count, sizeof count);
    for (PlayerNo player : AllPlayers()) {
        const std::uint32_t bits = PartyBitsNow(player);
        put(&bits, sizeof bits);
        bytes.push_back(g_swap.party_own[player.row()] ? 1 : 0);
    }
    bytes.push_back(static_cast<unsigned char>(g_swap.holder ? g_swap.holder->number() : 0));
    bytes.push_back(static_cast<unsigned char>(g_swap.place));
    return bytes;
}

bool ValuesFit(const unsigned char *data, std::size_t size) {
    const unsigned char *end = nullptr;
    return EachCarried(data, size, end, [](const CarriedValue &) {});
}

// This set becomes the giver's as it made the anchor: whose values the globals hold and the place they are of too, so all that follows (the
// place's start, a line's first run, the first member's join) is the giver's own way, with nothing of an arriver's in it.
bool TakeValues(const unsigned char *data, std::size_t size) {
    if (!ValuesFit(data, size)) {
        LogLine("players: FAULT: the anchor's values of every player (%zu bytes) are not this copy's: not taken\n", size);
        return false;
    }
    int                  known = 0, unknown = 0;
    bool                 said[kLines]{};
    const unsigned char *end = nullptr;
    (void)EachCarried(data, size, end, [&](const CarriedValue &value) { said[value.line] = true; });
    g_swap.place = static_cast<Place>(end[kCarriedEnd - 1]);
    if (const std::optional<PlayerNo> holder = PlayerNo::FromNumber(end[kCarriedEnd - 2])) {
        g_swap.holder = holder;
        g_swap.last.reset();
        g_swap.rests.reset(); // (as Handover: the record its document gave is the holder's)
    }
    for (int i = 0; i < kLines; ++i) {
        if (Field &field = g_swap.fields[i]; field.address != nullptr && IsCarried(field) && !said[i]) {
            field = Field{}; // (its routine has run here since the session's start and not at the giver's: it begins again as there)
        }
    }
    (void)EachCarried(data, size, end, [&](const CarriedValue &value) {
        Field &field = g_swap.fields[value.line];
        if (field.address == nullptr) { // (its routine has not run here in this session: TakeGiven as it does)
            g_swap.given[value.line].assign(value.rows, value.rows + kMaxPlayers * value.size);
            std::memcpy(g_swap.given_own[value.line], value.own, kMaxPlayers);
            ++unknown;
            return;
        }
        for (PlayerNo player : AllPlayers()) {
            std::memcpy(const_cast<unsigned char *>(Now(field, player)), value.rows + static_cast<std::size_t>(player.row()) * value.size, value.size); // (as PlaceOf)
            field.own[player.row()] = value.own[player.row()] != 0;
        }
        ++known;
    });
    for (PlayerNo player : AllPlayers()) {
        const unsigned char *at = end + static_cast<std::size_t>(player.row()) * kPartyBytes;
        std::uint32_t        bits = 0;
        std::memcpy(&bits, at, sizeof bits);
        SetPartyBits(player, bits);
        g_swap.party_own[player.row()] = at[sizeof bits] != 0;
    }
    LogLine("players: the anchor's values of every player: %zu bytes, %d fields in, %d kept until their routines run here; player %d holds the globals\n", size, known,
            unknown, g_swap.holder ? g_swap.holder->number() : 0);
    return true;
}

bool Bind(void *address, int size, const char *name) {
    return BindAs(address, size, name, Kind::kValue);
}

bool BindAddress(void *address, int size, const char *name) {
    return BindAs(address, size, name, Kind::kAddress);
}

bool BindView(void *address, int size, const char *name) {
    return BindAs(address, size, name, Kind::kView);
}

bool BindByLine(void *address, int size, const char *name) {
    return BindAs(address, size, name, std::nullopt);
}

void NoteFirst(const void *address, int size, const char *name) {
    const Field *field = Named(name);
    if (field == nullptr || !LineOf(*field).first || g_first[field - g_swap.fields].size != 0) {
        return;
    }
    FirstBytes &first = g_first[field - g_swap.fields];
    if (size <= 0 || size > static_cast<int>(sizeof first.bytes)) {
        ++g_swap.unlisted; // (a static grown past its room: said as one the table has no line for)
        return;
    }
    std::memcpy(first.bytes, address, static_cast<std::size_t>(size));
    first.size = size;
}

bool Has(const void *address) {
    return Find(address) != nullptr;
}

int Unlisted() {
    return g_swap.unlisted;
}

bool BindKept(void *address, int size, const char *name, Store store, Apart apart, void *aside) {
    if (Find(address) != nullptr) {
        return true;
    }
    if (!Bind(address, size, name)) {
        return false;
    }
    Field *field = Find(address);
    field->store = store;
    field->apart = aside != nullptr ? apart : nullptr;
    field->aside = static_cast<unsigned char *>(aside);
    for (int row = 0; row < kMaxPlayers; ++row) {
        field->copy[row].clear();
        field->own[row] = true; // its record is the player's own from the start: never the resident's values (CopyLive)
    }
    return true;
}

unsigned char *StagedCopy(PlayerNo player, const void *address) {
    Field *field = Find(address);
    return field != nullptr ? Copy(*field, player) : nullptr;
}

const unsigned char *ValueAt(PlayerNo player, const void *address) {
    const Field *field = Find(address);
    return field != nullptr ? Now(*field, player) : nullptr;
}

const unsigned char *ValueNamed(PlayerNo player, const char *name) {
    const Field *field = Named(name);
    return field != nullptr ? Now(*field, player) : nullptr;
}

unsigned char *PlaceOf(PlayerNo player, const void *address) {
    return const_cast<unsigned char *>(ValueAt(player, address)); // (every place it names is the swap set's, a player's record or the game's: none is const)
}

std::optional<PlayerNo> ValueIn(const void *address) {
    const Field *field = Find(address);
    return field != nullptr && g_swap.entered && Exchanged(*field, g_swap.entered_draw) ? g_swap.entered : g_swap.holder;
}

bool Exchanging() {
    return g_swap.entered.has_value();
}

bool Live(PlayerNo player) {
    return g_swap.entered ? *g_swap.entered == player : g_swap.holder == player;
}

void CopyLive(PlayerNo player) {
    SpreadFound();
    for (Field &field : Fields()) {
        if (field.address != nullptr && !field.own[player.row()]) { // (with no holder the game's own; else the line's own start, or the holder's value now)
            const mods::Registered *mod = ModOf(field); // (a mod's begins as its start value, never as another player's)
            const auto              size = static_cast<std::size_t>(field.size);
            const auto              start = mod != nullptr ? std::vector<unsigned char>{} : OwnStart(static_cast<int>(&field - g_swap.fields), size);
            const unsigned char    *from = IsFound(field) ? EveryonesOf(field).data() : !g_swap.holder ? field.address : mod != nullptr ? mod->start : !start.empty() ? start.data() : Now(field, *g_swap.holder);
            field.copy[player.row()].assign(from, from + field.size);
            field.own[player.row()] = true;
        }
    }
    for (int i = 0; i < kLines; ++i) { // (the same for a line only the anchor's giver has begun)
        unsigned char *const into = Given(g_swap.fields[i], player);
        if (into != nullptr && g_swap.holder == player) { // (what the anchor gave is its value now, as the globals are a bound line's: not begun again)
            g_swap.given_own[i][player.row()] = true;
        } else if (into != nullptr && !g_swap.given_own[i][player.row()] && g_swap.holder) {
            const auto start = OwnStart(i, SizeNow(g_swap.fields[i]));
            std::memmove(into, !start.empty() ? start.data() : Given(g_swap.fields[i], *g_swap.holder), SizeNow(g_swap.fields[i]));
            g_swap.given_own[i][player.row()] = true;
        }
    }
    if (!g_swap.party_own[player.row()]) {
        g_swap.party_bits[player.row()] = support::StartBits(player, LivePartyBits()); // (none if another has that pick: decision 160)
        g_swap.party_own[player.row()] = true;
    }
}

void TakeValue(PlayerNo player, PlayerNo from, const char *name) {
    Field *field = Named(name);
    if (field == nullptr || player == from) {
        return;
    }
    const unsigned char *value = Now(*field, from);
    if (value == nullptr) {
        return;
    }
    if (field->address == nullptr) {
        std::memcpy(Given(*field, player), value, SizeNow(*field));
        g_swap.given_own[field - g_swap.fields][player.row()] = true;
        return;
    }
    field->copy[player.row()].assign(value, value + field->size);
    field->own[player.row()] = true;
}

const unsigned char *NamedValue(PlayerNo player, const char *name) {
    const Field *field = Named(name);
    return field != nullptr ? Now(*field, player) : nullptr;
}

void OwnAs(PlayerNo player, const char *name, const char *as) {
    Field *field = Named(name);
    if (const Field *like = Named(as); field != nullptr && like != nullptr) {
        field->own[player.row()] = like->own[player.row()];
    }
}

unsigned char *LiveNamed(PlayerNo player, const char *name) {
    const Field *field = Named(name);
    return field != nullptr && Live(player) ? field->address : nullptr;
}

namespace {
// Unbinds every place's fields; `session` too: every field, and nobody holds the globals.
void DropFields(bool session) {
    for (Field &field : Fields()) {
        if (session || LineOf(field).place != Place::kNone || LineOf(field).any_place) {
            const auto line = &field - g_swap.fields;
            field = Field{};
            if (line < kLines) {
                g_swap.given[line].clear();
            }
        }
    }
    if (session) {
        g_swap.holder_runs = false;
        g_own_writes = {};
        g_swap.holder.reset();
        g_swap.last.reset();
    }
}
} // namespace

void SessionStarts() {
    DropFields(true);
    g_swap.rests.reset();
    g_swap.place = Place::kNone;
}

void PlaceStarts(Place place) {
    ModDoorShut(); // (no mod registers a value from the first place on)
    // Every place's, not only the one that ends: a floor's own init steps its camera before this (dng_main.cpp:524), and with nobody in the place yet,
    // as on a comer by an anchor, that binds the eye step's of the new floor (eye.cpp CoopSeamEyeStepDraw), which a copy that was in a town has not.
    // No line is wanted from before: a town's init binds none ahead of its seam (editloop.cpp:855; InitEditFlag :892, EditControlInit :934).
    DropFields(g_swap.place == Place::kNone); // (the holder stays the holder: the globals' session values are its own in every place)
    g_swap.place = place;
}

bool OwnsNothing(PlayerNo player) {
    bool owns = g_swap.party_own[player.row()];
    for (const Field &field : Fields()) {
        owns = owns || (field.address != nullptr && field.store == nullptr && field.own[player.row()]);
    }
    for (int i = 0; i < kLines; ++i) {
        owns = owns || (Given(g_swap.fields[i], player) != nullptr && g_swap.given_own[i][player.row()]);
    }
    return !owns;
}

void ResetOwnWrites(PlayerNo player) {
    g_own_writes.numbers[player.row()] = {};
    g_own_writes.numbers[kMaxPlayers] = {};
}

void ResetPlayer(PlayerNo player) {
    SpreadFound();
    for (Field &field : Fields()) {
        if (field.address != nullptr && field.store == nullptr) { // (a kept field's value is the player's record: its own line)
            field.copy[player.row()].assign(static_cast<std::size_t>(field.size), 0);
            field.own[player.row()] = false;
        }
    }
    for (int i = 0; i < kLines; ++i) {
        if (unsigned char *const given = Given(g_swap.fields[i], player); given != nullptr) {
            std::memset(given, 0, SizeNow(g_swap.fields[i]));
            g_swap.given_own[i][player.row()] = false;
        }
    }
    ModValuesOver(player);
    g_swap.party_bits[player.row()] = 0;
    g_swap.party_own[player.row()] = false;
    if (g_swap.holder == player) { // (a member's leave hands the globals over first, bodies.cpp; a session's start: nobody's)
        g_swap.last = player;
        g_swap.rests = player;
        g_swap.holder.reset();
    }
}

void SetPartyBits(PlayerNo player, unsigned bits) { // (where PartyBitsNow finds them)
    const bool in = g_swap.entered && !g_swap.entered_draw;
    if ((in && *g_swap.entered == player) || (!in && g_swap.holder == player)) {
        PutPartyBits(bits);
    } else if (g_swap.holder == player) {
        g_swap.party_kept = bits;
    } else {
        g_swap.party_bits[player.row()] = bits;
    }
}

int UnpickedStatus(int status) {
    return (status & PARTY_CHARA_STATUS_IN_PARTY) == 0 ? status : (status & PARTY_CHARA_STATUS_IN_HOUSE) != 0 ? PARTY_CHARA_STATUS_IN_HOUSE : PARTY_CHARA_STATUS_JOINED;
}

unsigned LivePartyBits() {
    unsigned          bits = 0;
    CUserDataManager *user = GetUserDataMan();
    for (int i = 0; i < 32 && user != nullptr; ++i) {
        bits |= (user->party_chara[i].status & PARTY_CHARA_STATUS_IN_PARTY) ? (1u << i) : 0u;
    }
    return bits;
}

// The player's camera angle into the step's camera and its eye_reverse into the game's option (its own PlayerInput's), the
// values there kept for Keep and Leave (PutBackInput).
void PutInput(PlayerNo player) {
    g_swap.yaw_at = nullptr;
    float yaw = 0.0f;
    if (float *angle = StepCameraAngle(); angle != nullptr && PlayerYaw(player, yaw)) {
        g_swap.yaw_at = angle;
        g_swap.yaw_kept = *angle;
        *angle = yaw;
    }
    g_swap.eye_at = nullptr;
    signed char eye_reverse = 0;
    if (signed char *option = EyeReverseOption(); option != nullptr && PlayerEyeReverse(player, eye_reverse)) {
        g_swap.eye_at = option;
        g_swap.eye_kept = *option;
        *option = eye_reverse;
    }
}

void PutBackInput() {
    if (g_swap.yaw_at != nullptr) {
        *g_swap.yaw_at = g_swap.yaw_kept;
        g_swap.yaw_at = nullptr;
    }
    if (g_swap.eye_at != nullptr) {
        *g_swap.eye_at = g_swap.eye_kept;
        g_swap.eye_at = nullptr;
    }
}

namespace {
// The player's copy into the globals. step_camera: its camera angle too (a step pass; a draw leaves the camera as the frame has it).
// One exchange at a time: a second begun inside another loses what the first kept, and this copy goes on with another player's body in the game's
// globals (two landings red: the floor's marks, drawn by a pass for each player inside the drawn player's view pass). What runs inside a view pass for
// somebody else goes through BesideViewPass. A test's game stops here; a player's says it and goes on.
void NotInside(PlayerNo player) {
    if (!g_swap.entered) {
        return;
    }
    LogLine("players: CHECK player %d's values asked in while player %d's are in\n", player.number(), g_swap.entered->number());
    if (std::getenv("DC2_ROW_LOG") != nullptr) {
        std::abort();
    }
}

void EnterWith(PlayerNo player, bool draw, bool step_camera) {
    NotInside(player);
    if (!draw && step_camera) {
        SpreadFound();
    }
    for (Field &field : Fields()) {
        if (Exchanged(field, draw)) {
            std::memcpy(field.kept.data(), field.address, static_cast<std::size_t>(field.size));
            std::memcpy(field.address, Copy(field, player), static_cast<std::size_t>(field.size));
        }
    }
    g_swap.entered = player;
    g_swap.entered_draw = draw;
    g_swap.yaw_at = nullptr;
    g_swap.eye_at = nullptr;
    if (!draw) {
        g_swap.party_kept = LivePartyBits();
        PutPartyBits(g_swap.party_bits[player.row()]);
        if (step_camera) {
            PutInput(player);
        }
    } else {
        OwnIn();
    }
}
} // namespace

void Enter(PlayerNo player, bool draw) {
    EnterWith(player, draw, true);
}

void EnterView(PlayerNo player) {
    EnterWith(player, false, false);
}

void Hold(PlayerNo player, bool draw) {
    NotInside(player);
    g_swap.yaw_at = nullptr;
    g_swap.eye_at = nullptr;
    if (draw) {
        OwnIn();
        return;
    }
    SpreadFound();
    g_swap.holder_runs = true;
    for (Field &field : Fields()) {
        if (field.address != nullptr && LineOf(field).pad) {
            std::memcpy(field.address, Copy(field, player), static_cast<std::size_t>(field.size));
        }
    }
    PutInput(player); // (Keep puts the camera's own angle and the copy's option back: the camera is the view's, not the step's)
}

void Keep(PlayerNo player, bool draw) {
    if (draw) {
        OwnOut();
    } else {
        g_swap.holder_runs = false;
    }
    for (Field &field : Fields()) {
        if (Exchanged(field, draw) && !(draw && IsFound(field))) { // (a draw changed nothing of it, and its copy is what SpreadFound compares with)
            std::memcpy(Copy(field, player), field.address, static_cast<std::size_t>(field.size));
        }
    }
    PutBackInput();
    if (!draw) {
        g_swap.party_bits[player.row()] = LivePartyBits();
    }
}

namespace {
// A kept field's resting player.
std::optional<PlayerNo> RestingOf(const Field &field) {
    if (field.address == nullptr || field.store == nullptr) {
        return std::nullopt;
    }
    return Resting();
}
} // namespace

std::optional<PlayerNo> Resting() {
    return g_swap.rests ? g_swap.rests : roster::LowestIn();
}
void Rests(std::optional<PlayerNo> player) {
    g_swap.rests = player;
}

void Handover(std::optional<PlayerNo> from, std::optional<PlayerNo> to) {
    SpreadFound();
    if (from) {
        Keep(*from, false);
        for (Field &field : Fields()) { // (a kept field not apart now: its holder's value is in its aside, which Keep leaves)
            if (field.address != nullptr && !IsApart(field)) {
                std::memcpy(Copy(field, *from), LiveAt(field), static_cast<std::size_t>(field.size));
            }
        }
    }
    if (to && !from) { // nobody held them: the globals' values are the game's own, and become to's
        for (Field &field : Fields()) { // but a kept field's are its resting player's: back to its record, to's record in
            if (const std::optional<PlayerNo> resting = RestingOf(field); resting && *resting != *to) {
                std::memcpy(Copy(field, *resting), LiveAt(field), static_cast<std::size_t>(field.size));
                std::memcpy(LiveAt(field), Copy(field, *to), static_cast<std::size_t>(field.size));
            }
        }
        for (Field &field : ModFields()) { // (a mod's: to's own value, where it has one, not what was left in the variable; a kept one's: above)
            if (field.address != nullptr && field.store == nullptr && field.own[to->row()]) {
                std::memcpy(field.address, Copy(field, *to), static_cast<std::size_t>(field.size));
            }
        }
        Keep(*to, false);
    } else if (to && to != from) {
        for (Field &field : Fields()) {
            if (field.address != nullptr) {
                std::memcpy(LiveAt(field), Copy(field, *to), static_cast<std::size_t>(field.size));
            }
        }
        PutPartyBits(g_swap.party_bits[to->row()]);
    }
    g_swap.last = to ? std::nullopt : from ? from : g_swap.last;
    g_swap.rests = to ? std::nullopt : from ? from : g_swap.rests; // (a kept field's too: nothing of from's left the globals)
    g_swap.holder = to;
}

std::optional<HolderNo> Holder() {
    return g_swap.holder ? std::optional<HolderNo>(HolderNo(*g_swap.holder)) : std::nullopt;
}

bool Holds(PlayerNo player) {
    return g_swap.holder == player;
}

void Brought(PlayerNo player) {
    if (!g_swap.holder) {
        g_swap.last = player;
    }
}

bool InGlobals(PlayerNo player) {
    return g_swap.holder ? g_swap.holder == player : g_swap.last == player;
}

void Leave(PlayerNo player, bool draw) {
    if (draw) {
        OwnOut();
    }
    for (Field &field : Fields()) {
        if (!Exchanged(field, draw)) {
            continue;
        }
        std::memcpy(Copy(field, player), field.address, static_cast<std::size_t>(field.size));
        std::memcpy(field.address, field.kept.data(), static_cast<std::size_t>(field.size));
    }
    PutBackInput();
    if (!draw) {
        g_swap.party_bits[player.row()] = LivePartyBits();
        PutPartyBits(g_swap.party_kept);
    }
    g_swap.entered.reset();
}

std::vector<unsigned char> Snapshot() {
    std::vector<unsigned char> bytes;
    for (const Field &field : Fields()) {
        if (field.address != nullptr) {
            bytes.insert(bytes.end(), field.address, field.address + field.size);
        }
    }
    const unsigned bits = LivePartyBits();
    const auto    *at = reinterpret_cast<const unsigned char *>(&bits);
    bytes.insert(bytes.end(), at, at + sizeof bits);
    return bytes;
}

const char *FirstDifferent(const std::vector<unsigned char> &a, const std::vector<unsigned char> &b) {
    std::size_t at = 0;
    for (const Field &field : Fields()) {
        const auto size = static_cast<std::size_t>(field.size); // (0 for a field not bound: nothing of it in a snapshot)
        if (at + size > a.size() || at + size > b.size() || std::memcmp(a.data() + at, b.data() + at, size) != 0) {
            return LineOf(field).name;
        }
        at += size;
    }
    return "party bits";
}

// (Each value line of the table in its order: whether its field was bound, then the field's live bytes. A field bound after
// the snapshot has no bytes in it, and a place's end inside a guard does not happen: a draw ends no place.)
// (Nor a mod's found variable: what a view writes there is this copy's own, OwnViewBegins.)
std::vector<unsigned char> ValueSnapshot() {
    std::vector<unsigned char> bytes;
    for (const Field &field : Fields()) {
        if (LineOf(field).kind != Kind::kValue || IsFound(field)) {
            continue;
        }
        bytes.push_back(field.address != nullptr ? 1 : 0);
        if (field.address != nullptr) {
            bytes.insert(bytes.end(), field.address, field.address + field.size);
        }
    }
    const unsigned bits = LivePartyBits();
    const auto    *at = reinterpret_cast<const unsigned char *>(&bits);
    bytes.insert(bytes.end(), at, at + sizeof bits);
    return bytes;
}

const char *PutValues(const std::vector<unsigned char> &values) {
    const char *first = "";
    std::size_t at = 0;
    for (Field &field : Fields()) {
        if (LineOf(field).kind != Kind::kValue || IsFound(field)) {
            continue;
        }
        if (at >= values.size()) {
            return *first ? first : LineOf(field).name; // (not a snapshot of this table)
        }
        if (values[at++] == 0) {
            continue; // (not bound at the snapshot: nothing of it to put back)
        }
        const auto size = static_cast<std::size_t>(field.size);
        if (field.address == nullptr || at + size > values.size()) {
            return *first ? first : LineOf(field).name;
        }
        if (std::memcmp(field.address, values.data() + at, size) != 0) {
            first = *first ? first : LineOf(field).name;
            std::memcpy(field.address, values.data() + at, size);
        }
        at += size;
    }
    unsigned bits = 0;
    if (at + sizeof bits <= values.size()) {
        std::memcpy(&bits, values.data() + at, sizeof bits);
        if (bits != LivePartyBits()) {
            first = *first ? first : "party bits";
            PutPartyBits(bits);
        }
    }
    return first;
}

void OwnViewBegins() {
    OwnIn();
}
void OwnViewEnds() {
    OwnOut();
}

bool PureRoundTrip(PlayerNo player) {
    SpreadFound();
    std::vector<std::vector<unsigned char>> copies;
    for (const Field &field : Fields()) {
        copies.emplace_back(field.address != nullptr ? Copy(field, player) : nullptr, field.address != nullptr ? Copy(field, player) + field.size : nullptr);
    }
    const unsigned bits = g_swap.party_bits[player.row()];
    const auto     before = Snapshot();
    Enter(player, false);
    Leave(player, false);
    bool same = Snapshot() == before && bits == g_swap.party_bits[player.row()];
    for (int i = 0; i < g_lines.count && same; ++i) {
        same = copies[static_cast<std::size_t>(i)].empty() ||
               std::memcmp(Copy(g_swap.fields[i], player), copies[static_cast<std::size_t>(i)].data(), copies[static_cast<std::size_t>(i)].size()) == 0;
    }
    return same;
}

int FieldCount() {
    int bound = 0;
    for (const Field &field : Fields()) {
        bound += field.address != nullptr ? 1 : 0;
    }
    return bound;
}

int ValueFieldCount() {
    int bound = 0;
    for (const Field &field : Fields()) {
        bound += field.address != nullptr && LineOf(field).kind == Kind::kValue ? 1 : 0;
    }
    return bound;
}

} // namespace coop::swap
