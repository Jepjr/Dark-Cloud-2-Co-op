// taker.cpp: the taker of the place's event and sub game (taker.hpp; design-principles A5). Jep, 2026-12-09.
// Where the game's routines of an event run, and for whom:
//   the asking: each member's own check in its pass (the dungeon's IsEventRun, Spheda's ball, the town's talk), lowest first,
//     until one asks; any pass that asks one (a death in a body pass, a menu's close that starts fishing) is its taker's too;
//   the event: its start (the dungeon's EventScriptSetup, the game's RunEvent) and its loop (EventLoop), in its taker's pass;
//   the sub game: its loop (sgLoopSubGame), in its taker's pass.
// What the event's routines then read as "the player" (scene slot 0, MainChara__2, player_chara, the pads, the battle view,
// the active character) is the taker's own, by the swap set. With no member in the place (single player) or no taker, every
// seam here leaves the game's line to run as it does: the plain game.
#include "coop/players/taker.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/stream_channels.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/body_files.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/entrance.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/place_lead.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/chest_event.hpp"
#include "coop/players/ridepod_voice.hpp"
#include "coop/players/fish_body.hpp"
#include "coop/players/fisher_slot.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/scene_cast.hpp"
#include "coop/players/scene_fails.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/story_place.hpp"
#include "coop/players/support.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/transitions.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

constexpr int kTaken = 3; // Taken's count
constexpr int kTownArrival = 100; // (after every door: editloop.cpp EditLoop)

// SHARED, lifetime: floor. The taker of the place's event and of its sub game, by Taken: set by the step when a member's own
// pass asks one (NoteAsked, the game's RunEvent in a pass), used up when the event or sub game is over, a place starts, or its
// taker leaves (A5: no global outlives its event). The same on every copy: set by the passes from SHARED rows.
struct EventTakers {
    std::optional<PlayerNo> of[kTaken];
    int                     held_story = -1; // the story event last held (its log line is said once, though a spot asks it each tick)
    bool                    goes_on = false; // the event that runs goes on in another script: its next start is no new event
    bool                    story = false;   // the event that runs is a story scene, or wrote a save flag: its jump is everyone's
    bool                    scene = false;   // the event that runs is the story's scene from its start (EventIsScene), over all its scripts
    SceneEnds               ends;            // ... and its hero could not be loaded: it ends (EndSceneWithNoHero)
    SceneCast               cast;            // ... and has its heroes in it by itself: the other players' bodies are not in its picture (AsideInScene)
    std::optional<PlayerNo> asker;           // who set off the event that runs, where its scene is another's hero's (StoryHeld)
    std::optional<PlayerNo> jumper;          // whose event just ended on a jump (TakeJumper: the same step)
    std::optional<PlayerNo> editor;          // whose event just ended by opening the Georama mode (TakeEditor: the same step)
    std::array<signed char, std::extent_v<decltype(CScene::chara)>> shown{}; // each scene slot as the event began: 1 shown, 0 hidden, -1 empty
    std::array<signed char, std::extent_v<decltype(CScene::chara)>> own_shown[kMaxPlayers]{}; // the same, as each player's own talk began
    bool                    own_story[kMaxPlayers]{}; // the player's own talk wrote a save flag: its jump is everyone's
    std::array<std::uint32_t, SAVE_BIT_FLAG_MAX / 32> own_flags{}; // the save's flags as the tick of an own talk that runs now began
    bool                    loads = false;   // an own talk became the place's to go on in another script (TalkTickEnds)
    bool                    ends_talks = false; // the place's script is to be another: this step ends the talks in it, and the next loads it
    std::optional<PlayerNo> loader;          // ... whose own talk loads it (nothing: the place's event)
    bool                    ends_half = false; // the floor list is asked for: this step ends the talks that are half done, by their script
    std::optional<PlayerNo> voice;           // whose own talk last became the place's: its voice stays on that one's channel (TalkVoiceNow)
    unsigned long           begun = ~0ul;    // the step the town's event last started on (CoopSeamTownEventBegin)
    std::uint32_t           door_pressed[kMaxPlayers]{}; // the door each player pressed while the town's one door was another's (DoorName; 0: none): KeepDoorPress
    bool                    left = false;    // the event that runs had a taker who left the place (EventTakerLeft)
    bool                    let_go = false;  // its player is cut off: its menu closes and it ends (LetEventMenuGo), and this with it
    bool                    lock_gone = false; // the town event's lock of its player's control is given back already: its end gives none back (TownLockGoes)
    int                     quiet = 0;       // the frames in a row its player was at rest for a silent copy (EventAnsweredFor)
    bool                    untaken = false; // inside the tick of a floor's arrival event that is nobody's (CoopSeamEventLoop)
    bool                    files_asked = false; // the script that runs, everyone's, has asked for files in the background (SceneFilesAsked)
    // A spot's scene put off for one step (HoldSpotScene): the event asked for in the last step (-1: none), and whether it is put off now.
    struct {
        int  asked = -1;
        bool held = false;
    } spot;
    // Whose scene the event asked last is, while it is asked again on the very next step with the same save flags (a spot asks each
    // step a player stands in it, and an event can take 14 ms to ask ahead).
    struct {
        int                                           event = -1;
        unsigned long                                 step = 0;
        SceneFor                                      scene;
        std::array<std::uint32_t, SAVE_BIT_FLAG_MAX / 32> flags{};
    } told;
    // What the menu the place's event opened last was answered with, in its player's MenuArg, which its script reads some ticks after the menu's close. MenuArg
    // is each copy's own, so it goes with the state here and into the MenuArg of the copy that takes one (PutEventAnswer). sum: none: a save's is each PC's own.
    struct {
        std::optional<PlayerNo> player;
        int                     open_type = 0;
        int                     param[std::extent_v<decltype(MENU_INIT_ARG::param)>]{}, result[std::extent_v<decltype(MENU_INIT_ARG::result)>]{};
    } answer;
};
EventTakers g_event_takers;

std::optional<PlayerNo> &Slot(Taken what) {
    return g_event_takers.of[static_cast<int>(what)];
}

bool Plain() {
    return !Resident() || !ResidentHolds();
}

void Take(Taken what, PlayerNo player) {
    if (!Slot(what)) {
        Slot(what) = player;
    }
}

// The game looks at no press while its player is in the eye view (dng_main.cpp IsEventRun), after what it checks for everyone: the
// healing spring, a monster's own event, the floor cleared. So with that value in, nothing a press asks is taken up, half or whole.
void QuietEventCheck(void (*check)()) {
    const int eye = DngStatus.eye_view;
    DngStatus.eye_view = 1;
    check();
    DngStatus.eye_view = eye;
}

// The monster that asks for the first hit's lesson now (one: the save's flag is set as it asks); nullptr: none.
CActiveMonster *LessonAsker() {
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        if (CActiveMonster *const monster = ActiveMonster->GetActiveMonster(i); monster != nullptr && monster->event_no == kHitLesson) {
            return monster;
        }
    }
    return nullptr;
}

// The look with that monster's ask out of its sight (nullptr: as it is).
void LessonAside(CActiveMonster *monster, const std::function<void()> &look) {
    const auto asks = monster != nullptr ? std::exchange(monster->event_no, static_cast<s16>(-1)) : static_cast<s16>(-1);
    look();
    if (monster != nullptr) {
        monster->event_no = asks; // (none any more, if its hitter has it)
    }
}

using SaveFlags = std::array<std::uint32_t, SAVE_BIT_FLAG_MAX / 32>;

SaveFlags FlagsNow() {
    SaveFlags flags{};
    std::ranges::copy(GetSaveData()->bit_flag, flags.begin());
    return flags;
}

// SHARED, lifetime: floor. A floor event's chests (chest_event.hpp): the chests already opened as it began, and the scripts' givings, counted
// on every copy alike by the step (the event's start, the script's call). sum: none: it steers no step, only when a floor word is told.
struct ChestOpenings {
    std::uint32_t opened_before = 0;
    unsigned long givings = 0;
    unsigned long givings_at_begin = 0;
};
ChestOpenings g_chest_openings;

bool FloorEventRuns() {
    return PortLoopNo == LOOP_DUNGEON && (DngStatus.mode == DNG_STATUS_EVENT || DngStatus.mode == DNG_STATUS_EVENT_MENU);
}

// An event starts on a floor where none runs (its setup, the game's RunEvent; one inside another's loop is that one's): the chests opened before.
void NoteChestsBefore() {
    if (PortLoopNo != LOOP_DUNGEON || TreasureBoxMan == nullptr || FloorEventRuns()) {
        return;
    }
    g_chest_openings.opened_before = 0;
    for (int i = 0; i < TREASURE_BOX_MAX && i < 32; ++i) {
        g_chest_openings.opened_before |= TreasureBoxMan->box[i].state != TREASURE_BOX_STATE_UNOPENED ? 1u << i : 0u;
    }
    g_chest_openings.givings_at_begin = g_chest_openings.givings;
}

void NoteShown(std::array<signed char, std::extent_v<decltype(CScene::chara)>> &shown) {
    CScene *const scene = PlaceScene();
    for (std::size_t slot = 0; slot < shown.size(); ++slot) {
        CCharacter2 *const character = scene != nullptr ? scene->GetCharacter(static_cast<int>(slot)) : nullptr;
        shown[slot] = character == nullptr ? -1 : character->GetShow() != 0 ? 1 : 0;
    }
}

