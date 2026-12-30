// event_slot.cpp: a player's own event (event_slot.hpp). Jep, 2026-12-23.
// The exchange is of bytes, at one address (word_slots.hpp), as a body's scene entries are (bodies.cpp SwapHolds): a sequence into its table, a
// handle to a character's place in the scene.
#include "coop/players/event_slot.hpp"
#include "coop/players/fisher_slot.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <new>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/body_files.hpp"
#include "coop/players/event_loads.hpp"
#include "coop/players/event_program.hpp"
#include "coop/players/event_rooms.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/house_acts.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/players.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/read_queue.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/scene_flags.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/story_place.hpp"
#include "coop/players/swing_body.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/players/word_slots.hpp"
#include "coop/state/arrival_document.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

using words::Add, words::AddBytes, words::AddEmpty, words::Bytes, words::Field, words::Fields, words::OffsetOf;

// CONST. The floor's own events (dng_main.hpp DNG_EVENT_*), the guides, and a floor's doors, asked by a point of the map (no DNG_EVENT_* names them): a star
// key's, and the locked room's. (An exit gate is its player's too while it is locked: leave.hpp LockedGate.)
constexpr int kStarDoor = 340, kKeyDoor = 348;
constexpr int kOwnEvents[] = {DNG_EVENT_TREASURE_BOX, DNG_EVENT_RANDOM_CIRCLE, DNG_EVENT_GEOSTONE, DNG_EVENT_MONSTER_TALK, DNG_EVENT_RANDOM_STONE,
                              DNG_EVENT_LEVEL_UP_GUIDE, DNG_EVENT_ROBO_BIKE_GUIDE, DNG_EVENT_MAGIC_SWORD_GUIDE, kHitLesson, kStarDoor, kKeyDoor};
constexpr int kOpensAnyDoor = 4; // the party member with whom a door's script opens it at once, with no key (examine_key_door: Donny)
// CONST. The guides the game shows once a save, to whoever comes to it first, and the save's flag of each, set before it is read: as it is asked
// (dng_main.cpp IsEventRun), the random stones' by its script's first lines (random_stone_guide), the first hit's by the monster (vanguard.luau).
struct Guide {
    int event_no, flag;
};
constexpr int   kHitLessonFlag = 51;
constexpr Guide kGuides[] = {{DNG_EVENT_LEVEL_UP_GUIDE, SAVE_FLAG_GUIDE_LEVEL_UP},
                             {DNG_EVENT_ROBO_BIKE_GUIDE, SAVE_FLAG_ROBO_BIKE_EVENT_SEEN},
                             {DNG_EVENT_MAGIC_SWORD_GUIDE, SAVE_FLAG_GUIDE_MAGIC_SWORD},
                             {DNG_EVENT_RANDOM_STONE, SAVE_FLAG_GUIDE_RANDOM_STONE},
                             {kHitLesson, kHitLessonFlag}};
// The scene's places an event's script loads its characters into; 8 to 11 are Spheda's course (shot.cpp).
constexpr int kFirstCharacter = 12, kCharacters = DNG_CHARA_SLOT_EVENT + DNG_CHARA_EVENT_NUM - kFirstCharacter;
constexpr int kEventCamera = 1; // the scene's camera an event is seen by (dng_main.cpp EventScriptSetup)
constexpr int kLockBit = 2, kShutBits = kLockBit | 4; // a chest's lock and trap, as its script reads its flags (treasure_chest.luau open_nearest)
constexpr int kStoneTaken = 256; // the floor's flag the geostone's script sets after its message (set_dungeon_floor_info(.., 5, 256))
constexpr int kStoneFlag = 31; // the save flag its script sets first: s02's scene of the forest asks for it (s02.luau)
constexpr float kMimicNear = 60.0f;
// A floor's own events load into rooms of their own, one a player's row (EventRoom): every player may have one at once (own-event.md, "Do four fit").
// A town's talk loads nothing while it is its player's (EventToPlace).
constexpr int         kGameMemory = 4, kEventStacks = 4; // the scene's stacks 5 to 8 are an event's, on what stack 4 leaves (dng_main.cpp)
constexpr int         kSharedBlocks = 4; // the scene counts an event's blocks from character 8 on: 8 to 11 are the place's (Spheda's course)
constexpr int         kFloorWindows = 2; // the scene's windows on a floor: an event's own, and the system's one it borrows
constexpr int         kTalk = 1000; // a town's talk (editloop.cpp TownPlayerTalk)
constexpr int         kVillagers = 32; // the entries of a town's villagers (villagermngr.hpp CVillagerMngr::data)
constexpr int         kSpot = 400; // a town's event asked at a spot of its map or at its save crystal (editctrl.cpp CheckMapEvent; CScene::GetMapEvent)
constexpr int         kSpotCounter = 4; // the counter that says where a save of Heim Rada's map stands its players again (m01.luau open_menu_at_exit)
constexpr int         kTownWindows = 4; // the scene's windows in a town (EditInit): an event's own, and the three of the system it borrows
constexpr std::size_t kWholeBytes = 320 * 1024;

// What the floor's loop and a player's own step read of an event.
struct LoopValues {
    int   mode = 0, active_camera = 0, before_camera = 0, event_run = 0, event_no = 0, running = 0;
    u32   pause = 0;
    s8    bar_show = 0, bar_show_old = 0;
    float bar_rate = 0.0f, bar_speed = 0.0f, projection = 0.0f;
};

// What a save's script writes into the save's record for the file alone, around the menu it opens (s70.luau, s08.luau, d01e01.luau: no music at its load;
// m01.luau: the spot). Two may save at once, and the place goes on: each event's are its own, in the record in its ticks and in its menu.
// (Of a time gate's question: which gate it is, f04.luau use_paznos_gate_*, read once its player is over the bridge.)
struct SaveMarks {
    u8  no_music = 0;
    s16 spot = 0;
    s16 gate = 0;
};

using TalkFlags = SceneFlags<SAVE_BIT_FLAG_MAX / 32>;

// SHARED, lifetime: floor. By its player's row: the event that runs, its loop values and, while it is not in, the rest of it as the game's
// globals hold it. Written by the step's passes alone, the same on every copy. Summed: the player part "own event"; sum: carried.
struct EventSlot {
    bool       runs = false;
    int        event_no = -1;
    bool       starting = false; // asked: its first tick runs the game's setup
    bool       gave = false; // its script has given an item
    bool       silent = false; // this step's act said its player's copy is not heard (LetSilentGo): its next tick looks, once
    bool       kept = false; // a town's talk, or a door: its script has changed something the save keeps (talk_end.ipp)
    bool       told = false; // kStoneFlag as a floor's event began: it goes back with a cut one
    bool       ended = false; // a floor's event of this player ended since the last look for a new one (TakeEventEnded)
    bool       rests = false; // ... and this tick's look took it: written by each look before the ball's step reads it (EventJustEnded)
    int        cuts = 0; // how many of the player's events were called off on this floor (view menu.cpp CoopSeamDngFadeStep)
    int        thing = -1; // the chest it opens, the monster it talks to (-1: another kind)
    int        talk[3]{}; // what the press on a monster noted for the script (EdEventInfo.monster_talk)
    float      stone[2][4]{}; // the geostone's place and turn as it began; a house's window: where the house stood
    PlayerEye  before; // the camera its player had as it began (_GET_BEFORE_CAMERA_*), the same on every copy
    int        menu_no = 0; // the menu it asked last, counted on through the floor's events (1 to 99)
    LoopValues loop;
    CSceneEventData asked; // whom a town's talk's press found, or a floor's door: what its script asks for as the triggered event
    std::array<std::int8_t, kVillagers> holds{}; // the holds its script has on each villager now (CVillagerData::stay counts everyone's: another may speak to the same one)
    TalkFlags       flags; // the save flags a town's talk turned in its last two ticks: for the scene it goes on in (scene_flags.hpp)
    bool            menu = false; // a town's talk waits for its player's own menu
    CEditEvent      box; // a town's chest or book, or a house's window, as the game steps it (town_box.ipp)
    int             end_code = 0; // ... how its window ended (MenuEndCode), as its player's copy said it
    bool            frees = false; // ... and whom it is with is free for the others meanwhile (a shop's keeper; one who waits for an item or a word is not)
    char            keyword[64]{}, topic[128]{}; // what a name entry its script opens asks for (SetEventKeyword), and the word it is right with
    int             keyword_code = 0;
    SaveMarks       marks; // a save's (event_no 400)
    bool            asks = false; // a town's question that is its player's own (BeginQuestion)
    int             yes = -1; // ... the line its player confirmed while another's way out was being settled (KeepAnswer); -1: none
    bool            effect = false; // ... whose script has an effect of its own now (a jump gate's)
    int             waits = 0; // the step it asked for another script on, and waits for the others' talks to end (0: it does not)
    char            directory[64]{}; // the game's current directory for files, its or the place's: whichever is not in (dataread.cpp holds 63)
    alignas(16) unsigned char whole[kWholeBytes]{};
};
EventSlot g_event_slots[kMaxPlayers];
// SHARED, lifetime: floor. By its player's row: the memory of that one's own event on a floor, its part of what the floor leaves an event, and the
// four stacks on it that the event's script asks the scene for as 5 to 8. Made as the event starts; the scene has them while the slot is in.
// sum: none: carried (the arenas' own numbers are compared as a state goes in: state arena_leases.cpp).
struct EventRoom {
    mgCMemory memory;
    mgCMemory stacks[kEventStacks];
};
EventRoom g_event_rooms[kMaxPlayers];
// SHARED, lifetime: process (each area's start ends it, EventAreaStarts, and a floor's then sets it, CoopSeamDngTextureTable: both before the place's
// own start, where the registry's floor lines are reset). The first of the texture blocks past the game's, which the rows after the first have for
// their events; 0: none here, so one event runs at once, in the game's. sum: none: the table's size.
int g_event_blocks = 0;
// SHARED, lifetime: process (as g_event_blocks: each area's start ends it, the place's table then sets it). The first of the blocks where a hero
// change beside a menu has its pictures (menu_aside.ipp), behind every other; 0: none here. Always made: what lies behind the table lies alike on
// every copy. sum: none: the table's size.
int g_change_blocks = 0;
// SHARED, lifetime: floor. By the player's row, what its event's script has asked to be read, the same files on every copy; its event's end
// drops each, and so does another copy's state put in here (the registry's line): none is given with a read under way. An event empties the
// queue as it starts to read (StartReadBG): with one queue for all it dropped what another's had asked for. sum: none: each is a file a script
// every copy runs names.
reads::Queue g_event_reads[kMaxPlayers];
// CONST once handed in (CoopSeamEventOwners). What event_func.cpp keeps to itself of a running event: its effect scripts, their heap, its sword trail.
struct EventOwners {
    dc2::memory::ArenaBuffer *effects = nullptr, *sword = nullptr;
    mgCMemory               **heap = nullptr;
};
EventOwners g_event_owners;
// SHARED, lifetime: process. By the player's row; its event's end drops each. sum: none: the event's own part sums what steps.
AsideProgram g_aside_programs[kMaxPlayers];

