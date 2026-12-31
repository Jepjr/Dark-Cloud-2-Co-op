// leave.cpp: one player's way out of a place while the others play on (leave.hpp). Jep, 2026-12-16.
#include "coop/players/leave.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/town_map.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/players.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/ridepod_voice.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/start_maps.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/story_place.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/town_parts.hpp"
#include "coop/players/support.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

// The events whose question leads out of their place, by map and number (port\src\luau\map; held against every script that
// changes the place, at each new pin: debug\build\lint\scriptlint.py). Which of its answers lead out its script says (story_place.hpp
// AnswerOf): a train's two, to board it or the world map; of a jump gate's five only the one to the bridge. story: the save flag without which the same "yes" starts a story scene, which takes everyone.
struct WayOut {
    const char *map;
    int         event;
    const char *to = nullptr; // the town or house it leads to (a train: the train itself, its station picked there)
    int         story = -1;
    int         dungeon = -1; // the dungeon whose floor list the "yes" opens
    int         into = -1; // ... or the event of that dungeon's own it starts in place of its list
};
constexpr WayOut kWaysOut[] = {
    // A town's edges, and its way into its dungeon.
    {"d01e01", 500, "m01"}, {"d01e01", 530, nullptr, -1, 0}, {"d04b01", 200, "g03", -1, 3}, {"d06e01", 200, "g05"},
    {"d06e01", 210, nullptr, -1, 5}, {"g01", 201, "s02"}, {"g02", 500, "s04"}, {"g02", 501, nullptr, -1, 2},
    {"g03", 201, nullptr, -1, 3}, {"g03", 202, "s27"}, {"g03", 203, "s09"}, {"g04", 551, "s10"}, {"g04", 552, nullptr, -1, 4},
    {"g05", 200, "s34"}, {"g05", 210, "d06e01"}, {"m01", 201, "s45"}, {"m01", 290, nullptr, -1, 6}, {"m01", 510, "d01e01"},
    {"s01", 600, "d01e01", -1, 0}, {"s02", 209, "g01"}, {"s02", 210, "s05", -1, 1}, {"s04", 500, "g02"},
    {"s05", 551, nullptr, -1, 1}, {"s05", 600, "s02"}, {"s09", 201, "g03"}, {"s10", 550, "g04", 504}, {"s12", 200, "g05", 700},
    {"s27", 201, "g03"}, {"s31", 200, "s33"}, {"s33", 200, nullptr, -1, 5, 500}, {"s33", 210, "s31"}, {"s34", 200, "g05"}, {"s45", 202, "m01"}, {"s45", 203, "i03h03"},
    {"i03h03", 202, "s45"}, {"i03h04", 202, "s45"}, {"f04", 560, "s30"}, {"f04", 561, "s30"}, {"f04", 562, "s30"}, {"f04", 563, "s30"},
    {"f04", 564, "s30"}, {"f04", 565, "s30"}, {"f04", 566, "s30"}, {"f04", 567, "s30"},
    {"s30", 560, "f04"},
    // The train at a station: board it, or the world map.
    {"s02", 250}, {"s04", 250}, {"s09", 250}, {"s10", 250}, {"s11", 250},
    {"s12", 250}, {"s31", 250}, {"s34", 250}, {"i02h01", 250},
    // A dungeon's floors that are a map of their own (s06: the first dungeon's fourth floor).
    {"d01b01", 510}, {"d02b01", 402}, {"d03b01", 510}, {"d05b01", 200}, {"d07b01", 300}, {"s06", 300, nullptr, 8}, {"s06", 600},
    {"s13", 200}, {"s14", 200}, {"s15", 200}, {"s16", 200}, {"s17", 520}, {"s18", 502}, {"s18", 520}, {"s19", 200}, {"s19", 201},
    {"s20", 550}, {"s20", 551}, {"s21", 200}, {"s23", 200}, {"s50", 200}, {"s50", 210}, {"s52", 300}, {"s54", 300}, {"s56", 510}, {"s61", 300}, {"s62", 300},
    {"s63", 300}, {"s69", 300},
};
constexpr int kGateFirst = 300, kGateLast = 333; // a floor's exit gates (d0N_*.luau script[300], [320], [330])
// The first dungeon's two gates whose "yes" starts a story scene once: the floor, and the save flag it sets.
constexpr struct { int floor, flag; } kGateScenes[] = {{1, 101}, {5, 9}};

enum class LeaveKind : unsigned char { kNone, kQuestion, kMenu };
enum class Said : unsigned char { kNot, kGoes, kStays };
enum class Called : unsigned char { kNo, kThere, kAgain }; // to a place its player was called to (LeaveFor); its own place again (LeaveToLoadAgain)

// SHARED, lifetime: floor. The way out asked: by whom, how, the question's window and the line its cursor was on, the menu's result;
// and the link's answer to it on this copy (said: each copy's own, read by the one step after it on that copy alone, when the
// copies have parted).
struct Leave {
    std::optional<PlayerNo> who;
    LeaveKind               kind = LeaveKind::kNone;
    int                     window = 0;
    int                     row = 0;
    int                     result[3] = {};
    Said                    said = Said::kNot;
    bool                    story = false; // kQuestion: a story scene lies behind its "yes" (asked before anyone goes: LeaveToStory)
    WayPrice                price = WayPrice::kNone; // kMenu: what it costs, not paid yet (LeavePays)
    Called                  called = Called::kNo; // kMenu
    bool                    shuts = false; // kMenu: asked at the YES, its menu open still by the group's frames (way_ahead.hpp)
    bool                    alone = false; // (with said, of the one copy left here)
    bool                    own = false; // kQuestion: in its player's own event (event_slot.hpp BeginQuestion)
    int                     event = -1; // kQuestion: that event
};
Leave g_leave;

// CONST: the view's end of its own menu as a floor ends (SetFloorLeft), handed in at the copy's start and the same on every copy of a build.
void (*g_floor_left)() = nullptr;
// CONST: the same of a menu that fades after its YES to a way out (SetWayFades).
bool (*g_way_fades)(PlayerNo) = nullptr;
// SHARED, lifetime: floor. The number of the event that runs, as the game started it.
int g_leave_event = -1;

const char *MapName() {
    CScene *scene = PlaceScene();
    const char *name = scene != nullptr ? scene->GetMapName(scene->active_map) : nullptr;
    return name != nullptr ? name : "";
}

// The game's own lookup takes the name as char * and only reads it.
int MapNumber(const char *name) {
    return SearchMapNo(const_cast<char *>(name));
}

// A floor of a dungeon's own list, whose exits are the gates (a map of its own, as s06, has doors of the same number).
bool OnGateFloor() {
    const char *map = MapName();
    return CurrentPlace() == Place::kDungeon && map[0] == 'd' && std::strlen(map) >= 6 && map[3] == 'f';
}

bool StoryFirst(int flag) {
    return flag >= 0 && CheckBitFlagMenu(flag) == 0;
}

// Whether that answer of the running event's question leads out of the place (line, top: as its window counts them), and whether a story scene is still to come behind them
// (everyone is asked first: s9-story-apart). here: its "yes" starts a story scene of this place first (a gate's, a way's
// own: refused while players are apart, CoopSeamEventButton).
struct WayTold {
    bool out = false;
    bool story = false;
    bool here = false;
};
WayTold WayOutNow(int event, int line, int top, const way::AnswerAhead *known) {
    const char *map = MapName();
    const int   dungeon = GetSaveData()->save_dungeon.stage_id;
    if (OnGateFloor()) {
        if (event < kGateFirst || event > kGateLast || line != top) {
            return {};
        }
        for (const auto &scene : kGateScenes) {
            if (dungeon == 0 && GetSaveData()->save_dungeon.floor_id[0] == scene.floor && StoryFirst(scene.flag)) {
                return {true, false, true};
            }
        }
        return {true, AnyFloorSceneToCome(dungeon, (event - kGateFirst) / 10)};
    }
    for (const WayOut &way : kWaysOut) {
        if (way.event == event && std::strcmp(way.map, map) == 0) {
            if (known != nullptr ? !known->out : !AnswerOf(way.event, line).out) {
                return {};
            }
            const int  list = CurrentPlace() == Place::kDungeon ? dungeon : way.into < 0 ? way.dungeon : -1;
            const bool behind = (list >= 0 && AnyFloorSceneToCome(list, -1)) ||
                                (way.into >= 0 && StorySceneToCome({.kind = PlaceAhead::Kind::kFloor, .stage = way.dungeon, .from = PlaceScene()->GetMainMapNo(), .event = way.into})) ||
                                (way.to != nullptr && StorySceneToCome({.map = MapNumber(way.to), .from = PlaceScene()->GetMainMapNo()}));
            return StoryFirst(way.story) ? WayTold{true, false, true} : WayTold{true, behind};
        }
    }
    return {};
}