// An event begins: no story yet, and the scene's characters as they stand.
void NoteEventBegins() {
    g_event_takers.story = false;
    g_event_takers.scene = false;
    g_event_takers.cast.Begins();
    g_event_takers.ends.Begins();
    g_event_takers.left = false;
    g_event_takers.asker.reset();
    NoteShown(g_event_takers.shown);
}

constexpr bool Jumps(int request) {
    return request == EVENT_REQUEST_MAP_JUMP || request == EVENT_REQUEST_INTERIOR || request == EVENT_REQUEST_OUTSIDE || request == EVENT_REQUEST_GOTO;
}

void UseUp(Taken what) {
    Slot(what).reset();
}

// StorySceneFor, its answer kept from one step to the next (EventTakers::told).
SceneFor SceneOf(int event_no) {
    auto           &told = g_event_takers.told;
    const SaveFlags flags = FlagsNow();
    if (told.event != event_no || WorldSteps() - told.step > 1 || told.flags != flags) {
        told.scene = StorySceneFor(event_no);
    }
    told.event = event_no;
    told.step = WorldSteps();
    told.flags = flags;
    return told.scene;
}

// A scene made for a hero nobody plays: that hero into the body of the player it runs as (its taker, else the place's first).
std::optional<PlayerNo> NobodysSceneBegins(unsigned persons) {
    const std::optional<PlayerNo> taker = EventTakerNow();
    const std::optional<PlayerNo> as = taker ? taker : ResidentPlayer();
    const std::optional<HeroId>   hero = NobodysHero(persons);
    if (!hero || !as) {
        return std::nullopt;
    }
    g_event_takers.ends.HeroLoaded(SceneHeroIn(*as, *hero));
    return as;
}

// A scene of one of those persons that waits for nobody: it is its hero's who is here; one whose hero is not has the game's own, as one nobody plays.
void HerosSceneBegins(int event_no, unsigned persons) {
    const std::optional<PlayerNo> taker = EventTakerNow(), as = taker ? taker : ResidentPlayer();
    const std::optional<HeroId>   own = as ? roster::PersonOf(*as) : std::nullopt;
    if (persons == 0 || !as || (own && (persons & (1u << own->chr_no())) != 0)) {
        return;
    }
    if (const std::optional<PlayerNo> hero = PlaysHere(persons)) {
        g_event_takers.asker = taker;
        UseUp(Taken::kEvent);
        Take(Taken::kEvent, *hero);
        LogLine("players: event %d, player %d's, runs as player %d's: its scene is their hero's", event_no, as->number(), hero->number());
        return;
    }
    g_event_takers.ends.HeroLoaded(SceneHeroIn(*as, *HeroId::FromChrNo(std::countr_zero(persons))));
}

// A floor's own event past its arrival (a door, a boss), never held: a floor waits for nobody.
void FloorSceneBegins(int event_no) {
    const SceneFor scene = StorySceneFor(event_no);
    g_event_takers.scene = SceneFromStart(scene.asked, {.pressed = EventTakerNow().has_value(), .arrival = FloorWayEvent(event_no)});
    g_event_takers.cast.Asked(scene.persons != 0 && scene.story);
    HerosSceneBegins(event_no, scene.persons);
}

// The story scene the event would start, made its hero's (the taker's slot); true: its hero plays, but not here. Only an event a player
// asked for (a talk, a spot) is held: it can be asked again. One the place starts by itself (an arrival: after a door, a map jump)
// is asked once and may place the player and fade the screen in, and one that goes on in another script has begun: each runs, as its
// hero's if that one is here. One whose hero nobody plays, or somebody elsewhere, runs with the game's own (SceneHeroIn). A place whose arrival has a scene takes everyone in (StoryDoor).
bool StoryHeld(int event_no, bool can_wait) {
    const SceneFor scene = SceneOf(event_no);
    const unsigned persons = scene.persons;
    const bool     story = scene.story;
    const bool     from_start = SceneFromStart(scene.asked, {.pressed = can_wait, .arrival = event_no == kTownArrival});
    g_event_takers.scene = g_event_takers.scene || (from_start && !can_wait); // (one a player asked for: below, once it is not held)
    if (persons == 0) {
        if (scene.any_heros) { // (set off by a hero it is that one's; a monster has none of its motions)
            HerosSceneBegins(event_no, 1u << HeroId(HeroId::Kind::Max).chr_no() | 1u << HeroId(HeroId::Kind::Monica).chr_no());
        }
        return false;
    }
    const std::optional<PlayerNo> setter = Slot(Taken::kEvent);
    if (can_wait && story && setter && story_call::RefusedApart(*setter, event_no, EventStart(*setter, event_no))) { // (players apart: it waits, they are called; DC1 W:11974)
        if (g_event_takers.held_story != event_no) {
            LogLine("players: story event %d, set off by player %d, is held: players of the session are apart", event_no, setter->number());
            g_event_takers.held_story = event_no;
        }
        return true;
    }
    g_event_takers.story = story;
    g_event_takers.scene = g_event_takers.scene || from_start;
    g_event_takers.cast.Asked(story);
    const int  person = std::countr_zero(persons);
    const auto plays = [&](PlayerNo player) {
        const std::optional<HeroId> hero = roster::PersonOf(player);
        return hero && hero->chr_no() == person;
    };
    const std::optional<PlayerNo> was = Slot(Taken::kEvent);
    for (PlayerNo player : AllPlayers()) {
        if (!plays(player)) {
            continue;
        }
        const SceneHero hero = SceneHeroFor(true, InPlace(player), can_wait);
        if (hero == SceneHero::kPlayers) {
            if (was != player) {
                LogLine("players: story event %d, set off by player %d, runs as hero %d's, player %d", event_no, was ? was->number() : 0, person, player.number());
                g_event_takers.asker = was; // (a gate's scene is its hero's, the way through it who took it's; nobody's: everyone's)
                g_event_takers.story = story || !was;
                Slot(Taken::kEvent) = player;
            }
            g_event_takers.held_story = -1;
            return false;
        }
        if (hero == SceneHero::kGames) {
            HerosSceneBegins(event_no, persons);
            return false;
        }
        if (g_event_takers.held_story != event_no) {
            LogLine("players: story event %d, set off by player %d, is held: its hero %d, player %d, is not here", event_no, was ? was->number() : 0, person, player.number());
            g_event_takers.held_story = event_no;
        }
        story_call::NoteNeed(event_no, persons, was); // (not lost in silence: who set it off is told whose it is)
        return true;
    }
    NobodysSceneBegins(persons);
    return false;
}

// The routines a once seam runs in the taker's pass (coop_seam.hpp: steplint judges their writes as the game's once-a-tick
// writes, so each runs at most once a tick; the row's count is that guard).
enum class Once : unsigned char { kSetup, kStart, kLoop, kSubGame, kCount };

// LOCAL, lifetime: process. What the last event tick read as "the player" (players.hpp EventRunStats), and the runs of each
// once routine in the taker's pass since the rows' last read (GetEventRunStats, every frame): the rows' own.
struct EventRuns {
    EventRunStats said;
    int           once[static_cast<int>(Once::kCount)] = {};
};
EventRuns g_event_runs;

// A once routine's run in the taker's pass, for the rows' count (nothing of the step reads it).
void NoteOnceRun(Once routine) {
    ++g_event_runs.once[static_cast<int>(routine)];
}

// The block in the taker's pass (its values in the globals); with no taker, inside a pass, or the plain game, as it is.
int AsTaker(Taken what, Once routine, const std::function<int()> &block) {
    const std::optional<TakerNo> taker = TakerOf(what);
    if (!taker || InPass() || Plain() || !BeginOwnPass(taker->player())) {
        return block();
    }
    NoteOnceRun(routine);
    const int result = block();
    EndOwnPass();
    return result;
}

// The block once, in that player's own pass; with none, as it is.
void InPassOf(std::optional<PlayerNo> player, const std::function<void()> &block) {
    const bool pass = player && BeginOwnPass(*player);
    block();
    if (pass) {
        EndOwnPass();
    }
}

// Inside an event's tick: the player whose values the globals hold and the player whose body the player slot names.
void NoteEventRun() {
    ++g_event_runs.said.loops;
    const std::optional<PlayerNo> as = InPass() ? PassingPlayer() : (swap::Holder() ? std::optional<PlayerNo>(swap::Holder()->player()) : std::nullopt);
    g_event_runs.said.as = as ? as->number() : 0;
    g_event_runs.said.slot = 0;
    CScene *scene = PlaceScene();
    CCharacter2 *body = scene != nullptr ? scene->GetCharacter(scene->player_chara) : nullptr;
    for (PlayerNo player : AllPlayers()) {
        if (body != nullptr && static_cast<CCharacter2 *>(BodyOf(player)) == body) {
            g_event_runs.said.slot = player.number();
        }
    }
}

// Before a tick of an event whose hero could not be loaded: the game's own skip, for everyone, wherever the script lets it (its waits: SceneHasNoHero).
void EndSceneWithNoHero() {
    if (g_event_takers.ends.Skips(EdEventInfo.skip_state == EVENT_SKIP_ENABLED)) {
        LogLine("players: the scene has no hero: it is skipped");
        SkipEventStart();
    }
}

// Whether that player is the town's event's, its control locked for it now (the game locks in the step that starts it and gives back in the one that ends it).
bool LocksInTownEvent(PlayerNo player) {
    return Slot(Taken::kTownEvent) == player && EditEvent.state == EDIT_EVENT_STATE_RUNNING && !g_event_takers.lock_gone;
}