// SHARED, lifetime: tick. What is in the globals now: a slot's loop values (and the place's meanwhile), and whether the whole slot is.
struct EventSlotIn {
    std::optional<PlayerNo> loop, whole;
    std::optional<PlayerNo> room; // whose characters and texture blocks the scene has now
    LoopValues              world;
};
EventSlotIn g_event_in;

bool OnFloor() {
    return CurrentPlace() == Place::kDungeon;
}

// The place's mode, by which its loop runs its own frame or an event: a floor's, or a town's control.
int ModeNow() {
    return OnFloor() ? static_cast<int>(DngStatus.mode) : PortTownControlMode;
}

int WalkMode() {
    return OnFloor() ? static_cast<int>(DNG_STATUS_FIELD) : static_cast<int>(EDIT_CONTROL_PLAYER);
}

int EventMode() {
    return OnFloor() ? static_cast<int>(DNG_STATUS_EVENT) : static_cast<int>(EDIT_CONTROL_EVENT);
}

int Windows() {
    return OnFloor() ? kFloorWindows : kTownWindows;
}

// The scene's places of an event's characters: the first of a slot's fields, so the floor's loops over them can have them alone.
Fields Characters() {
    Fields fields;
    for (int i = 0; OnFloor() && i < kCharacters; ++i) { // (a town's talk that loads one is the place's from there: EventToPlace)
        if (!ValleysOwn(kFirstCharacter + i)) {
            Add(fields, DngMainScene->chara[kFirstCharacter + i]);
        }
    }
    return fields;
}

// All that one running event of a floor has in the game's globals, in the one order every copy exchanges it. Not here, for an own event of a
// floor uses none of it (own-event.md, the scan): the rain, the event map. The local flags and counts are the floor's memory: the place's.
Fields Whole() {
    Fields fields = Characters();
    CScene &scene = *PlaceScene();
    AddBytes(fields, scene.GetCamera(kEventCamera), sizeof(CCameraControl)); // (each copy's own: LOCAL, in no sum; EventCameraOf: next to them)
    Add(fields, scene.event_data); // (whom a talk is with; which door)
    if (OnFloor()) {
        Add(fields, TreasureBoxMan->near_box); // (the chest the script's commands mean: a press check looks again in every player's pass)
        Add(fields, RandomCircle.hit); // (the circle the script uses up, the same way)
        AddBytes(fields, &scene.stack[kGameMemory], sizeof scene.stack[0] * (1 + kEventStacks));
        Add(fields, scene.stack_no);
        Add(fields, scene.villager_texb);
        Add(fields, scene.event_texb);
    } else {
        Add(fields, scene.fade); // (its script and its sequences read it: m06, s02, s04, s09, s30)
    }
    for (int window = 0; window < Windows(); ++window) {
        AddWindow(fields, *scene.GetMessage(window));
    }
    if (g_event_owners.effects != nullptr) {
        AddEmpty(fields, *g_event_owners.effects); // (what of it is live lies in its own event's stack)
        AddEmpty(fields, *g_event_owners.sword);
        AddEmpty(fields, *g_event_owners.heap);
    }
    Add(fields, EdEventInfo);
    Add(fields, EventObjHandleMother);
    Add(fields, cmr_seq_tbl);
    Add(fields, CameraSeq);
    Add(fields, obj_seq_tbl);
    Add(fields, ObjectSeq);
    Add(fields, EventSprite2);
    Add(fields, esMother);
    Add(fields, EventMarker);
    Add(fields, Hit_para);
    Add(fields, HitEffect);
    Add(fields, EventScreenEffect);
    Add(fields, EventScriptArg);
    Add(fields, SetWorldCoordFlg);
    Add(fields, PakuAnimEohNo);
    Add(fields, PakuMotionEohNo);
    Add(fields, PakuMotionType);
    Add(fields, PakuMotionType2);
    Add(fields, PakuAnimName);
    Add(fields, PakuAnimName2);
    Add(fields, PakuMotionName);
    Add(fields, PakuMotionName2);
    AddEmpty(fields, MenuArg.open_type); // (the menu the script asked for, and what it reads of its answer; the rest of it is the open menu's own)
    AddEmpty(fields, MenuArg.param);
    AddEmpty(fields, MenuArg.result);
    Add(fields, EventScript.end);
    Add(fields, EventScript.result);
    Add(fields, EventScript.skip_wait);
    Add(fields, EventScript.skip_end_count);
    return fields;
}

EventSlot &SlotOf(PlayerNo player) {
    return g_event_slots[player.row()];
}

LoopValues Now() {
    const CScene &scene = *PlaceScene();
    if (!OnFloor()) {
        LoopValues values{.mode = ModeNow(), .active_camera = scene.active_camera, .before_camera = scene.before_camera, .event_run = scene.event_run, .event_no = scene.event_no};
        values.projection = mgGetProjection();
        return values;
    }
    const DNG_BATTLE_AREA &area = *BattleAreaScene;
    return {DngStatus.mode,     scene.active_camera,     scene.before_camera,  scene.event_run,      scene.event_no,       area.script.running, static_cast<u32>(area.pause_flag),
            area.statusbar_show, area.statusbar_show_old, area.statusbar_rate, area.statusbar_speed, mgGetProjection()};
}

void Put(const LoopValues &values) {
    CScene &scene = *PlaceScene();
    scene.active_camera = values.active_camera;
    scene.before_camera = values.before_camera;
    scene.event_run = values.event_run;
    scene.event_no = values.event_no;
    mgSetProjection(values.projection);
    if (!OnFloor()) {
        PortTownControlMode = values.mode;
        return;
    }
    DngStatus.mode = values.mode;
    BattleAreaScene->script.running = values.running;
    BattleAreaScene->pause_flag = values.pause;
    BattleAreaScene->statusbar_show = values.bar_show;
    BattleAreaScene->statusbar_show_old = values.bar_show_old;
    BattleAreaScene->statusbar_rate = values.bar_rate;
    BattleAreaScene->statusbar_speed = values.bar_speed;
}

// The game's globals and the slot's bytes change places.
void Exchange(PlayerNo player, const Fields &fields) {
    words::Exchange(fields, SlotOf(player).whole);
}

// The game's current directory changes places with the slot's: a circle's script sets one, and waits some ticks before it reads there.
void ExchangeDirectory(PlayerNo player) {
    const std::string now = GetCurrentDir();
    EventSlot        &slot = SlotOf(player);
    SetCurrentDir(slot.directory);
    std::ranges::fill(slot.directory, 0);
    now.copy(slot.directory, sizeof slot.directory - 1);
}

// The queue of background reads changes places with the event's own.
void ExchangeReads(PlayerNo player) {
    reads::Exchange(g_event_reads[player.row()]);
}

// What a town keeps in the event's record past any event is the place's always, in a slot's record too: the townspeople's loaded text, the
// sound banks, the stopwatch. (A floor's own events use none of them.) Around each exchange, with the slot's record at that place aside.
void KeepPlaces(PlayerNo player, const Fields &fields) {
    if (OnFloor()) {
        return;
    }
    auto &aside = *std::launder(reinterpret_cast<ED_EVENT_INFO *>(SlotOf(player).whole + OffsetOf(fields, &EdEventInfo)));
    std::swap(EdEventInfo.npc_talk_text, aside.npc_talk_text);
    std::swap(EdEventInfo.npc_talk_size, aside.npc_talk_size);
    std::swap(EdEventInfo.npc_talk_storage, aside.npc_talk_storage);
    std::swap(EdEventInfo.snd_id, aside.snd_id);
    std::swap(EdEventInfo.last_snd_id, aside.last_snd_id);
    std::swap(EdEventInfo.stopwatch_start, aside.stopwatch_start);
    std::swap(EdEventInfo.stopwatch_limit, aside.stopwatch_limit);
    std::swap(EdEventInfo.stopwatch_x, aside.stopwatch_x);
    std::swap(EdEventInfo.stopwatch_y, aside.stopwatch_y);
    std::swap(EdEventInfo.stopwatch_style, aside.stopwatch_style);
}

void WholeIn(PlayerNo player) {
    const Fields fields = Whole();
    Exchange(player, fields);
    ExchangeDirectory(player);
    ExchangeReads(player);
    KeepPlaces(player, fields);
    ExchangeEventProgram(&EventScript, g_aside_programs[player.row()]);
    g_event_in.whole = g_event_in.room = player;
    BallIn(player); // (its own ball on a Spheda course: shot.hpp)
}

void WholeOut() {
    if (g_event_in.whole) {
        const PlayerNo player = *std::exchange(g_event_in.whole, std::nullopt);
        BallOut();
        ExchangeEventProgram(&EventScript, g_aside_programs[player.row()]);
        const Fields fields = Whole();
        KeepPlaces(player, fields);
        Exchange(player, fields);
        ExchangeDirectory(player);
        ExchangeReads(player);
        g_event_in.room.reset();
    }
}

// The room the player's own event has here: its row's, or the first where the floor has no texture blocks for more (EventCanStart: one at once).
int RoomRow(PlayerNo player) {
    return g_event_blocks > 0 ? static_cast<int>(player.row()) : 0;
}

// The room's memory anew: its row's part of what the floor's stacks leave (event_rooms.hpp), where the game gives one event all of it (scene.cpp
// AssignStack; the place's own stack begins behind the rooms: CoopSeamSceneStack).
bool MakeRoom(PlayerNo player) {
    CScene    &scene = *DngMainScene;
    mgCMemory *from = scene.stack[kGameMemory];
    if (from != nullptr && from->stack_size <= 0) {
        scene.AssignStack(kGameMemory);
    }
    if (from == nullptr || from->stack_size <= 0) {
        return false;
    }
    from->Align64();
    from->stSetLocked(true); // (as AssignStack leaves it)
    const int row = RoomRow(player);
    const int rest = from->stGetRest(), size = rooms::RoomSize(rest);
    if (size <= 0 || !g_event_rooms[row].memory.stShareBuffer(*from, std::span(from->stGetTop() + rooms::RoomAt(rest, row), static_cast<std::size_t>(size)))) {
        return false;
    }
    g_event_rooms[row].memory.stReset();
    return true;
}