// The event's window whose list of answers stands open, its cursor on one; -1: none.
int QuestionWindow() {
    for (int i = 0; i < 2; ++i) {
        const ClsMes *const window = GetEventMessage(i);
        if (window != nullptr && window->open != 0 && window->window_mode != 1 && window->select >= window->select_top) {
            return i;
        }
    }
    return -1;
}

// The number of the event whose script runs: a town's own event has its player's number (a floor's is noted for its tick: event_slot.cpp PlaceEventNumber).
int EventOfScript() {
    const std::optional<PlayerNo> own = CurrentPlace() == Place::kTown ? EventScriptOf() : std::nullopt;
    return own ? EventNumber(*own) : g_leave_event;
}

// Whether that flag is the one the running way out asks before a story scene of its own.
bool AsksBeforeScene(int flag) {
    const bool gate = CurrentPlace() == Place::kDungeon && g_leave_event >= kGateFirst && g_leave_event <= kGateLast;
    const bool first = std::ranges::any_of(kGateScenes, [&](const auto &scene) { return gate && GetSaveData()->save_dungeon.stage_id == 0 && scene.flag == flag; });
    return first || std::ranges::any_of(kWaysOut, [&](const WayOut &way) {
               return way.story == flag && way.event == EventOfScript() && std::strcmp(way.map, MapName()) == 0;
           });
}

// The game's block with the player in the game's globals (as world.cpp RunAs).
template <class Fn> void RunAs(PlayerNo player, Fn &&block) {
    if (swap::Live(player)) {
        block();
        return;
    }
    swap::Enter(player, false);
    block();
    swap::Leave(player, false);
}

// A way out as an act: the three numbers of a menu's close (player_table.hpp kLeave).
PlayerAct WayAct(ActKind kind, int loop, int map, int floor) {
    return PlayerAct{kind, ActPlace{ActPlaceKind::kNone, map % 100, 0}, ActPlace{ActPlaceKind::kNone, map / 100, 0}, ActPlace{ActPlaceKind::kNone, floor + 1, 0}, loop};
}

// The town around a player as a load names it: one that is loaded by parts by that player's own part (the save's number is the leader's: town_parts.cpp
// NumbersOfLeader), in a house by the part its door stands in (the save's part before the house, mapjump.cpp:369; none was read yet: the whole town). -1: a house come into from another house (the number before it
// is that house's), so the part is not known.
constexpr int kInParts = kTownOfParts; // (title.cpp's Continue: map 10 is loaded by the part the save names)
int TownAgainFrom(int outdoors) { // (outdoors: the part one stands in there; in a house its door's is everyone's)
    const int  town = GetMainMapNo();
    const bool house = InInterior() != 0;
    if (town != kInParts) {
        return town;
    }
    const int part = house ? GetSaveData()->prev_sub_map_no : outdoors;
    return part >= kInParts && part <= kLastPart ? part : house && part >= 0 ? -1 : town;
}
int TownAgain(PlayerNo player) {
    return TownAgainFrom(OwnPart(player));
}

// Its town is loaded again: the player is to stand where it stands now, or in front of the door of the house it is in, turned from it, as the
// game's own way out puts one (mapjump.cpp ExitInterior). By the port's own way for a save made in a town (mainloop.cpp AutosaveTown), on the
// first frame it has the control outdoors. Who comes in meanwhile has it too, by the anchor or the state (s7-autosave-spot).
void KeepPlace(PlayerNo player) {
    const float  *const pos = reinterpret_cast<const float *>(swap::NamedValue(player, "OldPos"));
    const float  *const turn = reinterpret_cast<const float *>(swap::NamedValue(player, "OldRot"));
    CScene *const       scene = PlaceScene();
    CCharacter2 *const  body = BodyOf(player);
    mgCCamera *const    camera = scene != nullptr ? scene->GetCamera(scene->active_camera) : nullptr;
    AutosaveSpawn       spawn;
    spawn.counter = 1; // (none is no spawn: save_slots.cpp ValidSpawn)
    spawn.map_no = GetSaveData()->map_no;
    if (InInterior() != 0) {
        if (pos == nullptr || turn == nullptr) {
            return;
        }
        // The camera where one is that followed it to the door; its own step draws it in.
        constexpr float kBehind = 60.0f, kEye = 15.0f, kOver = 25.0f;
        std::copy_n(pos, 4, spawn.position);
        spawn.rotation[1] = mgAngleLimit(std::numbers::pi_v<float> + turn[1]);
        std::copy_n(pos, 4, spawn.camera_ref);
        spawn.camera_ref[1] += kEye;
        std::copy_n(pos, 4, spawn.camera_pos);
        spawn.camera_pos[0] -= std::sin(turn[1]) * kBehind;
        spawn.camera_pos[1] += kOver;
        spawn.camera_pos[2] -= std::cos(turn[1]) * kBehind;
    } else if (body != nullptr && camera != nullptr) {
        body->GetPosition(spawn.position);
        body->GetRotation(spawn.rotation);
        camera->GetPos(spawn.camera_pos);
        camera->GetRef(spawn.camera_ref);
    } else {
        return;
    }
    SaveSlotSetPendingSpawn(spawn);
    LogLine("players: player %d's place kept over its town's load: map=%d house=%d at %.1f %.1f %.1f\n", player.number(), spawn.map_no, InInterior() != 0 ? 1 : 0, spawn.position[0], spawn.position[1], spawn.position[2]);
}

bool Off() {
    return !InPass();
}

} // namespace

void NoteEventNumber(int event_no) {
    g_leave_event = event_no;
}

int EventNumberNow() {
    return g_leave_event;
}

// A floor's event that holds the floor list, the floor's load and its opening: an arrival's, or a gate's on a floor.
bool FloorWayEvent(int event_no) {
    constexpr int kArrival = 1010; // (go_to_dungeon's: the floor is picked already)
    constexpr int kList = DNG_EVENT_FLOOR_START; // (a dungeon come into with no event named: a town's door; after a special floor)
    return event_no == kArrival || event_no == kList || (event_no >= kGateFirst && event_no <= kGateLast);
}

bool FloorInRain(std::uint32_t place) {
    const std::optional<PlayerPlace> at = PlaceOfWord(place);
    const char *const                name = at && at->kind == Place::kDungeon ? GetMapName(at->map_no, nullptr) : nullptr;
    return name != nullptr && std::string_view(name).ends_with('r'); // (d02f01r, d03f01r to d03f03r, d04f02r)
}

bool FloorListEvent() {
    return CurrentPlace() == Place::kDungeon && FloorWayEvent(g_leave_event);
}

bool IsGate(int event_no) {
    return event_no >= kGateFirst && event_no <= kGateLast && OnGateFloor();
}

bool LockedGate(int event_no) {
    constexpr int kCanyon = 2; // (d03_1.luau use_condor_perch: it never reads its flag)
    return IsGate(event_no) && GetSaveData()->save_dungeon.stage_id != kCanyon && GetLocalFlag((event_no - kGateFirst) / 10) == 0;
}

void ResetEventNumber() {
    g_leave_event = -1;
}

void SetFloorLeft(void (*end)()) {
    g_floor_left = end;
}

void SetWayFades(bool (*fades)(PlayerNo)) {
    g_way_fades = fades;
}