// The checksum's per-player part "event takes": what the player is the taker of.
void EventTakesPart(PlayerNo player, state::Fields &fields) {
    for (int what = 0; what < kTaken; ++what) {
        if (g_event_takers.of[what] == player) {
            fields.Field("taken", &what, sizeof what);
        }
    }
    if (const std::uint32_t door = g_event_takers.door_pressed[player.row()]; door != 0) {
        fields.Field("door pressed", &door, sizeof door);
    }
    if (const HeroBack &back = FloorRow(player).scene_hero; back.due) {
        fields.Field("scene hero", &back.failed, sizeof back.failed);
    }
}

} // namespace

std::optional<TakerNo> TakerOf(Taken what) {
    if (what == Taken::kEvent && EventIn()) { // (inside a pass of a player whose own event runs: that one's, never the place's)
        return TakerNo(*EventIn());
    }
    std::optional<PlayerNo> &taker = Slot(what);
    if (taker && !InPlace(*taker)) { // its taker left the place: nobody's (the holder's values run it)
        taker.reset();
        g_event_takers.let_go = g_event_takers.let_go && what == Taken::kSubGame;
        g_event_takers.left = g_event_takers.left || what == Taken::kEvent;
    }
    return taker ? std::optional<TakerNo>(TakerNo(*taker)) : std::nullopt;
}

Asked AskedNow() {
    Asked asked;
    CScene *scene = PlaceScene();
    asked.event = scene != nullptr && scene->event_run != 0;
    if (CurrentPlace() == Place::kDungeon && BattleAreaScene != nullptr && BattleAreaScene->script.event_no != -1) {
        asked.event = true;
    }
    asked.sub_game = words::SubGameWord() != 0; // (between two passes the place's: a race or a ride. A fishing is its player's own: Fishes)
    return asked;
}

void NoteAsked(PlayerNo player, const Asked &before) {
    if (Plain()) {
        return;
    }
    const Asked after = AskedNow();
    if (!before.event && after.event) {
        Take(Taken::kEvent, player);
    }
    if (!before.sub_game && after.sub_game && GetSubGameNo() != SUBGAME_BUGGY) { // (the chase is everyone's: chase.hpp)
        Take(Taken::kSubGame, player);
    }
}

void AskFloorEvent(PlayerNo player, int event_no) {
    const Asked before = AskedNow();
    BattleAreaScene->script.event_no = static_cast<s16>(event_no); // (as the floor's own checks ask one: dng_main.cpp DngPlayerEventCheck)
    NoteAsked(player, before);
}

void NoteSceneFileAsked() {
    g_event_takers.files_asked = true;
}

bool SceneFilesAsked() {
    return g_event_takers.files_asked;
}

void ResetEventTakers(PlayerNo player) {
    g_event_takers.lock_gone = g_event_takers.lock_gone || LocksInTownEvent(player); // (counted in the values that go with it)
    g_event_takers.left = g_event_takers.left || Slot(Taken::kEvent) == player;
    for (std::optional<PlayerNo> &taker : g_event_takers.of) {
        if (taker == player) {
            taker.reset(); // (an event of the leaver's runs on as the holder's)
            g_event_takers.let_go = g_event_takers.let_go && &taker == &Slot(Taken::kSubGame); // (... and so does its menu)
        }
    }
    g_event_takers.door_pressed[player.row()] = 0;
    g_event_takers.held_story = -1;
    g_event_takers.goes_on = false;
    if (g_event_takers.asker == player) { // (who set off another's scene is gone: its jump is everyone's who is left)
        g_event_takers.asker.reset();
        g_event_takers.story = true;
    }
    g_event_takers.jumper.reset();
    g_event_takers.editor.reset();
    g_event_takers.untaken = false;
}

std::optional<PlayerNo> TakeEditor() {
    return std::exchange(g_event_takers.editor, std::nullopt);
}

std::optional<PlayerNo> TakeJumper() {
    return std::exchange(g_event_takers.jumper, std::nullopt);
}

bool SceneIsEveryones(bool taken) {
    return CurrentPlace() == Place::kDungeon || !taken || g_event_takers.story;
}

void ShowAsBefore() {
    CScene *const                 scene = PlaceScene();
    const std::optional<PlayerNo> own = CurrentPlace() == Place::kTown ? EventScriptOf() : std::nullopt;
    const auto                   &before = own ? g_event_takers.own_shown[own->row()] : g_event_takers.shown;
    for (std::size_t slot = 1; scene != nullptr && slot < before.size(); ++slot) { // (slot 0: the player's, a body's own)
        CCharacter2 *const character = scene->GetCharacter(static_cast<int>(slot));
        const int          shown = before[slot];
        if (character != nullptr && shown >= 0 && (character->GetShow() != 0) != (shown != 0)) {
            character->Show(shown);
        }
    }
}

void TalkBegins(PlayerNo player) {
    NoteShown(g_event_takers.own_shown[player.row()]);
    g_event_takers.own_story[player.row()] = false;
}

// Its player's own, whoever else walks or talks (event_slot.hpp); one that puts a hero's motions on is that hero's scene: the place's.
void TalkAsked(std::optional<PlayerNo> player) {
    if (Plain() || CurrentPlace() != Place::kTown || !AskedNow().event) {
        return;
    }
    if (TalkIsWithTaken()) {
        PlaceScene()->event_run = 0;
        return;
    }
    // (a question that leads to the story's scene as its player gives the thing asked for, and has it: the place's from its start, or no friend could join in it, SpotSceneAsked)
    const auto question = [&] { return PlaceScene()->event_run != 0 && !SceneBehindItem(PlaceScene()->event_no) && BeginQuestion(*player); };
    if (player && OwnEvents() && !HasEvent(*player) && StorySceneFor(PlaceScene()->event_no).persons == 0 && (BeginTalk(*player) || question())) {
        TalkBegins(*player);
    }
}

// The town has one door event (EditEvent), and a press at a door while it runs, or in the step another asked for it, is refused by the game
// (CEditEvent::StartEvent) and forgotten. The door is kept with who pressed instead. A locked one leads nowhere: its press is over.
static bool KeepDoorPress(PlayerNo player, CScene &scene, bool behind) {
    const int flag = scene.event_data.event.flag;
    if (scene.event_run == 0 || scene.event_no != EDIT_LOOP_EVENT_EDIT_EVENT || (flag & FUNC_EVENT_DOOR) == 0 || (flag & FUNC_EVENT_CLOSE_DOOR) != 0 ||
        !(behind || EditEvent.state == EDIT_EVENT_STATE_RUNNING)) {
        return false;
    }
    std::uint32_t &door = g_event_takers.door_pressed[player.row()];
    if (door != DoorName(scene.event_data)) {
        door = DoorName(scene.event_data);
        LogLine("players: player %d's press at a door waits for the door before it", player.number());
    }
    scene.event_run = 0;
    return true;
}

// ... and asked again in each step of that player's walk, as its press would be, for as long as the game still finds that door where the player stands. Who
// walked off, asked for something else or opened a menu is at the door no more, and is not taken in.
void AskKeptDoor(PlayerNo player, CScene &scene) {
    const std::uint32_t door = std::exchange(g_event_takers.door_pressed[player.row()], 0u);
    CCharacter2 *const  body = BodyOf(player);
    if (door == 0 || body == nullptr || scene.event_run != 0 || HasEvent(player) || InEyeView(player) || TickRow(player).held.any()) {
        return;
    }
    float           at[4]{};
    CSceneEventData event{};
    body->GetPosition(at);
    if (scene.GetMapEvent(at, MAP_EVENT_CHECK_ACTION, &event) != 0 && (event.event.flag & FUNC_EVENT_DOOR) != 0 && DoorName(event) == door) {
        g_event_takers.door_pressed[player.row()] = door; // (until it starts: PressAlone)
        scene.RunEvent(EDIT_LOOP_EVENT_EDIT_EVENT, &event);
    }
}

void ForgetDoorPresses() {
    std::ranges::fill(g_event_takers.door_pressed, 0u);
}

// The game's RunEvent writes the later ask over the first, so a chest pressed with another's door took the door's place, under the wrong player.
// Here the place keeps its first.
void PressAlone(std::optional<PlayerNo> player, CScene &scene, const std::function<void()> &press) {
    const bool stands = player && scene.event_run != 0;
    const auto first = std::pair(scene.event_no, scene.event_data);
    if (stands) {
        scene.event_run = 0;
    }
    press();
    if (player && !KeepDoorPress(*player, scene, stands) && scene.event_run != 0) {
        g_event_takers.door_pressed[player->row()] = 0; // (it starts)
    }
    if (stands) {
        scene.event_run = 1;
        std::tie(scene.event_no, scene.event_data) = first;
    }
}

void TalkTickBegins() {
    g_event_takers.own_flags = FlagsNow();
    g_event_takers.loads = false;
}

void TalkTickEnds(PlayerNo player) {
    g_event_takers.own_story[player.row()] = g_event_takers.own_story[player.row()] || FlagsNow() != g_event_takers.own_flags;
    if (std::exchange(g_event_takers.loads, false) && PlaceScene() != nullptr && PlaceScene()->event_run != 0) {
        g_event_takers.goes_on = true; // (event.cpp StartEventSyori, as in CoopSeamEventLoop)
    }
}

void TalkToPlace(PlayerNo player) {
    NoteEventNumber(EventNumber(player)); // (one of the place's may have run since the talk began)
    EventToPlace(player, false);
    support::TalkPickToPlace(player);
    Slot(Taken::kEvent) = player;
    g_event_takers.story = g_event_takers.own_story[player.row()] || FlagsNow() != g_event_takers.own_flags;
    g_event_takers.left = false;
    g_event_takers.asker.reset();
    g_event_takers.voice = player;
    g_event_takers.shown = g_event_takers.own_shown[player.row()];
}

