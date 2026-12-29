// story_ready.cpp: the ready question at a story door (story_ready.hpp). Jep, 2026-12-17.
#include "coop/sync-story/story_ready.hpp"

#include <bit>
#include <cstring>
#include <iterator>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/free.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/records.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/story_place.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/trade.hpp"
#include "coop/sync-story/game_api.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::sync {
namespace {

// Where the town's door event stands with the question.
enum class Door : std::uint8_t {
    kNone,   // not judged yet, or no door
    kPlain,  // judged: nothing to ask, the game's own door
    kStands, // everyone is asked: its step waits
    kGoes,   // decided: it opens for those who go
    kEnds,   // decided: it does not open
    kCount
};

// SHARED, lifetime: session. The question of those here (a way to a story with players apart is refused: story_call RefusedApart), its
// number (its starter's: story_call NextNumber; 0: none yet), the door it is about, the persons the scene is made for (story_place.hpp,
// party bits), who goes in. way: the question holds a way out (StoryWay), not the town's door.
struct Story {
    session::ReadyTable table;
    std::uint32_t       number = 0;
    Door                door = Door::kNone;
    std::uint32_t       persons = 0;
    wire::PlayerSet     goes;
    bool                way = false;
    bool                stood = false; // the door began by itself (BeginsFrame): it opens from where its opener stands
    // The last way to a story refused as players were apart (Refused): whose, its call's number, and which scene. Who said yes to it and came is in with
    // the same way asked again: no second question. And how long each player here has been on its way by such a yes, in clock ticks (YesWaysFrame).
    struct Refusal {
        std::uint32_t starter = 0, number = 0, scene = 0;
    };
    Refusal       refused;
    std::uint32_t go_ticks[kMaxPlayers] = {};
};
Story g_story;
constexpr std::uint32_t kGoTicks = 60 * 60; // (DC1 coop_worlds.cpp ItemStoryTick kTripTicks, a minute)

// SHARED, lifetime: tick. The words the last StoryFrame told, the same on every copy of the group (TakeStoryTold; each copy shows its own).
std::vector<StoryTold> g_story_told;

// SHARED, lifetime: tick. The start the last StoryFrame came to, the same on every copy of the group (TakeStoryGo).
std::optional<StoryGo> g_story_go;

constexpr std::size_t kStoryBytes = 4 * (3 + kMaxPlayers) + 4 + 1 + 4 + sizeof(wire::PlayerSet::Bits) + 2 + session::ReadyTable::kBytes + story_call::kBytes + seal::kBytes;

wire::PlayerSet Here() {
    wire::PlayerSet here;
    for (PlayerNo player : AllPlayers()) {
        here = InPlace(player) ? here.With(wire::PlayerSet::Of(player)) : here;
    }
    return here;
}

// The session's players but this one: nobody else, nothing to ask (no look at the scene behind it).
bool Alone(PlayerNo player) {
    for (PlayerNo one : AllPlayers()) {
        if (one != player && roster::In(one)) {
            return false;
        }
    }
    return true;
}

void Tell(PlayerNo to, PlayerNo about, StoryWord word) {
    g_story_told.push_back(StoryTold{to, about, word});
    LogLine("story: player %d is told in player %d's row: %s\n", to.number(), about.number(),
            word == StoryWord::kStartedWithout ? "started the story scene without you" : word == StoryWord::kDidNotCome ? "didn't make it"
            : word == StoryWord::kCancelled ? "cancelled the invite" : "waiting for you");
}

// START NOW is offered only while the scene's hero is among those who would go (DC1 CoopWorldsReadyBox): a scene puts its motions on that
// hero's body (players taker.cpp StoryHeld). Nobody plays that hero, or it is nobody's: it runs for anyone.
std::optional<PlayerNo> HeroPlayer() {
    const int person = std::countr_zero(g_story.persons);
    for (PlayerNo player : AllPlayers()) {
        const std::optional<HeroId> hero = roster::PersonOf(player);
        if (g_story.persons != 0 && hero && hero->chr_no() == person) {
            return player;
        }
    }
    return std::nullopt;
}

bool HeroGoes(wire::PlayerSet goes) {
    const std::optional<PlayerNo> hero = HeroPlayer();
    return !hero || goes.Has(*hero);
}

// That hero stands here and would not go: it came in after the question was asked. Then everyone's yes starts nothing: the opener takes
// the question back and asks again.
bool HeroLeftHere(wire::PlayerSet goes) {
    const std::optional<PlayerNo> hero = HeroPlayer();
    return hero && InPlace(*hero) && !goes.Has(*hero);
}

// Why the player cannot be asked now, or nullptr. A trade's question that is there first is answered first; one that comes later waits for
// this one (players free.hpp Question: their order).
const char *BusyWith(PlayerNo player, Question asks = Question::kStory);

// The starter in another place whose call the player answers now: the lowest one still asking that the player has not answered. Never
// while its own group's question asks it (that one first).
std::optional<PlayerNo> CallerOf(PlayerNo player) {
    if (!roster::In(player) || !InPlace(player) || g_story.table.starter() == player || g_story.table.Asked().Has(player) || story_call::WayTo(player) || seal::Going(player)) {
        return std::nullopt; // (on its way to one already: the next call is asked once it is there)
    }
    for (PlayerNo starter : AllPlayers()) {
        const std::optional<story_call::Call> call = story_call::AsksFromAway(starter);
        if (starter != player && call && !call->floor_hero && !story_call::AnswerOf(player, starter, call->number)) {
            return starter;
        }
    }
    return std::nullopt;
}

const char *BusyWith(PlayerNo player, Question asks) {
    if (const char *const busy = NotFree(player, asks); busy != nullptr) {
        return busy;
    }
    return !g_story.table.Asking(player) && (trade::AskTo(player) || trade::AskOf(player)) ? "a hero trade" : nullptr;
}

// The question opens, the starter's door or way held: everyone here (nobody is apart: RefusedApart first). Its number is the starter's
// next, said as its word, so a call of the starter still asking is over and no number comes round again.
bool AskEveryone(PlayerNo starter, unsigned persons, bool way, std::uint32_t scene) {
    if (!g_story.table.Open(session::ReadyKind::kStoryStart, starter, Here())) {
        return false;
    }
    const Story::Refusal &was = g_story.refused;
    for (PlayerNo player : AllPlayers()) {
        if (was.starter == static_cast<std::uint32_t>(starter.number()) && was.number == story_call::CallOf(starter).number && was.scene == scene &&
            g_story.table.Asking(player) && BusyWith(player) == nullptr && story_call::AnswerOf(player, starter, was.number).value_or(false)) {
            g_story.table.Answer(player, true);
            LogLine("story: player %d said yes to this scene from another place: it is not asked again\n", player.number());
        }
    }
    g_story.number = story_call::NextNumber(starter);
    story_call::SayCall(starter, story_call::Call{g_story.number, story_call::CallState::kOver});
    g_story.persons = persons;
    g_story.goes = {};
    g_story.door = Door::kStands;
    g_story.way = way;
    return true;
}

// A way to a story scene with players apart (story_call RefusedApart), the scene noted for who says yes to it.
bool Refused(PlayerNo starter, int key, std::uint32_t scene, const story_call::Start &start) {
    if (!story_call::RefusedApart(starter, key, start)) {
        return false;
    }
    g_story.refused = Story::Refusal{static_cast<std::uint32_t>(starter.number()), story_call::CallOf(starter).number, scene};
    return true;
}

// The door's event, once its place is named and before anyone moves: judged once; a story scene still to come there asks everyone.
void StoryDoorJudged(int event_result) {
    const bool runs = EditEvent.state == EDIT_EVENT_STATE_RUNNING && EditEvent.type == EDIT_EVENT_TYPE_DOOR;
    if (!runs || g_story.way) {
        g_story.door = g_story.table.IsOpen() || g_story.way ? g_story.door : Door::kNone; // (an open one closes in StoryFrame: its door is gone)
        return;
    }
    const std::optional<PlayerNo> opener = TownEventTakerNow();
    if (g_story.door != Door::kNone || !opener || event_result != EDIT_EVENT_RESULT_CONTINUE || EditEvent.step != EDIT_DOOR_STEP_APPROACH) {
        return;
    }
    g_story.door = Door::kPlain;
    g_story.stood = story_call::BeginningOf(*opener).has_value();
    CScene *const scene = GetMainScene();
    if (Alone(*opener) || scene == nullptr || (EditEvent.data.event.flag & FUNC_EVENT_CLOSE_DOOR) != 0 ||
        EditEvent.data.event.point_no > 0) { // (a shut door, or an event of this place's own)
        return;
    }
    const bool                    out = std::strcmp(EditEvent.data.event.target, "exit") == 0;
    const int                     map = out ? scene->GetMainMapNo() : SearchMapNo(EditEvent.map_name);
    const std::optional<unsigned> persons = StoryBehind(*opener, map, out);
    const std::uint32_t behind = static_cast<std::uint32_t>(map) * 2 + (out ? 1 : 0);
    const story_call::Start start{story_call::Start::Kind::kDoor, {static_cast<std::int32_t>(DoorName(EditEvent.data)), out ? 1 : 0}, PlaceHere(*opener)};
    if (g_story.stood && !persons) {
        g_story.door = Door::kEnds; // (its scene was seen meanwhile: nobody is taken into a house for nothing)
        return;
    }
    if (persons && Refused(*opener, -1000 - map, behind, start)) {
        g_story.door = Door::kEnds; // (it does not open: StoryDoorHeld ends its event, nobody moved)
        return;
    }
    if (g_story.stood && story_call::AnyApart()) { // (who is apart said no: without the scene's hero nothing starts, as START NOW is not offered then)
        g_story.persons = *persons;
        if (const std::optional<PlayerNo> hero = HeroPlayer(); hero && !InPlace(*hero)) {
            story_call::NoteNeed(-1000 - map, *persons, *opener);
            g_story.door = Door::kEnds;
            return;
        }
    }
    if (persons && !Here().Without(wire::PlayerSet::Of(*opener)).empty() && AskEveryone(*opener, *persons, false, behind)) {
        LogLine("story: question %u: player %d's door stands until everyone here answered\n", static_cast<unsigned>(g_story.number), opener->number());
    }
}

void ResetStory() {
    g_story = Story{};
    story_call::Reset();
}

// A player's word to a call from another place (CallerOf), its answer said as its own word: a yes is told where its starter waits.
void CallAnswered(const StorySay &one) {
    const session::ReadySay       say = one.word.say;
    const std::optional<PlayerNo> starter = CallerOf(one.player);
    if (!starter || (say != session::ReadySay::kYes && say != session::ReadySay::kNo) || one.word.number != story_call::CallOf(*starter).number) {
        return;
    }
    const bool yes = say == session::ReadySay::kYes;
    story_call::SayAnswer(one.player, *starter, one.word.number, yes);
    LogLine("story: player %d answers player %d's call %u from another place: %s\n", one.player.number(), starter->number(),
            static_cast<unsigned>(one.word.number), yes ? "yes" : "no");
    if (yes) {
        Tell(one.player, *starter, StoryWord::kWaitingForYou);
    }
}

// Who said yes to a story call goes to its starter (DC1 coop_worlds.cpp StoryTripGo, StoryTripDoor), on every copy of its group and, once it has left, on its own:
// and to one who is on its own way once that one is there. A starter who moves on ends its call (CallsOver), and who was on its way stays where it is. A minute without coming to it gives the way up: said
// as its answer, so the starter's call ends.
void YesWaysFrame(int frame_ticks) {
    for (PlayerNo player : AllPlayers()) {
        std::uint32_t                &ticks = g_story.go_ticks[player.row()];
        const std::optional<PlayerNo> starter = story_call::WayTo(player);
        if (!starter || !InPlace(player)) {
            ticks = starter ? ticks : 0;
            continue;
        }
        ticks += static_cast<std::uint32_t>(frame_ticks);
        if (ticks > kGoTicks) {
            ticks = 0;
            story_call::SayAnswer(player, *starter, story_call::CallOf(*starter).number, story_call::Answer::kLapsed);
            LogLine("story: player %d did not come to player %d in a minute: it stays where it is\n", player.number(), starter->number());
        } else if (!story_call::WayTo(*starter)) {
            Follow(player, *starter);
        }
    }
}

// What a starter asked for while players were apart begins by itself, once who said yes is here and it is free itself (DC1 coop_worlds.cpp:23043: the
// door waits for the free walk): the same start again, which asks nobody who said yes (AskEveryone).
void BeginsFrame() {
    for (PlayerNo starter : AllPlayers()) {
        if (!InPlace(starter)) {
            continue;
        }
        const std::uint32_t at = PlaceHere(starter);
        const bool          free = FieldAlone() && !LeaveUnderWay() && !g_story.table.IsOpen() && BusyWith(starter) == nullptr;
        if (story_call::BeginningOf(starter) && free) {
            story_call::BeginsOver(starter); // (it ended, or never came to its scene)
        }
        const std::optional<story_call::Start> due = story_call::DueOf(starter);
        if (!due || at == 0) {
            continue;
        }
        bool ready = free;
        for (PlayerNo player : AllPlayers()) { // (a yes counts while its player could be asked: AskEveryone)
            const bool comes = InPlace(player) && story_call::AnswerOf(player, starter, story_call::CallOf(starter).number).value_or(false);
            ready = ready && (!comes || BusyWith(player) == nullptr);
        }
        if (due->at != at) {
            LogLine("story: player %d left the place it asked in: its start is dropped\n", starter.number());
            story_call::BeginsOver(starter);
        } else if (ready) {
            story_call::Begins(starter);
            const bool begun = BeginStart(starter, *due);
            LogLine("story: what player %d asked for %s\n", starter.number(), begun ? "begins by itself: who said yes is here" : "is not here to begin: it asks again itself");
            if (!begun) {
                story_call::BeginsOver(starter);
            }
            return; // (one at a time)
        }
    }
}

// The goer whose floor's call the player answers now (seal.hpp: a floor only the player's hero may enter), in another place or at the world map
// in this one: the lowest one still asking that the player has not answered.
std::optional<PlayerNo> FloorCallerOf(PlayerNo player) {
    const bool here = roster::In(player) && InPlace(player);
    for (PlayerNo goer : AllPlayers()) {
        const std::optional<story_call::Call> call = seal::AsksHere(goer) ? story_call::CallOf(goer) : story_call::AsksFromAway(goer);
        if (here && goer != player && call && call->floor_hero && trade::KeeperOf(*call->floor_hero) == player &&
            !story_call::AnswerCodeOf(player, goer, call->number)) {
            return goer;
        }
    }
    return std::nullopt;
}

// Why the player cannot answer a floor's call now, or nullptr: also a fallen one, whose own box is up (view down_box.cpp): it goes nowhere
// and trades no hero until it is up.
const char *BusyForFloor(PlayerNo player) {
    return BusyWith(player, Question::kFloorCall);
}

// A floor's call, in the step on every copy of the asked one's group: a busy player's answer is said at once (DC1 CallFree, its answer 2:
// "is busy right now"); a word the player said to it is its answer.
void FloorCalls(std::span<const StorySay> said, int frame_ticks) {
    for (PlayerNo player : AllPlayers()) {
        const std::optional<PlayerNo> goer = FloorCallerOf(player);
        if (!goer) {
            continue;
        }
        const std::uint32_t number = story_call::CallOf(*goer).number;
        std::optional<story_call::Answer> answer;
        const char *busy = g_story.table.Asked().Has(player) || g_story.table.starter() == player ? "a story question"
                           : seal::Going(player) || story_call::WayTo(player)                             ? "its way to another place"
                                                                                                          : BusyForFloor(player);
        if (busy != nullptr) {
            answer = story_call::Answer::kBusy;
            LogLine("story: player %d is busy (%s) for player %d's floor call %u: so answered\n", player.number(), busy, goer->number(), static_cast<unsigned>(number));
        }
        for (const StorySay &one : said) {
            if (answer || one.player != player || one.word.number != number) {
                continue;
            }
            answer = one.word.say == session::ReadySay::kYes    ? std::optional(story_call::Answer::kYes)
                     : one.word.say == session::ReadySay::kSwap ? std::optional(story_call::Answer::kSwap)
                     : one.word.say == session::ReadySay::kNo   ? std::optional(story_call::Answer::kNo)
                                                                : std::nullopt;
        }
        if (answer) {
            story_call::SayAnswer(player, *goer, number, *answer);
            LogLine("story: player %d answers player %d's floor call %u: %d\n", player.number(), goer->number(), static_cast<unsigned>(number), static_cast<int>(*answer));
            if (*answer == story_call::Answer::kYes) {
                seal::Goes(player, *goer, story_call::CallOf(*goer));
            }
        }
    }
    for (const seal::Held &late : seal::GoesFrame(frame_ticks)) {
        Tell(late.goer, late.keeper, StoryWord::kDidNotCome);
    }
}

} // namespace