// The room in the scene: what the event's script names as stacks 5 to 8, and where its characters' textures and its images go.
void PutRoom(PlayerNo player) {
    CScene   &scene = *DngMainScene;
    const int row = RoomRow(player);
    scene.stack[kGameMemory] = &g_event_rooms[row].memory;
    for (int i = 0; i < kEventStacks; ++i) {
        scene.stack[kGameMemory + 1 + i] = &g_event_rooms[row].stacks[i];
    }
    if (row > 0) {
        scene.villager_texb = rooms::CharaBlock(g_event_blocks, row) - kSharedBlocks;
        scene.event_texb = rooms::ImageBlock(g_event_blocks, row);
    }
}

// A new slot in the globals, the place's values aside in it.
void MakeWhole(PlayerNo player) {
    const Fields fields = Whole();
    words::Make(fields, SlotOf(player).whole);
    if (OnFloor()) {
        PutRoom(player);
    }
    std::ranges::fill(SlotOf(player).directory, 0);
    GetCurrentDir().copy(SlotOf(player).directory, sizeof SlotOf(player).directory - 1);
    DropEventReads(player);
    ExchangeReads(player);
    KeepPlaces(player, fields);
    DropEventProgram(g_aside_programs[player.row()]);
    ExchangeEventProgram(&EventScript, g_aside_programs[player.row()]);
    g_event_in.whole = g_event_in.room = player;
    BallIn(player);
}

// The slot that is in is over: what it owns goes, and the place's values are back.
void DropWhole(PlayerNo player) {
    if (g_event_in.whole != player) {
        return;
    }
    BallOut();
    const Fields fields = Whole();
    ExchangeEventProgram(&EventScript, g_aside_programs[player.row()]);
    DropEventProgram(g_aside_programs[player.row()]);
    KeepPlaces(player, fields);
    words::Drop(fields, SlotOf(player).whole);
    std::memset(SlotOf(player).whole, 0, kWholeBytes); // (an old name of a loaded thing in it would count as in use for one who comes: reached.hpp)
    SetCurrentDir(SlotOf(player).directory);
    std::ranges::fill(SlotOf(player).directory, 0);
    reads::EndAndBack(g_event_reads[player.row()]); // (the event's queue is in)
    g_event_in.whole.reset();
    g_event_in.room.reset();
}

// What the event is about: the chest, the circle, the monster (by their numbers on the floor).
int ThingOf(int event_no) {
    if (event_no == DNG_EVENT_TREASURE_BOX) {
        return TreasureBoxMan->near_box;
    }
    if (event_no == DNG_EVENT_RANDOM_CIRCLE) {
        return RandomCircle.hit;
    }
    if (IsDoor(event_no)) {
        return DngMainScene->event_data.map_event.parts_no; // (the piece of the map the door is)
    }
    return event_no == DNG_EVENT_MONSTER_TALK ? static_cast<int>(EdEventInfo.monster_talk[0]) - DNG_CHARA_SLOT_MONSTER : -1;
}

// Whether the slot holds a running event: from the end of its first tick on. Before it nothing of the whole is made.
bool Stands(PlayerNo player) {
    return SlotOf(player).runs && !SlotOf(player).starting;
}

int Running() {
    return static_cast<int>(std::ranges::count_if(g_event_slots, [](const EventSlot &slot) { return slot.runs; }));
}

void ShutWindows(int windows) {
    for (int window = 0; window < windows; ++window) {
        if (ClsMes *mes = PlaceScene()->GetMessage(window); mes != nullptr) {
            mes->mes_no = -1;
            mes->text_ptr = nullptr;
            mes->open = 0;
        }
    }
}

// The characters the event loaded go, with their textures; its windows shut.
void LetThingsGo() {
    for (int slot = kFirstCharacter; OnFloor() && slot < kFirstCharacter + kCharacters; ++slot) {
        if (!ValleysOwn(slot)) {
            DropEventCharacter(slot);
        }
    }
    ShutWindows(Windows());
}

// The slot's own words, its globals' values gone or handed over.
void Empty(EventSlot &slot) {
    slot.runs = slot.starting = slot.gave = slot.menu = slot.kept = slot.told = slot.silent = false;
    slot.event_no = slot.thing = -1;
    slot.waits = slot.keyword_code = slot.end_code = 0;
    slot.holds.fill(0);
    slot.flags = {};
    slot.box.Reset();
    slot.frees = false;
    std::ranges::fill(slot.keyword, 0);
    std::ranges::fill(slot.topic, 0);
    slot.loop = LoopValues{};
}

// The slot is over, in its player's pass or not: the loop values the globals hold are the place's from here.
void Over(PlayerNo player) {
    EventSlot &slot = SlotOf(player);
    DropWhole(player);
    if (g_event_in.loop == player) {
        Put(g_event_in.world);
        g_event_in.loop.reset();
    }
    Empty(slot);
    slot.ended = OnFloor();
    ResetEventLoads(player);
}

// The monster a mimic turns into stands (its script places it 51 frames after the chest is gone).
bool MimicStands(CTreasureBox &box) {
    float at[4]{}, stands[4]{};
    box.GetPosition(at);
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *const monster = ActiveMonster->GetActiveMonster(i);
        if (monster == nullptr || monster->state == ACTIVE_MONSTER_NONE || monster->monster_id != box.item[0]) {
            continue;
        }
        monster->GetPosition(stands);
        if (mgDistVector(at, stands) < kMimicNear) {
            return true;
        }
    }
    return false;
}

// Nobody hits who stands in an event: the game stops the world for it, here it is its own shelter, as downs.cpp. In its player's pass.
void Shelter() {
    if (!OnFloor()) {
        return;
    }
    if (CActionChara *const body = MainChara__2; body != nullptr) {
        body->muteki_time = 2;
        body->damage_req = ACTION_DAMAGE_REQ_NONE;
    }
}

// The chest's lock is paid for (its key, or the force): the script clears it in its own copy of the flags alone, so a cut would ask it twice.
void LockPaid(const EventSlot &slot) {
    if (slot.event_no == DNG_EVENT_TREASURE_BOX && slot.thing >= 0) {
        TreasureBoxMan->box[slot.thing].flags &= ~kLockBit;
    }
}

enum class Spent { kNotAsked, kSpent, kNone };

// The item an event asked for by a use-item menu is used up here, on every copy in one step, in its player's pass, by the game's own delete (menusys.cpp
// CItemSelect::CheckUse and MenuItemSelectInit, whose menu here writes a view of the bag alone). A chest's key is the world's one
// (key_items.hpp): what was spent before in this step counts, so two who pick the last one spend it once. kNone: there is none any more.
Spent SpendAsked(int item_no) {
    const auto asked = std::span(MenuArg.param).subspan(1);
    const auto end = std::ranges::find_if(asked, [](int no) { return no <= 0; });
    if (item_no <= 0 || MenuArg.param[0] != 1 || std::find(asked.begin(), end, item_no) == end) {
        return Spent::kNotAsked;
    }
    keys::Count();
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr || (keys::OneForAll(item_no) && keys::CountOf(item_no) <= 0)) {
        return Spent::kNone;
    }
    const auto place = std::ranges::find_if(user->used_data, [item_no](CGameDataUsed &item) { // (as the picker lists them: CItemSelect::SetPtrList)
        return item.item_no == item_no && item.GetSpectolNo() <= 0 && item.used_type != USED_ITEM_TYPE_BOILED;
    });
    if (place == std::end(user->used_data)) {
        return Spent::kNone;
    }
    place->DeleteNum(1);
    keys::Count();
    return Spent::kSpent;
}

// What the script had set in the world before its gift goes back, by kind (own-event.md, the table of a cut).
void PutThingBack(const EventSlot &slot) {
    if (slot.event_no == DNG_EVENT_TREASURE_BOX && slot.thing >= 0 && !slot.gave) {
        CTreasureBox &box = TreasureBoxMan->box[slot.thing];
        const bool    mimic = (box.flags & TREASURE_BOX_FLAG_MIMIC) != 0;
        if (box.state == TREASURE_BOX_STATE_UNOPENED || (mimic ? MimicStands(box) : box.state == TREASURE_BOX_STATE_NONE)) {
            return; // (not opened yet; or the monster is out; or a trap took the chest)
        }
        box.state = TREASURE_BOX_STATE_UNOPENED;
        box.lid_open = 0.0f;
        box.flags &= ~kShutBits; // (it stood open: its lock and its trap were paid)
    }
    if (slot.event_no == DNG_EVENT_GEOSTONE && ::GeoStone.flag != 0) {
        if (::GeoStone.CObjectFrame::frame != nullptr) {
            ::GeoStone.CObjectFrame::frame->DeleteReference();
        }
        ::GeoStone.SetPosition(const_cast<float *>(slot.stone[0]));
        ::GeoStone.SetRotation(const_cast<float *>(slot.stone[1]));
        ::GeoStone.anime = 1;
        if (NowFloorInfoPtr != nullptr && (NowFloorInfoPtr->flag & kStoneTaken) != 0) {
            ::GeoStone.SetFlag(0); // (its message is over: taken)
        } else if (!slot.told) {
            GetSaveData()->SetBitFlag(kStoneFlag, 0); // (it stands where it stood: nobody has taken it)
        }
    }
}

constexpr int kTownBox = EDIT_LOOP_EVENT_EDIT_EVENT; // the number the game asks CEditEvent by

// A house's window (town_box.ipp).
bool IsHouse(const EventSlot &slot) {
    return slot.event_no == kTownBox && (slot.asked.event.flag & FUNC_EVENT_ED_DOOR) != 0;
}

void EventPart(PlayerNo player, state::Fields &fields) {
    const EventSlot &slot = SlotOf(player);
    const int        runs = slot.runs ? 1 : 0;
    fields.Field("runs", &runs, sizeof runs);
    fields.Field("event", &slot.event_no, sizeof slot.event_no);
    fields.Field("thing", &slot.thing, sizeof slot.thing);
    const int gave = (slot.gave ? 1 : 0) | (slot.starting ? 2 : 0) | (slot.menu ? 4 : 0) | (slot.kept ? 8 : 0) | (slot.told ? 16 : 0) | (slot.frees ? 32 : 0) |
                     (slot.silent ? 64 : 0) | (slot.ended ? 128 : 0) | (slot.asks ? 256 : 0) | (slot.effect ? 512 : 0);
    fields.Field("gave", &gave, sizeof gave);
    fields.Field("cuts", &slot.cuts, sizeof slot.cuts);
    fields.Field("yes", &slot.yes, sizeof slot.yes);
    fields.Field("waits", &slot.waits, sizeof slot.waits);
    fields.Field("holds", slot.holds.data(), sizeof slot.holds);
    fields.Field("flags", &slot.flags, sizeof slot.flags);
    const int marks = slot.marks.gate << 24 | slot.marks.no_music << 16 | static_cast<u16>(slot.marks.spot);
    fields.Field("marks", &marks, sizeof marks);
    const int house = IsHouse(slot) ? slot.box.type << 16 | slot.box.step << 8 | slot.end_code : 0;
    fields.Field("house", &house, sizeof house);
    fields.Field("menu", &slot.menu_no, sizeof slot.menu_no);
    fields.Field("mode", &slot.loop.mode, sizeof slot.loop.mode);
    fields.Field("pause", &slot.loop.pause, sizeof slot.loop.pause);
}