std::optional<PlayerNo> TalkVoiceNow() {
    if (CurrentPlace() != Place::kTown) {
        return std::nullopt;
    }
    if (const std::optional<PlayerNo> own = EventScriptOf()) {
        return own;
    }
    const std::optional<PlayerNo> voice = g_event_takers.voice; // (a line begun in the talk is waited for, and closed, by the event it is now)
    return voice && PassingPlayer() == voice && EventTakerNow() == voice ? voice : std::nullopt;
}

bool TalkSpeaks() {
    if (CurrentPlace() != Place::kTown) {
        return false;
    }
    for (PlayerNo player : AllPlayers()) {
        if (HasEvent(player) && EzBgmChannel(TalkStreamOf(player)).IsOpen()) {
            return true;
        }
    }
    return false;
}

void TalkJumps(int request) {
    const std::optional<PlayerNo> player = CurrentPlace() == Place::kTown ? EventScriptOf() : std::nullopt;
    if (!player || !Jumps(request)) {
        return;
    }
    EventToPlace(*player, true); // (who stays has the town's own screen; who goes loads another place)
    EzBgmChannel(TalkStreamOf(*player)).Stop();
    EzBgmChannel(TalkStreamOf(*player)).Close();
    g_event_takers.shown = g_event_takers.own_shown[player->row()];
    g_event_takers.asker.reset();
    g_event_takers.story = g_event_takers.own_story[player->row()] || FlagsNow() != g_event_takers.own_flags;
    g_event_takers.jumper = g_event_takers.story ? std::nullopt : player;
    EndOwnPass(); // (who goes is decided, and the place left, outside every pass)
}

void TalksOfOldScriptEnd() {
    if (std::exchange(g_event_takers.ends_talks, false)) {
        CallEventsOff("the town goes on in another script", std::exchange(g_event_takers.loader, std::nullopt));
    }
    if (std::exchange(g_event_takers.ends_half, false)) {
        HalfTalksOff("the floor list opens", std::nullopt); // (who asked for it: its talk is the place's by now)
    }
}

std::optional<PlayerNo> EventTakerNow() {
    const std::optional<TakerNo> taker = TakerOf(Taken::kEvent);
    return taker ? std::optional<PlayerNo>(taker->player()) : std::nullopt;
}

bool EventSkipped() {
    return EdEventInfo.skip_state == EVENT_SKIP_FADE_OUT || EdEventInfo.skip_state == EVENT_SKIP_WAIT_SOUND;
}

bool EventIsScene() {
    return SceneNow(g_event_takers.scene, EdEventInfo.skip_state != EVENT_SKIP_NONE, FloorListEvent());
}

bool AsideInScene(PlayerNo player) {
    if (Plain() || EventIn() || !SceneShown()) {
        return false;
    }
    const std::optional<PlayerNo> taker = EventTakerNow(), as = taker ? taker : ResidentPlayer();
    return as && as != player && (g_event_takers.cast.on || !BodyShown(*as)); // (one that hides "the player" loads each hero it shows itself)
}

void SceneLosesBody(PlayerNo player) {
    if (Plain() || EventIn() || !SceneShown()) {
        return;
    }
    const std::optional<PlayerNo> taker = EventTakerNow(), as = taker ? taker : ResidentPlayer();
    const bool                    was = g_event_takers.ends.on;
    g_event_takers.ends.BodyLeaves(as, player);
    if (g_event_takers.ends.on && !was) {
        LogLine("players: the scene runs as player %d, who leaves: it ends", player.number());
    }
    if (CActionChara *const body = as == player ? BodyOf(player) : nullptr; body != nullptr) {
        body->DeleteExtMotion(); // (the scene's motions lie in the event's memory, and its script takes them off "the player", another by then)
    }
}

bool SceneHasNoHero() {
    return g_event_takers.ends.on && !EventIn();
}

bool EventGoesOn() {
    const CScene *const scene = PlaceScene();
    const bool          floor = CurrentPlace() == Place::kDungeon && BattleAreaScene != nullptr && BattleAreaScene->script.event_no != -1;
    return floor || (g_event_takers.goes_on && scene != nullptr && scene->event_run != 0);
}

bool OwnTalks() {
    return !Plain() && CurrentPlace() == Place::kTown;
}

bool PlainGame() {
    return Plain();
}

// The holder's own check stays the game's line, last.
int SphidaStepBeside(CSphida *sphida) {
    if (Plain() || sphida == nullptr) {
        return 0;
    }
    int started = 0;
    const std::function<bool(PlayerNo)> only = [&](PlayerNo player) { return started == 0 && !swap::Holds(player) && !Fishes(player); };
    EachMemberPass([&](std::optional<PlayerNo>) { started = sphida->Step(); }, only);
    return started;
}

std::optional<PlayerNo> EventStarterNow() {
    if (const std::optional<PlayerNo> own = EventScriptOf()) { // (inside a player's own event)
        return own;
    }
    const std::optional<PlayerNo> taker = EventTakerNow(), asker = g_event_takers.asker;
    return taker && asker && roster::In(*asker) ? asker : taker;
}

std::optional<PlayerNo> SubGameTakerNow() {
    const std::optional<TakerNo> taker = TakerOf(Taken::kSubGame);
    return taker ? std::optional<PlayerNo>(taker->player()) : std::nullopt;
}

bool AnothersSubGame(PlayerNo player) {
    const std::optional<PlayerNo> taker = Plain() ? std::nullopt : SubGameTakerNow();
    return taker && *taker != player;
}

void DropSubGameOver() {
    if (Plain() || InPass()) {
        return;
    }
    if (words::SubGameWord() == 0) {
        UseUp(Taken::kSubGame);
    }
    for (const PlayerNo player : AllPlayers()) {
        if (fisher::Fishes(player) && !fisher::Held(player) && !InPlace(player)) { // (it left the place: its fishing is nobody else's)
            fisher::Reset(player);
            ResetFishBody(player);
        }
    }
}

bool OwnFishing() {
    return !Plain() && (CurrentPlace() == Place::kTown || CurrentPlace() == Place::kDungeon);
}

bool Fishes(PlayerNo player) {
    return OwnFishing() && fisher::Fishes(player) && !fisher::Held(player);
}

std::vector<PlayerNo> Fishers() {
    std::vector<PlayerNo> fishers;
    if (!FishingHeld()) {
        for (const PlayerNo player : AllPlayers()) {
            if (Fishes(player) && InPlace(player)) {
                fishers.push_back(player);
            }
        }
    }
    return fishers;
}

std::optional<PlayerNo> FirstFisher() {
    const std::vector<PlayerNo> fishers = Fishers();
    return fishers.empty() ? std::nullopt : std::optional<PlayerNo>(fishers.front());
}

std::optional<PlayerNo> FisherIn() {
    const std::optional<PlayerNo> in = fisher::In();
    return in && Fishes(*in) ? in : std::nullopt;
}

bool AsFisher(PlayerNo player, const std::function<void()> &block) {
    const bool pass = !InPass();
    if (!Fishes(player) || (pass ? !BeginOwnPass(player) : PassingPlayer() != player)) {
        return false;
    }
    if (FirstFisher() == player) { // (once a tick for each: the rows count the lowest's)
        NoteOnceRun(Once::kSubGame);
    }
    {
        const FisherBodyIn in; // (a fisher with no fishing clips: the unseen lead in its slot)
        block();
    }
    if (pass) {
        EndOwnPass();
    }
    return true;
}

void CatchWindowIn(PlayerNo view) {
    if (!InPass() && Fishes(view) && !AskedNow().event && FishingSeenOf(view).mode == FISHING_CHARA_MODE_SUCCESS) { // (in a scene of everyone's the window is that one's)
        fisher::WindowIn(view);
    }
}
void CatchWindowOut() {
    fisher::WindowOut();
}
void StepCatchWindow() {
    if (CurrentPlace() == Place::kTown) {
        fisher::StepWindow();
    }
}
void StepCatchesBeside() {
    const std::optional<PlayerNo> drawn = fisher::WindowOwner();
    for (const PlayerNo player : Fishers()) {
        if (player != drawn) {
            fisher::With(player, fisher::StepWindow);
        }
    }
}
std::optional<PlayerNo> CatchWindowOwner() {
    return fisher::WindowOwner();
}

// A rod, a line and a fish stand in the world, whoever this copy draws: once for each fisher, its words in. False: nobody fishes.
bool ForEachFisher(const std::function<void()> &block) {
    const std::vector<PlayerNo> fishers = Fishers();
    for (const PlayerNo player : fishers) {
        fisher::With(player, block);
    }
    return !fishers.empty();
}

int AsSubGameTaker(const std::function<int()> &block) {
    const int finished = AsTaker(Taken::kSubGame, Once::kSubGame, block);
    if (!Plain() && words::SubGameWord() == 0) {
        UseUp(Taken::kSubGame);
    }
    return finished;
}

std::optional<PlayerNo> TownEventTakerNow() {
    const std::optional<TakerNo> taker = Plain() ? std::nullopt : TakerOf(Taken::kTownEvent);
    return taker ? std::optional<PlayerNo>(taker->player()) : std::nullopt;
}

std::optional<PlayerNo> DoorGoer(int event_result) {
    const bool goes = event_result == EDIT_EVENT_RESULT_ENTER || event_result == EDIT_EVENT_RESULT_ENTER_HOUSE || event_result == EDIT_EVENT_RESULT_EXIT;
    return goes ? TownEventTakerNow() : std::nullopt;
}