void StoryStart() {
    static constexpr WholeRecord kRecords[] = {{"g_story", Lifetime::kSession, ResetStory}}; // (of no player's leave: StoryFrame sees who is gone)
    AddWholeRecords(kRecords, static_cast<int>(std::size(kRecords)));
    ResetStory();
}

std::optional<wire::PlayerSet> StoryDoorStepped(int event_result) {
    if (DoorGoer(event_result)) { // (asked first: the game has ended its event on this very step, CEditEvent::Step)
        const bool goes = g_story.door == Door::kGoes;
        g_story.door = Door::kNone;
        return goes ? std::optional<wire::PlayerSet>(g_story.goes) : std::nullopt;
    }
    StoryDoorJudged(event_result);
    return std::nullopt;
}

// (begun with the door's first step; the game ends it as the door opens)
static void StopDoorCamera() {
    CScene *const scene = GetMainScene();
    if (auto *camera = scene != nullptr ? static_cast<CCameraControl *>(scene->GetCamera(scene->active_camera)) : nullptr; camera != nullptr) {
        camera->CancelRotBack();
    }
}

bool StoryDoorHeld(int &event_result) {
    if (EditEvent.state != EDIT_EVENT_STATE_RUNNING || g_story.way) {
        return false; // (its door is gone: StoryFrame closes the question, StoryDoorStepped forgets the door)
    }
    if (g_story.door == Door::kGoes && g_story.stood && EditEvent.step == EDIT_DOOR_STEP_APPROACH) {
        // It opens where it is: its opener walks meanwhile, and nobody is moved before the fade (DC1 coop_worlds.cpp:19346). The game's step here
        // slides the player to the door from wherever it stands (editevent.cpp:216-251).
        g_story.stood = false;
        EditEvent.step = EDIT_DOOR_STEP_OPEN;
        EditEvent.count = 0;
        StopDoorCamera();
        return false;
    }
    if (g_story.door == Door::kStands) {
        event_result = EDIT_EVENT_RESULT_CONTINUE;
        return true;
    }
    if (g_story.door != Door::kEnds) {
        return false;
    }
    g_story.door = Door::kNone;
    StopDoorCamera();
    event_result = EDIT_EVENT_RESULT_END;
    return true;
}

