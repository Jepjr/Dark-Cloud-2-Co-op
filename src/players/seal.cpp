// seal.cpp: a floor that limits the hero, with more than one player (seal.hpp). Jep, 2026-12-20.
#include "coop/players/seal.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <optional>
#include <utility>

#include "coop/core/log_line.hpp"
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
enum class Verdict : std::uint32_t { kNone, kGoes, kStays, kCount };
struct Pick {
    std::optional<Held>    held;
    std::uint32_t          swap_ticks = 0;
    std::optional<Outcome> last;
    std::uint32_t          told_ticks = 0;
    std::optional<Held>    coming;
    std::uint32_t          coming_ticks = 0;
    std::uint32_t          asks = 0;
    Verdict                verdict = Verdict::kNone;
    bool                   own = false;
    std::optional<Go>      go;
};
// SHARED, lifetime: session. By the player's row. Its own pick on a floor list, held while the floor's hero's player is asked (its dungeon and floor), and what the last
// one came to; swap_ticks: the clock ticks since its player said swap; told_ticks: since the last one ended; coming: who said it goes there too and is not there yet, with the clock ticks since;
// asks: how many picks it has asked with; verdict: what its list does with the last one, once it is held no more; own: that list was the world map's. go: that player, called, on its way
// (who called, the call, the floor; taken: its way out is asked). Written in the step and as a frame is taken, on every copy of the group
// alike; carried with the story question's (Bytes). sum: carried.
Pick g_picks[kMaxPlayers];
constexpr std::uint32_t kGoTicks = 60 * 60, kComeTicks = 75 * 60, kToldTicks = 6 * 60; // (DC1's 60 s, 75 s and a note's 6 s, in clock ticks of 60 a second)
// LOCAL, lifetime: process. A row's act before the list's pick asks the floor's seal (OnPickForTest); nothing in a session's play.
void (*g_on_pick_for_test)(int floor) = nullptr;

// Whose floor list is open: a floor's event's (a gate's, an arrival's), or a town's event's, whose door opens the list before any dungeon
// is there (event_func.cpp _GOTO_DNG_MAP; Palm Brinks' channel, event 530). The world map's list is no one's here: it runs in its player's
// own menu, on that player's copy alone (Held::own).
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

Pick &PickRow(PlayerNo goer) {
    return g_picks[goer.row()];
}

// The goer's pick is held no more: its call is over, and its list does as the verdict says.
void Decided(PlayerNo goer, std::optional<story_call::Answer> answer, Verdict verdict, const char *how) {
    Pick      &pick = PickRow(goer);
    const Held held = *pick.held;
    const auto state = answer == story_call::Answer::kYes ? story_call::CallState::kTaken : story_call::CallState::kOver;
    story_call::SayCall(goer, story_call::Call{held.number, state, held.hero, held.floor});
    if (held.asked && answer != story_call::Answer::kSwap) {
        trade::TakeBack(goer); // (the swap's ask ends with its call; a yes that crosses it still trades: trade.cpp PutAnswer)
    }
    pick.last = Outcome{held, answer};
    pick.told_ticks = 0;
    pick.held.reset();
    pick.swap_ticks = 0;
    pick.verdict = verdict;
    if (answer == story_call::Answer::kYes) {
        pick.coming = held;
        pick.coming_ticks = 0;
    }
    LogLine("players: seal: player %d's pick (call %u): %s\n", goer.number(), static_cast<unsigned>(held.number), how);
}

