// asks.cpp: a player's own asks of the world, run by the step (players.hpp PlayerAsks, RunWorldAsks; plan.md a11; design-
// principles A3; DCO2-NEW-coop-s7-own-commands). Jep, 2026-12-09.
// A player's own part (view\own_part.cpp: its menu) does not write the world on the copy that draws it: the game's call that
// would (the menu's UserDataRefresh; its item page's acts, acts.cpp; its close's SetActiveChrNo, which stamps the hero's
// battle status with the world's time and clears its timers; its pause's event skip, SkipEventStart, which fades the event
// out and skips it) becomes the player's ask, handed to a tick with its input. Here every copy's step runs
// the game's own routine for it, in the player's pass, first in the world's step that takes the tick's input, so every copy
// runs it on the same tick at the same point of the step. At a frame the world's hold holds, no step takes the tick's input:
// the frame's asks run as the link takes it, on every copy at that point (HoldFrame), in passes that are no world step.
// Nothing is copied of the routine. Its menu's close's fishing (DCO2-NEW-coop-s7-own-menu-rest): the close's own fishing pieces
// (recipes 1271, 1272: moved unchanged out of the dungeon's and the town's close) with what the close gave them in, so the
// player whose pass starts the sub game is its taker on every copy (taker.cpp NoteAsked), as the game's close would make it.
// An ask handed to the step is kept as the step's own until the step that runs it takes it (Keep): a frame whose step runs no
// taker (an event's frames, the world's menu, a load; for the quick loadout's slot, any frame but the field's) loses none
// (DC1's DCO-336: a command kept until it is applied, never lost; DCO2-NEW-coop-s7-trade-asker; the trade's words are kept as
// the trade's own: trade.cpp Heard).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>

#include "coop/core/switches.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/rod.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/players/support.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/core/log_line.hpp"
#include "coop/state/checksum.hpp"