int DoorStays() {
    return EDIT_EVENT_RESULT_END;
}

std::uint32_t DoorTo(int event_result) {
    return event_result == EDIT_EVENT_RESULT_ENTER || event_result == EDIT_EVENT_RESULT_ENTER_HOUSE ? DoorName(EditEvent.data) : 0;
}

std::uint32_t DoorName(const CSceneEventData &event) {
    std::uint32_t name = 0x811C9DC5u;
    for (int axis = 0; axis < 3; ++axis) { // (the door's own place, the same numbers on every copy that loaded the town)
        name = (name ^ static_cast<std::uint32_t>(std::lround(event.map_event.matrix[3][axis]))) * 0x01000193u;
    }
    return (name | 1) & ~kWayBehind; // (a house, never a way out of another kind)
}

void Arrives(PlayerNo player, std::uint32_t number, std::uint32_t door) {
    SessionRow(player).away.number = number;
    SessionRow(player).away.door = door;
    SessionRow(player).away.floor = SessionRow(player).away.build = 0; // (until the floor it goes to is built: OnFloor)
}

std::uint32_t FloorWay(std::uint32_t floor, std::uint32_t build) {
    return kWayBehind | (build ^ build >> 16 ^ floor << 8);
}

void OnFloor(PlayerNo player, std::uint32_t floor, std::uint32_t build) {
    PlayerAway &away = SessionRow(player).away;
    away.floor = floor;
    away.build = build;
    away.door = FloorWay(floor, build);
}

// A floor's one event holds the floor list, the load of the floor picked and the floor's opening scene. The list is its player's who took
// the gate, or nobody's in a dungeon come into from a town; a story scene there is its hero's either way (StoryHeld: on another's body its
// motions do not load and the body is dropped from the scene), and an opening with none is the first's of those who walk in (entrance.hpp).
void FloorArrives() {
    const bool untaken = g_event_takers.untaken && !InPass();
    if (!FloorListEvent() || (!untaken && !TakerOf(Taken::kEvent))) {
        return;
    }
    const CSaveDataDungeon       &save = GetSaveData()->save_dungeon;
    const std::vector<FloorScene> scenes = FloorScenes(save.stage_id, save.floor_id[save.stage_id]);
    g_event_takers.scene = !scenes.empty();
    // (no scene: the floor's entrance, the first walker's; nobody's when nobody walks in after it)
    std::optional<PlayerNo> hero = scenes.empty() ? entrance::Begins(save.stage_id, save.floor_id[save.stage_id]) : PlaysHere(scenes.front().persons);
    const bool pass = InPass() && PassingPlayer() == EventTakerNow();
    if (pass) {
        EndOwnPass();
    }
    if (!hero && !scenes.empty()) {
        hero = NobodysSceneBegins(scenes.front().persons);
    }
    g_event_takers.cast.Begins();
    g_event_takers.cast.Asked(hero && !scenes.empty() && scenes.front().persons != 0);
    UseUp(Taken::kEvent);
    if (hero) {
        Take(Taken::kEvent, *hero);
        LogLine("players: the opening of floor %d of dungeon %d runs as player %d's", save.floor_id[save.stage_id], save.stage_id, hero->number());
        if (pass || untaken) {
            BeginOwnPass(*hero); // (the rest of this tick of the event; AsTaker, or the untaken tick, ends it)
        }
    }
}

void TownEventIdle() {
    UseUp(Taken::kTownEvent);
}

EventRunStats GetEventRunStats() {
    EventRunStats stats = g_event_runs.said;
    for (int &runs : g_event_runs.once) {
        stats.most_once = runs > stats.most_once ? runs : stats.most_once;
        runs = 0;
    }
    return stats;
}

void ResetChestOpenings(PlayerNo) {
    g_chest_openings = ChestOpenings{};
}

ChestEvent ChestEventNow() {
    const bool runs = FloorEventRuns();
    return ChestEvent{runs, runs && g_chest_openings.givings != g_chest_openings.givings_at_begin, g_chest_openings.opened_before, EventChests()};
}

void HouseEntered(PlayerNo player) {
    g_event_takers.lock_gone = false;
    g_event_takers.begun = WorldSteps();
    Slot(Taken::kTownEvent) = player;
    NoteEventBegins();
    ++PortTownLockChara; // (editloop.cpp EditStepLock)
    LogLine("players: player %d goes in at a house's door from its window", player.number());
}

void TownAsksFor(PlayerNo player) {
    Take(Taken::kEvent, player);
}

// (its things are looked for in the bag of who set it off)
static bool SceneBehindItemOf(std::optional<PlayerNo> asker, int event_no) {
    const bool pass = asker && BeginOwnPass(*asker);
    const bool scene = SceneBehindItem(event_no);
    if (pass) {
        EndOwnPass();
    }
    return scene;
}

bool SpotSceneAsked(bool keeps) {
    constexpr int       kTalk = 1000; // (editloop.cpp EditLoop: whoever is talked to)
    const CScene *const scene = PlaceScene();
    const int           asked = scene != nullptr && scene->event_run != 0 ? scene->event_no : -1;
    const int           before = std::exchange(g_event_takers.spot.asked, asked);
    return keeps && asked >= 0 && asked != before && asked != kTalk && asked != EDIT_LOOP_EVENT_EDIT_EVENT && !Plain() && CurrentPlace() == Place::kTown &&
           PortTownControlMode == EDIT_CONTROL_PLAYER && !story_call::AnyApart() && (SceneOf(asked).story || SceneBehindItemOf(EventTakerNow(), asked)); // (players apart: StoryHeld refuses it)
}

bool HoldSpotScene() {
    PortTownControlMode = EDIT_CONTROL_EVENT;
    g_event_takers.spot.held = HoldEventAsked();
    if (!g_event_takers.spot.held) {
        PortTownControlMode = EDIT_CONTROL_PLAYER;
        return false;
    }
    g_event_takers.cast.Begins(); // (the last scene's cast is not this one's: nobody is out of the picture of the step between)
    return true;
}

void SpotSceneGoes() {
    if (std::exchange(g_event_takers.spot.held, false)) {
        PortTownControlMode = EDIT_CONTROL_PLAYER;
    }
}

std::optional<AskedEvent> PutSceneOff() {
    CScene *const scene = GetMainScene();
    if (PortLoopNo != LOOP_EDIT || scene == nullptr || scene->event_run == 0) {
        return std::nullopt;
    }
    const auto *const with = reinterpret_cast<const unsigned char *>(&scene->event_data);
    scene->event_run = 0;
    PortTownControlMode = EDIT_CONTROL_PLAYER;
    return AskedEvent{scene->event_no, {with, with + sizeof scene->event_data}};
}

bool AskAgain(const AskedEvent &event) {
    CScene *const scene = GetMainScene();
    if (PortLoopNo != LOOP_EDIT || scene == nullptr || scene->event_run != 0 || PortTownControlMode != EDIT_CONTROL_PLAYER || event.with.size() != sizeof scene->event_data) {
        return false;
    }
    scene->event_no = event.event_no;
    std::memcpy(&scene->event_data, event.with.data(), event.with.size());
    scene->event_run = 1;
    return HoldSpotScene();
}

void TakerStart() {
    state::AddPlayerPart("event takes", EventTakesPart);
}

} // namespace coop

using namespace coop;

// MainKeyCore's event check (the game's IsEventRun, moved unchanged into a function): once for each member in its pass, lowest
// first, until one asks an event (the game's own check asks one a tick); the asker is its taker (NoteAsked, passes.cpp). Who is in an
// event of its own is asked last, and only for what is everyone's: with all of them in one, the floor cleared and a monster's scene still start.
void CoopSeamPlayerEventCheck(void (*check)()) {
    if (Plain()) {
        check();
        return;
    }
    // A press asks beside another player's own event as ever: the exit, a gate are everyone's and start (CoopSeamDngEventSetup); an own one
    // begins here at once, so nobody's keys or menu wait a tick for it. One there is no room for, or whose chest, monster or stone
    // another player has, asks nothing.
    bool quiet[kMaxPlayers]{}; // whose look asks nothing: who is in an event, or was till this tick
    for (PlayerNo player : AllPlayers()) {
        quiet[player.row()] = TakeEventEnded(player) || HasEvent(player);
    }
    const std::function<bool(PlayerNo)> only = [&quiet](PlayerNo player) { return !AskedNow().event && !quiet[player.row()] && !Fishes(player); };
    // (Not who shoots at Spheda: a course's floor is cleared already, and a scene of everyone's would call the shot off.)
    const std::function<bool(PlayerNo)> last = [&quiet](PlayerNo player) { return !AskedNow().event && !Shoots(player) && (quiet[player.row()] || HasEvent(player)); };
    // The lesson a monster asks after a blow of Max's: the game hands it to whoever looks first. It is that hero's player's, and waits on the monster
    // while that one is busy; with nobody here as Max it is whoever's.
    CActiveMonster *const         lesson = LessonAsker();
    const std::optional<PlayerNo> hitter = lesson != nullptr ? PlaysHere(1u << HeroId(HeroId::Kind::Max).chr_no()) : std::nullopt;
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            const auto          before = BattleAreaScene->script.event_no;
            CActionChara *const body = MainChara__2;
            const ACTION_ACCELE walks = body != nullptr ? body->accele : ACTION_ACCELE{};
            LessonAside(player && hitter && *player != *hitter ? lesson : nullptr, check);
            // A door is asked by a point of the map, in the scene's own words (CScene::RunEvent), which MainKeyCore would make the floor's event:
            // they are taken back whether it begins or not.
            CScene *const scene = DngMainScene;
            const bool    door = scene->event_run != 0 && IsDoor(scene->event_no);
            const int     asked = door ? scene->event_no : BattleAreaScene->script.event_no;
            if (player && !door && scene->event_run != 0 && TryHolds(*player, scene->event_no)) {
                scene->event_run = 0;
                return;
            }
            if (player && scene->event_run == 0 && asked == before) {
                ReviveCheck(*player);
            }
            if (!player || !OwnEvents() || (!door && asked == before)) {
                return;
            }
            // (A gate another player is just opening is no way on yet: it asks nothing, as a door in somebody's hands.)
            if (!IsOwnEvent(asked) && !(door && EventThingTaken(*player, asked))) {
                return;
            }
            BattleAreaScene->script.event_no = before;
            scene->event_run = door ? 0 : scene->event_run;
            if (EventCanStart(*player) && !EventThingTaken(*player, asked)) {
                BeginEvent(*player, asked);
                return;
            }
            GuideNotRead(asked);
            if (body != nullptr) {
                body->accele = walks; // (a circle's ask stops who stands in it, each tick: none is asked)
            }
        },
        only);
    EachMemberPass(
        [&](std::optional<PlayerNo>) {
            LessonAside(lesson, [check] { QuietEventCheck(check); });
            RedMarkModel->draw_request = false; // (its press asks nothing now)
        },
        last);
    if (lesson != nullptr && lesson->event_no == kHitLesson && lesson->state != ACTIVE_MONSTER_LIVE) {
        lesson->event_no = -1; // (it fell while its hitter was busy: the next one asks again)
        GuideNotRead(kHitLesson);
    }
}