// Who is asked for the goer's floor: the hero's player. Nobody where it goes with the goer (an event's list takes everyone here in; the world map's
// its own player alone, so there one beside the goer is asked too), where it stands on that floor already, or where nobody plays the hero.
// With another group's yes in, that is the one it gave the hero to, though the trade runs here only in the field (trade.hpp KeeperOf): the Roster
// still names the one who gave it, who is asked for nothing it can answer.
std::optional<PlayerNo> WhoIsAsked(PlayerNo goer, HeroId hero, std::uint32_t place, bool own) {
    const std::optional<PlayerNo> keeper = trade::KeeperOf(hero);
    if (!keeper || *keeper == goer || !roster::In(*keeper) || (!own && (Plays(hero) || InPlace(*keeper))) ||
        (place != 0 && !InPlace(*keeper) && SessionRow(*keeper).away.floor == place)) {
        return std::nullopt;
    }
    return keeper;
}

// Whether the goer is at the list it picked on still.
bool AtItsList(const Held &held) {
    return roster::In(held.goer) && InPlace(held.goer) && (held.own ? TickRow(held.goer).held.menu : ListsPlayer() == held.goer);
}

// The hero is the goer's: the trade is agreed. The bodies change in the field, once the goer's menu is closed (SwapGoes).
bool Swapped(const Held &held) {
    const std::optional<trade::Due> due = trade::DueNow();
    const auto                      both = [&](PlayerNo one, PlayerNo two) { return due && due->first == one && due->second == two; };
    return held.asked && !trade::AskOf(held.goer) &&
           (trade::KeeperOf(held.hero) == held.goer || both(held.goer, held.keeper) || both(held.keeper, held.goer));
}

// A held pick, once for every frame the group takes (a held frame of the world's too: a goer alone in its place stands in its menu).
void HeldFrame(PlayerNo goer, int frame_ticks) {
    Pick      &pick = PickRow(goer);
    const Held held = *pick.held;
    if (!AtItsList(held)) {
        Decided(goer, std::nullopt, Verdict::kNone, "its goer is at the list no more: the call is over");
        return;
    }
    if (Swapped(held)) {
        Decided(goer, story_call::Answer::kSwap, Verdict::kGoes, "swapped: it goes");
        return;
    }
    if (held.asked && trade::CancelSaid(goer)) { // (while the swap is asked the trade's own window takes the Circle: view trade.cpp)
        Decided(goer, std::nullopt, Verdict::kStays, "taken back by its goer (its Circle)");
        return;
    }
    const std::optional<PlayerNo> keeper = WhoIsAsked(goer, held.hero, held.floor, held.own);
    if (!keeper) {
        Decided(goer, std::nullopt, Verdict::kGoes, "its hero's player is here or gone: it goes");
        return;
    }
    if (*keeper != held.keeper) { // (the call names the hero, so its new player has it already: no other number)
        if (held.asked) {
            trade::TakeBack(goer);
        }
        pick.held->keeper = *keeper;
        pick.held->swaps = pick.held->asked = false;
        pick.swap_ticks = 0;
        LogLine("players: seal: player %d's pick (call %u): its hero is player %d's now, who is asked\n", goer.number(), static_cast<unsigned>(held.number),
                keeper->number());
        return;
    }
    if (held.swaps) { // the hero trade across places is asked as soon as it can be, and its refusal is the pick's
        pick.swap_ticks += static_cast<std::uint32_t>(frame_ticks);
        if (pick.swap_ticks > kGoTicks) {
            Decided(goer, story_call::Answer::kNo, Verdict::kStays, "the swap did not come in a minute: it does not go");
        } else if (!held.asked) {
            trade::Asked(goer, Character::Hero(held.hero));
            pick.held->asked = trade::AskOf(goer).has_value();
        } else if (!trade::AskOf(goer)) {
            Decided(goer, story_call::Answer::kNo, Verdict::kStays, "the swap was refused: it does not go");
        }
        return;
    }
    const std::optional<story_call::Answer> answer = story_call::AnswerCodeOf(held.keeper, goer, held.number);
    if (answer == story_call::Answer::kSwap) {
        pick.held->swaps = true;
        LogLine("players: seal: player %d's pick (call %u): its swap is agreed\n", goer.number(), static_cast<unsigned>(held.number));
    } else if (answer) {
        const bool goes = *answer == story_call::Answer::kYes;
        Decided(goer, answer, goes ? Verdict::kGoes : Verdict::kStays, goes ? "answered go there too: it goes"
                                                                       : *answer == story_call::Answer::kBusy ? "its player is busy: it does not go"
                                                                                                              : "answered cancel: it does not go");
    }
}