#include "coop/players/town_spots.ipp"

// A save at a crystal: its number, where that is no listed spot's (Girard's pick-up has the same).
bool IsSave(const EventSlot &slot) {
    return slot.event_no == kSpot && !IsTownSpot(kSpot);
}

// A talk that ends before its script's end: whom its script hid stands there again, and whom it held is let go.
void PutTalkBack(PlayerNo player) {
    ShowAsBefore();
    LetVillagersGo(SlotOf(player));
}

SaveMarks MarksNow() {
    const CSaveData &save = *GetSaveData();
    return {save.skip_load_bgm, save.short_flag[kSpotCounter], save.short_flag[way::kGateCount]};
}

void PutMarks(const SaveMarks &marks) {
    CSaveData &save = *GetSaveData();
    save.skip_load_bgm = marks.no_music;
    save.short_flag[kSpotCounter] = marks.spot;
    save.short_flag[way::kGateCount] = marks.gate;
}

#include "coop/players/talk_end.ipp"
#include "coop/players/town_box.ipp"

// The event's first tick: the game's setup, its script to its first wait.
void Start(PlayerNo player) {
    EventSlot          &slot = SlotOf(player);
    SYSTEM_SCRIPT_INFO &script = BattleAreaScene->script;
    const auto          asked = script.event_no; // (the floor's own ask, if one stands)
    slot.starting = false;
    if (!MakeRoom(player)) {
        LogLine("players: player %d's own event %d does not start: no memory for it", player.number(), slot.event_no);
        Over(player);
        return;
    }
    MakeWhole(player);
    ShutWindows(kFloorWindows); // (the place's words stay in the place's)
    DngMainScene->event_data = slot.asked;
    slot.kept = slot.event_no == kKeyDoor && GetUserDataMan()->NowPartyCharaID() == kOpensAnyDoor; // (its script opens the door from here on, whatever is answered)
    TreasureBoxMan->near_box = slot.event_no == DNG_EVENT_TREASURE_BOX ? slot.thing : -1;
    RandomCircle.hit = slot.event_no == DNG_EVENT_RANDOM_CIRCLE ? slot.thing : -1;
    std::ranges::copy(slot.talk, EdEventInfo.monster_talk);
    DngStatus.mode = DNG_STATUS_FIELD;
    script.event_no = static_cast<s16>(slot.event_no);
    EventScriptSetup(&script); // (named, never handed: a comer's copy may run this tick with no ask of its own before it)
    script.event_no = asked;
    if (DngStatus.mode == DNG_STATUS_FIELD) {
        LogLine("players: player %d's own event %d did not start", player.number(), slot.event_no);
        LetThingsGo();
        Over(player);
        return;
    }
    WholeOut();
}

} // namespace

bool TalkEnds() {
    return g_talk_ends;
}

bool OwnEvents() {
    return (!PlainGame() && CurrentPlace() == Place::kDungeon) || OwnTalks();
}

bool IsOwnEvent(int event_no) {
    return std::ranges::find(kOwnEvents, event_no) != std::end(kOwnEvents) || LockedGate(event_no);
}

void GuideNotRead(int event_no) {
    const Guide *const guide = std::ranges::find(kGuides, event_no, &Guide::event_no);
    if (guide != std::end(kGuides)) {
        DngSaveData->SetBitFlag(guide->flag, 0);
    }
}

bool IsDoor(int event_no) {
    return event_no == kStarDoor || event_no == kKeyDoor || IsGate(event_no);
}

bool HasEvent(PlayerNo player) {
    return SlotOf(player).runs;
}

bool TakeEventEnded(PlayerNo player) {
    EventSlot &slot = SlotOf(player);
    slot.rests = std::exchange(slot.ended, false);
    return slot.rests;
}

bool EventJustEnded(PlayerNo player) {
    return SlotOf(player).rests;
}

bool AnyEvent() {
    return Running() > 0;
}

std::optional<PlayerNo> EventIn() {
    return g_event_in.loop;
}

bool EventStands(PlayerNo player) {
    return Stands(player) && !PlaceHoldsTalks();
}

bool EventOnScreen(PlayerNo player) {
    return g_event_in.whole == player;
}

int EventNumber(PlayerNo player) {
    return HasEvent(player) ? SlotOf(player).event_no : -1;
}

int EventThing(PlayerNo player) {
    return HasEvent(player) ? SlotOf(player).thing : -1;
}

const PlayerEye &EventEyeBefore(PlayerNo player) {
    return SlotOf(player).before;
}

std::optional<PlayerNo> EventScriptOf() {
    return g_event_in.whole;
}

mgCCamera *EventCameraOf(PlayerNo player) {
    if (!Stands(player) || SlotOf(player).loop.active_camera != kEventCamera) {
        return nullptr;
    }
    return g_event_in.whole == player ? PlaceScene()->GetCamera(kEventCamera)
                                      : std::launder(reinterpret_cast<CCameraControl *>(SlotOf(player).whole + Bytes(Characters())));
}

void NoteEventGift() {
    if (g_event_in.whole) {
        SlotOf(*g_event_in.whole).gave = true;
    }
}

std::uint32_t EventChests() {
    std::uint32_t chests = 0;
    for (const EventSlot &slot : g_event_slots) {
        chests |= slot.runs && !slot.gave && slot.event_no == DNG_EVENT_TREASURE_BOX && slot.thing >= 0 ? 1u << slot.thing : 0u;
    }
    return chests;
}

bool EventCharacter(int slot) {
    return slot >= kFirstCharacter && slot < kFirstCharacter + kCharacters && !ValleysOwn(slot);
}

void DropEventCharacter(int slot) {
    CScene *const scene = DngMainScene;
    if (scene->GetCharacter(slot) == nullptr) {
        return;
    }
    const int block = scene->GetCharaTexb(slot);
    if (block >= scene->villager_texb && block < scene->villager_texb + scene->villager_texb_num) { // (a copy of a monster is drawn with the monster's own)
        mgTexManager.DeleteBlock(block);
    }
    scene->DeleteChara(slot);
}

bool EventCanStart(PlayerNo player) {
    if (!OnFloor()) { // (one that waits to load another script waits for the talks that run, never for new ones)
        return !HasEvent(player) && std::ranges::none_of(g_event_slots, [](const EventSlot &slot) { return slot.waits != 0; });
    }
    return !HasEvent(player) && (g_event_blocks > 0 || Running() == 0);
}

bool EventThingTaken(PlayerNo player, int event_no) {
    const int thing = ThingOf(event_no);
    for (PlayerNo has : AllPlayers()) {
        if (has != player && HasEvent(has) && SlotOf(has).event_no == event_no && SlotOf(has).thing == thing) {
            return true;
        }
    }
    return false;
}

bool TalkIsWithTaken() {
    const CScene &scene = *PlaceScene();
    if (scene.event_run == 0 || scene.event_no != kTalk) {
        return false;
    }
    for (PlayerNo talks : AllPlayers()) {
        const EventSlot &slot = SlotOf(talks);
        if (HasEvent(talks) && !(slot.menu && slot.frees) && slot.thing == scene.event_data.chara_slot) {
            return true;
        }
    }
    return false;
}

bool BeginTalk(PlayerNo player) {
    CScene &scene = *PlaceScene();
    const int event_no = scene.event_no;
    if (scene.event_run == 0 || !OwnEvents() || (event_no != kTalk && !(event_no == kSpot && StorySceneFor(event_no).asked.Saves()))) {
        return false;
    }
    const CSceneEventData asked = scene.event_data;
    if (!EventCanStart(player)) {
        scene.event_run = 0; // (a press asks nothing meanwhile)
        return false;
    }
    scene.event_run = 0;
    BeginEvent(player, event_no);
    EventSlot &slot = SlotOf(player);
    slot.thing = event_no == kTalk ? asked.chara_slot : -1; // (a save point has room for everyone)
    slot.marks = MarksNow();
    slot.asked = asked;
    ReadKeeperBanksAhead(player, scene);
    return slot.runs;
}

bool AnyTownChest() {
    return std::ranges::any_of(g_event_slots, [](const EventSlot &slot) { return slot.runs && OpensChest(slot); });
}

bool BeginBox(PlayerNo player) {
    CScene &scene = *PlaceScene();
    if (OnFloor() || !OwnEvents() || scene.event_run == 0 || scene.event_no != kTownBox) {
        return false;
    }
    const int  flag = scene.event_data.event.flag;
    const bool house = AsksHouse(scene.event_data);
    if (!house && ((flag & FUNC_EVENT_DOOR) != 0 || (flag & (FUNC_EVENT_TREASURE_BOX | FUNC_EVENT_BOOK)) == 0)) {
        return false;
    }
    const CSceneEventData asked = scene.event_data;
    const bool            chest = (asked.event.flag & FUNC_EVENT_TREASURE_BOX) != 0;
    const int             thing = chest ? asked.map_event.point_no : house ? asked.map_event.parts_no : -1;
    scene.event_run = 0; // (its player's own, or a press that asks nothing: another opens that chest)
    bool opened = false;
    for (PlayerNo has : AllPlayers()) {
        opened = opened || (has != player && HasEvent(has) && OpensChest(SlotOf(has)) && SlotOf(has).thing == thing);
    }
    if (!EventCanStart(player) || (chest && (opened || !ChestStands(thing)))) {
        return false;
    }
    BeginEvent(player, kTownBox);
    EventSlot &slot = SlotOf(player);
    slot.thing = thing;
    slot.asked = asked;
    if (house) {
        house::PartAt(thing)->GetLocalPos(slot.stone[0]);
    }
    return slot.runs;
}

bool HouseWindowOpen(PlayerNo player) {
    const EventSlot &slot = SlotOf(player);
    return slot.runs && IsHouse(slot) && slot.box.type == EDIT_EVENT_TYPE_HOUSE_DOOR && slot.box.step > EDIT_HOUSE_DOOR_STEP_OPEN_MENU;
}

