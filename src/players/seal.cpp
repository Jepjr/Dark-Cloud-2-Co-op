// seal.cpp: a floor that limits the hero, with more than one player (seal.hpp). Jep, 2026-12-20.
#include "coop/players/seal.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/ship_battle.hpp"
#include "coop/players/trade.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop::seal {
namespace {

// The one hero a floor of this status lets on, or nothing: no seal of a hero, or both sealed (no floor has that).
std::optional<HeroId> FloorsHero(int status) {
    const bool max = (status & DNG_FLOOR_DISABLE_MAX) != 0, monica = (status & DNG_FLOOR_DISABLE_MONICA) != 0;
    if (max == monica) {
        return std::nullopt;
    }
    return HeroId(max ? HeroId::Kind::Monica : HeroId::Kind::Max);
}

bool Plays(HeroId hero) {
    return PlaysHere(1u << hero.chr_no()).has_value();
}

const char *NameOf(HeroId hero) { // (the mockup's words: the game's own short names)
    return hero.GamesPerson() == HeroId(HeroId::Kind::Max) ? "Max" : "Monica";
}

struct Go {
    PlayerNo      goer;
    std::uint32_t number = 0, floor = 0, ticks = 0;
    bool          taken = false;
};
struct Pick {
    std::optional<Held>    held;
    std::uint32_t          swap_ticks = 0;
    std::optional<Outcome> last;
    std::uint32_t          told_ticks = 0;
    std::optional<Held>    coming;
    std::uint32_t          coming_ticks = 0;
    std::optional<Go>      goes[kMaxPlayers];
};
// SHARED, lifetime: session. The floor list's pick held while the floor's hero's player is asked (its dungeon and floor), and what the last
// one came to; swap_ticks: the clock ticks since its player said swap; told_ticks: since the last one ended; coming: who said it goes there too and is not there yet, with the clock ticks since. goes: this group's called players on their way
// (who called, the call, the floor; taken: its way out is asked). Written in the step and as a frame is taken, on every copy of the group
// alike; carried with the story question's (Bytes). sum: carried.
Pick g_pick;
constexpr std::uint32_t kGoTicks = 60 * 60, kComeTicks = 75 * 60, kToldTicks = 6 * 60; // (DC1's 60 s, 75 s and a note's 6 s, in clock ticks of 60 a second)
// LOCAL, lifetime: process. A row's act before the list's pick asks the floor's seal (OnPickForTest); nothing in a session's play.
void (*g_on_pick_for_test)(int floor) = nullptr;

// The floor's record's place in the save plus one, as a player's word says where it stands (PlayerAway::floor); 0: none.
std::uint32_t FloorPlace(int stage, int floor) {
    CSaveDataDungeon     &save = GetSaveData()->save_dungeon;
    const DNG_FLOOR_SAVE *info = save.GetFloorInfoPtr(stage, floor);
    const std::ptrdiff_t  at = info != nullptr ? info - save.floor_info : -1;
    return at >= 0 && at < SAVE_DUNGEON_FLOOR_NUM ? static_cast<std::uint32_t>(at + 1) : 0;
}

// Whose floor list is open: a floor's event's (a gate's, an arrival's), or a town's event's, whose door opens the list before any dungeon
// is there (event_func.cpp _GOTO_DNG_MAP; Palm Brinks' channel, event 530). The world map's list is no one's here: it runs in its player's
// own menu, on that player's copy alone, and what is held is every copy's.
std::optional<PlayerNo> ListsPlayer() {
    if (CurrentPlace() != Place::kTown) {
        return FloorListEvent() ? EventTakerNow() : std::nullopt;
    }
    if (MenuCommonInfo == nullptr || MenuCommonInfo->open_type != MENU_OPEN_DNG_TREE_MAP) {
        return std::nullopt;
    }
    const std::optional<PlayerNo> door = TownEventTakerNow(); // (an event's menu in a town is its door's taker's, else its event's: taker.cpp EventMenuTaker)
    return door ? door : EventTakerNow();
}

void Decided(std::optional<story_call::Answer> answer, const char *how) {
    const Held held = *g_pick.held;
    const auto state = answer == story_call::Answer::kYes ? story_call::CallState::kTaken : story_call::CallState::kOver;
    story_call::SayCall(held.goer, story_call::Call{held.number, state, held.hero, held.floor});
    if (held.asked && answer != story_call::Answer::kSwap) {
        trade::TakeBack(held.goer); // (the swap's ask ends with its call; a yes that crosses it still trades: trade.cpp PutAnswer)
    }
    if (!SwitchOn(TestSwitch::kSealToldByNumber) || !g_pick.last || g_pick.last->held.number != held.number) {
        g_pick.last = Outcome{held, answer};
        g_pick.told_ticks = 0;
    }
    g_pick.held.reset();
    g_pick.swap_ticks = 0;
    if (answer == story_call::Answer::kYes) {
        g_pick.coming = held;
        g_pick.coming_ticks = 0;
    }
    LogLine("players: seal: player %d's pick (call %u): %s\n", held.goer.number(), static_cast<unsigned>(held.number), how);
}

// A held pick whose swap is agreed: the hero trade across places is asked as soon as it can be, and its refusal is the pick's.
void SwapStep(const Held &held, int *action, int cancel) {
    if (!held.asked) {
        trade::Asked(held.goer, Character::Hero(held.hero));
        g_pick.held->asked = trade::AskOf(held.goer).has_value();
    } else if (!trade::AskOf(held.goer)) {
        Decided(story_call::Answer::kNo, "the swap was refused: it does not go");
        *action = cancel;
    }
}

// The dungeon and floor of a record's place (FloorPlace's other way).
struct StageFloor {
    int stage, floor;
};
std::optional<StageFloor> FloorAt(std::uint32_t place) {
    for (int stage = 0; place != 0 && FloorPlace(stage, 0) != 0; ++stage) {
        for (int floor = 0; FloorPlace(stage, floor) != 0; ++floor) {
            if (FloorPlace(stage, floor) == place) {
                return StageFloor{stage, floor};
            }
        }
    }
    return std::nullopt;
}

// Who plays the hero from here: with another group's yes in, the one it gave the hero to, though the trade runs here only in the field
// (trade.hpp KeeperOf): the Roster still names the one who gave it, who is asked for nothing it can answer.
std::optional<PlayerNo> KeeperNow(HeroId hero) {
    return SwitchOn(TestSwitch::kSealPickRoster) ? roster::PlayerOf(Character::Hero(hero)) : trade::KeeperOf(hero);
}

// Whether a go not taken yet has no call any more: its goer stands on the floor, or its call still asks or was ended by the yes; else the call
// ended another way (its Circle crossed the yes), its goer is not in the session (one named gone elsewhere keeps its words: roster.hpp Leave), or
// the goer calls for something else.
bool CallGone(const Go &go) {
    if (go.taken || SwitchOn(TestSwitch::kSealGoStays)) {
        return false;
    }
    if (!roster::In(go.goer)) {
        return true;
    }
    if (SessionRow(go.goer).away.floor == go.floor) {
        return false;
    }
    const story_call::Call call = story_call::CallOf(go.goer);
    return call.number != go.number || (call.state != story_call::CallState::kAsks && call.state != story_call::CallState::kTaken);
}

// Bytes' words: a player as its number (0: none), a held pick in eight.
void PutHeld(std::vector<std::uint32_t> &words, const std::optional<Held> &held, std::uint32_t more) {
    const std::uint32_t row[8] = {held ? static_cast<std::uint32_t>(held->goer.number()) : 0,
                                   held ? static_cast<std::uint32_t>(held->hero.chr_no()) : 0,
                                   held ? static_cast<std::uint32_t>(held->keeper.number()) : 0,
                                   held ? held->number : 0,
                                   held ? held->floor : 0,
                                   held && held->swaps ? 1u : 0u,
                                   held && held->asked ? 1u : 0u,
                                   more};
    words.insert(words.end(), row, row + 8);
}
bool TakeHeld(const std::uint32_t *row, std::optional<Held> &held) {
    if (row[0] == 0) {
        return true;
    }
    const auto goer = PlayerNo::FromNumber(static_cast<int>(row[0])), keeper = PlayerNo::FromNumber(static_cast<int>(row[2]));
    const auto hero = HeroId::FromChrNo(static_cast<int>(row[1]));
    if (row[0] > kMaxPlayers || row[2] > kMaxPlayers || !goer || !keeper || !hero || row[4] > SAVE_DUNGEON_FLOOR_NUM || row[5] > 1 || row[6] > 1) {
        return false;
    }
    held = Held{*goer, *hero, *keeper, row[3], row[4], row[5] != 0, row[6] != 0};
    return true;
}

} // namespace