// The menu way out answered with "goes", to be gone by in this loop.
static bool MenuWayGoes(bool (*rule)(const MenuShut &) = GoesNow) {
    return g_leave.kind == LeaveKind::kMenu && g_leave.said == Said::kGoes &&
           rule({.ahead = g_leave.shuts, .alone = g_leave.alone, .fades = g_leave.who && g_way_fades != nullptr && g_way_fades(*g_leave.who)});
}

bool WayGoesHeld() {
    return MenuWayGoes(GoesHeld);
}

void FloorLeft() {
    if (g_floor_left != nullptr) {
        g_floor_left();
    }
}

std::optional<PlayerNo> LeaveAsked() {
    g_leave.shuts = g_leave.shuts && g_leave.who && TickRow(*g_leave.who).held.menu; // (between two steps, on every copy of the group alike)
    const bool own = g_leave.kind == LeaveKind::kQuestion && g_leave.own && g_leave.who;
    if (g_leave.kind == LeaveKind::kQuestion && !(own ? AsksInSlot(*g_leave.who) : EventRuns())) {
        g_leave = Leave{}; // (its event ended before the answer was read: skipped, or its player gone)
    }
    if (g_leave.kind == LeaveKind::kNone || g_leave.said != Said::kNot) {
        return std::nullopt;
    }
    if (g_leave.kind == LeaveKind::kQuestion) { // (the script moved its cursor after it read the held press: no answer to this one)
        const bool          in = own && EventViewIn(*g_leave.who); // (its windows are its player's)
        const ClsMes *const window = GetEventMessage(g_leave.window);
        const bool          stands = (in || !own) && window != nullptr && window->open != 0 && window->select == g_leave.row;
        if (in) {
            EventViewOut();
        }
        if (!stands) {
            g_leave = Leave{};
            return std::nullopt;
        }
    }
    return g_leave.who;
}

bool LeavePayable() {
    bool payable = true;
    if (g_leave.who && g_leave.price != WayPrice::kNone) {
        RunAs(*g_leave.who, [&] { payable = WayPayable(*g_leave.who, g_leave.price); });
        if (!payable) {
            LogLine("players: player %d's way out is refused: it has not its price any more\n", g_leave.who->number());
        }
    }
    return payable;
}

void LeavePays(PlayerNo goer) {
    if (g_leave.who == goer && g_leave.price != WayPrice::kNone) {
        const WayPrice price = std::exchange(g_leave.price, WayPrice::kNone);
        RunAs(goer, [&] { PayWay(goer, price); });
    }
}

void LeaveEndsInDefeat() {
    if (g_leave.kind == LeaveKind::kMenu && g_leave.called == Called::kNo && g_leave.said == Said::kNot) {
        LogLine("players: player %d's way out ends: everyone is down\n", g_leave.who ? g_leave.who->number() : 0);
        g_leave = Leave{};
    }
}

void LeaveAnswered(bool goes, bool alone) {
    if (goes && g_leave.who) {
        LeavePays(*g_leave.who); // (everyone goes, nobody parts; paid already where the link parted them)
    }
    g_leave.said = goes ? Said::kGoes : Said::kStays;
    g_leave.alone = alone;
    if (g_leave.kind == LeaveKind::kMenu && !goes) {
        g_leave = Leave{}; // (nothing runs here)
    }
}

std::uint32_t FloorRecord(int stage, int floor) {
    CSaveDataDungeon     &save = GetSaveData()->save_dungeon;
    const DNG_FLOOR_SAVE *info = save.GetFloorInfoPtr(stage, floor);
    const std::ptrdiff_t  at = info != nullptr ? info - save.floor_info : -1;
    return at >= 0 && at < SAVE_DUNGEON_FLOOR_NUM ? static_cast<std::uint32_t>(at + 1) : 0;
}

std::optional<PlaceAhead> FloorOfRecord(std::uint32_t record) {
    for (int stage = 0; record != 0 && FloorRecord(stage, 0) != 0; ++stage) {
        for (int floor = 0; FloorRecord(stage, floor) != 0; ++floor) {
            if (FloorRecord(stage, floor) == record) {
                return PlaceAhead{.kind = PlaceAhead::Kind::kFloor, .stage = stage, .floor = floor};
            }
        }
    }
    return std::nullopt;
}

bool LeaveFor(PlayerNo player, const PlaceAhead &place) {
    if (g_leave.kind != LeaveKind::kNone || EventRuns()) {
        return false;
    }
    const bool floor = place.kind == PlaceAhead::Kind::kFloor;
    g_leave = Leave{player, LeaveKind::kMenu, 0, 0, {floor ? LOOP_DUNGEON : LOOP_EDIT, floor ? place.stage : place.map, floor ? place.floor : -1}, Said::kNot};
    g_leave.called = Called::kThere;
    if (floor) {
        LogLine("players: player %d's way out asked: onto dungeon %d's floor %d, where it was called\n", player.number(), place.stage, place.floor);
    } else {
        LogLine("players: player %d's way out asked: to town %d, where it was called\n", player.number(), place.map);
    }
    return true;
}

bool LeaveCalled() {
    return g_leave.kind == LeaveKind::kMenu && g_leave.called != Called::kNo;
}

std::uint32_t LeaveScene() {
    std::uint32_t name = 0x811C9DC5u;
    const auto    with = [&name](int value) { name = (name ^ static_cast<std::uint32_t>(value)) * 0x01000193u; };
    with(static_cast<int>(g_leave.kind));
    with(PlaceScene() != nullptr ? PlaceScene()->GetMainMapNo() : -1);
    if (g_leave.kind == LeaveKind::kQuestion) {
        with(g_leave.event);
        with(g_leave.row);
    } else {
        std::ranges::for_each(g_leave.result, with);
    }
    return name;
}

// The town a place in it belongs to, by its map (players HouseOfTown): a house of Palm Brinks is a map of its own, any other town's has the town's number.
static int TownOf(int map_no) {
    return GetMapType(map_no) == MAP_TYPE_INTERIOR ? kInParts : TownMap(map_no, -1, false);
}

// The first point of this place's maps the wanted one, as the player's own press there would find it: what it is, and where.
struct PointFound {
    CSceneEventData      event{};
    std::array<float, 4> at{};
};
template <class Asks, class Wanted> static std::optional<PointFound> FindPoint(const Asks &asks, const Wanted &wanted) {
    CScene *const             scene = PlaceScene();
    CMap                     *maps[8]{};
    const int                 count = scene != nullptr ? scene->GetActiveMap(maps, 8) : 0;
    std::optional<PointFound> found;
    const auto                looks = [&](CFuncPointMngr &points, CMapParts *part) {
        std::vector<std::array<float, 4>> spots; // (the game's look below walks the same points: they are read first)
        points.GetStart(FUNC_POINT_EVENT);
        while (const CFuncPoint *point = points.Get()) {
            if (asks(point->event)) {
                spots.push_back({point->position[0], point->position[1], point->position[2], 1.0f});
            }
        }
        for (std::array<float, 4> &at : spots) {
            if (part != nullptr) {
                sceVu0FMATRIX to_world;
                part->GetLWMatrix(to_world);
                sceVu0ApplyMatrix(at.data(), to_world, at.data());
            }
            for (const int check : {MAP_EVENT_CHECK_ACTION, MAP_EVENT_CHECK_TOUCH}) { // (a gate is walked into, a door pressed)
                PointFound here{.at = at};
                if (!found && scene->GetMapEvent(at.data(), check, &here.event) != 0 && wanted(here.event)) {
                    found = here;
                }
            }
        }
        return found.has_value();
    };
    for (int no = 0; no < count; ++no) {
        if (looks(maps[no]->func_point, nullptr)) {
            return found;
        }
        for (int i = 0; i < maps[no]->place_parts_max; ++i) {
            CMapParts &part = maps[no]->place_parts[i];
            if (part.name[0] != 0 && looks(part.func_point_mngr, &part)) {
                return found;
            }
        }
    }
    return std::nullopt;
}