bool BeginSpot(PlayerNo player) {
    CScene &scene = *PlaceScene();
    if (OnFloor() || !OwnEvents() || scene.event_run == 0 || !IsTownSpot(scene.event_no)) {
        return false;
    }
    const CSceneEventData asked = scene.event_data;
    const int             number = scene.event_no;
    const bool            pressed = SpotPressed(asked);
    bool                  taken = false;
    for (PlayerNo has : AllPlayers()) {
        taken = taken || (has != player && HasEvent(has) && SlotOf(has).event_no == number);
    }
    const bool starts = EventCanStart(player) && !(pressed && taken);
    if (!starts && !pressed) {
        return false; // (another's talk waits to load its script: the barrier holds all the same, as the town's own event)
    }
    scene.event_run = 0; // (its player's own, or a press that asks nothing)
    if (!starts) {
        return false;
    }
    BeginEvent(player, number);
    SlotOf(player).thing = -1;
    SlotOf(player).asked = asked;
    return HasEvent(player);
}

bool BeginQuestion(PlayerNo player) {
    CScene &scene = *PlaceScene();
    if (OnFloor() || !OwnEvents() || scene.event_run == 0 || scene.event_no == kTalk || scene.event_no == kTownBox || !AsksAlone(scene.event_no)) {
        return false;
    }
    const CSceneEventData asked = scene.event_data;
    if (!EventCanStart(player)) { // (another's talk waits to load its script: walked into it is the town's own, as before)
        scene.event_run = SpotPressed(asked) ? 0 : scene.event_run;
        return false;
    }
    const int number = scene.event_no;
    scene.event_run = 0;
    BeginEvent(player, number);
    EventSlot &slot = SlotOf(player);
    slot.asks = slot.runs;
    slot.thing = -1;
    slot.asked = asked;
    slot.marks = MarksNow();
    return slot.runs;
}

bool AsksInSlot(PlayerNo player) {
    return HasEvent(player) && SlotOf(player).asks;
}

void KeepAnswer(PlayerNo player, int line) {
    SlotOf(player).yes = line;
}

bool TakeKeptAnswer(PlayerNo player, int line) {
    return std::exchange(SlotOf(player).yes, -1) == line && line >= 0; // (its cursor moved since: no answer any more)
}

bool EventHasEffect(PlayerNo player) {
    return HasEvent(player) && SlotOf(player).effect;
}

void BeginEvent(PlayerNo player, int event_no) {
    if (const std::size_t bytes = Bytes(Whole()); bytes > kWholeBytes) {
        LogLine("players: event %d of player %d does not start: a slot is %d bytes, %d too few", event_no, player.number(), static_cast<int>(bytes),
                static_cast<int>(bytes - kWholeBytes));
        return;
    }
    EventSlot &slot = SlotOf(player);
    ResetEventLoads(player);
    slot.runs = slot.starting = true;
    slot.gave = slot.kept = slot.silent = slot.asks = slot.effect = false;
    slot.yes = -1;
    slot.event_no = event_no;
    slot.thing = OnFloor() ? ThingOf(event_no) : -1; // (a town's: whoever begins it says it)
    if (OnFloor()) {
        std::ranges::copy(EdEventInfo.monster_talk, slot.talk);
        slot.asked = DngMainScene->event_data; // (as the press left it: the next player's look may write it)
        ::GeoStone.GetPosition(slot.stone[0]);
        ::GeoStone.GetRotation(slot.stone[1]);
    }
    slot.told = GetSaveData()->GetBitFlag(kStoneFlag) != 0;
    slot.before = TickRow(player).pad.eye;
    slot.loop = Now();
    slot.loop.mode = EventMode();
    Shelter();
    LogLine("players: event %d is player %d's own (%d): the place goes on", event_no, player.number(), slot.thing);
}

bool BeginEventInStep(PlayerNo player, int event_no) {
    if (Bytes(Whole()) > kWholeBytes || !MakeRoom(player)) {
        LogLine("players: player %d's own event %d does not start: no memory for it", player.number(), event_no);
        return false;
    }
    EventSlot &slot = SlotOf(player);
    ResetEventLoads(player);
    slot.runs = true;
    slot.starting = slot.gave = slot.kept = false;
    slot.event_no = event_no;
    slot.thing = -1;
    slot.told = GetSaveData()->GetBitFlag(kStoneFlag) != 0;
    slot.before = TickRow(player).pad.eye;
    g_event_in.world = Now();
    g_event_in.loop = player;
    MakeWhole(player);
    ShutWindows(kFloorWindows);
    InitEvent(DngMainScene); // (the routine's own was on the place's event)
    LogLine("players: event %d is player %d's own: the floor goes on", event_no, player.number());
    return true;
}

void EventBegunInStep(PlayerNo player, int place_camera) {
    g_event_in.world.active_camera = place_camera; // (the routine named the event's camera before it asked)
    if (DngStatus.mode != DNG_STATUS_EVENT) {
        LogLine("players: player %d's own event %d did not start", player.number(), SlotOf(player).event_no);
        SwingOver(player);
        LetThingsGo();
        Over(player);
        return;
    }
    Shelter();
}

void EventPassIn(PlayerNo player) {
    if (!HasEvent(player) || g_event_in.loop || PlaceScene() == nullptr || PlaceHoldsTalks()) { // (a returning copy's pass may come before its floor stands)
        return;
    }
    g_event_in.world = Now();
    g_event_in.loop = player;
    Put(SlotOf(player).loop);
}

void EventPassOut(PlayerNo player) {
    if (g_event_in.loop != player || !HasEvent(player)) {
        return;
    }
    WholeOut();
    SlotOf(player).loop = Now();
    Put(g_event_in.world);
    g_event_in.loop.reset();
}

bool IsSceneWindow(const ClsMes *mes) {
    CScene *const scene = PlaceScene();
    for (int window = 0; scene != nullptr && mes != nullptr && window < (OnFloor() ? kFloorWindows : kTownWindows); ++window) {
        if (scene->GetMessage(window) == mes) {
            return true;
        }
    }
    return false;
}

// Whether the event stands at a menu or at words on a window: its script goes on at its player's answer alone.
static bool WaitsForAnswer(PlayerNo player) {
    if (EventMenuNo(player) != 0) {
        return true;
    }
    WholeIn(player);
    bool words = false;
    for (int window = 0; window < (OnFloor() ? kFloorWindows : kTownWindows); ++window) {
        const ClsMes *mes = PlaceScene()->GetMessage(window);
        words = words || (mes != nullptr && mes->open != 0 && mes->mes_no != -1);
    }
    WholeOut();
    return words;
}

// Once a tick, in the player's pass: whether the event is to be called off for the silence. The mark is taken whatever the event does now, so one
// that came at a menu cuts no words after it. One that has given its item ends by itself on a floor; a town's talk waits for a press after it too.
static bool EndsForSilence(PlayerNo player) {
    EventSlot &slot = SlotOf(player);
    return std::exchange(slot.silent, false) && !slot.starting && !(OnFloor() && slot.gave) && WaitsForAnswer(player);
}
constexpr const char *kNotHeard = "it waits for them, and their copy is not heard";

// What a word on a silent player's event names it by, so one that comes late ends no other.
struct SilentNote {
    int event_no = -1, thing = -1, cuts = 0;
    friend bool operator==(const SilentNote &, const SilentNote &) = default;
};
static_assert(sizeof(SilentNote) <= PlayerAct::kNoteBytes, "a silent player's event fits its act");

static SilentNote NoteOf(PlayerNo player) {
    const EventSlot &slot = SlotOf(player);
    return SilentNote{slot.event_no, slot.thing, slot.cuts};
}

std::optional<PlayerAct> SilentEventAct(PlayerNo player) {
    if (!HasEvent(player) || (OnFloor() && SlotOf(player).gave)) {
        return std::nullopt;
    }
    PlayerAct act;
    act.kind = ActKind::kEventSilent;
    act.quantity = player.number();
    const SilentNote note = NoteOf(player);
    std::memcpy(act.note.data(), &note, sizeof note);
    return act;
}

// No mark while an event of the place's holds the talks: none is ticked to take it, and their player may be back before one is. The leader asks again.
void LetSilentGo(const PlayerAct &act) {
    if (PlaceHoldsTalks()) {
        return;
    }
    const std::optional<PlayerNo> player = PlayerNo::FromNumber(act.quantity);
    SilentNote                    note;
    std::memcpy(&note, act.note.data(), sizeof note);
    if (player && HasEvent(*player) && note == NoteOf(*player)) {
        SlotOf(*player).silent = true;
    }
}

// A town's talk, once a tick in its player's pass. start: the game's start of an event (EditStep's, moved into a function); run: the town
// loop's event branch, which ends it, or leaves it to the place.
void TickTalk(PlayerNo player, void (*start)(int), const std::function<void()> &run) {
    if (!HasEvent(player) || g_event_in.loop != player) {
        return;
    }
    if (EndsForSilence(player)) { // (its shop's page too: it closes itself, and what was bought stays bought)
        CallEventOff(player, kNotHeard);
        return;
    }
    if (IsHouse(SlotOf(player)) && !HouseStands(SlotOf(player))) {
        CallEventOff(player, "its house is not there any more");
        return;
    }
    if (SlotOf(player).menu) { // (its menu is open: the talk waits for the menu's answer)
        return;
    }
    EventSlot      &slot = SlotOf(player);
    CScene         &scene = *PlaceScene();
    const Holds     held = HoldsNow();
    const bool      saves = IsSave(slot) || slot.asks;
    const SaveMarks marks = MarksNow();
    RecordAside(); // (outside the marks put in for the script: they are no change of the save's)
    if (saves) {
        PutMarks(slot.marks);
    }
    if (slot.starting) {
        slot.starting = false;
        MakeWhole(player);
        ShutWindows(kTownWindows);
        scene.event_data = slot.asked;
        auto *const captured = scene.fade.cross_texture;
        scene.fade = CFadeInOut{}; // (the place's may be another's door's black)
        scene.fade.cross_texture = captured;
        PortTownControlMode = WalkMode();
        if (IsBox(slot)) {
            StartBox(slot);
        } else {
            start(slot.event_no);
        }
        if (PortTownControlMode == WalkMode()) {
            LogLine("players: player %d's own %s did not start", player.number(), KindOf(slot));
            if (saves) {
                PutMarks(marks);
            }
            Over(player);
            return;
        }
    } else {
        WholeIn(player);
        if (IsBox(slot)) {
            StepBox(player, slot);
        } else {
            run();
        }
    }
    if (g_event_in.whole != player) {
        return; // (it is the place's now, or its player has gone with its jump)
    }
    if (saves) {
        slot.marks = MarksNow();
        PutMarks(ModeNow() == WalkMode() ? SaveMarks{marks.no_music, slot.marks.spot, slot.marks.gate} : marks); // (over: the spot stays, as the game leaves it)
    }
    slot.effect = g_event_owners.effects != nullptr && !g_event_owners.effects->Bytes().empty();
    slot.kept = slot.kept || slot.effect || RecordChanged(); // (cut on its way to another gate, its script ends it: its player stands there, shown again)
    NoteFlags(slot);
    NoteHolds(slot, held);
    for (int window = 0; window < kTownWindows; ++window) { // (as EditStep and the end of the town's frame step the place's)
        if (ClsMes *const mes = scene.GetMessage(window); mes != nullptr) {
            mes->Step();
        }
    }
    if (mgCCamera *const camera = scene.active_camera == kEventCamera ? scene.GetCamera(kEventCamera) : nullptr; camera != nullptr) {
        camera->Step(1);
    }
    scene.fade.FadeStep();
    if (ModeNow() == WalkMode()) {
        LogLine("players: player %d's own %s is over", player.number(), KindOf(slot));
        Over(player);
        return;
    }
    if (slot.menu) {
        slot.menu_no = slot.menu_no % 99 + 1;
        LogLine("players: player %d's own talk waits for their menu (kind %d)", player.number(), static_cast<int>(MenuArg.open_type));
    }
    WholeOut();
}