std::optional<Held> HeldNow() {
    return g_pick.held;
}

std::optional<Outcome> LastOutcome() {
    return g_pick.told_ticks <= kToldTicks ? g_pick.last : std::nullopt;
}

void OnPickForTest(void (*act)(int floor)) {
    g_on_pick_for_test = act;
}

void ResetPick() {
    g_pick = Pick{};
}

void Goes(PlayerNo keeper, PlayerNo goer, const story_call::Call &call) {
    if (!Going(keeper)) {
        g_pick.goes[keeper.row()] = Go{goer, call.number, call.floor};
    }
}

bool Going(PlayerNo keeper) {
    const std::optional<Go> &go = g_pick.goes[keeper.row()];
    return go && !CallGone(*go);
}

std::optional<Held> GoesFrame(int frame_ticks) {
    if (g_pick.held && (!roster::In(g_pick.held->goer) || !InPlace(g_pick.held->goer) || !ListsPlayer())) {
        Decided(std::nullopt, "its goer is at the list no more: the call is over");
    }
    g_pick.swap_ticks += g_pick.held && g_pick.held->swaps ? static_cast<std::uint32_t>(frame_ticks) : 0;
    if (g_pick.held && g_pick.swap_ticks > kGoTicks && !SwitchOn(TestSwitch::kSealSwapHeld)) { // (while its ask is up the goer's place is held, and the list steps no more)
        trade::TakeBack(g_pick.held->goer);
    }
    g_pick.told_ticks = std::min(g_pick.told_ticks + static_cast<std::uint32_t>(frame_ticks), kToldTicks + 1);
    for (PlayerNo player : AllPlayers()) {
        std::optional<Go> &go = g_pick.goes[player.row()];
        if (!go) {
            continue;
        }
        if (!roster::In(player) || !InPlace(player) || SessionRow(player).away.floor == go->floor) {
            go.reset(); // (gone from here: its own copy follows it)
            continue;
        }
        if (CallGone(*go)) {
            LogLine("players: seal: player %d's go to floor place %u is over with player %d's call %u\n", player.number(), static_cast<unsigned>(go->floor),
                    go->goer.number(), static_cast<unsigned>(go->number));
            go.reset();
            continue;
        }
        // Once its caller stands there: the floor is built once, by who picked it, and who comes loads it as that copy's load record says
        // (link LoadRecordStart). Both at once each began it alone, and the meeting refused the state.
        const std::optional<StageFloor> to = FloorAt(go->floor);
        if (!go->taken && to && SessionRow(go->goer).away.floor == go->floor) {
            go->taken = LeaveForFloor(player, to->stage, to->floor);
        }
        if (!to || ((go->ticks += static_cast<std::uint32_t>(frame_ticks)) > kGoTicks && !SwitchOn(TestSwitch::kSealGoUnlapsed))) {
            story_call::SayAnswer(player, go->goer, go->number, story_call::Answer::kLapsed);
            LogLine("players: seal: player %d's go to floor place %u lapsed\n", player.number(), static_cast<unsigned>(go->floor));
            go.reset();
        }
    }
    if (!g_pick.coming) {
        return std::nullopt;
    }
    const Held held = *g_pick.coming;
    const bool lapsed = story_call::AnswerCodeOf(held.keeper, held.goer, held.number) == story_call::Answer::kLapsed;
    if (!roster::In(held.goer) || !roster::In(held.keeper) || !InPlace(held.goer) || (InPlace(held.keeper) && WorldInField())) {
        g_pick.coming.reset(); // (there; or one of the two is gone, and that is told)
    } else if (lapsed || (g_pick.coming_ticks += static_cast<std::uint32_t>(frame_ticks)) > kComeTicks) {
        LogLine("players: seal: player %d said it goes to player %d's floor and did not come (%s)\n", held.keeper.number(), held.goer.number(),
                lapsed ? "it said so" : "75 s");
        g_pick.coming.reset();
        return held;
    }
    return std::nullopt;
}