namespace coop {

static_assert(PlayerAsks::kActiveHeroes == USER_CHARA_NUM, "the close's ask carries any hero a status is kept for");

namespace {
// SHARED, lifetime: session. Each player's own asks handed to the step (a frame's input, or unlinked its read: Keep) that no
// step has taken yet. Not summed: like the tick row it is the step's input until a step runs it, and what each ask does is
// summed where it lands (DC1's DCO-336: a command waits outside the state until applied); a copy's own read hands its asks
// on before its step, so a sum taken between the two would differ by asks no step has run (the menu pace rows, beside a
// copy's own menu). Its trade word is the trade's (trade.cpp), never kept here. sum: none. Written only by
// KeepAsks, the takers (RunWorldAsks, TakeLoadout, TakeEyeEnd) and the leave's reset.
PlayerAsks g_kept[kMaxPlayers];

PlayerAsks &KeptOf(PlayerNo player) {
    return g_kept[player.row()];
}

// The part "asks" is the twin's alone (asks-summed: the kept asks summed as world state, as before); read at each sum, since a
// copy at a saved moment holds its twin off until the moment's tick.
void AsksPart(PlayerNo player, state::Fields &fields) {
    if (!SwitchOn(TestSwitch::kAsksSummed)) {
        return;
    }
    const PlayerAsks  &kept = KeptOf(player);
    const std::int32_t values[] = {kept.refresh, kept.active, kept.skip ? 1 : 0, kept.eye_end ? 1 : 0, kept.loadout.slot,
                                   kept.fishing.pieces, kept.fishing.fishing ? 1 : 0, kept.fishing.reload ? 1 : 0,
                                   kept.fishing.rod, kept.fishing.bait, kept.acts.count};
    fields.Field("asks", values, sizeof values);
    fields.Field("loadout", kept.loadout.entry.data(), kept.loadout.entry.size());
    constexpr int kWords = 11; // an act's kind, its three places' kind, number and hero, its quantity (the twin's: no fish's note)
    std::int32_t  acts[PlayerActs::kMost * kWords] = {};
    for (int i = 0; i < kept.acts.count; ++i) {
        const PlayerAct &act = kept.acts.list[static_cast<std::size_t>(i)];
        const ActPlace   places[3] = {act.a, act.b, act.c};
        std::int32_t    *at = acts + i * kWords;
        at[0] = static_cast<std::int32_t>(act.kind);
        for (int k = 0; k < 3; ++k) {
            at[1 + 3 * k] = static_cast<std::int32_t>(places[k].kind);
            at[2 + 3 * k] = places[k].no;
            at[3 + 3 * k] = places[k].hero;
        }
        at[10] = act.quantity;
    }
    fields.Field("acts", acts, sizeof acts);
}

} // namespace

bool ActsWait(PlayerNo player, std::optional<ActKind> kind) {
    const PlayerActs &acts = KeptOf(player).acts;
    return std::any_of(acts.list.begin(), acts.list.begin() + acts.count, [&](const PlayerAct &act) { return !kind || act.kind == *kind; });
}

namespace {

bool Asked(PlayerNo player) {
    const PlayerAsks &kept = KeptOf(player);
    return kept.refresh > 0 || kept.active >= 0 || kept.skip || kept.acts.count > 0 || kept.fishing.pieces != 0 || kept.mods.count > 0 || PicturesAsked(player);
}

// CONST: the closes' own fishing pieces, the game's code (recipes 1271, 1272), which the loops hand each frame (CoopSeamDngFishing,
// CoopSeamTownFishing): the same functions every frame and on every copy of a build. A loop's stay set past it, so a piece runs
// only in its own loop (PortLoopNo).
struct FishingPieces {
    void (*dng)() = nullptr;
    void (*town_exit)() = nullptr;
    void (*town_start)(SubGameInfo *) = nullptr;
};
FishingPieces g_fishing_pieces;

void RunFishing(PlayerNo player, const PlayerFishing &fishing);

// A STAND-IN (DCO2-NEW-coop-s10-second-fisher): the game has room for one fishing, and a second start wrote over the one that runs. Till each player has
// its own, who starts while another fishes gets its weapon back, and a menu closed without the rod ends nobody else's fishing, on a floor too.
void AskedFishing(PlayerNo player, const PlayerFishing &fishing) {
    if (!AnothersSubGame(player) || SwitchOn(TestSwitch::kFishingOverAnother)) {
        RunFishing(player, fishing);
        return;
    }
    if (fishing.fishing) {
        coop::LogLine("players: player %d's fishing is not started: player %d fishes: the rod is put away\n", player.number(), SubGameTakerNow()->number());
        rod::PutAway(player);
    }
}

// The close's fishing pieces it reached, in the close's order, with what the close gave them in: the menu's end code and result
// (MenuArg) and its etc flag's hero reload (the game's own Init and Set of it), each put back as this copy held it after.
void RunFishing(PlayerNo player, const PlayerFishing &fishing) {
    const bool dng = (fishing.pieces & PlayerFishing::kDng) != 0;
    const bool exit = (fishing.pieces & PlayerFishing::kTownExit) != 0;
    const bool start = (fishing.pieces & PlayerFishing::kTownStart) != 0;
    if ((dng && (PortLoopNo != LOOP_DUNGEON || g_fishing_pieces.dng == nullptr)) ||
        ((exit || start) && (PortLoopNo != LOOP_EDIT || g_fishing_pieces.town_exit == nullptr || g_fishing_pieces.town_start == nullptr))) {
        coop::LogLine("players: player %d: its menu's close's fishing (pieces %d) came in another loop (%d): nothing run\n",
                      player.number(), fishing.pieces, static_cast<int>(PortLoopNo));
        return;
    }
    if (start && FishingHeld() && !SwitchOn(TestSwitch::kOwnStartSwallowed)) {
        // (the group's state goes in next, with the fishing loaded for it: this copy's one sub game is that one's. An own fishing that ran ends as
        // the state comes, its rod put away (FishingAsGiver); one asked in between ends the same way, before it starts.)
        rod::PutAway(player);
        coop::LogLine("players: player %d's own fishing is not started: its group's state comes with another's: the rod is put away\n", player.number());
        return;
    }
    const int end_code = MenuArg.end_code;
    const int rod = MenuArg.result[0];
    const int bait = MenuArg.result[1];
    const int etc = GetMenuEtcFlag();
    MenuArg.end_code = fishing.fishing ? MENU_END_FISHING : MENU_END_NONE;
    MenuArg.result[0] = fishing.rod;
    MenuArg.result[1] = fishing.bait;
    InitMenuEtcSpecialFlag();
    SetMenuEtcFlag((etc & ~MENU_ETC_FLAG_CHARA_RELOAD) | (fishing.reload ? MENU_ETC_FLAG_CHARA_RELOAD : 0));
    if (dng) {
        g_fishing_pieces.dng();
    }
    if (exit) {
        g_fishing_pieces.town_exit();
    }
    if (start) {
        g_fishing_pieces.town_start(nullptr); // (the piece takes the running sub game's info itself)
    }
    InitMenuEtcSpecialFlag();
    SetMenuEtcFlag(etc);
    MenuArg.end_code = end_code;
    MenuArg.result[0] = rod;
    MenuArg.result[1] = bait;
}
} // namespace

void StartFishing(PlayerNo player, int rod, int bait) {
    PlayerFishing fishing;
    fishing.pieces = PlayerFishing::kTownStart;
    fishing.fishing = true;
    fishing.rod = rod;
    fishing.bait = bait;
    RunFishing(player, fishing);
}

void RunWorldAsks(bool step) {
    DropSubGameOver();
    for (PlayerNo player : AllPlayers()) { // the windows' words kept, before any pass reads a window (text_windows.cpp)
        HearShown(player, KeptOf(player).shown);
        KeptOf(player).shown = PlayerShowns{};
    }
    for (PlayerNo player : AllPlayers()) { // the leader's session settings, in force before any pass (session_settings.cpp)
        HearSettings(player, KeptOf(player).settings);
    }
    between::Step(); // (asks between players whose item is gone: items_between.cpp)
    PickAquarium(); // (the aquarium the setting in force says in the game's record, before any pass: bags.cpp)
    if (!roster::LowestIn() && !SwitchOn(TestSwitch::kModActAloneLost)) { // (single player: nobody is in, so no pass is any player's; the variables hold the one value there is)
        for (PlayerNo player : AllPlayers()) {
            mods::RunAll(player, KeptOf(player).mods);
        }
    }
    bool any = false;
    for (PlayerNo player : AllPlayers()) {
        any = any || Asked(player) || MenuLeft(player);
    }
    if (!any) {
        return;
    }
    EachMemberPass(
        [](std::optional<PlayerNo> player) {
            if (!player) {
                return;
            }
            for (int n = KeptOf(*player).refresh; n > 0; --n) {
                UserDataRefresh(); // the game's own, with the player's values in (its bag's items' timers: the player's own)
            }
            KeptOf(*player).refresh = 0;
            // Its menu's acts on its items, in their order (acts.cpp: the game's MenuDataSwap and item use), before its close's
            // hero is set active again (the close's SetActiveChrNo reads the equipment its acts left, as the game's close does).
            RunActs(*player, KeptOf(*player).acts);
            KeptOf(*player).acts = PlayerActs{};
            if (MenuLeft(*player)) { // (a scene or the place's end ended its menu; before the close's hero is set active, as an equip's landing is)
                MenuLeftHome(*player);
            }
            mods::RunAll(*player, KeptOf(*player).mods);
            RunPictures(*player); // (its pictures into the album, its menu's out of it: pictures.cpp)
            if (const int hero = KeptOf(*player).active; hero >= 0) {
                if (CUserDataManager *user = GetUserDataMan()) {
                    user->SetActiveChrNo(hero); // the game's own, as the menu's close calls it (MenuExitCore): the player's in
                }
                KeptOf(*player).active = -1;
            }
            // Its menu's close's fishing, after its acts (the close's equip is its acts') and its hero set active again, as
            // the game's close runs it after MenuMainExit.
            if (const PlayerFishing fishing = KeptOf(*player).fishing; fishing.pieces != 0) {
                KeptOf(*player).fishing = PlayerFishing{};
                AskedFishing(*player, fishing);
            }
            if (KeptOf(*player).skip) {
                // The game's own skip, as its pause's key runs it (nowload.cpp PauseKeys), by the gate the game's pause offers it
                // by (its event_skip: CheckEventSkip as the pause began): an event that ended, or another member's skip on this
                // tick that started it already, leaves nothing to skip. Any member may skip: the pause's keys are the pauser's.
                if (CheckEventSkip()) {
                    SkipEventStart();
                }
                KeptOf(*player).skip = false;
            }
        },
        [](PlayerNo player) { return Asked(player) || MenuLeft(player); }, step);
    // The townsfolk's refresh owed to the players whose values were not in it (support.cpp): each one's own run, in its pass.
    EachMemberPass(
        [](std::optional<PlayerNo> player) {
            if (player) {
                support::RunOwedRefresh(*player);
            }
        },
        support::Owed, step);
}

void KeepAsks(PlayerNo player, const PlayerAsks &asks) {
    PlayerAsks &kept = KeptOf(player);
    if (SwitchOn(TestSwitch::kAsksFrameOnly)) { // the twin: the frame's asks in place of the kept ones, as before
        kept = asks;
        kept.trade = PlayerTradeInput{};
        return;
    }
    if (asks.loadout.slot >= 0) { // (a second slot before the first is equipped: the last one asked, as the panel shows it)
        if (kept.loadout.slot >= 0) {
            coop::LogLine("players: player %d asked loadout slot %d with slot %d not equipped yet: the new one kept\n",
                          player.number(), asks.loadout.slot, kept.loadout.slot);
        }
        kept.loadout = asks.loadout;
    }
    kept.refresh = std::min(kept.refresh + asks.refresh, PlayerAsks::kMaxRefreshes);
    kept.active = asks.active >= 0 ? asks.active : kept.active; // (its last close's hero: the one its menu left active)
    kept.skip = kept.skip || asks.skip;
    kept.eye_end = kept.eye_end || asks.eye_end;
    for (int i = 0, press = 0; i < asks.acts.count; ++i) {
        press = i == 0 || BeginsPress(asks.acts.list[static_cast<std::size_t>(i)]) ? PressLength(asks.acts, i) : press - 1; // (what is left of its press)
        const int room = PlayerActs::kMost - kept.acts.count;
        if (SwitchOn(TestSwitch::kPressCut) ? room <= 0 : room < press) { // (a press whole, or none of it: a lift told in part has its item twice, or not at all)
            coop::LogLine("players: player %d: %d acts of its menu with %d not run yet: dropped\n", player.number(),
                          asks.acts.count - i, kept.acts.count);
            SessionRow(player).user.acts_run += SwitchOn(TestSwitch::kPressCut) ? 0u : static_cast<std::uint32_t>(asks.acts.count - i); // (its menu waits for no act that never runs)
            break;
        }
        kept.acts.list[static_cast<std::size_t>(kept.acts.count++)] = asks.acts.list[static_cast<std::size_t>(i)];
    }
    if (asks.fishing.pieces != 0) {
        kept.fishing = asks.fishing;
    }
    mods::Keep(kept.mods, asks.mods, player);
    KeepShown(kept.shown, asks.shown);
    for (int i = 0; i < asks.settings.count; ++i) { // (in their order: a later change of one after an earlier)
        if (kept.settings.count >= PlayerSettings::kMost) {
            LogLine("players: player %d: %d session settings with %d not heard yet: dropped\n", player.number(),
                    asks.settings.count - i, kept.settings.count);
            break;
        }
        kept.settings.list[static_cast<std::size_t>(kept.settings.count++)] = asks.settings.list[static_cast<std::size_t>(i)];
    }
}

bool LoadoutKept(PlayerNo player) {
    return KeptOf(player).loadout.slot >= 0;
}

PlayerLoadout TakeLoadout(PlayerNo player) {
    const PlayerLoadout asked = KeptOf(player).loadout;
    KeptOf(player).loadout = PlayerLoadout{};
    return asked;
}

bool TakeEyeEnd(PlayerNo player) {
    const bool asked = KeptOf(player).eye_end;
    KeptOf(player).eye_end = false;
    return asked;
}

void ResetKeptAsks(PlayerNo player) {
    KeptOf(player) = PlayerAsks{};
}

void AsksStart() {
    state::AddPlayerPart("asks", AsksPart); // (empty but with its twin)
}

} // namespace coop

using namespace coop;

void CoopSeamDngFishing(void (*once)()) {
    g_fishing_pieces.dng = once;
}

void CoopSeamTownFishing(void (*once)(), void (*start)(SubGameInfo *)) {
    g_fishing_pieces.town_exit = once;
    g_fishing_pieces.town_start = start;
}