// A house whose door is a script's (Palm Brinks'): the script jumps to it by its map's name (JumpAsked), so that is the name of the place, not the door's own (DoorName).
static std::uint32_t HouseByMap(const char *map) {
    std::uint32_t name = 0x811C9DC5u;
    for (; *map != 0; ++map) {
        name = (name ^ static_cast<unsigned char>(*map)) * 0x01000193u;
    }
    return (name | 1) & ~kWayBehind;
}

// The door that leads to that house, by either name of it, or out of this one; its event asked in the player's own pass, as by its press.
static std::optional<PointFound> FindDoor(std::uint32_t house, bool out) {
    return FindPoint([](const CFuncPoint::EventData &point) { return (point.flag & FUNC_EVENT_DOOR) != 0 && (point.flag & FUNC_EVENT_CLOSE_DOOR) == 0; },
                     [&](const CSceneEventData &event) {
                         return (event.event.flag & FUNC_EVENT_DOOR) != 0 && (std::strcmp(event.event.target, "exit") == 0) == out && (out || DoorName(event) == house || HouseByMap(event.event.target) == house);
                     });
}

static void AskEvent(PlayerNo player, int event_no, CSceneEventData *event) {
    const bool pass = BeginOwnPass(player);
    PlaceScene()->RunEvent(event_no, event);
    if (pass) {
        EndOwnPass();
    }
}

// In by the house's door of that name (DoorTo): the player is stood at it and opens it, as by its own press.
static void OpenDoor(PlayerNo player, std::uint32_t house) {
    CCharacter2 *const        body = BodyOf(player);
    std::optional<PointFound> door = body != nullptr ? FindDoor(house, false) : std::nullopt;
    if (door) {
        body->SetPosition(door->at.data());
        AskEvent(player, EDIT_LOOP_EVENT_EDIT_EVENT, &door->event);
        LogLine("players: player %d goes in by the door of house %u, where it was called\n", player.number(), static_cast<unsigned>(house));
    } else {
        LogLine("players: player %d stays outdoors: no door of house %u is loaded here\n", player.number(), static_cast<unsigned>(house));
    }
}

std::string OpenDoorOf(PlayerNo player, std::string_view house) {
    const std::optional<PointFound> door = FindPoint([](const CFuncPoint::EventData &point) { return (point.flag & FUNC_EVENT_DOOR) != 0; },
                                                     [&](const CSceneEventData &event) { return house == event.event.target; });
    if (door) {
        OpenDoor(player, DoorName(door->event));
        return {};
    }
    std::string doors = "no door here leads there, but to:";
    (void)FindPoint([](const CFuncPoint::EventData &point) { return (point.flag & FUNC_EVENT_DOOR) != 0; },
                    [&](const CSceneEventData &event) { doors += std::string(" ") + event.event.target; return false; });
    return doors;
}

bool DoorLeadsTo(PlayerNo player, PlayerNo there) {
    if (EditEvent.type != EDIT_EVENT_TYPE_DOOR || EditEvent.state != EDIT_EVENT_STATE_RUNNING || TownEventTakerNow() != player) {
        return false;
    }
    const PlayerAway                &stands = SessionRow(there).away;
    const std::optional<PlayerPlace> to = WhereIs(there), from = WhereIs(player);
    return stands.away && to && from && to->kind == Place::kTown && from->kind == Place::kTown && TownOf(to->map_no) == TownOf(from->map_no) &&
           stands.house == (InInterior() != 0 ? 0 : DoorName(EditEvent.data));
}

std::uint32_t PlaceHere(PlayerNo player) {
    if (!InPlace(player)) {
        return 0;
    }
    if (CurrentPlace() == Place::kDungeon) {
        const CSaveDataDungeon &save = GetSaveData()->save_dungeon;
        return kWayBehind | FloorRecord(save.stage_id, save.floor_id[save.stage_id]);
    }
    const std::uint32_t map = PlaceWord(WhereIs(player));
    return map != 0 ? (map ^ DoorBehind() * 0x01000193u) & ~kWayBehind : 0;
}

story_call::Start EventStart(PlayerNo setter, int event_no, int row) {
    return {story_call::Start::Kind::kEvent, {event_no, row}, PlaceHere(setter)};
}

story_call::Start LeaveStart(PlayerNo goer) {
    if (g_leave.kind == LeaveKind::kQuestion) {
        return EventStart(goer, g_leave_event, g_leave.row);
    }
    return {story_call::Start::Kind::kWay, {g_leave.result[0], g_leave.result[1], g_leave.result[2], static_cast<int>(g_leave.price)}, PlaceHere(goer)};
}

bool BeginStart(PlayerNo starter, const story_call::Start &start) {
    constexpr int kTalk = 1000; // (editloop.cpp:1529: a villager's talk, whose words are who stands before the player)
    const auto   &number = start.number;
    if (start.kind == story_call::Start::Kind::kWay) {
        return LeaveByMenu(starter, number[0], number[1], number[2], static_cast<WayPrice>(number[3]));
    }
    if (start.kind == story_call::Start::Kind::kDoor) {
        std::optional<PointFound> door = FindDoor(static_cast<std::uint32_t>(number[0]), number[1] != 0);
        if (door) {
            AskEvent(starter, EDIT_LOOP_EVENT_EDIT_EVENT, &door->event);
        }
        return door.has_value();
    }
    if (start.kind != story_call::Start::Kind::kEvent || number[0] == kTalk) {
        return false;
    }
    const auto                is = [&](const CFuncPoint::EventData &point) { return point.point_no == number[0]; };
    std::optional<PointFound> point = FindPoint(is, [&](const CSceneEventData &event) { return is(event.event); });
    AskEvent(starter, number[0], point ? &point->event : nullptr); // (one of no point is asked with none: editloop.cpp:1236)
    return true;
}

// The row of the running event's question its player answered before the others were called (BeginStart); -1: none, or it is let through.
static int RowAnswered() {
    const std::optional<PlayerNo>          taker = EventTakerNow();
    const std::optional<story_call::Start> start = taker ? story_call::BeginningOf(*taker) : std::nullopt;
    return start && start->kind == story_call::Start::Kind::kEvent && start->number[0] == g_leave_event && g_leave.kind == LeaveKind::kNone ? start->number[1] : -1;
}

void QuestionPad(int *down) {
    const int row = RowAnswered(), window = row >= 0 ? QuestionWindow() : -1;
    if (window < 0) {
        return;
    }
    const int at = GetEventMessage(window)->select;
    *down = at == row ? 0 : at < row ? PAD_DOWN | PAD_RIGHT : PAD_UP | PAD_LEFT; // (whichever way its window lists them)
}

void Follow(PlayerNo player, PlayerNo caller) {
    const PlayerAway                &there = SessionRow(caller).away;
    const std::optional<PlayerPlace> to = WhereIs(caller), from = WhereIs(player);
    if (!there.away || !to || !from || !InPlace(player) || LeaveUnderWay() || !FieldAlone() || Fishes(player) || Shoots(player) || Builds(player) || LiesDown(player)) {
        return;
    }
    if (to->kind == Place::kDungeon) {
        const PlayerAway                &own = SessionRow(player).away;
        const std::optional<PlaceAhead>  floor = own.floor == there.floor && own.build == there.build ? std::nullopt : FloorOfRecord(there.floor);
        if (floor) {
            (void)LeaveFor(player, *floor);
        }
        return;
    }
    if (from->kind == Place::kTown && PlaceWord(from) == there.map && DoorBehind() == there.house) {
        return; // (there: the two meet)
    }
    const int town = TownOf(to->map_no);
    if (from->kind == Place::kTown && InInterior() == 0 && TownOf(from->map_no) == town) {
        OpenDoor(player, there.house);
        return;
    }
    const int part = PartsWord::From(there.part).own; // (in a house the one its door stands in)
    (void)LeaveFor(player, PlaceAhead{.map = town == kInParts && IsTownPart(part) ? part : town});
}