void SwapsAgreed() {
    for (PlayerNo player : AllPlayers()) {
        const std::optional<trade::Ask> ask = InPlace(player) ? trade::AskTo(player) : std::nullopt;
        if (!ask || InPlace(ask->asker) || trade::DueNow() || SwitchOn(TestSwitch::kSealSwapUnsaid)) {
            continue;
        }
        const story_call::Call call = story_call::CallOf(ask->asker);
        if (call.state == story_call::CallState::kAsks && call.floor_hero && *call.floor_hero == ask->wants.Person() &&
            story_call::AnswerCodeOf(player, ask->asker, call.number) == story_call::Answer::kSwap) {
            LogLine("players: seal: player %d said swap to call %u: the trade's yes\n", player.number(), static_cast<unsigned>(call.number));
            trade::Heard(player, PlayerTradeInput{TradeSay::kYes, -1});
        }
    }
}

std::vector<unsigned char> Bytes() {
    std::vector<std::uint32_t> words;
    PutHeld(words, g_pick.held, g_pick.swap_ticks);
    PutHeld(words, g_pick.last ? std::optional<Held>(g_pick.last->held) : std::nullopt,
            g_pick.last && g_pick.last->answer ? 1 + static_cast<std::uint32_t>(*g_pick.last->answer) : 0);
    PutHeld(words, g_pick.coming, g_pick.told_ticks);
    words.push_back(g_pick.coming ? g_pick.coming_ticks : 0);
    for (const std::optional<Go> &go : g_pick.goes) {
        const std::uint32_t row[5] = {go ? static_cast<std::uint32_t>(go->goer.number()) : 0, go ? go->number : 0, go ? go->floor : 0, go ? go->ticks : 0,
                                      go && go->taken ? 1u : 0u};
        words.insert(words.end(), row, row + 5);
    }
    std::vector<unsigned char> bytes(kBytes);
    std::memcpy(bytes.data(), words.data(), kBytes);
    return bytes;
}