void StoryFrame(std::span<const StorySay> said, int frame_ticks) {
    session::ReadyTable          &table = g_story.table;
    const std::optional<PlayerNo> starter = table.starter();
    g_story_told.clear();
    g_story_go.reset();
    if (g_story.way && !g_story.table.IsOpen() && !LeaveAsked()) {
        StoryWayTaken(); // (its goer's way out ended before the link read the answer: an event skipped, its player gone)
    }
    std::uint32_t at = 0;
    for (PlayerNo player : AllPlayers()) {
        at = at == 0 ? PlaceHere(player) : at;
    }
    for (const story_call::NotCome &late : story_call::CallsOver(at)) {
        Tell(late.starter, late.player, StoryWord::kDidNotCome);
    }
    for (const story_call::NotCome &call : story_call::TakeCancelled()) {
        Tell(call.player, call.starter, StoryWord::kCancelled);
    }
    for (const StorySay &one : said) {
        CallAnswered(one);
    }
    YesWaysFrame(frame_ticks);
    BeginsFrame();
    FloorCalls(said, frame_ticks);
    if (g_story.door == Door::kGoes && !g_story.way && !TownEventTakerNow()) {
        g_story.door = Door::kEnds; // (its opener left between the decision and the open door: nobody's door opens for nobody)
    }
    if (!starter) {
        return;
    }
    const bool starter_left = !InPlace(*starter) || (g_story.way ? LeaveAsked() != starter
                                                                 : TownEventTakerNow() != starter || EditEvent.state != EDIT_EVENT_STATE_RUNNING);
    if (starter_left) {
        table.Left(*starter);
    }
    for (PlayerNo player : AllPlayers()) {
        if (player == *starter || !table.Asked().Has(player)) {
            continue;
        }
        if (!InPlace(player)) {
            table.Left(player);
        } else if (const char *busy = BusyWith(player); busy != nullptr) {
            table.QuestionWaits(player, busy);
        } else {
            table.QuestionComesUp(player);
        }
    }
    session::ReadyPick pick = session::ReadyPick::kNone;
    for (const StorySay &one : said) {
        const session::ReadySay say = one.word.say;
        if (one.word.number != g_story.number || (one.player != *starter && !table.Asked().Has(one.player))) {
            continue; // (an older question's word, late; or a call's answer: CallAnswered)
        }
        if (one.player != *starter) {
            if (say == session::ReadySay::kYes || say == session::ReadySay::kNo) {
                table.Answer(one.player, say == session::ReadySay::kYes);
            }
        } else if (say == session::ReadySay::kStartNow || say == session::ReadySay::kCancel) {
            pick = say == session::ReadySay::kCancel ? session::ReadyPick::kCancel : session::ReadyPick::kStartNow;
        }
    }
    const wire::PlayerSet goes = table.Accepted().With(wire::PlayerSet::Of(*starter)).Only(Here()); // (who goes: who said yes and is here)
    table.Buttons(true, HeroGoes(goes));
    if (pick == session::ReadyPick::kStartNow && !table.OffersStartNow()) {
        OwnRow(*starter).ready.over = false; // (refused as it came: the opener's box, where it is, takes keys again)
    }
    if (pick != session::ReadyPick::kCancel && !starter_left && table.Accepted() == table.Asked() && HeroLeftHere(goes)) {
        return;
    }
    const wire::PlayerSet        asked = table.Asked();
    const session::ReadyDecision decision = table.Decide(pick);
    if (decision.outcome == session::ReadyOutcome::kWaiting) {
        return;
    }
    const bool starts = decision.outcome != session::ReadyOutcome::kCancel;
    g_story.goes = decision.goes.Only(Here()); // (who is not here does not go: a scene starts with those at its door)
    g_story.door = starts ? Door::kGoes : Door::kEnds;
    if (starts) {
        g_story_go = StoryGo{*starter, g_story.goes};
    }
    for (PlayerNo player : AllPlayers()) {
        if (starts && asked.Has(player) && !g_story.goes.Has(player) && InPlace(player)) {
            Tell(player, *starter, StoryWord::kStartedWithout);
        }
    }
}