const char *AgainWaits(PlayerNo player) {
    if (CurrentPlace() != Place::kTown) {
        return "no town";
    }
    if (g_leave.kind != LeaveKind::kNone && !AgainAsked()) {
        return "another way out";
    }
    if (!FieldAlone()) {
        return "an event, a talk or a scene";
    }
    if (Fishes(player) || Builds(player) || LiesDown(player)) {
        return "its player fishes, builds, aims or lies down";
    }
    if (GetMainMapNo() == EDIT_ANALYZE_MAP_HEIM && GetSaveData()->GetBitFlag(SAVE_FLAG_HEIM_FIRE_OUT) == 0) {
        return "a burning town, which the game burns further at each way out of it"; // (editloop.cpp:2180 BurnEditParts)
    }
    return TownAgain(player) < 0 ? "a house beyond a house, its part of the town not known" : nullptr;
}

int TownAround(PlayerNo player) {
    return TownAgain(player);
}

std::optional<WayAgain> AgainWay(PlayerNo player, int part) {
    const int own = CurrentPlace() == Place::kTown ? TownAgain(player) : -1, town = own >= kInParts && own <= kLastPart && part > 0 ? part : own;
    return town >= 0 ? std::optional(WayAgain{WayAct(ActKind::kAgain, LOOP_EDIT, town, -1), PlaceAhead{.map = town}}) : std::nullopt;
}

void LeaveToLoadAgain(PlayerNo player, int map) {
    CSaveData *const save = GetSaveData();
    if (g_leave.kind != LeaveKind::kNone || AgainWaits(player) != nullptr || CheckStartChapter8(save) != 0 ||
        StorySceneToCome({.map = GetMainMapNo(), .from = save->prev_map_no})) { // (asked here, in the step, so by every copy of the group alike)
        return;
    }
    g_leave = Leave{player, LeaveKind::kMenu, 0, 0, {LOOP_EDIT, map, -1}, Said::kNot};
    g_leave.called = Called::kAgain; // (it stands in that place: no story is asked of anybody, and nobody is asked along)
    LogLine("players: player %d's way out asked: its own town again (map %d)\n", player.number(), map);
}

bool AgainAsked() {
    return g_leave.kind == LeaveKind::kMenu && g_leave.called == Called::kAgain;
}

void AgainDropped() {
    if (AgainAsked() && g_leave.said == Said::kNot) {
        g_leave = Leave{};
    }
}

bool LeaveToStory() {
    if (g_leave.called != Called::kNo) {
        return false; // (its question was the call; a scene there waits for its hero: CoopSeamEventFlag)
    }
    if (g_leave.kind != LeaveKind::kMenu) {
        return g_leave.kind == LeaveKind::kQuestion && g_leave.story;
    }
    const auto [loop, map, floor] = g_leave.result;
    if (CurrentPlace() == Place::kDungeon || loop == LOOP_DUNGEON) {
        const int stage = CurrentPlace() == Place::kDungeon ? GetSaveData()->save_dungeon.stage_id : map;
        if (floor == 0 && CurrentPlace() == Place::kDungeon) { // (the floor map's way to town)
            const bool known = stage >= 0 && stage < static_cast<int>(std::size(kTownOf));
            return known && StorySceneToCome({.map = MapNumber(kTownOf[stage]), .from = PlaceScene()->GetMainMapNo()});
        }
        return floor > 0 ? StorySceneToCome({.kind = PlaceAhead::Kind::kFloor, .stage = stage, .floor = floor}) : floor < 0 && AnyFloorSceneToCome(stage, -1);
    }
    return loop == LOOP_EDIT && StorySceneToCome({.map = map, .from = PlaceScene()->GetMainMapNo()});
}

std::optional<Jump> JumpAsked(int request) {
    const std::optional<PlayerNo> goer = TakeJumper();
    const bool                    jumps = request == EVENT_REQUEST_MAP_JUMP || request == EVENT_REQUEST_INTERIOR || request == EVENT_REQUEST_OUTSIDE || request == EVENT_REQUEST_GOTO;
    if (!goer || !jumps || FloorListEvent()) {
        return std::nullopt;
    }
    if (request == EVENT_REQUEST_OUTSIDE) {
        return Jump{*goer, 0};
    }
    if (request != EVENT_REQUEST_INTERIOR) {
        return Jump{*goer, kWayBehind};
    }
    return Jump{*goer, HouseByMap(EdEventInfo.jump_map_name)};
}

bool JumpToStory(const Jump &jump, int request) {
    constexpr int kArrival = 100, kFloorPicked = 1010; // (editloop.cpp: a jump that names no event; go_to_dungeon with its floor)
    const int     here = PlaceScene()->GetMainMapNo();
    PlaceAhead    place{.map = here, .event = EdEventInfo.event_no > 0 ? EdEventInfo.event_no : kArrival};
    bool          any_floor = false;
    if (request == EVENT_REQUEST_OUTSIDE) {
        place.out = true;
    } else if (request != EVENT_REQUEST_GOTO) {
        place.map = MapNumber(EdEventInfo.jump_map_name);
        place.from = request == EVENT_REQUEST_MAP_JUMP ? here : -1; // (as a house's door: story_place.hpp)
    } else if (PortNextLoopNo == LOOP_EDIT) {
        place = PlaceAhead{.map = NextInitArg.map_no, .from = here, .event = NextInitArg.event_no > 0 ? NextInitArg.event_no : kArrival};
    } else {
        place = PlaceAhead{.kind = PlaceAhead::Kind::kFloor, .stage = NextInitArg.map_no, .floor = NextInitArg.floor_no, .from = here};
        if (NextInitArg.event_no != kFloorPicked) { // (the floor list, the floor picked behind it; or an event of the dungeon's own)
            any_floor = NextInitArg.event_no < 0 || NextInitArg.event_no == DNG_EVENT_FLOOR_START;
            place.event = NextInitArg.event_no;
        }
    }
    const bool pass = BeginOwnPass(jump.goer); // (what the arrival reads of "the player" is the goer's: StoryDoor)
    const bool story = any_floor ? AnyFloorSceneToCome(place.stage, -1) : StorySceneToCome(place);
    if (pass) {
        EndOwnPass();
    }
    return story;
}

int JumpStays() {
    constexpr int kBack = 30; // (the scripts' own fade in, most often)
    CScene *const scene = PlaceScene();
    EdEventFinish();
    EdEventEnd();
    EdEventInfo.event_no = -1; // (as the place's loop leaves it after a jump)
    EdEventInfo.map_draw = true;
    if (scene != nullptr) {
        if (scene->fade.alpha > 0.0f) {
            scene->fade.FadeIn(kBack);
        }
        if (const auto *const music = scene->GetActiveBgmInfo(); music != nullptr && (music->fade_speed < 0.0f || music->fade_volf < 1.0f)) {
            scene->FadeInBGM(kBack);
        }
        scene->skip_load_bgm = false; // (said for the next place's load, which is not this copy's)
        scene->skip_load_sound = false;
        scene->skip_play_bgm = false;
    }
    ShowAsBefore();
    return EVENT_REQUEST_END;
}

bool LeaveUnderWay() {
    return g_leave.kind != LeaveKind::kNone;
}

bool AtFloorList() {
    const bool menu = PortLoopNo == LOOP_DUNGEON ? DngStatus.mode == DNG_STATUS_EVENT_MENU : PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU;
    return menu && MenuCommonInfo != nullptr && MenuCommonInfo->open_type == MENU_OPEN_DNG_TREE_MAP;
}

// The menu that is the place's own now (a player's own menu is not: view), by what it was opened as; -1: none.
static int PlaceMenu() {
    const bool menu = PortLoopNo == LOOP_DUNGEON ? DngStatus.mode == DNG_STATUS_MENU || DngStatus.mode == DNG_STATUS_EVENT_MENU
                                                 : PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU;
    return menu && MenuCommonInfo != nullptr ? MenuCommonInfo->open_type : -1;
}

// What of this place bars a start now. (The floor list is the event's own wait for a choice, and the game itself saves there: its save is
// whole. Any other event or scene bars.)
static JoinWait PlaceBars() {
    if (AtFloorList() || (!EventRuns() && WorldInField())) {
        return JoinWait::kNone;
    }
    if (ShooterNow()) {
        return JoinWait::kShot;
    }
    if (const int menu = PlaceMenu(); menu >= 0) { // (before the event that opened it: what the host looks at)
        return menu == MENU_OPEN_WORLD_MOVE || menu == MENU_OPEN_WORLD_MOVE_B ? JoinWait::kWorldMap : JoinWait::kMenu;
    }
    return EventRuns() || SceneShown() ? JoinWait::kScene : JoinWait::kBetween;
}