namespace {
// Over a stretch of the place's event: as its script has the weapons put away or shown again, everyone's follow its own player's (HandsFollowScript).
class HandsFollow {
public:
    HandsFollow() : was_(WeaponsAway()), own_(EventTakerNow()) {}
    ~HandsFollow() {
        HandsFollowScript(was_, own_ ? own_ : EventTakerNow());
    }
    HandsFollow(const HandsFollow &) = delete;
    HandsFollow &operator=(const HandsFollow &) = delete;

private:
    bool                    was_;
    std::optional<PlayerNo> own_;
};
} // namespace

// MainKeyCore's event start (the game's EventScriptSetup, moved into a function): in the taker's pass, so its eye view reset,
// its carried item and its footsteps are the taker's body's. An event that did not start is nobody's. The game's RunEvent in it finds
// the event's taker there already (CoopSeamEventStart, in a pass): what is noted as an event begins is noted here.
void CoopSeamDngEventSetup(void (*setup)(SYSTEM_SCRIPT_INFO *), SYSTEM_SCRIPT_INFO *script) {
    const HandsFollow hands; // (a script runs to its first wait as it starts)
    if (OwnEvents()) {
        const std::optional<PlayerNo> asker = EventTakerNow();
        if (asker && IsOwnEvent(script->event_no) && EventCanStart(*asker)) {
            UseUp(Taken::kEvent);
            if (BeginOwnPass(*asker)) { // (asked by no press: a script's own ask)
                BeginEvent(*asker, script->event_no);
                EndOwnPass();
            }
            return;
        }
        // (Everyone's: the floor cleared, a boss's scene, an open gate. A wait would harm the floor (own-event.md): the own events end.)
        LogLine("players: event %d is the floor's own", script->event_no);
        CallEventsOff("an event of everyone's starts");
    }
    NoteChestsBefore();
    const bool taken = !Plain() && TakerOf(Taken::kEvent);
    g_event_takers.ends.Begins(); // (one that nobody took too)
    g_event_takers.scene = false;
    if (taken) { // (a floor's event that goes on in another script starts inside its loop, never here)
        NoteEventBegins();
    }
    if (!Plain() && !InPass() && script->event_no != DNG_EVENT_FLOOR_START) { // (that one's scene: FloorArrives)
        FloorSceneBegins(script->event_no);
    }
    StopRidepodVoices(); // (the game stops its voice as an event starts: everyone's, not the taker's alone)
    const SaveFlags before = FlagsNow();
    AsTaker(Taken::kEvent, Once::kSetup, [&] {
        AsAnswered(script->event_no, [&] { setup(script); });
        return 0;
    });
    g_event_takers.story = g_event_takers.story || (taken && FlagsNow() != before); // (a script runs to its first wait as it starts)
    if (DngStatus.mode != DNG_STATUS_EVENT) {
        UseUp(Taken::kEvent);
    }
}

// RunEvent (event.cpp), first: inside a member's pass the event is that member's (Spheda's shot); outside one, the event the
// place has a taker for starts in the taker's pass (*event_no takes RunEvent's answer: non-zero, started). An event that did
// not start is nobody's.
int CoopSeamEventStart(int (*run)(int, CScene *), int *event_no, CScene *scene) {
    EventBankWanted(); // (its last frame's sound bundle read ahead while it runs, single player too: body_files.cpp HeroBundles)
    NoteChestsBefore();
    NoteEventNumber(*event_no); // (whether its question is a way out: leave.hpp)
    support::TalkScriptStarts();
    if (!InPass()) { // (in its taker's pass it comes through here again)
        NoteArrival(*event_no);
    }
    if (Plain()) {
        g_event_takers.cast.Begins(); // (a place's first event begins in its load, before any player is in it: what it loads says its cast)
        return 0;
    }
    if (EventIn()) {
        return 0; // (a player's own event, as it starts or goes on: event_slot.hpp)
    }
    if (SphedaStarting()) { // (Spheda's step in a player's pass asks it: that player's own, begun here in its slot)
        if (!SphedaStarts(*event_no)) {
            *event_no = 0;
            return 1;
        }
        return 0;
    }
    g_event_takers.files_asked = false;
    if (InPass()) {
        // (An event that has its taker already began outside: the game's RunEvent comes through here again in that one's pass, below,
        // and what was noted of it, whose scene it is and who set it off, stands.)
        if (const std::optional<PlayerNo> player = PassingPlayer(); player && !Slot(Taken::kEvent)) {
            Take(Taken::kEvent, *player);
            NoteEventBegins();
        }
        return 0;
    }
    const bool asked = TakerOf(Taken::kEvent).has_value(); // (a player's own pass asked it: NoteAsked)
    if (const std::optional<TakerNo> door = TakerOf(Taken::kTownEvent); door && !TakerOf(Taken::kEvent)) {
        Take(Taken::kEvent, door->player()); // (the script a door calls as it starts: its player's)
    }
    // A story scene is its hero's, whoever set it off (SD 144; DC1 CoopWorldsHoldStoryEvent, StoryNeedsToan): with the hero's player
    // in the place it runs in that one's pass; with that player elsewhere it is held: not started, nothing marked seen, the place
    // goes on as after an event that did not start. An event that goes on in another script is its hero's there too, and never held.
    const bool goes_on = std::exchange(g_event_takers.goes_on, false);
    if (!goes_on) {
        NoteEventBegins();
    }
    if (CurrentPlace() == Place::kTown && StoryHeld(*event_no, asked && !goes_on)) {
        UseUp(Taken::kEvent);
        *event_no = 0;
        return 1;
    }
    const std::optional<TakerNo> taker = TakerOf(Taken::kEvent);
    if (!taker) {
        return 0;
    }
    if (CurrentPlace() == Place::kTown && HasEvent(taker->player())) {
        CallEventOff(taker->player(), "a scene of theirs starts");
    }
    const int number = *event_no;
    const SaveFlags before = FlagsNow();
    *event_no = AsTaker(Taken::kEvent, Once::kStart, [&] { return run(number, scene); });
    g_event_takers.story = g_event_takers.story || FlagsNow() != before; // (a script runs to its first wait as it starts)
    if (*event_no == 0) {
        UseUp(Taken::kEvent);
    }
    return 1;
}

// _LOAD_MOTION (event_func.cpp), before the read of its file: a script puts motions on a character of the scene. A story's on "the player": the scene has its
// heroes in it by itself, however it began (scene_cast.hpp). A player's own event is no scene of the place's.
void CoopSeamEventMotionFile(int chara_no, const char *pack) {
    if (!EventIn() && pack != nullptr) {
        g_event_takers.cast.Loads(chara_no, pack);
    }
}