WayAsk StoryWay(PlayerNo goer, wire::PlayerSet &goes) {
    if (!g_story.way) {
        if (Refused(goer, -2000 - goer.number(), LeaveScene(), LeaveStart(goer))) {
            goes = {};
            return WayAsk::kEnds; // (it does not go: nobody moves)
        }
        const bool alone = Here().Without(wire::PlayerSet::Of(goer)).empty();
        if (alone || !AskEveryone(goer, 0, true, LeaveScene())) { // (nobody here to ask; another's question first: it asks again)
            goes = Here();
            return alone ? WayAsk::kGoes : WayAsk::kAsks;
        }
        LogLine("story: question %u: player %d's way out stands until everyone here answered\n", static_cast<unsigned>(g_story.number), goer.number());
        return WayAsk::kAsks;
    }
    if (g_story.door == Door::kGoes) {
        goes = g_story.goes;
        return WayAsk::kGoes;
    }
    return g_story.door == Door::kEnds ? WayAsk::kEnds : WayAsk::kAsks;
}

void StoryWayTaken() {
    if (g_story.way && !g_story.table.IsOpen()) {
        g_story.way = false;
        g_story.door = Door::kNone;
        g_story.goes = {};
    }
}

const session::ReadyTable &StoryTable() {
    return g_story.table;
}