// Whether a go not taken yet has no call any more: its goer stands on the floor, or its call still asks or was ended by the yes; else the call
// ended another way (its Circle crossed the yes), its goer is not in the session (one named gone elsewhere keeps its words: roster.hpp Leave), or
// the goer calls for something else.
bool CallGone(const Go &go) {
    if (go.taken) {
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
                                   (held && held->swaps ? 1u : 0u) | (held && held->own ? 2u : 0u),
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
    if (row[0] > kMaxPlayers || row[2] > kMaxPlayers || !goer || !keeper || !hero || row[4] > SAVE_DUNGEON_FLOOR_NUM || row[5] > 3 || row[6] > 1) {
        return false;
    }
    held = Held{*goer, *hero, *keeper, row[3], row[4], (row[5] & 1) != 0, row[6] != 0, (row[5] & 2) != 0};
    return true;
}

} // namespace

std::optional<Held> HeldOf(PlayerNo goer) {
    return PickRow(goer).held;
}

std::optional<Outcome> LastOutcome(PlayerNo goer) {
    const Pick &pick = PickRow(goer);
    return pick.told_ticks <= kToldTicks ? pick.last : std::nullopt;
}

PickNow PickOf(PlayerNo goer) {
    const Pick &pick = PickRow(goer);
    return PickNow{pick.asks, pick.held.has_value(), pick.verdict == Verdict::kGoes};
}

void OnPickForTest(void (*act)(int floor)) {
    g_on_pick_for_test = act;
}

void ResetPick() {
    std::ranges::fill(g_picks, Pick{});
}

std::optional<SealedFloor> SealedFloorOf(int stage, int floor) {
    DNG_BATTLE_AREA *const area = menu_GetBattleAreaScene(); // (the list's own table's, in a town too: dngmenu.cpp DngTreeMapInit)
    if (area == nullptr || floor < 0) {
        return std::nullopt;
    }
    if (g_on_pick_for_test != nullptr) {
        g_on_pick_for_test(floor);
    }
    const int                   seal = area->floor_manager.IsSealFloor(floor); // (the game's own: dngfloor.cpp IsSealFloor)
    const std::optional<HeroId> hero = seal > 0 ? FloorsHero(1 << (seal - 1)) : std::nullopt; // (as the floor's load sets it: dng_event.cpp)
    return hero ? std::optional<SealedFloor>(SealedFloor{*hero, FloorRecord(stage, floor)}) : std::nullopt;
}

bool AsksFor(PlayerNo goer, const SealedFloor &floor, bool own) {
    return WhoIsAsked(goer, floor.hero, floor.place, own).has_value();
}

void Ask(PlayerNo goer, const SealedFloor &floor, bool own) {
    Pick &pick = PickRow(goer);
    if (pick.held) {
        return;
    }
    ++pick.asks;
    pick.own = own;
    pick.verdict = Verdict::kGoes;
    const std::optional<PlayerNo> keeper = WhoIsAsked(goer, floor.hero, floor.place, own);
    if (!keeper) {
        return; // (someone going plays its hero; nobody does, or stands there: the floor's rule decides there)
    }
    const std::uint32_t number = story_call::NextNumber(goer);
    const Held          held{goer, floor.hero, *keeper, number, floor.place, false, false, own};
    if (!AtItsList(held)) {
        pick.verdict = Verdict::kNone; // (its menu was closed before its act ran)
        return;
    }
    story_call::SayCall(goer, story_call::Call{number, story_call::CallState::kAsks, floor.hero, floor.place});
    pick.held = held;
    LogLine("players: seal: player %d picks floor place %u, only hero %d's, on %s: it waits, player %d is asked (call %u)\n", goer.number(),
            static_cast<unsigned>(floor.place), floor.hero.chr_no(), own ? "its world map" : "the floor list", keeper->number(), static_cast<unsigned>(number));
}