// EventLoop (event.cpp), first: the event's tick in its taker's pass (its keys, its script's "player"); the taker is used up
// when the loop says the event is over (anything but going on or a sub mode).
int CoopSeamEventLoop(int (*loop)(), int *request) {
    const HandsFollow hands;
    if (!Plain() && !InPass() && !TakerOf(Taken::kEvent) && FloorListEvent() && !g_event_takers.untaken) {
        // A floor's arrival nobody took: its tick as the game runs it, until the load of the floor in it finds the opening's hero
        // (FloorArrives), whose pass the rest of the tick is (the scene may load its motions there); the next ticks are its taker's.
        g_event_takers.untaken = true; // (loop comes through here again: the game's own lines then, as for any event nobody took)
        *request = loop();
        g_event_takers.untaken = false;
        if (InPass()) {
            EndOwnPass();
        }
        if (*request != EVENT_REQUEST_NONE && *request != EVENT_REQUEST_SUB_MODE) {
            UseUp(Taken::kEvent);
        }
        return 1;
    }
    if (Plain() || InPass() || !TakerOf(Taken::kEvent)) {
        if (Resident()) {
            NoteEventRun();
        }
        if (EventIn()) {
            NoteOnceRun(Once::kLoop); // (a player's own event, in its tick: event_slot.hpp)
        }
        return 0;
    }
    CScene *const scene = PlaceScene();
    const bool    asked = scene != nullptr && scene->event_run != 0; // (a new event, asked before this tick of the loop)
    const SaveFlags before = FlagsNow();
    *request = AsTaker(Taken::kEvent, Once::kLoop, [&] {
        NoteEventRun();
        EndSceneWithNoHero();
        return std::exchange(g_event_takers.let_go, false) ? JumpStays() : loop();
    });
    g_event_takers.ends.HeroLoaded(!SceneSwitchFailed());
    if (!asked && scene != nullptr && scene->event_run != 0) {
        g_event_takers.goes_on = true; // (event.cpp StartEventSyori)
    }
    g_event_takers.story = g_event_takers.story || FlagsNow() != before; // (before the talks end: a flag of their rest is not this event's)
    TalksOfOldScriptEnd();
    if (Jumps(*request) && !g_event_takers.story) {
        const std::optional<PlayerNo> asker = g_event_takers.asker;
        g_event_takers.jumper = asker && InPlace(*asker) ? asker : EventTakerNow();
    }
    if (*request == EVENT_REQUEST_EDIT_MODE) {
        g_event_takers.editor = EventTakerNow();
    }
    // (On a floor another script the event asks for has begun in this same tick, event.cpp EVENT_REQUEST_LOAD_SCRIPT: the event goes on, still its
    // taker's. Dropped, the floor list a special floor's last script asks for in that first stretch was asked in its player's MenuArg and opened in
    // no pass, by the drawn player's: a friend's copy opened that friend's last menu in its place and stayed black, DCO2-NEW-coop-spheda-valley.)
    const bool goes_on = *request == EVENT_REQUEST_LOAD_SCRIPT && CurrentPlace() == Place::kDungeon;
    if (*request != EVENT_REQUEST_NONE && *request != EVENT_REQUEST_SUB_MODE && !goes_on) {
        if (g_event_takers.scene) {
            ForgetDoorPresses(); // (a story's scene behind it was everyone's)
        }
        UseUp(Taken::kEvent);
    }
    return 1;
}

// sgLoopSubGame (subgame.cpp), first: the sub game's tick in its taker's pass (the player whose menu started it); used up when
// the sub game has ended.
int CoopSeamSubGameLoop(int (*loop)(), int *finished) {
    if (Plain() || InPass() || !TakerOf(Taken::kSubGame)) {
        return 0;
    }
    *finished = AsSubGameTaker(loop);
    return 1;
}

// SubGameRunning, GetSubGameNo, sgGetItemOver (subgame.cpp), first: a fishing loaded for a state that is not put yet is nobody's here. And with
// nobody fishing (CoopSeamSubGameOf answers for those) a town's sub game, a race or a buggy ride, is its taker's alone: in another player's pass
// or view none runs, so its walk, menu and quick change go on. No taker yet, or outside every pass: the game's own answer.
int CoopSeamSubGameAside() {
    if (FishingHeld()) {
        return 1;
    }
    if (!OwnFishing() || fisher::First()) {
        return 0;
    }
    const std::optional<PlayerNo> taker = SubGameTakerNow();
    const std::optional<PlayerNo> as = InPass() ? PassingPlayer() : ViewPassPlayer();
    return taker && as && *as != *taker ? 1 : 0;
}

// SHARED, lifetime: tick. What the seam below was just answered: written and read by the one line that asks, never kept.
static int g_sub_game_says = 0;

int CoopSeamSubGameSays() {
    return g_sub_game_says;
}

// The same three, sgGetItemOverReset and sgMenuOpenEnable, next: whose fishing they ask for (DC1 DCO-02, each
// player fishes for itself). In a pass or a view of a player the globals hold that one's own, or none: the game's own answer, so its walk, talk,
// doors, menu, quick change and town HUD are the game's as they stand. Outside them the place asks whether anybody fishes: the lowest fisher's.
int CoopSeamSubGameOf(int (*once)()) {
    const std::optional<PlayerNo> in = fisher::In(), fisher = fisher::First();
    if (!fisher || FishingHeld() || (in && (fisher::Fishes(*in) || OwnFishing()))) {
        return 0;
    }
    fisher::With(*fisher, [&] { g_sub_game_says = once(); });
    return 1;
}

// EditLoop's talk check (the game's block, moved unchanged into a function): once for each member in its pass, lowest first;
// the game's own check asks nothing once the scene runs an event, and the member whose pass asked is its taker. An event that another's press
// asked in this tick (a door) keeps nobody else from a talk; one that nobody's press asked, or this member's own, does.
void CoopSeamTownTalkPass(void (*talk)(CCharacter2 *&), CCharacter2 *&chara) {
    if (Plain()) {
        talk(chara);
        return;
    }
    const std::function<bool(PlayerNo)> only = [](PlayerNo player) {
        const std::optional<TakerNo> asker = TakerOf(Taken::kEvent);
        const bool                   free = !AskedNow().event || (asker && asker->player() != player);
        return free && !Builds(player) && !Fishes(player) && !HasEvent(player);
    };
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            PressAlone(player, *PlaceScene(), [&] {
                talk(chara);
                TalkAsked(player);
            });
        },
        only);
}

// The menus a talk opens that show and ask its player alone. Every other is the place's: the ways out and the race take everyone with them.
static bool IsOwnMenu(int open_type) {
    switch (open_type) {
        case MENU_OPEN_SHOP: return true;
        case MENU_OPEN_SAVE: return true; // (asked by an own event alone at a save point: event_slot.cpp SavesHere)
        case MENU_OPEN_NAME_REGIST:
        case MENU_OPEN_MONSTER_BOOK:
        case MENU_OPEN_USE_ITEM:
        case MENU_OPEN_USE_ITEM_B:
        case MENU_OPEN_MAIN_TOWN_ITEM_OVER:
        case MENU_OPEN_MAIN_DUNGEON_ITEM_OVER: return true;
        default: return false;
    }
}

// EventLoop, as the event's script stopped for this tick, before what it asks is done: 1, the event waits as it stands. A town's own talk
// that asks for what the place has one of goes on as the place's event from here. For another script it waits until no other talk runs in
// this one (a wait nobody else feels), but those that wait to load one themselves; the place's own event waits for none. Then the talks
// left end, by the old script, before the game reads the new one into its buffer: outside every pass, so the event that loads waits this
// one tick (own-event-cut.md). A menu that is its player's own is waited for by the talk alone (event_slot.hpp TalkAsksMenu).
int CoopSeamEventAsks(int request) {
    if (Plain() || CurrentPlace() != Place::kTown) {
        return 0;
    }
    const std::optional<PlayerNo> player = EventScriptOf();
    const bool                    script = request == EVENT_REQUEST_LOAD_SCRIPT;
    const auto still_read = [player] {
        bool any = false;
        for (PlayerNo talks : AllPlayers()) {
            any = any || (talks != player && HasEvent(talks));
        }
        return any;
    };
    if (script && still_read()) {
        if (!player || !TalkWaitsForScript(*player)) {
            g_event_takers.ends_talks = true;
            g_event_takers.loader = player;
            if (!InPass()) { // (an event nobody took: no pass to wait out)
                TalksOfOldScriptEnd();
            }
        }
        if (still_read()) {
            EdEventInfo.command_mode = EVENT_COMMAND_UNK_1; // (the game's own mode that resumes no script and does nothing else)
            return 1;
        }
    }
    if (player && !script && EdEventInfo.command_mode == EVENT_COMMAND_SUB_MODE && IsOwnMenu(MenuArg.open_type)) {
        TalkAsksMenu(*player);
        return 0;
    }
    if (script) {
        EdEventInfo.command_mode = EVENT_COMMAND_RUN;
    }
    // Who picks a floor in the list takes the place along, or a save from it, and a friend's half-done talk would be cut there: Parn paid, and neither
    // the paint nor Parn. So those talks end by their script now, unseen, as they do on a floor.
    if (!script && EdEventInfo.command_mode == EVENT_COMMAND_SUB_MODE && MenuArg.open_type == MENU_OPEN_DNG_TREE_MAP) {
        g_event_takers.ends_half = true;
        if (!InPass()) { // (an event nobody took: no pass to wait out)
            TalksOfOldScriptEnd();
        }
    }
    if (player && (script || EdEventInfo.command_mode == EVENT_COMMAND_SUB_MODE)) {
        g_event_takers.loads = g_event_takers.loads || script;
        TalkToPlace(*player);
    }
    return 0;
}

// EditStep, as the town's own event starts (CEditEvent::StartEvent: a door, a chest, a book): the press's event is over, the
// town's event is its player's from here, until none runs (CoopSeamTownEventStep's answer).
void CoopSeamTownEventBegin() {
    g_event_takers.lock_gone = false;
    if (!Plain()) {
        g_event_takers.begun = WorldSteps();
        Slot(Taken::kTownEvent) = Slot(Taken::kEvent);
        UseUp(Taken::kEvent);
        // (it is no script: RunEvent notes none; the script a door calls begins after it)
        NoteEventBegins();
    }
}

// ... and as it does not start, another town event running (a story door stands for as long as it asks everyone): nobody's. Kept, it made
// its presser the taker of whatever event was asked next, by anyone (Take).
void CoopSeamTownEventAsked() {
    if (!Plain() && g_event_takers.begun != WorldSteps()) {
        UseUp(Taken::kEvent);
    }
}