std::uint32_t StoryNumber() {
    return g_story.number;
}

bool StoryAsks(PlayerNo player) {
    return g_story.table.starter() == player || g_story.table.Asking(player) || (CallerOf(player) && BusyWith(player) == nullptr);
}

std::optional<PlayerNo> StoryAskerOf(PlayerNo player) {
    const std::optional<PlayerNo> caller = CallerOf(player);
    return caller ? caller : g_story.table.starter();
}

std::optional<PlayerNo> FloorAskerOf(PlayerNo player) {
    const std::optional<PlayerNo> goer = FloorCallerOf(player);
    return goer && !StoryAsks(player) && BusyForFloor(player) == nullptr ? goer : std::nullopt;
}

std::uint32_t StoryNumberOf(PlayerNo player) {
    const std::optional<PlayerNo> caller = CallerOf(player);
    return caller ? story_call::CallOf(*caller).number : g_story.number;
}

std::vector<StoryTold> TakeStoryTold() {
    return std::exchange(g_story_told, {});
}

std::optional<StoryGo> TakeStoryGo() {
    return std::exchange(g_story_go, std::nullopt);
}

std::vector<unsigned char> StoryBytes() {
    std::vector<unsigned char> bytes(kStoryBytes);
    wire::Writer               w(bytes.data(), bytes.size());
    w.put(g_story.number);
    w.put(static_cast<std::uint8_t>(g_story.door));
    w.put(g_story.persons);
    w.put(g_story.goes.bits());
    w.put(static_cast<std::uint8_t>(g_story.way ? 1 : 0));
    w.put(static_cast<std::uint8_t>(g_story.stood ? 1 : 0));
    w.put(g_story.refused.starter);
    w.put(g_story.refused.number);
    w.put(g_story.refused.scene);
    for (std::uint32_t ticks : g_story.go_ticks) {
        w.put(ticks);
    }
    g_story.table.Write(w);
    const std::vector<unsigned char> calls = story_call::Bytes();
    w.bytes(calls.data(), calls.size());
    const std::vector<unsigned char> picks = seal::Bytes();
    w.bytes(picks.data(), picks.size());
    return bytes;
}