void Back(PlayerNo goer) {
    if (PickRow(goer).held) {
        Decided(goer, std::nullopt, Verdict::kStays, "taken back by its goer (its Circle)");
    }
}

PlayerAct AskAct(const SealedFloor &floor) {
    const int place = static_cast<int>(floor.place);
    return PlayerAct{ActKind::kFloorPick, ActPlace{ActPlaceKind::kNone, place % 100, 0}, ActPlace{ActPlaceKind::kNone, place / 100, 0}, {}, 1 + floor.hero.chr_no()};
}

PlayerAct BackAct() {
    return PlayerAct{ActKind::kFloorPick, {}, {}, {}, 0};
}

void RunPick(PlayerNo goer, const PlayerAct &act) {
    if (act.quantity == 0) {
        Back(goer);
        return;
    }
    const std::optional<HeroId> hero = HeroId::FromChrNo(act.quantity - 1);
    const int                   place = act.a.no + 100 * act.b.no;
    if (hero && (*hero == HeroId(HeroId::Kind::Max) || *hero == HeroId(HeroId::Kind::Monica)) && place <= SAVE_DUNGEON_FLOOR_NUM) {
        Ask(goer, SealedFloor{*hero, static_cast<std::uint32_t>(place)}, true);
    }
}

bool AsksHere(PlayerNo goer) {
    return PickRow(goer).held && PickRow(goer).held->own;
}

bool SwapGoes(PlayerNo player) {
    if (!InPlace(player) || !TickRow(player).held.menu) {
        return false;
    }
    const Pick &pick = PickRow(player);
    return (pick.held && pick.held->own && pick.held->asked) ||
           (pick.last && pick.last->held.own && pick.last->answer == story_call::Answer::kSwap && pick.told_ticks <= kToldTicks);
}

void Goes(PlayerNo keeper, PlayerNo goer, const story_call::Call &call) {
    if (!Going(keeper)) {
        PickRow(keeper).go = Go{goer, call.number, call.floor};
    }
}

bool Going(PlayerNo keeper) {
    const std::optional<Go> &go = PickRow(keeper).go;
    return go && !CallGone(*go);
}

std::vector<Held> GoesFrame(int frame_ticks) {
    std::vector<Held> late;
    for (PlayerNo goer : AllPlayers()) {
        Pick &pick = PickRow(goer);
        pick.told_ticks = std::min(pick.told_ticks + static_cast<std::uint32_t>(frame_ticks), kToldTicks + 1);
        if (pick.held) {
            HeldFrame(goer, frame_ticks);
        }
    }
    for (PlayerNo player : AllPlayers()) {
        std::optional<Go> &go = PickRow(player).go;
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
        const std::optional<PlaceAhead> to = FloorOfRecord(go->floor);
        if (!go->taken && to && !InPlace(go->goer) && SessionRow(go->goer).away.floor == go->floor) {
            go->taken = LeaveFor(player, *to);
        }
        if (!to || (go->ticks += static_cast<std::uint32_t>(frame_ticks)) > kGoTicks) {
            story_call::SayAnswer(player, go->goer, go->number, story_call::Answer::kLapsed);
            LogLine("players: seal: player %d's go to floor place %u lapsed\n", player.number(), static_cast<unsigned>(go->floor));
            go.reset();
        }
    }
    for (PlayerNo goer : AllPlayers()) {
        Pick &pick = PickRow(goer);
        if (!pick.coming) {
            continue;
        }
        const Held held = *pick.coming;
        const bool lapsed = story_call::AnswerCodeOf(held.keeper, held.goer, held.number) == story_call::Answer::kLapsed;
        // (there: on a floor, for the two of a world map's pick can stand in one town before)
        const bool there = InPlace(held.keeper) && WorldInField() && CurrentPlace() == Place::kDungeon;
        if (!roster::In(held.goer) || !roster::In(held.keeper) || !InPlace(held.goer) || there) {
            pick.coming.reset(); // (there; or one of the two is gone, and that is told)
        } else if (lapsed || (pick.coming_ticks += static_cast<std::uint32_t>(frame_ticks)) > kComeTicks) {
            LogLine("players: seal: player %d said it goes to player %d's floor and did not come (%s)\n", held.keeper.number(), held.goer.number(),
                    lapsed ? "it said so" : "75 s");
            pick.coming.reset();
            late.push_back(held);
        }
    }
    return late;
}