bool Take(std::span<const unsigned char> bytes, bool put) {
    std::uint32_t words[kBytes / 4];
    if (bytes.size() != kBytes) {
        return false;
    }
    std::memcpy(words, bytes.data(), kBytes);
    Pick                pick;
    std::optional<Held> last;
    if (!TakeHeld(words, pick.held) || !TakeHeld(words + 8, last) || !TakeHeld(words + 16, pick.coming) ||
        words[15] > static_cast<std::uint32_t>(story_call::Answer::kCount)) {
        return false;
    }
    if (last) {
        pick.last = Outcome{*last, words[15] != 0 ? std::optional(static_cast<story_call::Answer>(words[15] - 1)) : std::nullopt};
    }
    pick.swap_ticks = words[7];
    pick.told_ticks = std::min(words[23], kToldTicks + 1);
    pick.coming_ticks = words[24];
    for (int row = 0; row < kMaxPlayers; ++row) {
        const std::uint32_t *const go = words + 25 + 5 * row;
        if (go[0] == 0) {
            continue;
        }
        const auto goer = go[0] <= kMaxPlayers ? PlayerNo::FromNumber(static_cast<int>(go[0])) : std::nullopt;
        if (!goer || go[2] > SAVE_DUNGEON_FLOOR_NUM || go[4] > 1) {
            return false;
        }
        pick.goes[row] = Go{*goer, go[1], go[2], go[3], go[4] != 0};
    }
    if (put) {
        g_pick = pick;
    }
    return true;
}

std::string LateWord(PlayerNo arriver) {
    if (CurrentPlace() != Place::kDungeon || BattleAreaScene == nullptr || SwitchOn(TestSwitch::kSealAskOff)) {
        return {};
    }
    const std::optional<HeroId> hero = FloorsHero(BattleAreaScene->floor_status);
    if (!hero || !Plays(*hero) || SwitchOn(TestSwitch::kSealLateQuiet)) {
        return {};
    }
    const HeroId sealed = *hero == HeroId(HeroId::Kind::Max) ? HeroId(HeroId::Kind::Monica) : HeroId(HeroId::Kind::Max);
    LogLine("players: seal: player %d came late to a floor sealed for hero %d: told its rule\n", arriver.number(), sealed.chr_no());
    return std::string("Sealed floor: ") + NameOf(sealed) + " can fight while " + NameOf(*hero) + " is here.";
}