bool TakeStory(std::span<const unsigned char> bytes, bool put) {
    wire::Reader r("story question", bytes.data(), bytes.size());
    Story        story;
    story.number = r.take<std::uint32_t>("story number"); // (any)
    story.door = static_cast<Door>(r.index(r.take<std::uint8_t>("story door"), static_cast<std::size_t>(Door::kCount), "story door"));
    story.persons = r.take<std::uint32_t>("story persons"); // (any: bits of persons)
    const auto goes = wire::PlayerSet::FromBits(r.take<wire::PlayerSet::Bits>("story goes"));
    story.way = r.index(r.take<std::uint8_t>("story way"), 2, "story way") != 0;
    story.stood = r.index(r.take<std::uint8_t>("story stood"), 2, "story stood") != 0;
    story.refused.starter = static_cast<std::uint32_t>(r.index(r.take<std::uint32_t>("refused starter"), kMaxPlayers + 1, "refused starter"));
    story.refused.number = r.take<std::uint32_t>("refused number"); // (any)
    story.refused.scene = r.take<std::uint32_t>("refused scene");   // (any: a name)
    for (std::uint32_t &ticks : story.go_ticks) {
        ticks = r.take<std::uint32_t>("way's ticks"); // (any: past the minute it is given up)
    }
    const auto                 table = session::ReadyTable::Read(r);
    const unsigned char *const calls = r.bytes(story_call::kBytes, "story calls");
    const unsigned char *const picks = r.bytes(seal::kBytes, "floor picks");
    if (!table || !goes || calls == nullptr || picks == nullptr || !r.done("story question: its end") || !story_call::Take({calls, story_call::kBytes}, false) ||
        !seal::Take({picks, seal::kBytes}, false)) {
        return false;
    }
    if (!put) {
        return true;
    }
    (void)story_call::Take({calls, story_call::kBytes}); // (both read whole above)
    (void)seal::Take({picks, seal::kBytes});
    story.table = *table;
    story.goes = *goes;
    g_story = story;
    for (PlayerNo player : AllPlayers()) {
        OwnRow(player).ready.over = false; // (a word said here before the copy was apart never came: its box takes keys again)
    }
    return true;
}

} // namespace coop::sync