void SwapsAgreed() {
    for (PlayerNo player : AllPlayers()) {
        const std::optional<trade::Ask> ask = InPlace(player) ? trade::AskTo(player) : std::nullopt;
        if (!ask || trade::DueNow()) {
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
    for (const Pick &pick : g_picks) {
        PutHeld(words, pick.held, pick.swap_ticks);
        PutHeld(words, pick.last ? std::optional<Held>(pick.last->held) : std::nullopt,
                pick.last && pick.last->answer ? 1 + static_cast<std::uint32_t>(*pick.last->answer) : 0);
        PutHeld(words, pick.coming, pick.told_ticks);
        const std::optional<Go> &go = pick.go;
        const std::uint32_t      row[8] = {pick.coming ? pick.coming_ticks : 0, pick.asks, static_cast<std::uint32_t>(pick.verdict) << 1 | (pick.own ? 1u : 0u),
                                           go ? static_cast<std::uint32_t>(go->goer.number()) : 0, go ? go->number : 0, go ? go->floor : 0, go ? go->ticks : 0,
                                           go && go->taken ? 1u : 0u};
        words.insert(words.end(), row, row + 8);
    }
    std::vector<unsigned char> bytes(kBytes);
    std::memcpy(bytes.data(), words.data(), kBytes);
    return bytes;
}

bool Take(std::span<const unsigned char> bytes, bool put) {
    std::uint32_t all[kBytes / 4];
    if (bytes.size() != kBytes) {
        return false;
    }
    std::memcpy(all, bytes.data(), kBytes);
    Pick picks[kMaxPlayers];
    for (int i = 0; i < kMaxPlayers; ++i) {
        const std::uint32_t *const words = all + 32 * i, *const go = words + 27;
        Pick                      &pick = picks[i];
        std::optional<Held>        last;
        const auto                 goer = go[0] <= kMaxPlayers ? PlayerNo::FromNumber(static_cast<int>(go[0])) : std::nullopt;
        if (!TakeHeld(words, pick.held) || !TakeHeld(words + 8, last) || !TakeHeld(words + 16, pick.coming) ||
            words[15] > static_cast<std::uint32_t>(story_call::Answer::kCount) || words[26] >> 1 >= static_cast<std::uint32_t>(Verdict::kCount) ||
            (go[0] != 0 && (!goer || go[2] > SAVE_DUNGEON_FLOOR_NUM || go[4] > 1))) {
            return false;
        }
        for (const std::optional<Held> *of : {&pick.held, &last, &pick.coming}) {
            if (*of && (*of)->goer.row() != i) {
                return false;
            }
        }
        if (last) {
            pick.last = Outcome{*last, words[15] != 0 ? std::optional(static_cast<story_call::Answer>(words[15] - 1)) : std::nullopt};
        }
        pick.swap_ticks = words[7];
        pick.told_ticks = std::min(words[23], kToldTicks + 1);
        pick.coming_ticks = words[24];
        pick.asks = words[25];
        pick.verdict = static_cast<Verdict>(words[26] >> 1);
        pick.own = (words[26] & 1) != 0;
        if (go[0] != 0) {
            pick.go = Go{*goer, go[1], go[2], go[3], go[4] != 0};
        }
    }
    if (put) {
        std::ranges::copy(picks, g_picks);
    }
    return true;
}

std::string LateWord(PlayerNo arriver) {
    if (CurrentPlace() != Place::kDungeon || BattleAreaScene == nullptr) {
        return {};
    }
    const std::optional<HeroId> hero = FloorsHero(BattleAreaScene->floor_status);
    if (!hero || !Plays(*hero)) {
        return {};
    }
    const HeroId sealed = *hero == HeroId(HeroId::Kind::Max) ? HeroId(HeroId::Kind::Monica) : HeroId(HeroId::Kind::Max);
    LogLine("players: seal: player %d came late to a floor sealed for hero %d: told its rule\n", arriver.number(), sealed.chr_no());
    return std::string("Sealed floor: ") + NameOf(sealed) + " can fight while " + NameOf(*hero) + " is here.";
}

bool GivesKept(Character hero) {
    if (CurrentPlace() != Place::kDungeon || BattleAreaScene == nullptr) {
        return false;
    }
    const std::optional<HeroId>   floors = FloorsHero(BattleAreaScene->floor_status);
    const std::optional<PlayerNo> holder = roster::HolderOf(hero);
    return floors && Character::Hero(*floors) == hero && !Plays(*floors) && holder && !roster::CharacterAnywhere(*holder); // (one in, or elsewhere, plays it)
}

void Step(MayChange may) {
    if (CurrentPlace() != Place::kDungeon || BattleAreaScene == nullptr || !WorldInField()) {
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
    const std::optional<HeroId> hero = seal::FloorsHero(BattleAreaScene->floor_status);
    if (hero && hero->chr_no() == *chara_no) { // (any other switch is a story's, its own)
        LogLine("players: seal: the floor's script asks for hero %d, hero %d is there: nobody is switched\n", *chara_no, active);
        *chara_no = active;
    }
}

void CoopSeamSealChange(unsigned short *flags) {
    if (!SessionOpen() || CurrentPlace() != Place::kDungeon) {
        return;
    }
    const std::optional<HeroId> hero = seal::FloorsHero(*flags);
    if (hero && seal::Plays(*hero)) { // (everyone fights: the rule is met)
        *flags &= static_cast<unsigned short>(~(DNG_FLOOR_DISABLE_MAX | DNG_FLOOR_DISABLE_MONICA));
    }
}

// The floor list of an event (a gate's, a door's; seal.hpp): in the step, on every copy of the group at the list.
void coop::seal::ListPick(int *action, int stage, int floor, const ListActions &does) {
    const std::optional<PlayerNo> goer = ListsPlayer();
    if (!goer) {
        if (*action == does.jump) {
            LogLine("players: seal: floor %d of dungeon %d picked at no player's list (place %d): nobody is asked\n", floor, stage, static_cast<int>(CurrentPlace()));
        }
        return;
    }
    Pick &pick = PickRow(*goer);
    if (pick.own && !pick.held) { // (what a world map's pick came to is no word of this list's)
        pick.own = false;
        pick.verdict = Verdict::kNone;
    }
    if (!pick.held && pick.verdict == Verdict::kNone && *action == does.jump) {
        if (const std::optional<SealedFloor> sealed = SealedFloorOf(stage, floor)) {
            Ask(*goer, *sealed, false);
        }
    } else if (pick.held && *action == does.cancel) {
        Back(*goer);
    }
    if (pick.held) {
        *action = does.none; // (it waits; the list's pointer and window stand)
    } else if (const Verdict verdict = std::exchange(pick.verdict, Verdict::kNone); verdict != Verdict::kNone) {
        *action = verdict == Verdict::kGoes ? does.jump : does.cancel;
    }
}