bool GivesKept(Character hero) {
    if (CurrentPlace() != Place::kDungeon || BattleAreaScene == nullptr || SwitchOn(TestSwitch::kSealKeptBarred)) {
        return false;
    }
    const std::optional<HeroId>   floors = FloorsHero(BattleAreaScene->floor_status);
    const std::optional<PlayerNo> holder = roster::HolderOf(hero);
    return floors && Character::Hero(*floors) == hero && !Plays(*floors) && holder && !roster::CharacterAnywhere(*holder); // (one in, or elsewhere, plays it)
}

void Step(MayChange may) {
    if (CurrentPlace() != Place::kDungeon || BattleAreaScene == nullptr || !WorldInField() || SwitchOn(TestSwitch::kSealGameOwn)) {
        return;
    }
    const std::optional<HeroId> hero = FloorsHero(BattleAreaScene->floor_status);
    if (!hero || Plays(*hero) || trade::DueNow() || trade::ChangeNow()) {
        return;
    }
    const Character floors = Character::Hero(*hero);
    for (PlayerNo player : AllPlayers()) {
        if (InPlace(player) && roster::PersonOf(player) && (roster::CharacterFree(floors, player) || GivesKept(floors)) && may(player, *hero)) {
            LogLine("players: seal: player %d becomes hero %d, the floor's\n", player.number(), hero->chr_no());
            trade::Changes(player, *hero);
            return;
        }
    }
}

void Break(PlayerNo player, CGameDataUsed *scroll) {
    const bool sealed = CurrentPlace() == Place::kDungeon && BattleAreaScene != nullptr && (BattleAreaScene->floor_status & DNG_FLOOR_SEAL_MASK) != 0;
    if (!sealed || scroll->item_no != ITEM_ID_SEAL_BREAKING_SCROLL) {
        LogLine("players: seal: player %d's scroll opens nothing (sealed %d): kept\n", player.number(), sealed ? 1 : 0);
        return;
    }
    CoopGameBreakSeal(scroll, BattleAreaScene);
    LogLine("players: seal: player %d's scroll opens the floor\n", player.number());
}

} // namespace coop::seal

using namespace coop;

void CoopSeamSealSwitch(int *chara_no, int active) {
    if (!SessionOpen() || BattleAreaScene == nullptr || *chara_no == active) {
        return;
    }
    if (ship_battle::KeepsHero()) {
        LogLine("players: ship battle: event 510 asks for hero %d: nobody is switched\n", *chara_no);
        *chara_no = active;
        return;
    }
    if (SwitchOn(TestSwitch::kSealGameOwn)) {
        return;
    }
    const std::optional<HeroId> hero = seal::FloorsHero(BattleAreaScene->floor_status);
    if (hero && hero->chr_no() == *chara_no) { // (any other switch is a story's, its own)
        LogLine("players: seal: the floor's script asks for hero %d, hero %d is there: nobody is switched\n", *chara_no, active);
        *chara_no = active;
    }
}

void CoopSeamSealChange(unsigned short *flags) {
    if (!SessionOpen() || CurrentPlace() != Place::kDungeon || SwitchOn(TestSwitch::kSealGameOwn)) {
        return;
    }
    const std::optional<HeroId> hero = seal::FloorsHero(*flags);
    if (hero && seal::Plays(*hero)) { // (everyone fights: the rule is met)
        *flags &= static_cast<unsigned short>(~(DNG_FLOOR_DISABLE_MAX | DNG_FLOOR_DISABLE_MONICA));
    }
}

