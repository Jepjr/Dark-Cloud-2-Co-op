// story_place.cpp: the game's own arrival event asked ahead of time (story_place.hpp). Jep, 2026-12-16.
// The script of the place ahead is loaded into a script instance of this file's own and its program run there. Its commands are
// this file's: a read of the save goes to the game's own command, every other does nothing (a value it would give stays unset, as
// a failed command leaves it), and a wait ends at once. What the event would do to the story is noted: a save flag changed, another
// map asked for, the motions it puts on the player; a script it goes on in is followed. The scenes of the houses mark themselves seen first thing, so the answer is there at once; an
// event still at it after kMostSteps waits with nothing noted starts no scene.
#include "coop/players/story_place.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/scene_cast.hpp"
#include "coop/players/script_host.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/way_answer.hpp"

namespace coop {
namespace {

constexpr int kArrival = 100;     // (editloop.cpp: MainScene->RunEvent(100, ...) after a door, in and out)
constexpr int kFloorArrival = 1010; // (go_to_dungeon's, each dungeon's own script: it loads the floor picked and plays its opening)
constexpr int kMostSteps = 2000; // (a long scene saves its flag at its end: s31 510, s51 510 past 300)
constexpr HeroId kPersons[] = {HeroId(HeroId::Kind::Max), HeroId(HeroId::Kind::Monica)};

// SHARED, lifetime: tick. What the event asked ahead would do, filled by its commands while it runs (Ask) and read right after: from
// the shared save alone, the same on every copy; nothing is kept between two asks.
struct Ahead : EventAsked {
    int  flag = -1;       // the save flag it would change; -1: another map
    int  hero = -1;       // the person it is asked for (USER_CHARA); -1: the one who plays
    std::string pack;     // the first pack of motions it puts on the player: its file, and the name it is loaded by
    std::string pack_name;
    bool fits = true;     // and the person's model holds them
    std::string script;   // the script it goes on in ("<map>/<file>.stb"), and the program there
    int         program = -1;
    const PlaceAhead *floor = nullptr; // the floor asked about, as if picked
    std::vector<int>  seen;            // the flags taken as set (FloorScenes: a scene seen, another may follow)
    bool last_asked = false;           // ... and the last of them was asked for
    int  town = -1;       // a floor that is a town's map: the map its script goes to (a floor 0, the town), the event that starts there,
    int  town_event = -1; // (-1: the arrival's)
    int  left = -1;       // and the map its script says it left
    bool plain = true;    // it asked nothing a Told does not hold (FloorsTold)
    int  unplain = -1;    // the first command that did
    bool gives = false;   // the player says yes to what it asks, and gives the thing its menu is opened for (SceneBehindItem)
    bool given = false;   // ... and has it
    std::optional<way::AnswerAhead> answer; // the answer its question is given (AnswerOf)
    bool only_plain = false; // it is to ask nothing else (AskFloorsAhead, outside the step: the game's other answers write memory of its own)
};
Ahead g_ahead;
// SHARED, lifetime: tick. An event is being asked ahead: what it asks the save comes through the game's own commands and their seams.
bool g_asking = false;

// SHARED, lifetime: tick. The house or town a door is asked about (StorySceneToCome): what the game says there of the map before it.
std::optional<PlaceAhead> g_door;

// Of those commands the ones a kept answer holds the values of (FloorsTold): flags, counters, how far the story is; a map's type is a
// table's; the visits of the floor asked about.
bool PlainRead(int no, dc2::script::RunArguments arguments, int count) {
    switch (no) {
        case EVENT_EXT_GET_FLAG:
        case EVENT_EXT_GET_CNT:
        case EVENT_EXT_GET_CHAPTER:
        case EVENT_EXT_GET_SAVEDATA_ETC:
        case EVENT_EXT_GET_MAP_TYPE:
            return true;
        case EVENT_EXT_GET_FLOOR_INFO: {
            constexpr int kVisits = 7; // (event_func.cpp _GET_FLOOR_INFO)
            return g_ahead.floor != nullptr && count > 2 && dc2::script::RunInteger(arguments) == g_ahead.floor->stage &&
                   dc2::script::RunInteger(arguments + 1) == g_ahead.floor->floor && dc2::script::RunInteger(arguments + 2) == kVisits;
        }
        default:
            return false;
    }
}

// The commands that only read the save, or a table of the game's, and that an event chooses its way by: the game's own answer them.
// (CHECK_INVENT_ITEM reads the inventions' file into the menu's work memory, as it does each time a script asks it.)
constexpr bool ReadsSave(int no) {
    switch (no) {
        case EVENT_EXT_GET_FLAG:
        case EVENT_EXT_GET_CNT:
        case EVENT_EXT_GET_LOCAL_FLAG:
        case EVENT_EXT_GET_LOCAL_CNT:
        case EVENT_EXT_GET_ACTIVE_CHR_NO:
        case EVENT_EXT_GET_NPC_STATUS:
        case EVENT_EXT_GET_NOW_PARTY_CHARA:
        case EVENT_EXT_GET_ITEM_NUM:
        case EVENT_EXT_GET_ITEM_HAVE_NUM:
        case EVENT_EXT_GET_CHAPTER:
        case EVENT_EXT_GET_QUEST_ETC:
        case EVENT_EXT_GET_EVENT_DATA:
        case EVENT_EXT_GET_CONTROL_CHRID:
        case EVENT_EXT_GET_NOW_MAP_NO:
        case EVENT_EXT_GET_OLD_MAP_NO:
        case EVENT_EXT_GET_OLD_INTERIOR_MAP_NO:
        case EVENT_EXT_GET_MAP_TYPE:
        case EVENT_EXT_GET_MONEY:
        case EVENT_EXT_GET_NOW_LOOP_NO:
        case EVENT_EXT_GET_ANALYZE:
        case EVENT_EXT_GET_DIORAMA_PERCENT:
        case EVENT_EXT_CHECK_ENABLE_CHARA_CHANGE:
        case EVENT_EXT_GET_INVENTION_ID:
        case EVENT_EXT_CHECK_INVENT_ITEM:
        case EVENT_EXT_CHECK_INVENT_PHOTO:
        case EVENT_EXT_CHECK_GET_ITEM_LIMIT:
        case EVENT_EXT_CHECK_ITEM_OVER:
        case EVENT_EXT_GET_FLOOR_INFO:
        case EVENT_EXT_GET_OMAKE_FLAG:
            return true;
        default:
            return false;
    }
}

// SHARED, lifetime: process. The motions each person's town model holds for scenes (its document's external ones, by file name with
// no ending), read once: the disc's, the same on every copy. One that could not be read is not kept: the next ask reads it again.
std::map<int, std::set<std::string>> g_motions_of;

const std::set<std::string> &MotionsOf(int person) {
    static const std::set<std::string> kNone;
    if (const auto known = g_motions_of.find(person); known != g_motions_of.end()) {
        return known->second;
    }
    const auto  model = MainCharaModelName(person, 1);
    std::string error = "no model named";
    const auto  document = model && !model->empty() ? model_assets::ReadGameplay(dc2::character::ModelAssetPath("chara", *model, false), error) : nullptr;
    if (!document) {
        LogLine("players: hero %d's model could not be read for its motions of scenes (%s): read again at the next ask", person, error.c_str());
        g_ahead.plain = false; // (no answer made without it is kept)
        return kNone;
    }
    std::set<std::string> &motions = g_motions_of[person];
    const auto            &resources = document->contains("resources") ? document->at("resources") : *document; // (model_assets.cpp Resources)
    for (const auto &motion : resources.value("animations", nlohmann::json::array())) {
        if (const std::string key = motion.value("external", std::string{}); !key.empty() && motion.contains("variants")) {
            motions.insert(std::string(FileStem(key)));
        }
    }
    LogLine("players: hero %d's model holds %d motions of scenes", person, static_cast<int>(motions.size()));
    return motions;
}

// A motion made for one hero: its name says so, or another's model holds it and this one's does not (one that neither names is anybody's).
bool Fits(int person, const std::string &motion) {
    if (const std::optional<HeroId> whose = NamedFor(motion)) {
        return whose->chr_no() == person;
    }
    return MotionsOf(person).contains(motion) ||
           std::ranges::none_of(kPersons, [&](HeroId hero) { return MotionsOf(hero.chr_no()).contains(motion); });
}

int Give(dc2::script::RunArguments arguments, int value) {
    RS_STACKDATA &held = dc2::script::RunOutput(arguments);
    held.type = RS_INT;
    held.val.i = value;
    return 1;
}

bool Seen(int flag) {
    return std::ranges::find(g_ahead.seen, flag) != g_ahead.seen.end();
}

// ... of its question: what the script is told of it, and what only reads and a question's event asks before it (the contest that is on, a fight's bit).
std::optional<int> AnswerPicked(int no, dc2::script::RunArguments arguments, int count) {
    switch (no) {
        case way::kPads:
            return count == 1 ? g_ahead.answer->Says(no, 0, 0) : std::nullopt;
        case way::kCursor:
        case way::kWindowState:
        case way::kSetTop:
        case way::kGetTop:
        case way::kButton:
            return count == 2 ? g_ahead.answer->Says(no, dc2::script::RunInteger(arguments), no == way::kCursor || no == way::kSetTop ? dc2::script::RunInteger(arguments + 1) : 0) : std::nullopt;
        case way::kMenu:
            return g_ahead.answer->Says(no, dc2::script::RunInteger(arguments), 0);
        case way::kScript:
            return g_ahead.answer->Says(no, 0, count > 1 ? dc2::script::RunInteger(arguments + 1) : 0);
        case way::kCount:
            return g_ahead.answer->Says(no, dc2::script::RunInteger(arguments), 0);
        default:
            return g_ahead.answer->Says(no, 0, 0);
    }
}

bool AskedBeforeAnswer(int no, dc2::script::RunArguments arguments, int count) {
    return no == EVENT_EXT_GET_BIT_CTRL || (no == EVENT_EXT_GET_MENU_ETC && count > 0 && dc2::script::RunInteger(arguments) == EVENT_GET_MENU_SQUARE_EVENT);
}

int Answer(int no, dc2::script::RunArguments arguments, int count) {
    if (g_ahead.answer) {
        if (const std::optional<int> value = AnswerPicked(no, arguments, count)) {
            return Give(no == way::kPads ? arguments : arguments + 1, *value);
        }
        if (AskedBeforeAnswer(no, arguments, count)) {
            return EventScript.ext_func_table != nullptr ? dc2::script::InvokeRunFunction(EventScript.ext_func_table[no], arguments, count, no) : 1;
        }
    }
    // (A floor asked for nobody's hero is asked for Max, whoever takes the gate: one answer for every player. Its opening asks who is played
    // to choose that one's motions, and what spot was touched for a part of a floor not loaded here: that one is not answered.)
    if (no == EVENT_EXT_GET_ACTIVE_CHR_NO && count == 1 && (g_ahead.hero >= 0 || g_ahead.floor != nullptr)) {
        return Give(arguments, g_ahead.hero >= 0 ? g_ahead.hero : HeroId(HeroId::Kind::Max).chr_no());
    }
    if (no == EVENT_EXT_GET_EVENT_DATA && g_ahead.floor != nullptr) {
        return 1;
    }
    if (g_ahead.floor != nullptr && count == 1 && (no == EVENT_EXT_DNG_GET_FLOOR_ID || no == EVENT_EXT_DNG_GET_STAGE_ID)) {
        return Give(arguments, no == EVENT_EXT_DNG_GET_FLOOR_ID ? g_ahead.floor->floor : g_ahead.floor->stage);
    }
    if (no == EVENT_EXT_CHECK_MC_LOAD && g_door && g_door->load) { // (the game's own command clears it as it is asked: never run ahead)
        return Give(arguments, 1);
    }
    if (no == EVENT_EXT_GET_FLAG && count == 2 && Seen(dc2::script::RunInteger(arguments))) {
        g_ahead.last_asked = g_ahead.last_asked || dc2::script::RunInteger(arguments) == g_ahead.seen.back();
        return Give(arguments + 1, 1);
    }
    if (g_door && count == 1 && (no == EVENT_EXT_GET_OLD_MAP_NO || no == EVENT_EXT_GET_OLD_INTERIOR_MAP_NO)) {
        RS_STACKDATA &before = dc2::script::RunOutput(arguments); // (mapjump.cpp GotoInterior, EditExitInterior: no map before a house, nor
        before.type = RS_INT;                                     // before the town again; there the house before it is the town's own number)
        before.val.i = no == EVENT_EXT_GET_OLD_INTERIOR_MAP_NO && g_door->out ? g_door->map : no == EVENT_EXT_GET_OLD_MAP_NO ? g_door->from : -1;
        return 1;
    }
    if (ReadsSave(no) || (no == EVENT_EXT_GET_SAVEDATA_ETC && count > 0 && dc2::script::RunInteger(arguments) == EVENT_GET_SAVEDATA_GAME_PROGRESS)) {
        if (g_ahead.plain && !PlainRead(no, arguments, count)) {
            g_ahead.plain = false;
            g_ahead.unplain = no;
        }
        if (g_ahead.only_plain && !g_ahead.plain) {
            return 1;
        }
        return EventScript.ext_func_table != nullptr ? dc2::script::InvokeRunFunction(EventScript.ext_func_table[no], arguments, count, no) : 1;
    }
    if (no == EVENT_EXT_JOIN_PARTY_MEMBER && count == 2) { // (with a place for the answer it asks whether the story's party holds that person:
        const int person = dc2::script::RunInteger(arguments++); // the time gates' scenes choose by it; else it changes the party: nothing here)
        if (arguments.At().type == RS_PTR) {
            g_ahead.unplain = g_ahead.plain ? no : g_ahead.unplain;
            g_ahead.plain = false;
            return Give(arguments, (GetSaveData()->user_data.GetNowPartyMember() >> person) & 1);
        }
        return 1;
    }
    if (g_ahead.gives && no == EVENT_EXT_GET_MES_STATUS && count == 2) {
        constexpr int kAllSaid = 3; // (message.luau step: a press answers it)
        return Give(arguments + 1, kAllSaid);
    }
    if (g_ahead.gives && no == EVENT_EXT_CHECK_BUTTON && count == 2) {
        return Give(arguments + 1, 1);
    }
    if (g_ahead.gives && no == EVENT_EXT_GOTO_USE_ITEM && count >= 2) { // (its first value is where the menu writes the thing: event_func.cpp)
        const int item = dc2::script::RunInteger(arguments + 1);
        g_ahead.given = GetUserItemHaveNum(item) > 0;
        return g_ahead.given ? Give(arguments, item) : 1;
    }
    if (no == EVENT_EXT_SET_FLAG && count >= 2) {
        const int flag = dc2::script::RunInteger(arguments++);
        if (!g_ahead.story && !Seen(flag) && (GetSaveData()->GetBitFlag(flag) != 0) != (dc2::script::RunInteger(arguments) != 0)) {
            g_ahead.story = true;
            g_ahead.flag = flag;
        }
    } else if (no == EVENT_EXT_MES_MAKE) {
        g_ahead.speaks = true;
    } else if (no == EVENT_EXT_MAP_JUMP) {
        g_ahead.jumps = true;
    } else if (no == EVENT_EXT_CMRS_SET_POS || no == EVENT_EXT_CTRLC_ROT_BACK) { // (a shot of a scene's; a turn of the players' own camera to a place)
        g_ahead.shots = true;
    } else if (no == EVENT_EXT_GOTO_MENU && count >= 1) {
        g_ahead.menu = dc2::script::RunInteger(arguments);
    } else if (no == EVENT_EXT_GOTO_EDIT && count >= 1 && g_ahead.town < 0) {
        g_ahead.town = dc2::script::RunInteger(arguments++);
        g_ahead.town_event = count > 1 ? dc2::script::RunInteger(arguments) : -1;
    } else if (no == EVENT_EXT_SET_NOW_MAP_NO && count >= 1) {
        g_ahead.left = dc2::script::RunInteger(arguments);
    } else if (no == EVENT_EXT_LOAD_SCRIPT && count >= 2) {
        g_ahead.script = dc2::script::RunText(arguments++);
        g_ahead.program = dc2::script::RunInteger(arguments);
    } else if (no == EVENT_EXT_LOAD_MOTION && count == 4) {
        const std::string motion(FileStem(dc2::script::RunText(arguments + 1)));
        if (dc2::script::RunInteger(arguments + 3) == 0) { // (scene slot 0: the player)
            if (!std::exchange(g_ahead.motions, true)) {
                g_ahead.pack = dc2::script::RunText(arguments + 1);
                g_ahead.pack_name = dc2::script::RunText(arguments + 2);
            }
            g_ahead.fits = g_ahead.fits && (g_ahead.hero < 0 || Fits(g_ahead.hero, motion));
        }
    } else if (no == EVENT_EXT_GET_PADDOWN && count == 1) { // (a wait for a press: pressed)
        Give(arguments, -1);
    }
    return 1;
}

// One program of a module, until it is over, has nothing left to say (done), or only waits.
void RunAhead(const std::string &module, int event_no, const std::function<bool()> &done) {
    script_host::Run<&Answer>(module, event_no, kMostSteps, false, done, [event_no](const CRunScript &script) { return AnswersAhead(script, event_no); });
}

// The script module a map runs (mapjump.cpp LoadMapScript: the villagers' houses share Georama's, the copy's language first).
std::optional<std::string> ModuleOf(int map) {
    const char *const name = GetMapName(map, nullptr);
    if (name == nullptr) {
        return std::nullopt;
    }
    const std::string path = dc2::world::MapPath(GetMapType(map) == MAP_TYPE_GEORAMA_INTERIOR ? "g00" : name);
    std::optional<std::string> own = luau_runtime::ModuleForScript(path + "_" + std::to_string(LanguageCode) + ".stb");
    return own ? own : luau_runtime::ModuleForScript(path + ".stb");
}

// A script file in the copy's language, or the plain one.
std::optional<std::string> ModuleAt(const std::string &path) {
    std::optional<std::string> own = luau_runtime::ModuleForScript(path + "_" + std::to_string(LanguageCode) + ".stb");
    return own ? own : luau_runtime::ModuleForScript(path + "_1.stb");
}

// The module of a script an event goes on in, as the event loop finds it (event.cpp EVENT_REQUEST_LOAD_SCRIPT).
std::optional<std::string> ModuleOfScript(const std::string &script) {
    const std::size_t at = script.find('/');
    if (at == std::string::npos) {
        return std::nullopt;
    }
    const std::string path = dc2::world::MapPath(script.substr(0, at));
    std::string       file = script.substr(at + 1, script.find(".stb") - at - 1); // ("s06.stb" is asked for as "s06_1.stb": event_func.cpp _LOAD_SCRIPT)
    if (file.ends_with("_1")) {
        file.resize(file.size() - 2);
    }
    return ModuleAt(path.substr(0, path.find_last_of('/') + 1) + file);
}

// The event asked ahead for that person, through the scripts it goes on in.
void Ask(std::optional<std::string> module, int event_no, int hero, const std::function<bool()> &done, const PlaceAhead *floor = nullptr,
         const std::vector<int> &seen = {}, std::optional<way::AnswerAhead> answer = {}, bool gives = false) {
    constexpr int kMostScripts = 4;
    const bool only_plain = g_ahead.only_plain;
    g_ahead = Ahead{};
    g_ahead.hero = hero;
    g_ahead.floor = floor;
    g_ahead.seen = seen;
    g_ahead.gives = gives;
    g_ahead.answer = answer;
    g_ahead.only_plain = only_plain;
    g_asking = true;
    for (int scripts = 0; module && event_no >= 0 && scripts < kMostScripts && !done(); ++scripts) {
        g_ahead.script.clear();
        RunAhead(*module, event_no, done);
        module = g_ahead.script.empty() ? std::nullopt : ModuleOfScript(g_ahead.script);
        event_no = g_ahead.program;
    }
    g_asking = false;
}

void AskFloor(const PlaceAhead &place, int hero, const std::function<bool()> &done, const std::vector<int> &seen = {}) {
    Ask(ModuleAt(dc2::world::MapPath("d0" + std::to_string(place.stage + 1))), place.event == kArrival ? kFloorArrival : place.event, hero, done, &place, seen);
}

// What each floor's opening was asked to be, kept while the save stays as it was when it was asked: a cache, nothing of the step hangs on whether an answer is in it, so it is neither summed nor carried, and a copy that has it and one that asks
// anew say the same. One that asked the save anything else (PlainRead) is not kept. The floors' scripts ask flags and the floor's visits;
// the towns a floor leads to, counters too.
struct Told {
    bool                                   asked = false; // `story` and `flag`
    bool                                   plain = false; // ... and they may be told again
    bool                                   story = false;
    int                                    flag = -1;
    int                                    visits = 0;
    std::optional<std::vector<FloorScene>> scenes;
};
struct FloorsTold {
    std::array<std::uint32_t, SAVE_BIT_FLAG_MAX / 32> flags{};
    std::array<std::int16_t, SAVE_SHORT_FLAG_MAX>     counters{};
    int                                               progress = -1;
    std::map<std::array<int, 3>, Told>                floors; // by dungeon, floor and the map left for it
};
FloorsTold g_floors_told; // SHARED, lifetime: process (a cache: above)

int VisitsOf(int stage, int floor) {
    const DNG_FLOOR_SAVE *const info = GetSaveData()->save_dungeon.GetFloorInfoPtr(stage, floor);
    return info != nullptr ? info->visit_count : 0;
}

Told &ToldOf(int stage, int floor, int from) {
    const CSaveData &save = *GetSaveData();
    if (!std::ranges::equal(g_floors_told.flags, save.bit_flag) || !std::ranges::equal(g_floors_told.counters, save.short_flag) ||
        g_floors_told.progress != save.game_progress) {
        g_floors_told.floors.clear();
        std::ranges::copy(save.bit_flag, g_floors_told.flags.begin());
        std::ranges::copy(save.short_flag, g_floors_told.counters.begin());
        g_floors_told.progress = save.game_progress;
    }
    return g_floors_told.floors[{stage, floor, from}];
}

bool ToCome(const PlaceAhead &place);

// The map a floor is left for a town from, as the town's arrival hears it: the place's own (its script may say another: Ahead::left).
int MapLeft() {
    CScene *const scene = PlaceScene();
    return scene != nullptr ? scene->GetMainMapNo() : -1;
}

// A floor's answer, the kept one where there is one.
const Told &AskedFloor(int stage, int floor, int from) {
    Told     &told = ToldOf(stage, floor, from);
    const int visits = VisitsOf(stage, floor);
    if (!told.asked || !told.plain || told.visits != visits) {
        told.story = ToCome({.kind = PlaceAhead::Kind::kFloor, .stage = stage, .floor = floor, .from = from});
        told.flag = g_ahead.flag;
        told.plain = g_ahead.plain;
        told.visits = visits;
        if (!told.plain && !std::exchange(told.asked, true)) {
            LogLine("players: floor %d of dungeon %d is asked anew each time: its arrival asks more than the save's flags (command %d)", floor, stage, g_ahead.unplain);
        }
        told.asked = true;
    }
    return told;
}

bool TownSceneAsked() {
    return g_ahead.ToCome();
}

// The place's own arrival event asked; g_ahead holds what it said last.
bool ToCome(const PlaceAhead &place) {
    if (place.kind == PlaceAhead::Kind::kFloor) {
        AskFloor(place, -1, [] { return g_ahead.story || g_ahead.town >= 0; });
        if (g_ahead.story || g_ahead.town < 0) {
            return g_ahead.story;
        }
        const bool plain = g_ahead.plain; // (a floor that is a town's map, and floor 0, the town: the scene is that map's)
        const bool story = ToCome({.map = g_ahead.town, .from = g_ahead.left >= 0 ? g_ahead.left : place.from,
                                   .event = g_ahead.town_event > 0 ? g_ahead.town_event : kArrival});
        g_ahead.plain = g_ahead.plain && plain;
        return story;
    }
    g_door = place;
    Ask(ModuleOf(place.map), place.event, -1, TownSceneAsked);
    g_door.reset();
    if (TownSceneAsked()) {
        LogLine("players: a story scene is still to come in map %d (save flag %d)", place.map, g_ahead.flag);
    }
    return TownSceneAsked();
}

// The floors a player can pick now: the dungeon's open ones (floor 0, the town, from a floor alone: from the town it is no way out), and the
// one behind each gate from..to of the floor it is on.
std::vector<int> FloorsToPick(int stage, int from, int to) {
    constexpr int     kFloors = 40; // (more than any dungeon has: GetFloorInfoPtr says which there are)
    CSaveDataDungeon &save = GetSaveData()->save_dungeon;
    std::vector<int>  floors;
    for (int floor = CurrentPlace() == Place::kDungeon ? 0 : 1; floor < kFloors; ++floor) {
        if (const DNG_FLOOR_SAVE *info = save.GetFloorInfoPtr(stage, floor); info != nullptr && info->flag != 0) {
            floors.push_back(floor);
        }
    }
    const int on = save.floor_id[stage];
    for (int gate = from; gate <= to && DngMainScene != nullptr && CurrentPlace() == Place::kDungeon; ++gate) {
        if (const int next = DngMainScene->battle_area.floor_manager.GetDngMapNextFloorID(on, gate); next > 0) {
            floors.push_back(next);
        }
    }
    return floors;
}

} // namespace

bool AskingAhead() {
    return g_asking;
}

bool StorySceneToCome(const PlaceAhead &place) {
    return place.kind == PlaceAhead::Kind::kFloor && place.event == kArrival ? AskedFloor(place.stage, place.floor, MapLeft()).story : ToCome(place);
}

std::optional<std::vector<int>> ScenesAtLoad(int map, int from) {
    constexpr std::size_t kMostScenes = 8;
    std::vector<int>      flags;
    while (true) {
        g_door = PlaceAhead{.map = map, .from = from, .load = true};
        Ask(ModuleOf(map), kArrival, -1, TownSceneAsked, nullptr, flags);
        g_door.reset();
        if (!flags.empty() && !g_ahead.last_asked) {
            return std::nullopt; // (the scene set that flag and never asked it: it would play all the same)
        }
        if (!TownSceneAsked()) {
            return flags;
        }
        if (g_ahead.flag < 0 || flags.size() == kMostScenes) {
            return std::nullopt;
        }
        flags.push_back(g_ahead.flag);
    }
}

// The scene of that event in that script, and whose it is (story_place.hpp StorySceneFor).
static SceneFor SceneOf(const std::optional<std::string> &module, int event_no) {
    SceneFor   scene;
    EventAsked asked;
    bool       anyones = true; // (every hero's model holds the motions it would put on them)
    for (const HeroId hero : kPersons) {
        Ask(module, event_no, hero.chr_no(), [] { return !g_ahead.fits || (g_ahead.story && g_ahead.motions); });
        if (g_ahead.fits) {
            asked = g_ahead;
        }
        if (g_ahead.fits && !g_ahead.story && !g_ahead.motions) {
            return {.asked = asked}; // (a talk: no hero's scene, whoever it is asked for)
        }
        anyones = anyones && g_ahead.fits;
        scene.story = scene.story || (g_ahead.fits && g_ahead.story);
        scene.persons |= g_ahead.fits && g_ahead.motions ? 1u << hero.chr_no() : 0u; // (one it has no motions for is not who it is about)
    }
    scene = scene.story || !anyones ? scene : SceneFor{.any_heros = scene.persons != 0};
    scene.asked = asked;
    return scene;
}

// The script that runs in the place.
static std::optional<std::string> ModuleNow() {
    return luau_runtime::HandleModule(std::span<const char>(reinterpret_cast<const char *>(EventScript.program_view.data()), EventScript.program_view.size()));
}

SceneFor StorySceneFor(int event_no) {
    return SceneOf(ModuleNow(), event_no);
}

bool SceneBehindItem(int event_no) {
    Ask(ModuleNow(), event_no, -1, [] { return g_ahead.given && g_ahead.story; }, nullptr, {}, {}, true);
    return g_ahead.given && g_ahead.story;
}

bool AsksAlone(int event_no) {
    Ask(ModuleNow(), event_no, -1, [] { return g_ahead.answer->at >= 0 || g_ahead.answer->more; }, nullptr, {}, way::AnswerAhead{.line = -1});
    return g_ahead.answer->at >= 0 && !g_ahead.answer->more;
}

way::AnswerAhead AnswerOf(int event_no, int line) {
    static_assert(way::kPads == EVENT_EXT_GET_PADDOWN && way::kInterior == EVENT_EXT_GOTO_INTERIOR && way::kOutside == EVENT_EXT_GOTO_OUTSIDE && way::kMapJump == EVENT_EXT_MAP_JUMP);
    static_assert(way::kFloorList == EVENT_EXT_GOTO_DNG_MAP && way::kDungeon == EVENT_EXT_GOTO_DNG && way::kEdit == EVENT_EXT_GOTO_EDIT && way::kInteriorAgain == EVENT_EXT_MOVE_INTERIOR);
    static_assert(way::kDungeonMap == EVENT_EXT_LOAD_DUNGEON_MAP_FILE && way::kScript == EVENT_EXT_LOAD_SCRIPT && way::kMenu == EVENT_EXT_GOTO_MENU && way::kButton == EVENT_EXT_CHECK_BUTTON);
    static_assert(way::kCursor == EVENT_EXT_SET_MES_CURSOR && way::kWindowState == EVENT_EXT_GET_MES_STATUS && way::kSetTop == EVENT_EXT_SET_MES_QUESTION_GYOU);
    static_assert(way::kGetTop == EVENT_EXT_GET_MES_QUESTION_GYOU && way::kConfirm == EVENT_BUTTON_CONFIRM && way::kFloorStart == DNG_EVENT_FLOOR_START);
    static_assert(way::kFloorListMenu == MENU_OPEN_DNG_TREE_MAP && way::kWorldMenu == MENU_OPEN_WORLD_MOVE && way::kWorldMenuB == MENU_OPEN_WORLD_MOVE_B);
    static_assert(way::kCount == EVENT_EXT_SET_CNT);
    static_assert(way::kDown == (PAD_DOWN | PAD_RIGHT) && way::kUp == (PAD_UP | PAD_LEFT));
    Ask(ModuleNow(), event_no, -1, [] { return g_ahead.answer->out; }, nullptr, {}, way::AnswerAhead{.line = line});
    if (!g_ahead.answer->given) { // (its jump, if it makes one, is judged as any event's: JumpAsked)
        LogLine("players: event %d's question was not come to as its script was asked ahead: answer %d is not held", event_no, line);
    }
    return *g_ahead.answer;
}

std::vector<FloorScene> FloorScenes(int stage, int floor) {
    constexpr std::size_t kMostScenes = 8;
    constexpr int         kNoTown = -1; // (its own scenes alone: no map is left)
    Told                 &told = ToldOf(stage, floor, kNoTown);
    if (told.scenes && told.visits == VisitsOf(stage, floor)) {
        return *told.scenes;
    }
    const PlaceAhead        place{.kind = PlaceAhead::Kind::kFloor, .stage = stage, .floor = floor};
    std::vector<FloorScene> scenes;
    std::vector<int>        seen;
    bool                    plain = true;
    while (scenes.size() < kMostScenes) {
        AskFloor(place, -1, [] { return g_ahead.story; }, seen);
        plain = plain && g_ahead.plain;
        if (!g_ahead.story) {
            break;
        }
        FloorScene scene{.flag = g_ahead.flag};
        for (const HeroId hero : kPersons) {
            AskFloor(place, hero.chr_no(), [] { return !g_ahead.fits || (g_ahead.story && g_ahead.motions); }, seen);
            plain = plain && g_ahead.plain;
            scene.persons |= g_ahead.fits && g_ahead.motions ? 1u << hero.chr_no() : 0u; // (as StorySceneFor; none: anybody's)
        }
        scenes.push_back(scene);
        seen.push_back(scene.flag);
    }
    told.visits = VisitsOf(stage, floor);
    told.scenes = plain ? std::optional<std::vector<FloorScene>>(scenes) : std::nullopt;
    return scenes;
}

EntranceMotions EntranceMotionsOf(int stage, int floor, HeroId hero) {
    AskFloor({.kind = PlaceAhead::Kind::kFloor, .stage = stage, .floor = floor}, hero.chr_no(), [] { return g_ahead.motions; });
    return {g_ahead.pack, g_ahead.pack_name};
}

bool AnyFloorSceneToCome(int stage, int gate) {
    for (const int floor : FloorsToPick(stage, gate, gate < 0 ? gate - 1 : gate)) {
        if (const Told &told = AskedFloor(stage, floor, MapLeft()); told.story) {
            LogLine("players: floor %d of dungeon %d has a story scene still to come (save flag %d)", floor, stage, told.flag);
            return true;
        }
    }
    return false;
}

bool AskFloorsAhead(int stage) {
    constexpr int kLastGate = 3; // (leave.cpp kGateLast)
    const int     from = MapLeft();
    for (const int floor : FloorsToPick(stage, 0, kLastGate)) {
        if (!ToldOf(stage, floor, from).asked) {
            g_ahead.only_plain = true;
            (void)AskedFloor(stage, floor, from);
            g_ahead.only_plain = false;
            return true;
        }
    }
    return false;
}

void ForgetFloorsTold() {
    g_floors_told.floors.clear();
}

std::optional<unsigned> StoryBehind(PlayerNo goer, int map, bool out) {
    const PlaceAhead place{.map = map, .out = out};
    const bool       pass = BeginOwnPass(goer); // (the event of the arrival is its taker's: what it reads of "the player" is the goer's)
    const bool       story = StorySceneToCome(place);
    g_door = place; // (asked for each person as it was asked for anyone)
    const unsigned persons = story ? SceneOf(ModuleOf(map), place.event).persons : 0;
    g_door.reset();
    if (pass) {
        EndOwnPass();
    }
    return story ? std::optional<unsigned>(persons) : std::nullopt;
}

} // namespace coop

// The scripts' folder is looked for once, as their list is made: it does not move while the game runs.
void CoopSeamScriptsRoot(const std::filesystem::path &found, std::optional<std::filesystem::path> *set) {
    if (!set->has_value() || (*set)->empty()) {
        *set = found;
    }
}

int CoopSeamStateMapRests() {
    return coop::script_host::g_ahead_now ? 1 : 0;
}