// A floor's other ways out are its own events': the floor map's is the one the game has on every floor (kTownOf).
static TownToJoin TownWhateverRuns();
TownToJoin JoinTown() {
    if (PlaceScene() != nullptr && GetSaveData() != nullptr) {
        if (const JoinWait bars = PlaceBars(); bars != JoinWait::kNone) {
            return {.waits = bars};
        }
    }
    return TownWhateverRuns();
}

TownToJoin TownBeforeScene(bool spot, bool story) {
    constexpr int       kArrival = 100;
    const CScene *const scene = PlaceScene();
    if (PortLoopNo != LOOP_EDIT || scene == nullptr || scene->event_run == 0 || (InInterior() != 0 && !spot && !story) || GetSaveData() == nullptr) {
        return {.waits = JoinWait::kBetween};
    }
    if (!story && scene->event_no == kArrival && !StorySceneToCome({.map = GetMainMapNo(), .from = scene->old_map_no})) {
        return {.waits = JoinWait::kBetween};
    }
    TownToJoin town = TownWhateverRuns();
    if (town.map == kInParts && InInterior() != 0) { // (the save names the house as the part read there: the friend needs the part its door stands in)
        const int part = TownAgainFrom(kInParts);
        town = part >= 0 ? TownToJoin{.map = part} : TownToJoin{.waits = JoinWait::kBetween};
    }
    return town;
}

bool HoldEventAsked() {
    CScene *const scene = GetMainScene();
    if (PortLoopNo != LOOP_EDIT || PortTownControlMode != EDIT_CONTROL_EVENT || scene == nullptr || scene->event_run == 0) {
        return false;
    }
    scene->event_run = 0; // (CScene::RunEvent's mark: EditStep starts what it names)
    EdEventInfo.command_mode = EVENT_COMMAND_UNK_1;
    return true;
}

void AskHeldEvent() {
    if (CScene *const scene = GetMainScene(); scene != nullptr) {
        scene->event_run = 1;
    }
}

bool TakeHeldEvent() {
    const CScene *const scene = GetMainScene();
    if (scene == nullptr || scene->event_run == 0 || EdEventInfo.command_mode != EVENT_COMMAND_UNK_1) {
        return false;
    }
    EdEventInfo.command_mode = EVENT_COMMAND_RUN;
    SpotSceneGoes();
    return true;
}

static TownToJoin TownWhateverRuns() {
    CScene *const    scene = PlaceScene();
    CSaveData *const save = GetSaveData();
    if (scene == nullptr || save == nullptr) {
        return {.waits = JoinWait::kBetween};
    }
    if (CheckStartChapter8(save) != 0) { // (Continue goes to its story scene whatever the save's town)
        return {.waits = JoinWait::kChapter8};
    }
    const bool floor = CurrentPlace() == Place::kDungeon;
    const int  stage = save->save_dungeon.stage_id;
    const int  town = !floor ? GetMainMapNo() // (the town, in a house of its too)
                      : stage >= 0 && stage < static_cast<int>(std::size(kTownOf)) ? MapNumber(kTownOf[stage]) : -1;
    const char *const name = town >= 0 ? GetMapName(town, nullptr) : nullptr;
    if (name == nullptr) {
        return {.waits = JoinWait::kNoTown};
    }
    if (!GameStartsIn(name)) {
        return {.waits = name == kRideMap ? JoinWait::kRide : JoinWait::kScene};
    }
    // The friend starts there by the save's load. A story scene ahead in the town is no bar: the town's script plays none on a load, or it is
    // held on the friend's copy (HeldAtLoad), and it waits for everyone at the next way in. DC1 stands the friend on a black screen till the
    // others come (netplay_join.cpp:44 JoinLoadTown, DCO-208): whether a friend walks or waits is these lines and HeldAtLoad, nothing else.
    if (!ScenesAtLoad(town, save->prev_map_no)) {
        return {.waits = JoinWait::kStory};
    }
    return {.map = town == kInParts && save->sub_map_no >= kInParts && save->sub_map_no <= kLastPart ? save->sub_map_no : town};
}

bool SceneOpensArea(int loop_no) {
    constexpr int              kArrival = 100, kFloorPicked = 1010; // (as JumpToStory)
    const INIT_LOOP_ARG *const arg = GetNowInitArg();
    if (arg == nullptr || GetSaveData() == nullptr || (loop_no != LOOP_EDIT && loop_no != LOOP_DUNGEON)) {
        return false;
    }
    if (loop_no == LOOP_EDIT) {
        return StorySceneToCome({.map = arg->map_no, .from = GetSaveData()->prev_map_no, .event = arg->event_no > 0 ? arg->event_no : kArrival, .load = arg->mc_load != 0});
    }
    PlaceAhead place{.kind = PlaceAhead::Kind::kFloor, .stage = arg->map_no, .floor = arg->floor_no};
    if (arg->event_no > 0 && arg->event_no != kFloorPicked && arg->event_no != DNG_EVENT_FLOOR_START) {
        place.event = arg->event_no;
    }
    return StorySceneToCome(place);
}

// A friend's town starts on its copy by the save's load (state MakeTownAnchor) while the others are elsewhere: a story scene its script would
// play on a load all the same (Sindain's station, s02.luau:1054, asks for the load only after it) is held. Its flag reads as if it had
// played and stays unset, so everyone sees it at the next way in. A save the players load together is no such start: nobody is elsewhere.
static bool HeldAtLoad(int flag) {
    constexpr int              kArrival = 100;
    const INIT_LOOP_ARG *const arg = GetNowInitArg();
    if (PortLoopNo != LOOP_EDIT || arg == nullptr || arg->mc_load == 0 || g_leave_event != kArrival) {
        return false;
    }
    bool elsewhere = false;
    for (PlayerNo player : AllPlayers()) {
        elsewhere = elsewhere || (roster::In(player) && SessionRow(player).away.away);
    }
    if (!elsewhere) {
        return false;
    }
    const CScene *const scene = GetMainScene();
    if (scene == nullptr) {
        return false;
    }
    // (from: as the script asks it, event_func.cpp:6221. The save's own is written over by this load, mapjump.cpp:214: by it a scene that asks where
    // they came from was never found, and the friend's game played it from its start, alone)
    const auto scenes = ScenesAtLoad(arg->map_no, scene->old_map_no);
    return scenes && std::ranges::find(*scenes, flag) != scenes->end();
}

bool EventRuns() {
    return EventTakerNow().has_value() || TownEventTakerNow().has_value();
}

bool SceneShown() {
    return PortLoopNo == LOOP_DUNGEON ? DngStatus.mode == DNG_STATUS_EVENT || DngStatus.mode == DNG_STATUS_EVENT_MENU
                                      : PortLoopNo == LOOP_EDIT && PortTownControlMode == EDIT_CONTROL_EVENT;
}

static bool SharedSceneRuns() {
    const CScene *scene = GetMainScene();
    return EventRuns() || TalkSpeaks() || (scene != nullptr && scene->event_run != 0) || (PortLoopNo == LOOP_DUNGEON && DngStatus.mode != DNG_STATUS_FIELD) ||
           (PortLoopNo == LOOP_EDIT && PortTownControlMode == EDIT_CONTROL_EVENT);
}

bool SceneRuns() {
    return AnyEvent() || SharedSceneRuns();
}

bool PlaceFree() {
    return WorldInField() && !SharedSceneRuns();
}

bool OwnEventsAlone() {
    return AnyEvent() && !SharedSceneRuns();
}

bool FieldAlone() {
    return WorldInField() && !SceneRuns();
}

bool InItsEvent(PlayerNo player) {
    // (a Spheda shot and a player's own event end at once as their player goes, so nobody waits for their end: shot.hpp, event_slot.hpp)
    return EventTakerNow() == player || TownEventTakerNow() == player; // (a town's door: until TownEventIdle, the step after its END)
}