// The floor list's pick (seal.hpp Pick; DC1 ForceRefuseApart from_menu): in the step, on every copy of the group at the list.
void CoopSeamSealPick(int *action, int stage, int floor, int jump, int cancel, int none) {
    if (!SessionOpen() || SwitchOn(TestSwitch::kSealAskOff)) {
        return;
    }
    const std::optional<PlayerNo> goer = seal::ListsPlayer();
    DNG_BATTLE_AREA *const        area = menu_GetBattleAreaScene(); // (the list's own table's, in a town too: dngmenu.cpp DngTreeMapInit)
    if (seal::g_pick.held) {
        const seal::Held held = *seal::g_pick.held;
        if (held.asked && !trade::AskOf(held.goer) && trade::KeeperOf(held.hero) == held.goer) { // (its hero is the goer's; the body changes in the floor's field)
            seal::Decided(story_call::Answer::kSwap, "swapped: it goes");
            *action = jump;
            return;
        }
        if (held.swaps && SwitchOn(TestSwitch::kSealSwapHeld)) { // (the twin: nothing but the trade's end ends an agreed swap)
            *action = none;
            seal::SwapStep(held, action, cancel);
            return;
        }
        if (goer != held.goer || seal::FloorPlace(stage, floor) != held.floor) {
            seal::Decided(std::nullopt, "its list or its pointer moved on: the call is over");
            return;
        }
        if (*action == cancel || (held.asked && trade::CancelSaid(held.goer))) { // (while the swap is asked the trade's own window takes the Circle: view trade.cpp)
            seal::Decided(std::nullopt, "taken back by its goer (its Circle)");
            *action = cancel;
            return;
        }
        // The rule met meanwhile (its player here now, or gone, or plays another): the pick goes, and the floor's own rule decides there.
        if (!roster::In(held.keeper) || InPlace(held.keeper) || seal::KeeperNow(held.hero) != held.keeper) {
            seal::Decided(std::nullopt, "its hero's player is here, gone or another's now: it goes");
            *action = jump;
            return;
        }
        if (held.swaps) {
            *action = none;
            if (seal::g_pick.swap_ticks > seal::kGoTicks) {
                seal::Decided(story_call::Answer::kNo, "the swap did not come in a minute: it does not go");
                *action = cancel;
                return;
            }
            seal::SwapStep(held, action, cancel);
            return;
        }
        const std::optional<story_call::Answer> answer = story_call::AnswerCodeOf(held.keeper, held.goer, held.number);
        if (!answer) {
            *action = none; // (it waits; the list's pointer and window stand)
            return;
        }
        if (*answer == story_call::Answer::kSwap) {
            seal::g_pick.held->swaps = true;
            *action = none;
            LogLine("players: seal: player %d's pick (call %u): its swap is agreed\n", held.goer.number(), static_cast<unsigned>(held.number));
            return;
        }
        const bool goes = *answer == story_call::Answer::kYes;
        seal::Decided(answer, goes ? "answered go there too: it goes"
                              : *answer == story_call::Answer::kBusy ? "its player is busy: it does not go"
                                                                     : "answered cancel: it does not go");
        *action = goes ? jump : cancel;
        return;
    }
    if (*action != jump || floor < 0) {
        return;
    }
    if (!goer || area == nullptr) {
        LogLine("players: seal: floor %d of dungeon %d picked at no player's list (place %d): nobody is asked\n", floor, stage, static_cast<int>(CurrentPlace()));
        return;
    }
    if (seal::g_on_pick_for_test != nullptr) {
        seal::g_on_pick_for_test(floor);
    }
    const int                        seal = area->floor_manager.IsSealFloor(floor); // (the game's own: dngfloor.cpp IsSealFloor)
    const std::optional<HeroId>      hero = seal > 0 ? seal::FloorsHero(1 << (seal - 1)) : std::nullopt; // (as the floor's load sets it: dng_event.cpp)
    const std::optional<PlayerNo>    keeper = hero ? seal::KeeperNow(*hero) : std::nullopt;
    if (!hero || seal::Plays(*hero) || !keeper || InPlace(*keeper) || *keeper == *goer) {
        return; // (no seal; someone going plays its hero; nobody does: the floor's rule decides there)
    }
    const std::uint32_t place = seal::FloorPlace(stage, floor);
    if (place != 0 && SessionRow(*keeper).away.floor == place) {
        LogLine("players: seal: player %d picks floor %d, sealed for hero %d's player %d, who stands there: it goes\n", goer->number(), floor,
                hero->chr_no(), keeper->number());
        return;
    }
    const std::uint32_t number = story_call::NextNumber(*goer);
    story_call::SayCall(*goer, story_call::Call{number, story_call::CallState::kAsks, *hero, place});
    seal::g_pick.held = seal::Held{*goer, *hero, *keeper, number, place};
    *action = none;
    LogLine("players: seal: player %d picks floor %d of dungeon %d, only hero %d's: it waits, player %d is asked (call %u)\n", goer->number(), floor, stage,
            hero->chr_no(), keeper->number(), static_cast<unsigned>(number));
}