void TalkAsksMenu(PlayerNo player) {
    EventSlot &slot = SlotOf(player);
    slot.menu = g_event_in.whole == player;
    slot.frees = MenuArg.open_type == MENU_OPEN_SHOP;
    slot.end_code = MENU_END_NONE;
}

// Two entries may be open at once, each on its own copy, and the game keeps one question: each event's lies in its slot till its menu opens.
bool KeepEventKeyword(const char *keyword, const char *topic, int code) {
    if (!g_event_in.whole) {
        return false;
    }
    EventSlot &slot = SlotOf(*g_event_in.whole);
    std::snprintf(slot.keyword, sizeof slot.keyword, "%s", keyword != nullptr ? keyword : "");
    std::snprintf(slot.topic, sizeof slot.topic, "%s", topic != nullptr ? topic : "");
    slot.keyword_code = code;
    return true;
}

bool TalkIsHalf(PlayerNo player) {
    const EventSlot &slot = SlotOf(player);
    // (two may save at once: neither waits; a chest gives its item and is taken in one step, so a save may be made beside its words)
    return HasEvent(player) && slot.kept && !IsSave(slot) && !slot.asks && !IsBox(slot) && !(slot.menu && slot.frees);
}

std::optional<PlayerNo> TalkHalfDone(std::optional<PlayerNo> but) {
    for (PlayerNo talks : AllPlayers()) {
        const PlayerAway &away = SessionRow(talks).away;
        if (talks != but && (TalkIsHalf(talks) || (roster::In(talks) && away.away && away.half != 0))) {
            return talks;
        }
    }
    return std::nullopt;
}

bool PlaceHoldsTalks() {
    return PortLoopNo == LOOP_EDIT && !g_event_in.loop && PortTownControlMode != EDIT_CONTROL_PLAYER;
}

bool TalkWaitsForScript(PlayerNo player) {
    EventSlot &slot = SlotOf(player);
    if (slot.waits == 0) {
        slot.waits = static_cast<int>(WorldSteps() & 0x3FFFFFFF) + 1;
    }
    bool wait = false;
    for (PlayerNo talks : AllPlayers()) {
        if (talks == player || !HasEvent(talks)) {
            continue;
        }
        const int asked = SlotOf(talks).waits;
        wait = wait || asked == 0 || asked < slot.waits || (asked == slot.waits && talks.row() < player.row()); // (the first who asked goes first)
    }
    return wait;
}

// The question of an event's name entry, into the game's own.
static void KeywordIn(EventSlot &slot) {
    SetEventKeyword(slot.keyword, slot.topic, slot.keyword_code);
}

void EventToPlace(PlayerNo player, bool keeps_fade) {
    if (g_event_in.whole != player) {
        return;
    }
    EventSlot   &slot = SlotOf(player);
    const Fields fields = Whole();
    if (MenuArg.open_type == MENU_OPEN_NAME_REGIST) {
        KeywordIn(slot);
    }
    CFadeInOut   fade; // (the place's own, aside in the slot)
    std::memcpy(static_cast<void *>(&fade), slot.whole + OffsetOf(fields, &PlaceScene()->fade), sizeof fade);
    Exchange(player, fields); // (the place's values in once more, for what they own to go where it was made)
    const unsigned char *aside = slot.whole;
    for (int i = 0; i < fields.count; ++i) {
        const Field &field = fields.list[static_cast<std::size_t>(i)];
        if (field.drop != nullptr) {
            field.drop(field.at, field.bytes);
        }
        std::memcpy(field.at, aside, field.bytes);
        aside += (field.bytes + 15) & ~std::size_t{15};
    }
    if (keeps_fade) {
        PlaceScene()->fade = fade;
    }
    DropEventProgram(g_aside_programs[player.row()]); // (the event's program runs on; the place had none)
    TextWindowsToPlace(player);
    LogLine("players: player %d's own event %d is the place's from here", player.number(), slot.event_no);
    std::memset(slot.whole, 0, kWholeBytes);
    std::ranges::fill(slot.directory, 0); // (the event's stays in: the place's now)
    DropEventReads(player); // (so does its queue of reads; the place's goes, as the game empties it for an event of its own)
    Empty(slot);
    ResetEventLoads(player);
    g_event_in.whole.reset();
    g_event_in.room.reset();
    g_event_in.loop.reset(); // (the globals hold the event's loop values: the place's now)
}

// The number noted of the event that runs is this one's in its tick alone (a "yes" in it is judged by it: leave.cpp WayOutNow), and the place's
// again after it: a locked gate's stands for the floor list there (FloorListEvent).
struct PlaceEventNumber {
    int place = EventNumberNow();
    explicit PlaceEventNumber(int own) { NoteEventNumber(own); }
    ~PlaceEventNumber() { NoteEventNumber(place); }
    PlaceEventNumber(const PlaceEventNumber &) = delete;
    PlaceEventNumber &operator=(const PlaceEventNumber &) = delete;
};

void TickEvent(PlayerNo player, int (*run)()) {
    if (!HasEvent(player) || g_event_in.loop != player) {
        return;
    }
    Shelter();
    const EventSlot &slot = SlotOf(player);
    if (const CActiveMonster *monster = slot.event_no == DNG_EVENT_MONSTER_TALK ? ActiveMonster->GetActiveMonster(slot.thing) : nullptr;
        slot.event_no == DNG_EVENT_MONSTER_TALK && (monster == nullptr || monster->state == ACTIVE_MONSTER_NONE || monster->life <= 0)) {
        CallEventOff(player, "the monster they talk to is gone");
        return;
    }
    if (CBattleCharaInfo *const info = GetBattleCharaInfo(); info != nullptr && info->GetNowHp_i() <= 0) {
        CallEventOff(player, "they have fallen");
        return;
    }
    if (EndsForSilence(player)) {
        CallEventOff(player, kNotHeard);
        return;
    }
    const PlaceEventNumber place(slot.event_no);
    if (slot.starting) {
        Start(player);
        return;
    }
    if (slot.loop.mode != DNG_STATUS_EVENT) {
        return; // (its menu is open: the event waits for the menu's answer)
    }
    WholeIn(player);
    if (!RoundWaits(player)) {
        const ShooterBodyIn in(player);
        run();
    }
    SphedaTicked(player);
    if (TryEnds(player)) {
        CallEventOff(player, "their try is over: the rest of it is everyone's");
        return;
    }
    RoundAsks(player);
    if (DngStatus.mode == DNG_STATUS_EVENT_MENU) {
        SlotOf(player).menu_no = SlotOf(player).menu_no % 99 + 1;
        LogLine("players: player %d's own event %d waits for their menu (kind %d)", player.number(), SlotOf(player).event_no, static_cast<int>(MenuArg.open_type));
    }
    if (DngStatus.mode == DNG_STATUS_FIELD) {
        LogLine("players: player %d's own event %d is over", player.number(), SlotOf(player).event_no);
        SwingOver(player);
        Over(player);
        return;
    }
    WholeOut();
}

int EventMenuNo(PlayerNo player) {
    const EventSlot &slot = SlotOf(player);
    if (!slot.runs || !OnFloor()) {
        return slot.runs && slot.menu ? slot.menu_no : 0;
    }
    return (g_event_in.loop == player ? ModeNow() : slot.loop.mode) == DNG_STATUS_EVENT_MENU ? slot.menu_no : 0;
}

void PutSaveMarks(PlayerNo player) {
    if (HasEvent(player) && !OnFloor() && IsSave(SlotOf(player))) {
        PutMarks(SlotOf(player).marks);
    }
}

void PutEventMenu(PlayerNo player) {
    if (EventMenuNo(player) == 0 || g_event_in.whole) {
        return;
    }
    WholeIn(player);
    const auto kind = MenuArg.open_type;
    const auto asked = std::to_array(MenuArg.param);
    WholeOut();
    MenuArg.open_type = kind;
    std::ranges::copy(asked, MenuArg.param);
    if (kind == MENU_OPEN_NAME_REGIST) {
        KeywordIn(SlotOf(player));
    }
}

void AnswerEventMenu(PlayerNo player, int menu_no, int item_no) {
    if (EventMenuNo(player) != menu_no || menu_no == 0) {
        LogLine("players: player %d's menu %d is answered, its event waits for none such: nothing", player.number(), menu_no);
        return;
    }
    if (OnFloor()) {
        (g_event_in.loop == player ? DngStatus.mode : SlotOf(player).loop.mode) = DNG_STATUS_EVENT;
    }
    SlotOf(player).menu = false;
    const bool out = g_event_in.whole != player;
    if (out) {
        WholeIn(player); // (what the script asked for is in its slot, the same on every copy)
    }
    const bool use = MenuArg.open_type == MENU_OPEN_USE_ITEM || MenuArg.open_type == MENU_OPEN_USE_ITEM_B;
    if (const Spent spent = use ? SpendAsked(item_no) : Spent::kNotAsked; spent == Spent::kSpent) {
        LockPaid(SlotOf(player));
        SlotOf(player).kept = true;
    } else if (spent == Spent::kNone) {
        LogLine("players: player %d's item %d is not there any more: nothing picked", player.number(), item_no);
        item_no = -1;
    }
    if (IsHouse(SlotOf(player))) {
        SlotOf(player).end_code = std::max(item_no, 0); // (view menu.cpp EventMenuAnswers: its window's end in the item's place)
    }
    std::ranges::fill(MenuArg.result, 0);
    MenuArg.result[0] = item_no; // (as the menu's close leaves it: the script may read it, _GET_MENU_PARAM)
    if (use) {
        AnswerEventItem(item_no);
    }
    if (out) {
        WholeOut();
    }
    LogLine("players: player %d's own event goes on: its menu is closed (item %d)", player.number(), item_no);
}