// The town's lock of the player's control for that event, and its letting go (LockChara, a per-actor value), each the game's
// line moved into a function: in its taker's pass. With no taker, or inside a pass, the line as it is.
// Its player went before its end: the count went with them (TownLockGoes), so its first line after that, the letting go, is nobody's.
void CoopSeamTownEventLock(void (*once)()) {
    if (std::exchange(g_event_takers.lock_gone, false)) {
        return;
    }
    InPassOf(InPass() ? std::nullopt : TownEventTakerNow(), once);
}

// The menu an event opens, in a town or on a floor, holds the world, on every copy. The event asked for it in its player's pass, in that
// player's MenuArg (a view static: each player's own), so it opens, runs, takes its keys and answers there too. Outside a pass
// each copy opened the menu its own drawn player's MenuArg named (player 1's items for player 2's house door), by player 1's
// pad alone, and the copies parted at its close (s9-part-house; a floor's: s9-one-copy-faults).
static std::optional<PlayerNo> EventMenuTaker() {
    if (InPass()) {
        return std::nullopt;
    }
    const std::optional<PlayerNo> door = TownEventTakerNow();
    return door || Plain() ? door : EventTakerNow();
}

static bool EventMenuUp() {
    return PortLoopNo == LOOP_DUNGEON ? DngStatus.mode == DNG_STATUS_EVENT_MENU : PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU;
}

// In the pass of the event's player, around its menu's frame.
static void NoteEventAnswer(bool was_up) {
    const std::optional<PlayerNo> player = InPass() ? PassingPlayer() : OutsidePlayer();
    if (!was_up || EventMenuUp() || !player) {
        return;
    }
    auto &answer = g_event_takers.answer;
    answer.player = player;
    answer.open_type = static_cast<int>(MenuArg.open_type);
    std::ranges::copy(MenuArg.param, answer.param);
    std::ranges::copy(MenuArg.result, answer.result);
}

void coop::PutEventAnswer() {
    const auto &answer = g_event_takers.answer;
    if (!answer.player || !InPlace(*answer.player) || !EventTakerNow() || EventMenuUp()) {
        return;
    }
    InPassOf(answer.player, [&] {
        MenuArg.open_type = static_cast<decltype(MenuArg.open_type)>(answer.open_type);
        std::ranges::copy(answer.param, MenuArg.param);
        std::ranges::copy(answer.result, MenuArg.result);
    });
}

// SHARED, lifetime: floor. The save screen an event's menu opened (taker.hpp), written by the step alone, the same on every copy.
// sum: none: no state is put in while an event's menu is open (state_carry.cpp TownUnserved, PlaceNow), and what it steers, the menu's
// close, is summed as the town's or the floor's own mode.
static SaveScreen g_save_screen;

std::optional<EventAnswer> coop::EventAnsweredFor(bool counts) {
    const bool                    menu = EventMenuUp();
    const std::optional<PlayerNo> taker = menu ? EventMenuTaker() : EventTakerNow();
    const std::optional<PlayerNo> owner = Plain() || (!menu && !SceneShown()) ? std::nullopt : taker ? taker : OutsidePlayer();
    if (!owner || !TickRow(*owner).held.away) {
        g_event_takers.quiet = 0;
        return std::nullopt;
    }
    g_event_takers.quiet += counts && g_event_takers.quiet < lead::kQuietAnswers ? 1 : 0;
    const std::optional<PlayerNo> by = lead::AnswersFor(*owner, g_event_takers.quiet, [](PlayerNo player) {
        return roster::In(player) && InPlace(player) && InLinkGroup(player) && !TickRow(player).held.away;
    });
    if (by && g_save_screen.step == SaveScreenStep::kOpen) { // (its list is its own PC's: nobody else picks in it, it closes)
        g_save_screen.step = SaveScreenStep::kLeft;
        LogLine("players: own save: player %d is not heard: the save screen is left\n", owner->number());
    }
    return by && g_save_screen.step == SaveScreenStep::kNone ? std::optional<EventAnswer>(EventAnswer{*owner, *by}) : std::nullopt;
}

std::optional<PlayerNo> coop::EventMenuPlayer() {
    if (InPass()) {
        return PassingPlayer();
    }
    return OutsidePlayer(); // (whose pad the menu is answered by)
}

bool coop::EventTakerLeft() {
    return g_event_takers.left && !g_event_takers.story; // (a scene goes on for who is left, its own save too)
}

const SaveScreen &coop::SaveScreenNow() {
    return g_save_screen;
}

void coop::SaveScreenTo(SaveScreenStep step, std::optional<PlayerNo> player) {
    g_save_screen.step = step;
    if (step == SaveScreenStep::kNone || player) {
        g_save_screen.player = player;
    }
}

void coop::LeaveSaveScreen(PlayerNo player) {
    if (g_save_screen.step == SaveScreenStep::kOpen && g_save_screen.player == player) {
        g_save_screen.step = SaveScreenStep::kLeft;
    }
}

void coop::ResetSaveScreen(PlayerNo) {
    g_save_screen = SaveScreen{};
}

void CoopSeamTownEventMenuOpen(void (*once)(int), int menu_mode) {
    if (menu_mode == EDIT_LOOP_EDIT_MENU && OwnEditors()) { // (a builder's parts menu: in its pass, with its editor in)
        const std::optional<PlayerNo> builder = PartsMenuOf();
        InPassOf(builder, [&] {
            const BuilderPass in(builder);
            once(menu_mode);
        });
        return;
    }
    InPassOf(EventMenuTaker(), [&] { once(menu_mode); });
}

void CoopSeamTownEventMenu(void (*once)(int &, CCharacter2 *, SubGameInfo *), int &finish, CCharacter2 *chara, SubGameInfo *current_subgame) {
    if (PortTownLoopMode == EDIT_LOOP_EDIT_MENU && OwnEditors()) {
        const std::optional<PlayerNo> builder = PartsMenuOf();
        if (!builder) { // (its builder left the game under it: the menu ends, the town walks on)
            MenuMainExit();
            PortTownLoopMode = EDIT_LOOP_WALK;
            return;
        }
        InPassOf(builder, [&] {
            const BuilderPass in(builder);
            once(finish, chara, current_subgame);
        });
        return;
    }
    InPassOf(EventMenuTaker(), [&] {
        if (g_event_takers.let_go) { // (LetEventMenuGo; closed as the game closes it, TownMenuFrame)
            MenuMainExit();
            SaveScreenTo(SaveScreenStep::kNone);
            PortTownLoopMode = EDIT_LOOP_WALK;
            // (a script's event has its end to come, CoopSeamEventLoop; a house door's own steps end it, with nothing picked: it is over with its menu)
            g_event_takers.let_go = EventTakerNow().has_value();
            return;
        }
        const bool was_up = EventMenuUp();
        once(finish, chara, current_subgame);
        NoteEventAnswer(was_up);
    });
}

void coop::LetEventMenuGo(PlayerNo player) {
    const bool floor = PortLoopNo == LOOP_DUNGEON && DngStatus.mode == DNG_STATUS_EVENT_MENU;
    const bool town = PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU;
    if ((!floor && !town) || g_event_takers.let_go || g_event_takers.story || EventMenuTaker() != player) {
        return;
    }
    g_event_takers.let_go = true;
    LogLine("players: player %d is cut off: their event's menu closes here and the event ends\n", player.number());
}

void coop::TownLockGoes(PlayerNo player) {
    if (!LocksInTownEvent(player) || !BeginOwnPass(player)) {
        return;
    }
    PortTownLockChara = std::max(PortTownLockChara - 1, 0);
    EndOwnPass();
    g_event_takers.lock_gone = true;
    LogLine("players: player %d has the control back: the town's event here is no longer theirs\n", player.number());
}

void coop::HandEventOn(PlayerNo player) {
    const bool script = Slot(Taken::kEvent) == player;
    const bool menu = (PortLoopNo == LOOP_DUNGEON && DngStatus.mode == DNG_STATUS_EVENT_MENU) || (PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU);
    const bool story = g_event_takers.story;
    if (!script || Plain() || g_event_takers.let_go || (menu && !story) || LeaveUnderWay()) {
        return;
    }
    const std::optional<PlayerNo> here = OutsidePlayer();
    if (!here || *here == player || !InPlace(*here) || (story && !swap::Holds(player))) {
        return;
    }
    Slot(Taken::kEvent) = story ? std::nullopt : here;
    if (g_event_takers.asker == player) { // (else its jump would be the absent player's: CoopSeamEventLoop)
        g_event_takers.asker.reset();
    }
    WindowsHandedOn(player);
    LogLine("players: player %d is cut off: their %s here is player %d's to answer\n", player.number(), story ? "scene" : "talk", here->number());
}

void coop::OpenDngEventMenu(void (*own)()) {
    InPassOf(EventMenuTaker(), own);
}

void CoopSeamDngEventMenuKey(void (*once)(int &), int &key) {
    InPassOf(DngStatus.mode == DNG_STATUS_EVENT_MENU ? EventMenuTaker() : std::nullopt, [&] { once(key); });
}

void CoopSeamDngEventMenu(void (*once)(int), int key) {
    InPassOf(EventMenuTaker(), [&] {
        const bool was_up = EventMenuUp();
        once(g_event_takers.let_go ? 1 : key); // (LetEventMenuGo: the frame's own close, as at any menu's end)
        NoteEventAnswer(was_up);
        if (g_event_takers.let_go) {
            SaveScreenTo(SaveScreenStep::kNone);
        }
    });
}

// _ADD_ITEM (event_func.cpp), before its giving: a script gives an item (chest_event.hpp).
void CoopSeamScriptItemGiven() {
    ++g_chest_openings.givings;
    NoteEventGift();
}