bool LeaveByMenu(PlayerNo player, int loop, int map, int floor, WayPrice price, bool shuts) {
    if (g_leave.kind != LeaveKind::kNone) { // (another's question is being answered: this one is asked again by its player)
        LogLine("players: player %d's way out is refused: player %d's is being answered\n", player.number(), g_leave.who ? g_leave.who->number() : 0);
        if (g_leave.who && *g_leave.who != player) {
            story_call::NoteWaits(*g_leave.who, player);
        }
        return false;
    }
    if (!WayPayable(player, price)) {
        LogLine("players: player %d's way out is refused: it has not its price\n", player.number());
        return false;
    }
    g_leave = Leave{player, LeaveKind::kMenu, 0, 0, {loop, map, floor}, Said::kNot};
    g_leave.price = price;
    g_leave.shuts = shuts;
    return true;
}

std::optional<PlayerAct> AlongAct() {
    if (CurrentPlace() != Place::kDungeon || !g_leave.who || g_leave.called != Called::kNo || LeaveToStory()) {
        return std::nullopt;
    }
    const auto act = [](int loop, int map, int floor) { // (as the floor map's close makes it: view menu.cpp CoopSeamMenuMove)
        return WayAct(ActKind::kLeave, loop, map, floor);
    };
    if (g_leave.kind == LeaveKind::kMenu) {
        return act(g_leave.result[0], g_leave.result[1], g_leave.result[2]);
    }
    if (g_leave.kind == LeaveKind::kQuestion && g_leave_event >= kGateFirst && g_leave_event <= kGateLast && BattleAreaScene != nullptr) {
        // The floor list as the gate's "yes" opens it, on the floor behind the gate: the script's get_dungeon_next_floor (route: the gate's
        // number) before its set_dungeon_floor (d01_1.luau:1014-1015, event_func.cpp _GET_NEXT_FLOOR), here as the leaver's copy ran it.
        const CSaveDataDungeon &save = GetSaveData()->save_dungeon;
        const int next = BattleAreaScene->floor_manager.GetDngMapNextFloorID(save.floor_id[save.stage_id], (g_leave_event - kGateFirst) / 10);
        return act(LOOP_DUNGEON, save.stage_id, std::max(next, 0));
    }
    return std::nullopt;
}

std::optional<PlayerAct> TownAct(PlayerNo player, const char **why) {
    *why = CurrentPlace() != Place::kDungeon                      ? "no floor"
           : g_leave.kind != LeaveKind::kNone                    ? "another way out"
           : !FieldAlone()                                       ? "an event, a menu or a scene"
           : Fishes(player) || Shoots(player) || LiesDown(player) ? "its player fishes, aims or lies down"
                                                                 : nullptr;
    if (*why != nullptr) {
        return std::nullopt;
    }
    if (const TownToJoin town = JoinTown(); town.map < 0) {
        *why = JoinWaitLineOf(town.waits).log;
    } else if (StorySceneToCome({.map = town.map, .from = PlaceScene()->GetMainMapNo()})) { // (this player walks in, as a friend who joins does not)
        *why = "a story scene waits in the town";
    }
    if (*why != nullptr) {
        return std::nullopt;
    }
    return WayAct(ActKind::kLeave, 0, 1, 0); // (the floor map's and the Escape Powder's own numbers: downs.cpp DownLeave)
}

void AskWaysAhead() {
    if (PlaceScene() == nullptr || EventRuns()) {
        return;
    }
    if (CurrentPlace() == Place::kDungeon) {
        AskFloorsAhead(GetSaveData()->save_dungeon.stage_id);
        return;
    }
    const char *const map = MapName();
    for (const WayOut &way : kWaysOut) {
        if (way.dungeon >= 0 && way.into < 0 && std::strcmp(way.map, map) == 0 && AskFloorsAhead(way.dungeon)) {
            return;
        }
    }
}

void ResetLeave(PlayerNo player) {
    if (g_leave.who == player) {
        g_leave = Leave{};
    }
}

} // namespace coop

using namespace coop;

// CEohMother::CheckMotionEnd (event_func.cpp), first: whether a body's motion a script waits for is over, whatever its frame.
int CoopSeamEventMotionOver() {
    return TalkEnds() || SceneHasNoHero() ? 1 : 0; // (nobody sees it, and only the world's step would move it: talk_end.ipp; a hero who is not there: scene_fails.hpp)
}

// The confirm press on an answer of a player's own question that leads nowhere: what the script does behind it is that player's alone (a "no", a jump gate's way
// to another gate), or everyone's from here (a lift, a menu, a scene, a way out kWaysOut does not name).
static void OwnAnswer(PlayerNo player, const way::AnswerAhead &answer) {
    if (!answer.given || answer.more || answer.out) {
        TalkToPlace(player);
    }
}

// _CHECK_BUTTON (event_func.cpp): the button a script asks for, 0 the cancel button, 1 the confirm button, and whether the taker's pad
// pressed it. The scripts read the cancel button first, then the other (message.luau choose_option, select_option).
void CoopSeamEventButton(int button, int *pressed) {
    if (TalkEnds()) { // (nobody's press: cancel closes a message, and is a choice's "no")
        *pressed = button == EVENT_BUTTON_CANCEL ? 1 : 0;
        return;
    }
    support::TalkPress(button, pressed);
    if (const int row = RowAnswered(); row >= 0 && button == EVENT_BUTTON_CONFIRM) { // (its words turn, and the row answered is taken: QuestionPad)
        const int window = QuestionWindow();
        *pressed = window < 0 || GetEventMessage(window)->select == row ? 1 : 0;
    }
    if (button != EVENT_BUTTON_CANCEL && button != EVENT_BUTTON_CONFIRM) {
        return;
    }
    const std::optional<PlayerNo> own = CurrentPlace() == Place::kTown ? EventScriptOf() : std::nullopt;
    if (own && !AsksInSlot(*own)) {
        return; // (a talk, a chest, a save: no way out; its jump, if it makes one, is TalkJumps')
    }
    const std::optional<PlayerNo> taker = own ? own : EventTakerNow();
    if (g_leave.kind == LeaveKind::kQuestion && g_leave.own == own.has_value() && (!own || g_leave.who == own)) {
        const bool confirm = button == EVENT_BUTTON_CONFIRM;
        if (own && confirm && g_leave.said == Said::kGoes) {
            TalkToPlace(*own); // (it goes, alone here or with everyone: its way is the place's event)
        }
        *pressed = g_leave.said == (confirm ? Said::kGoes : Said::kStays) ? 1 : 0; // (held, both 0, until the link says who goes)
        if (confirm && g_leave.said != Said::kNot) {
            g_leave = Leave{}; // (read last: the answer is given)
        }
        return;
    }
    if (own && button == EVENT_BUTTON_CANCEL && *pressed != 0) {
        KeepAnswer(*own, -1);
    } else if (own && button == EVENT_BUTTON_CONFIRM && *pressed == 0) {
        const int asks = QuestionWindow();
        *pressed = asks >= 0 && TakeKeptAnswer(*own, GetEventMessage(asks)->select) ? 1 : 0;
    }
    if (button != EVENT_BUTTON_CONFIRM || *pressed == 0 || Off()) {
        return;
    }
    const int window = taker ? QuestionWindow() : -1;
    if (window < 0) {
        return;
    }
    const int                             event = own ? EventNumber(*own) : g_leave_event;
    const int                             line = GetEventMessage(window)->select;
    const std::optional<way::AnswerAhead> answer = own ? std::optional(AnswerOf(event, line)) : std::nullopt;
    const WayTold                         out = WayOutNow(event, line, GetEventMessage(window)->select_top, answer ? &*answer : nullptr);
    if (!out.out) {
        if (own) {
            OwnAnswer(*own, *answer);
        }
        return;
    }
    if (out.here) { // (its "yes" starts a story scene here: with players apart it does not take, and they are called; DC1 W:11974)
        if (story_call::RefusedApart(*taker, -4000 - event, EventStart(*taker, event, line))) {
            LogLine("players: player %d's yes to %s's event %d does not take: its story scene waits for the players apart\n", taker->number(), MapName(), event);
            *pressed = 0;
        } else if (own) {
            TalkToPlace(*own); // (the scene is everyone's)
        }
        return;
    }
    if (g_leave.kind != LeaveKind::kNone) { // (another player's menu closed on a way out in this step: its goer parts first, then this one is
        *pressed = 0;                       // pressed again; let through, every copy left would read it and go)
        if (own && !g_leave.story) { // (its player's own question: kept till the first has gone. Behind a story scene everyone is asked, this one too)
            KeepAnswer(*own, line);
        }
        return;
    }
    g_leave = Leave{*taker, LeaveKind::kQuestion, window, line, {}, Said::kNot, out.story};
    g_leave.own = own.has_value();
    g_leave.event = event;
    LogLine("players: player %d's way out asked: %s's event %d%s\n", taker->number(), MapName(), event, out.story ? " (a story scene behind it)" : "");
    *pressed = 0;
}