void CallEventOff(PlayerNo player, const char *why) {
    if (!HasEvent(player) || PlaceScene() == nullptr) {
        return;
    }
    const bool pass = PassingPlayer() != player && BeginOwnPass(player);
    LogLine("players: player %d's own event %d is called off: %s", player.number(), SlotOf(player).event_no, why);
    ++SlotOf(player).cuts;
    GuideNotRead(SlotOf(player).event_no);
    if (SlotOf(player).starting) { // (nothing of it has run)
        Over(player);
        if (pass) {
            EndOwnPass();
        }
        return;
    }
    if (g_event_in.whole != player) {
        WholeIn(player);
    }
    if (OnFloor()) { // (a chest's key marks it kept too: the chest is put back, its lock paid)
        if ((SlotOf(player).event_no == kKeyDoor || IsGate(SlotOf(player).event_no)) && SlotOf(player).kept) {
            EndByScript(player);
        }
        PutThingBack(SlotOf(player));
        if (IsSphedaEvent(SlotOf(player).event_no)) {
            SphedaCut(player);
        }
    } else if (IsBox(SlotOf(player))) {
        PutBoxBack(player, SlotOf(player));
    } else {
        if (SlotOf(player).kept) {
            EndByScript(player);
        }
        PutTalkBack(player);
    }
    SwingOver(player);
    EventScript.end = 1;
    EdEventInfo.request = EVENT_REQUEST_NONE;
    EdEventInfo.command_mode = EVENT_COMMAND_RUN;
    EdEventFinish();
    EdEventEnd();
    LetThingsGo();
    CScene &scene = *PlaceScene();
    if (CCharacter2 *body = scene.GetCharacter(scene.player_chara); body != nullptr) {
        body->DeleteExtMotion();
        body->Show(1);
        scene.SetActive(SCENE_DATA_CHARA, scene.player_chara); // (the found item's scene has another stand in for it)
    }
    if (OnFloor()) { // (a script may have hidden the weapons: shown again, or put away where the floor has them so, as the game's shot leaves them)
        CheckWeaponEnable();
    }
    Over(player);
    if (pass) {
        EndOwnPass();
    }
}

void CallEventsOff(const char *why, std::optional<PlayerNo> but) {
    for (PlayerNo player : AllPlayers()) {
        if (player != but) {
            CallEventOff(player, why);
        }
    }
}

void HalfTalksOff(const char *why, std::optional<PlayerNo> but) {
    for (PlayerNo player : AllPlayers()) {
        if (player != but && TalkIsHalf(player)) {
            CallEventOff(player, why);
        }
    }
}

// A floor's autosave is the game as that floor's load event began (memcard.cpp SaveSlotRecordFloorEntry), so what counts is whether a friend's talk
// was half done as that document was built, not as it is written.
namespace {
// SHARED, lifetime: process. The newest document built with half a talk in it (never read through: compared alone).
const SaveDocument *g_half_entry = nullptr;
} // namespace

void FloorEntryTaken(const SaveDocument *document) {
    if (state::TakingAnchor()) {
        return; // (a newcomer's document, between a floor's record and its write: the mark stays the record's)
    }
    const std::optional<PlayerNo> talks = TalkHalfDone();
    g_half_entry = talks ? document : g_half_entry == document ? nullptr : g_half_entry;
    if (talks) {
        LogLine("players: a save's image is taken while player %d's talk is half done: a floor's record so taken is not written", talks->number());
    }
}

int EventCuts(PlayerNo player) {
    return SlotOf(player).cuts;
}

bool EventViewIn(PlayerNo player) {
    if (!Stands(player) || g_event_in.loop || PlaceHoldsTalks()) { // (asked this tick: the frame is the floor's still)
        return false;
    }
    EventPassIn(player);
    WholeIn(player);
    return true;
}

void EventViewOut() {
    if (g_event_in.loop) { // (a draw writes nothing of the step's: the loop values stay as the last pass left them)
        WholeOut();
        Put(g_event_in.world);
        g_event_in.loop.reset();
    }
}

void WithEventRoom(PlayerNo player, bool made, const std::function<void()> &work) {
    if (!OnFloor() || HasEvent(player) || g_event_in.loop || g_event_in.whole) {
        return;
    }
    CScene      &scene = *DngMainScene;
    const Fields characters = Characters();
    const auto   stacks = std::to_array(scene.stack);
    const int    stack_no = scene.stack_no, villagers = scene.villager_texb, images = scene.event_texb;
    Exchange(player, characters);
    for (int i = 0; !made && i < characters.count; ++i) {
        const Field &field = characters.list[static_cast<std::size_t>(i)];
        if (field.make != nullptr) {
            field.make(field.at, field.bytes);
        }
    }
    PutRoom(player);
    g_event_in.room = player;
    work();
    g_event_in.room.reset();
    std::ranges::copy(stacks, scene.stack);
    scene.stack_no = stack_no;
    scene.villager_texb = villagers;
    scene.event_texb = images;
    Exchange(player, characters);
}

bool EventRoomAnew(PlayerNo player) {
    CScene          &scene = *DngMainScene; // (the room is in: its memory is made from the floor's own stack, which the scene has no name for now)
    mgCMemory *const in = std::exchange(scene.stack[kGameMemory], &BuffStageSubChara);
    const bool made = MakeRoom(player);
    scene.stack[kGameMemory] = in;
    return made;
}

std::vector<const mgCMemory *> EventRoomArenas(PlayerNo player) {
    const EventRoom               &room = g_event_rooms[RoomRow(player)];
    std::vector<const mgCMemory *> arenas{&room.memory};
    for (const mgCMemory &stack : room.stacks) {
        arenas.push_back(&stack);
    }
    return arenas;
}

void StepUnseenEvents(std::optional<PlayerNo> seen) {
    for (PlayerNo player : AllPlayers()) {
        if (player != seen && EventViewIn(player)) {
            if (mgCCamera *camera = PlaceScene()->GetCamera(PlaceScene()->active_camera); camera != nullptr) {
                camera->Step(1);
            }
            for (int window = 0; window < Windows(); ++window) { // (DngHudDraw steps the two that are in as it draws)
                PlaceScene()->GetMessage(window)->Step();
            }
            EventViewOut();
        }
    }
}

void EventBarsStep(const std::function<void()> &once) {
    for (PlayerNo player : AllPlayers()) {
        if (HasEvent(player) && !g_event_in.loop) {
            EventPassIn(player);
            once();
            EventPassOut(player);
        }
    }
}

void WithEventCharacters(const std::function<void()> &once) {
    once(); // (the place's, or those of the slot this copy's draw has in)
    WithBallsAside(once);
    if (!AnyEvent()) {
        return;
    }
    const Fields characters = Characters();
    const auto   room = g_event_in.room;
    for (PlayerNo player : AllPlayers()) {
        if (Stands(player) && g_event_in.whole != player) {
            Exchange(player, characters);
            g_event_in.room = player;
            once();
            Exchange(player, characters);
        }
    }
    g_event_in.room = room;
}

void DrawUnseenEventEffects() {
    if (g_event_owners.effects == nullptr || !AnyEvent()) {
        return;
    }
    const std::size_t at = OffsetOf(Whole(), g_event_owners.effects);
    const auto        room = g_event_in.room;
    for (PlayerNo player : AllPlayers()) {
        if (!Stands(player) || g_event_in.whole == player) {
            continue;
        }
        dc2::memory::ArenaBuffer effects;
        std::memcpy(static_cast<void *>(&effects), SlotOf(player).whole + at, sizeof effects);
        if (const std::span<u8> bytes = effects.Bytes(); bytes.size() == sizeof(CEffectScriptMan)) {
            g_event_in.room = player;
            std::launder(reinterpret_cast<CEffectScriptMan *>(bytes.data()))->Draw();
        }
    }
    g_event_in.room = room;
}

namespace {

// A model's pictures: how many lie in that row's blocks, and how many somewhere no own event of that row put them.
void CountPictures(const mgCFrame *frame, int row, EventSeen &seen) {
    for (; frame != nullptr; frame = frame->brother) {
        for (int i = 0; frame->visual != nullptr && i < frame->visual->GetMaterialNum(); ++i) {
            const mgMaterial *const material = frame->visual->GetMaterial(i);
            if (material == nullptr || material->texture == nullptr) {
                continue;
            }
            const int whose = rooms::RowOfBlock(g_event_blocks, material->texture->block);
            seen.own += whose == row ? 1 : 0;
            seen.elsewhere += material->texture->block < 0 || (whose >= 0 && whose != row) ? 1 : 0;
        }
        CountPictures(frame->child, row, seen);
    }
}

long long QuadwordsFrom(const mgCMemory &floor, const mgCMemory &memory) {
    return memory.stack == nullptr || floor.stack == nullptr ? -1 : static_cast<long long>(memory.stack - floor.stack);
}

} // namespace

std::vector<TextWindowNow> TextWindowsOf(PlayerNo player) {
    if (OnFloor() || !Stands(player) || g_event_in.loop || g_event_in.whole) {
        return {};
    }
    WholeIn(player);
    std::vector<TextWindowNow> now = TextWindowsNow();
    WholeOut();
    return now;
}

std::optional<EventSeen> EventSeenNow(PlayerNo player) {
    if (!Stands(player) || g_event_in.loop || g_event_in.whole) {
        return std::nullopt;
    }
    const int        row = RoomRow(player);
    const mgCMemory &memory = g_event_rooms[row].memory;
    EventSeen        seen{.block = rooms::CharaBlock(g_event_blocks, row), .memory = QuadwordsFrom(BuffStageSubChara, memory), .size = memory.stack_size};
    std::array<std::array<dc2::text::MessageTable, 2>, kFloorWindows> tables; // (the place's, compared alone: another process's is no address here)
    for (int window = 0; window < kFloorWindows; ++window) {
        const ClsMes &mes = *DngMainScene->GetMessage(window);
        tables[static_cast<std::size_t>(window)] = {mes.buff, mes.buff_system};
    }
    WholeIn(player);
    for (int window = 0; window < kFloorWindows; ++window) {
        const ClsMes &mes = *DngMainScene->GetMessage(window);
        const auto   &place = tables[static_cast<std::size_t>(window)];
        seen.tables += (mes.buff == place[0] ? 0 : 1) + (mes.buff_system == place[1] ? 0 : 1);
    }
    for (int slot = kFirstCharacter; slot < kFirstCharacter + kCharacters; ++slot) {
        if (CCharacter2 *body = DngMainScene->GetCharacter(slot); body != nullptr) {
            CountPictures(body->CObjectFrame::frame, row, seen);
        }
    }
    for (int window = 0; window < kFloorWindows; ++window) {
        if (const ClsMes *mes = DngMainScene->GetMessage(window); mes != nullptr && mes->open != 0 && mes->mes_no != -1) { // (its text_ptr is a town talk's alone)
            seen.words = window * 100000 + (mes->mes_no < 0 ? 99999 : static_cast<int>(mes->mes_no));
        }
    }
    WholeOut();
    return seen;
}