// _GET_FLAG (event_func.cpp): a save flag a script asks. A floor's opening scene, or the one a gate leads to, is made for the story's
// hero: where nobody here plays that one it is held: its flag reads as if it had played, the floor opens as any and the gate leads on,
// and the flag stays unset for the next arrival (SD 144; DC1: coop_worlds.cpp:19225 CoopWorldsHoldStoryEvent); everyone here is told
// in its hero's player's row that it waits for that one (story_call NoteNeed). Where nobody in the session plays that hero
// nobody will come for it: it plays, with the game's own (players.hpp SceneHeroIn).
void CoopSeamEventFlag(int flag, int *value) {
    if (*value != 0 || !SessionOpen() || AskingAhead()) { // (no look at scene->event_run: the floor's events never set it)
        return;
    }
    if (HeldAtLoad(flag)) {
        LogLine("players: the story scene behind save flag %d is held (town %d, a friend's start by a load): it waits for everyone", flag, GetNowInitArg()->map_no);
        *value = 1;
        return;
    }
    const CSaveDataDungeon &save = GetSaveData()->save_dungeon;
    const int               floor = save.floor_id[save.stage_id];
    unsigned                persons = AsksBeforeScene(flag) ? 1u << HeroId(HeroId::Kind::Max).chr_no() : 0u;
    if (persons == 0 && CurrentPlace() == Place::kDungeon) {
        const std::vector<FloorScene> scenes = FloorScenes(save.stage_id, floor);
        const auto                    scene = std::ranges::find(scenes, flag, &FloorScene::flag);
        persons = scene != scenes.end() ? scene->persons : 0u;
    }
    if (persons != 0 && !NobodysHero(persons) && !PlaysHere(persons)) {
        LogLine("players: the story scene behind save flag %d is held (dungeon %d, floor %d): the hero it is made for is not here", flag, save.stage_id, floor);
        story_call::NoteNeed(-1 - flag, persons, std::nullopt); // (never skipped in silence: everyone here is told whose it is)
        *value = 1;
    }
}

// The end of the place's loop: the goer's copy runs the game's own lines of its menu's close, the menu's result in (recipes 1650,
// 1651: DngMenuMove, TownMenuMove).
void CoopSeamDngLeave(void (*move)()) {
    if (!MenuWayGoes() || CurrentPlace() != Place::kDungeon) {
        return;
    }
    if (g_leave.called != Called::kNo) {
        // From a floor onto another: the world map's lines of it, repeated (editloop.cpp:1385-1391, TownMenuMove: the jump with
        // its event). That routine is the town's menu close and sets the town's scene and control too; the floor's (DngMenuMove) leads to its
        // dungeon's town alone: to any town, its lines (dng_main.cpp:1080-1085) with that one.
        INIT_LOOP_ARG arg;
        const int     loop = g_leave.result[0];
        arg.map_no = g_leave.result[1];
        if (loop == LOOP_DUNGEON) {
            arg.floor_no = g_leave.result[2];
        }
        arg.event_no = loop == LOOP_DUNGEON ? 1010 : 100;
        g_leave = Leave{};
        StopRidepodVoices();
        NextLoop(loop, arg);
        DngStatus.mode = DNG_STATUS_EXIT;
        FloorLeft();
        return;
    }
    if (g_leave.result[0] == LOOP_DUNGEON && g_leave.who) { // (the floor list of who goes along: the gate's own, as its "yes" opens it)
        const PlayerNo goer = *g_leave.who;
        if (const int floor = g_leave.result[2]; floor > 0) {
            // The gate's script's lines before its list, for who passes it after its leaver (DC1 ReachNextFloor; d01_1.luau:1015-1017,
            // event_func.cpp _SET_FLOOR_INFO field 5, _DNG_SET_FLOOR_ID): the floor left marked passed, the one behind it open, and that one
            // the dungeon's floor, so the list stands on it. The leaver's copy said the same marks; they reach here later as its words.
            constexpr u16     kPassed = 2, kOpen = 1;
            CSaveDataDungeon &save = GetSaveData()->save_dungeon;
            if (DNG_FLOOR_SAVE *left = save.GetFloorInfoPtr(save.stage_id, save.floor_id[save.stage_id])) {
                left->flag |= kPassed;
            }
            if (DNG_FLOOR_SAVE *behind = save.GetFloorInfoPtr(save.stage_id, floor)) {
                behind->flag |= kOpen;
            }
            save.SetFloorID(floor);
        }
        g_leave = Leave{};
        AskFloorEvent(goer, DNG_EVENT_FLOOR_START);
        LogLine("players: player %d goes along: its floor list is asked\n", goer.number());
        return;
    }
    std::copy(g_leave.result, g_leave.result + 3, MenuArg.result);
    g_leave = Leave{};
    StopRidepodVoices(); // (the menu that leads out stopped its own player's; the floor ends for everyone here)
    move();
    FloorLeft();
}

void coop::StartsAtTownStart() {
    // The script's own place_player_at_entrance_b (palm_brinks_town.luau:123), whose ground is the town's own map's.
    AutosaveSpawn spawn;
    spawn.counter = 1; // (none is no spawn: save_slots.cpp ValidSpawn)
    spawn.map_no = kInParts;
    std::ranges::copy(std::array{200.0f, 0.0f, -20.8f, 1.0f}, spawn.position);
    spawn.rotation[1] = 1.89f;
    std::ranges::copy(std::array{225.0f, 30.0f, 160.0f, 1.0f}, spawn.camera_pos);
    std::ranges::copy(std::array{225.0f, 30.0f, 280.0f, 1.0f}, spawn.camera_ref);
    SaveSlotSetPendingSpawn(spawn);
    LogLine("players: another part of the town than the load's own: its player starts at the town's start\n");
}

void CoopSeamTownLeave(void (*move)(int &), int &finish) {
    if (!MenuWayGoes() || CurrentPlace() != Place::kTown) {
        return;
    }
    if (g_leave.called != Called::kNo && g_leave.result[0] == LOOP_EDIT) {
        // Another town, or its own again: the floor map's lines of the way to a town, repeated (dng_main.cpp:1080-1084), and this loop's end as the world
        // map's pick of a floor ends it (editloop.cpp:1384, TownMenuMove). A change of mode, not that routine's EditMapJump: the arenas of the
        // mode's own start (editloop.cpp:597-624) are begun nowhere else, and they have to count from the record too.
        INIT_LOOP_ARG arg;
        arg.map_no = g_leave.result[1];
        arg.event_no = 100;
        // (whose own part of the town has no slot there stands on nothing where it stood in it: the town's start, as a load puts one)
        if (const int own = g_leave.who ? TownAgain(*g_leave.who) : -1; g_leave.who && (own == arg.map_no || (g_leave.called == Called::kAgain && !IsTownPart(own)))) {
            KeepPlace(*g_leave.who);
        }
        g_leave = Leave{};
        StopRidepodVoices();
        NextLoop(LOOP_EDIT, arg);
        finish = 1;
        return;
    }
    std::copy(g_leave.result, g_leave.result + 3, MenuArg.result);
    g_leave = Leave{};
    move(finish);
}