EventSeen PlaceStackNow() {
    const mgCMemory *const memory = DngMainScene != nullptr && !g_event_in.room ? DngMainScene->GetStack(kGameMemory + 1) : nullptr;
    return memory != nullptr && memory->stack_size > 0 ? EventSeen{.memory = QuadwordsFrom(BuffStageSubChara, *memory), .size = memory->stack_size} : EventSeen{};
}

void EventReadQueue(std::shared_ptr<dc2::io::FileReadState> *slots, int count) {
    if (!g_event_in.whole) { // (the game hands in the same slots each time)
        reads::HandedIn(slots, count);
    }
}

void WithEventReads(PlayerNo player, const std::function<void()> &look) {
    const bool in = g_event_in.whole == player; // (its queue is in the slots already)
    if (!in) {
        ExchangeReads(player);
    }
    look();
    if (!in) {
        ExchangeReads(player);
    }
}

// What an event still waited to read goes with it.
void DropEventReads(PlayerNo player) {
    std::ranges::fill(g_event_reads[player.row()], nullptr);
}

void EventAreaStarts() {
    g_event_blocks = 0;
    g_change_blocks = 0;
}

int ChangeBlocks() {
    return g_change_blocks > 0 && g_change_blocks + kMenuBlocks <= mgTexManager.block_max ? g_change_blocks : 0; // (a table made since has none)
}

void ResetEventSlot(PlayerNo player) {
    DropEventProgram(g_aside_programs[player.row()]);
    EventSlot &slot = SlotOf(player);
    Empty(slot);
    slot.menu_no = slot.cuts = 0;
    std::ranges::fill(slot.directory, 0);
    DropEventReads(player);
    std::memset(slot.whole, 0, kWholeBytes);
}

void ResetEventRoom(PlayerNo player) {
    EventRoom &room = g_event_rooms[player.row()];
    for (mgCMemory &stack : room.stacks) {
        stack.stSetBuffer(nullptr, 0); // (as ClearStack leaves the stacks after its own)
    }
    room.memory.stSetBuffer(nullptr, 0);
}

void ResetEventIn() {
    g_event_in = EventSlotIn{};
}

void EventSlotStart() {
    state::AddPlayerPart("own event", EventPart);
}

} // namespace coop

int CoopSeamEventKeyword(const char *keyword, const char *topic, int code) {
    return coop::KeepEventKeyword(keyword, topic, code) ? 1 : 0;
}

void CoopSeamEventCharaStep(void (*step)(float, float *, int), float power, float *wind, int first) {
    coop::WithEventCharacters([&] { step(power, wind, first); });
}

void CoopSeamEventCharaShadow(void (*draw)(float (&)[4], float (&)[4], float (&)[4]), float (&dir)[4], float (&pos)[4], float (&normal)[4]) {
    coop::WithEventCharacters([&] { draw(dir, pos, normal); });
}

void CoopSeamEventCharaDraw(void (*draw)(mgCTextureManager *), mgCTextureManager *tex_man) {
    coop::WithEventCharacters([&] { draw(tex_man); });
}

void CoopSeamEventCharaEffectDraw(void (*draw)()) {
    coop::WithEventCharacters([&] { draw(); });
    coop::DrawUnseenEventEffects(); // (the one whose event is on the screen has its effects drawn by the game: EdEventDraw)
}

// EditDrawCore (editloop.cpp), after the draw of the event whose slot this copy's view has in, or the place's: the light round a friend who goes to another
// gate of the same place is in the world for everyone.
void CoopSeamTownEventEffects() {
    coop::DrawUnseenEventEffects();
}

// EdEventLoopInit (event_func.cpp), first, as a place's loop starts: where that file keeps a running event's effect scripts, their heap and its
// sword trail. They go into the slots with the rest.
void CoopSeamEventOwners(dc2::memory::ArenaBuffer *effects, mgCMemory **heap, dc2::memory::ArenaBuffer *sword) {
    coop::g_event_owners = {.effects = effects, .sword = sword, .heap = heap};
}

// memoryInit (dng_main.cpp), after the game gave its texture table its size and before it is emptied: the same table with blocks past the
// game's for the own events of the rows after the first. The game's own free ones are its monsters' effects' (monster.cpp clears them to 0xAA).
// On every floor, a session open or not: a player may open one while they stand there, and what lies behind the table must lie alike on the copy of
// who comes, which loads that floor with the session open.
void CoopSeamDngTextureTable(mgCMemory *memory) {
    coop::g_event_blocks = mgTexManager.block_max;
    coop::g_change_blocks = mgTexManager.block_max + coop::rooms::BlocksPast();
    mgTexManager.SetTableBuffer(mgTexManager.texture_max, coop::g_change_blocks + coop::kMenuBlocks, memory);
}

// EditInit (editloop.cpp), after the town's table has its size: likewise, for a hero change beside a menu alone. The game's table has no
// sixteen free blocks in a row (its last used one is 213 of 221).
void CoopSeamTownTextureTable(mgCMemory *memory) {
    coop::g_change_blocks = mgTexManager.block_max;
    mgTexManager.SetTableBuffer(mgTexManager.texture_max, coop::g_change_blocks + coop::kMenuBlocks, memory);
}

// SearchHash (mg_texture.cpp), each texture of the name asked for: 1 passes one of another player's own event by. A model and an image find theirs by
// name in any block, the oldest first, and every event names its own alike ("ev12"): the second player's chest showed the first one's pictures,
// and lost them with that one's end. A look-up in a named block is that block's.
int CoopSeamTextureElsewhere(const mgCTextureManager *manager, int block, int asked) {
    if (asked < 0 && manager == &mgTexManager && coop::MenuAsideHides(block)) {
        return 1; // (a hero change runs beside this copy's open menu, whose pages have pictures of the same names)
    }
    if (asked < 0 && manager == &mgTexManager && coop::ModelBlockHidden(block)) {
        return 1; // (the lobby loads a model beside the ones that stand there)
    }
    if (asked < 0 && manager == &mgTexManager && coop::AnotherBodysBlock(block)) {
        return 1; // (a body's pictures are its own: of two who are one hero for a moment, as they trade, too)
    }
    if (asked < 0 && manager == &mgTexManager && coop::fisher::AnothersBlock(block)) {
        return 1; // (every fishing names its pictures alike)
    }
    if (asked >= 0 || manager != &mgTexManager || !coop::SessionOpen()) {
        return 0;
    }
    const CSphida *const course = coop::CurrentPlace() == coop::Place::kDungeon ? GetSphidaPtr() : nullptr;
    const auto           in = coop::g_event_in.room;
    return coop::rooms::Elsewhere(coop::g_event_blocks, block, course != nullptr ? course->tex_bank : -1, in ? coop::RoomRow(*in) : -1,
                                  coop::HasEvent(*coop::PlayerNo::FromRow(0)))
               ? 1
               : 0;
}

// CScene::AssignStack (scene.cpp), before it hands a stack what the one before it leaves: the floor's own stack 5 begins behind the rooms of the
// players' own events. The game takes it for a floor's fishing and the item page, which here run beside an event, and for an event of everyone's.
// A session open or not: who opens the page alone may have it open still as a friend comes, and that one opens a chest.
void CoopSeamSceneStack(const CScene *scene, int index, unsigned __int128 **source, int *remaining) {
    if (index != coop::kGameMemory + 1 || scene != DngMainScene || scene->stack[coop::kGameMemory] != &BuffStageSubChara || PortLoopNo != LOOP_DUNGEON ||
        *source == nullptr || *remaining <= 0) {
        return;
    }
    const int ahead = coop::rooms::PlaceAt(*remaining);
    *source += ahead;
    *remaining -= ahead;
}

// ThinkHost (monster.cpp), a monster's turn, first: the one a player talks to stands and is only animated, as the game has it while its event
// holds the floor (DNG_PAUSE_ENEMY_STEP); the others go on.
int CoopSeamMonsterTalks(CActiveMonster *monster, int number) {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (coop::EventNumber(player) == DNG_EVENT_MONSTER_TALK && coop::EventThing(player) == number) {
            monster->Step();
            return 1;
        }
    }
    return 0;
}

// _GET_BEFORE_CAMERA_* (event_func.cpp), after the game's own read: the camera before the event's, as CoopSeamScriptCameraRead for the active
// one. In an own event: the one its player had as it began, the same on every copy.
void CoopSeamScriptCameraBefore(float *vector, int ref) {
    if (const std::optional<coop::PlayerNo> player = coop::EventScriptOf()) {
        const coop::PlayerEye &eye = coop::EventEyeBefore(*player);
        std::memcpy(vector, ref != 0 ? eye.ref : eye.pos, sizeof eye.pos);
    }
}

// IsEventRun (dng_main.cpp), the floor cleared: the monsters are counted, and the chests that hide one. A mimic whose chest is open and whose
// monster is not placed yet (51 frames, dungeon.luau spawn_monster_from_chest) is neither; the game never looks then, for that event holds
// the floor. Here the floor goes on, so it is one enemy till its event is over.
void CoopSeamMimicsComing(int *num) {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (const int chest = coop::EventNumber(player) == DNG_EVENT_TREASURE_BOX ? coop::EventThing(player) : -1; chest >= 0) {
            const CTreasureBox &box = TreasureBoxMan->box[chest];
            *num += box.state == TREASURE_BOX_STATE_NONE && (box.flags & TREASURE_BOX_FLAG_MIMIC) != 0 ? 1 : 0;
        }
    }
}

// _ADD_WHP and _ADD_HP_RATE2 (event_func.cpp), last: the script takes what forcing a chest costs. Its lock is paid with it. (A trap that goes
// off costs the same and opens nothing: with the lock paid before it there is no lock left to clear.)
void CoopSeamEventPaid() {
    if (const std::optional<coop::PlayerNo> player = coop::EventScriptOf()) {
        coop::LockPaid(coop::SlotOf(*player));
    }
}

// SaveSlotWriteAutosave (memcard.cpp), before a floor's record is written: 1, it has half of a friend's talk, so this floor's autosave is left out,
// nobody waits, and the next floor makes one.
int CoopSeamFloorEntryHalf(const SaveDocument *document) {
    return document != nullptr && document == coop::g_half_entry ? 1 : 0;
}

// AutosaveTown (mainloop.cpp), before it writes: 1, a talk here, this copy's player's or a friend's, is half done, so it is written on the first
// frame without one (view menu.cpp CoopSeamSaveYes has why). It asks nobody anything, so nobody waits.
int CoopSeamAutosaveWaits() {
    return coop::TalkHalfDone() ? 1 : 0;
}
