// downs.cpp: a player with no life lies down while another of its group stands (downs.hpp; death-rule.md rules 1, 2, 5). Jep, 2026-12-20.
// Where the game's own routines of a fall run, and for whom:
//   the fall: IsRunDeadEvent in the player's key pass asks the death, and the hero's RunScript in its script pass runs the death
//     program (ACTION_PROG_DEAD: the hero's own fall, max.luau on_death) and writes the floor's event 1200 (recipe 1890: that line moved
//     into ActionDeadEvent). The program runs as the game runs it; the event is written only when no other member of the place
//     stands (CoopSeamPlayerFalls; nor, by the setting, elsewhere: below). Else the player lies down: the floor is not paused and nobody's pass is held.
//   lying down: the death program ends at once and hands the hero back to its normal program (actionchara.cpp, ACTION_PROG_MAIN at a
//     program's end), so the player's script pass and its event check do not run while it lies (CoopSeamPlayerLies, recipe 1891): its
//     hero keeps the death's last pose, its stick turns nothing and its press asks no event (DC1 DCO-273, DCO-280, DCO-431). The
//     game's own menu and hero change are closed already at no life (DngPlayerMenuRequest's dead). No monster goes after it (world.cpp
//     CanBeGoneAfter).
//   getting up: life above 0 while lying down (the Items page's Resurrection Powder, menucls1.cpp; Bruno's cure, menuchr.cpp; both write
//     the hero's own life) gets the player up, by the game's own back-to-normal program (ACTION_PROG_RESET, max.luau reset) in its
//     next pass: one rule for every way life comes back (DC1 DCO-513).
//   everyone down: the last fall writes the event, which runs once in its taker's pass on every copy at one tick (DCO-284): the game's
//     defeat sequence as far as its fall. No GAME OVER and no press in a session (the owner, 12-28): every script that shows the picture first asks
//     for its file in the background (DefeatPictureAsked). The script runs as the game wrote it, but for the picture and its press: from the picture's
//     first sprite to the press it waits for, its sprites stay undrawn, its waits pass at once and the press is answered (CoopSeamEventScriptRan).
//     Then come its own fade and its own exit flag. The way out goes to the dungeon's town by the floor menu's own lines (DngMenuMove), the
//     exit's own cure heals the heroes (PlayerPartyCure), and each member's purse is halved by the game's AddMoney (decision 117).
//   a loss of the script's own (a flame at the ship's gunner, the moon down, the fish fight lost: DCO2-NEW-coop-s11-boss-game-over): its
//     event asks for the same picture with nobody down, and is that same defeat from there (SceneLost: one that sets the exit flag without it). The
//     train's chase has no dungeon: its question's "return to the title" puts everyone in the locomotive before the chase (map s08), no money taken.
//   a breakdown (death-rule.md rule 4): the Ridepod or the monster form at its end is no down while its player's own hero can take over
//     (the game's own answer, CheckQuickChange): no event. The game's own breakdown first (DCO2-NEW-coop-s10-breakdown-show), at its own pace: the form
//     stands broken down for 60 ticks (dungeon.luau run_defeat_sequence's two waits), the Ridepod in its broken-down motion and smoke,
//     which every copy shows, then the message (view) stands on its player's screen until its player presses Cross, read in its own pass
//     from its own input, so on one tick on every copy. Meanwhile it cannot act (its script pass is held as a fallen one's) or be hit
//     (the game's own muteki_time), no monster goes after it (world.cpp CanBeGoneAfter), and it still stands for a friend who falls: its
//     hero is about to take over. At the press the player goes back to its hero by the game's own hero change, run as
//     a quick change's is, between two ticks (trade.hpp Changes, bodies.cpp ChangeHero). With the hero unable (no life, or stopped or
//     turned to stone), the fall's rule above decides, and the player lying goes back to its hero as soon as the hero can.
// With no member in the place (single player) every seam here leaves the game's line to run as it does.
//   its own box (view down_box.cpp; mockup downs 01, 01b, 02, decision 161; DC1 coop_deathmenu.cpp): Leave, half its purse, to the
//     dungeon's town alone (DownLeave: the floor map's paid jump, dngmenu.cpp TREE_MAP_ACTION_JUMP, and the escape item's way out, the
//     player's way out by leave.cpp as its menu's); Use an Escape Powder (the item's own: one taken, the same way out); Request help
//     (CallForHelp: a count view shows on the others' screens). A standing member beside it is asked "Use a Resurrection Powder?":
//     YES uses one from its own bag on the fallen hero by the Items page's own use (ReviveHero; acts.cpp kRevive), which gets it up.
//   from another place (Revive from anywhere, s10-revive-from-afar; DC1 coop_deathmenu.cpp:333, DCO-4202, DCO-4206): the player lies as long as any
//     player of the session stands anywhere (StanderFor); its fall and its calls go to the others as its own word (DownWordOf); a friend's powder
//     comes as an item on its way does (items_between.hpp) and is used here on the hero, or goes back (PowderReaches).
#include "coop/players/downs.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string_view>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/before_fight.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/free.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/players.hpp"
#include "coop/players/own_life.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/trade.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

// SHARED, lifetime: floor. Each player's down, by row: from its fall while another member stood until its hero has life again (a
// leave or the floor's start ends it). The same on every copy: set by the passes from SHARED rows.
struct Downs {
    std::array<bool, kMaxPlayers>          down{};
    std::array<std::uint32_t, kMaxPlayers> help{}; // its calls for help on this floor
    std::array<bool, kMaxPlayers>          leaves{}; // it lies here still, its own way out to the town taken: to the others elsewhere it lies no more
    struct Smoke {
        int group = 0; // its owner in the floor's effects (its player's alias slot)
        int slot = -1; // its place there; -1 none
    };
    std::array<Smoke, kMaxPlayers> smoke{}; // its smoke; outlives the row's reset (TidySmoke)
};
Downs g_downs;

// A broken-down form's ticks (PlayerFloorRow::broken): past kBreakTicks it waits for its player's press; kBreakOver after it.
constexpr int kBreakTicks = 60; // (dungeon.luau run_defeat_sequence: two waits of 30 before its message)
constexpr int kBreakOver = kBreakTicks + 2;
char          kBrokenMotion[] = "\x8C\xCC\x8F\xE1";                 // CONST. "broken down", the event's own name for it
char          kSmokeName[] = "\x83\x8D\x83\x7B\x8C\xCC\x8F\xE1"; // CONST. "Ridepod broken down" (effscript.cpp, its robot_malfunction)

// The locomotive before the chase (map s08): where its script stands the hero of a save loaded there (s08.luau default_event), turned to 0.
constexpr float kLocomotiveSpot[4] = {38.0f, 36.1f, -100.0f, 1.0f};
constexpr int   kChaseBegun = 204; // the save flag the chase's opening sets (s03.luau): unset, s08 is as before it, its way out the chase

// SHARED, lifetime: floor. The defeat of everyone down runs: set by its fall, used up by its way out.
bool g_defeat = false;

// SHARED, lifetime: floor. The defeat's script is between GAME OVER's first sprite and the press after it: true within one tick alone.
bool g_picture_past = false;

// The most times its script is run on in that tick: the picture's own waits are 30 and 120 frames (dungeon.luau run_defeat_sequence). A script that is
// not at its press by then goes on in the next tick, its sprites still undrawn.
constexpr int kPictureTurns = 300;

// CONST: the view's word about a defeat (SetDefeatWord), handed in at the copy's start and the same on every copy of a build.
void (*g_defeat_word)() = nullptr;

bool Plain() {
    return !Resident() || !ResidentHolds() || !InPass() || !PassingPlayer();
}

// Whether the Ridepod or the monster form is the one in (its fall is a breakdown), not a hero.
bool FormIn() {
    CBattleCharaInfo *info = GetBattleCharaInfo();
    return info != nullptr && (info->chr_no == USER_CHARA_ROBO || info->chr_no == USER_CHARA_MONSTER);
}

// Whether the one in is at its end, as IsRunDeadEvent asks it (a monster form also with its badge's life gone, its hero's left).
bool AtItsEnd(CBattleCharaInfo &info) {
    return info.GetNowHp_i() <= 0 || (info.chr_no == USER_CHARA_MONSTER && info.GetWhpNowVol(0) <= 0);
}

// Whether a hero nobody plays can go on for the fallen player (one alone in its session): the defeat's script asks the same and offers it.
bool HeroLeft() {
    CUserDataManager *const user = GetUserDataMan();
    loan::StoryPartyRead(true); // (the heroes the others play are not free: as the script's own question is asked)
    const bool left = user != nullptr && (user->CheckEnableCharaChange(USER_CHARA_MAX, nullptr) != 0 || user->CheckEnableCharaChange(USER_CHARA_MONICA, nullptr) != 0);
    loan::StoryPartyRead(false);
    return left;
}

// The passing player's broken form gives way to the player's own hero, never another's: its own change, run between two ticks as
// a quick change's is. False: the game does not let that hero in now, or the player plays a badge: it has no hero to go back to.
bool GoesBack(PlayerNo player) {
    const std::optional<HeroId> hero = roster::PersonOf(player);
    if (!hero || !MayChangeHero(player, *hero)) {
        return false;
    }
    if (trade::Changing(player)) {
        return true; // (asked already: it waits for the world's field)
    }
    trade::Changes(player, *hero);
    LogLine("players: player %d breaks down: back to hero %d\n", player.number(), hero->chr_no());
    return true;
}

// A member of the place that stands: not lying down, and its hero has life (a broken-down form's is about to take over).
bool Stands(PlayerNo player) {
    const std::optional<PlayerVitals> vitals = VitalsOf(player);
    return InPlace(player) && !g_downs.down[player.row()] && vitals && (vitals->hp > 0 || BreaksDown(player));
}

// The one question of a fall and of every tick lying down: a member of the place, not this player, that stands; with Revive from anywhere on, a
// player of the session in another place too, till its own word says it lies down or its defeat runs (nothing: nobody). One that quit, or that the link names gone, is
// not in the Roster. Two who fall apart in one moment each lie till the other's word is here, then both defeats run.
std::optional<PlayerNo> StanderFor(PlayerNo player) {
    for (PlayerNo stander : AllPlayers()) {
        if (stander != player && Stands(stander)) {
            return stander;
        }
    }
    for (PlayerNo stander : AllPlayers()) {
        if (ReviveFromAnywhere() && stander != player && roster::In(stander) && !InPlace(stander) &&
            (DownWordOf(stander) & (PlayerAway::kLies | PlayerAway::kDefeat)) == 0) {
            return stander;
        }
    }
    return std::nullopt;
}

// The Ridepod's smoke, in the floor's own effects (the event has a manager of its own; this one the floor steps and draws with no
// event). Its script reads scene character 0's place once, as it starts: so its first step runs here, alone, in the player's pass, where
// that is the player's body. With no base loaded (CoopSeamFloorEffects) there is no smoke.
void StartSmoke(PlayerNo player) {
    const std::optional<BodySlot> owner = AliasOf(player); // (no other effect is made in an alias's name)
    CEffectScriptMan *const       fx = FxScriptMan;
    if (fx == nullptr || !owner || g_downs.smoke[player.row()].slot >= 0) {
        return;
    }
    const int slot = fx->CreateEffSpt(kSmokeName, owner->slot(), 1);
    if (slot < 0) {
        LogLine("players: player %d's Ridepod has no smoke\n", player.number());
        return;
    }
    _EFF_SCRIPT *const effect = fx->slot[owner->slot()][slot];
    _EFF_SCRIPT *const head = fx->head, *const tail = fx->tail, *const before = effect->prev, *const after = effect->next;
    effect->prev = effect->next = nullptr;
    fx->head = fx->tail = effect;
    fx->Step();
    const bool runs = fx->head == effect;
    fx->head = !runs && head == effect ? after : head;
    fx->tail = !runs && tail == effect ? before : tail;
    if (runs) {
        effect->prev = before;
        effect->next = after;
        g_downs.smoke[player.row()] = {owner->slot(), slot};
        LogLine("players: player %d's Ridepod smokes\n", player.number());
    } else { // (its script ended at once: out of the list)
        if (before != nullptr) {
            before->next = after;
        }
        if (after != nullptr) {
            after->prev = before;
        }
    }
}

// The smoke of every player whose form is broken down no more (its hero is in, it fell, it left), gone: in the step, before the floor's
// effects step, so on one tick on every copy.
void TidySmoke() {
    for (PlayerNo player : AllPlayers()) {
        Downs::Smoke &smoke = g_downs.smoke[player.row()];
        if (smoke.slot >= 0 && !BreaksDown(player)) {
            if (FxScriptMan != nullptr) {
                FxScriptMan->DeleteEffSpt(smoke.group, smoke.slot);
            }
            smoke = {};
            LogLine("players: player %d's Ridepod smokes no more\n", player.number());
        }
    }
}

// A tick of the passing player's broken-down form, in its script pass (1) and its event check (0). True: the pass is held.
bool HeldBroken(PlayerNo player, CActionChara &body, int script) {
    int &broken = FloorRow(player).broken;
    if (!FormIn()) { // (its hero is in: the change ran between the ticks)
        broken = 0;
        TidySmoke();
        return false;
    }
    if (script == 0) {
        return true;
    }
    if (broken == 1 && GetBattleCharaInfo()->chr_no == USER_CHARA_ROBO) {
        body.SetMotion(kBrokenMotion, 6, 1); // (as the event sets it, over the death program's: _ACTCHR_SET_MOTION)
        StartSmoke(player);
    }
    body.muteki_time = 2; // (the game counts it down once a tick, and no hit counts while it is above 0)
    body.damage_req = ACTION_DAMAGE_REQ_NONE;
    if (BreakdownWaits(player) && PadCtrl.Btn(PAD_BTN_CONFIRM) != 0) {
        broken = kBreakOver;
        LogLine("players: player %d answers its breakdown\n", player.number());
    } else if (broken <= kBreakTicks) {
        ++broken;
    }
    if (broken != kBreakOver || GoesBack(player)) {
        return true;
    }
    broken = 0; // (its hero cannot take over any more: the fall's rule decides, in its RunScript)
    TidySmoke();
    body.muteki_time = 0;
    body.damage_req = ACTION_DAMAGE_REQ_DEAD;
    return false;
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

// The checksum's per-player part "down".
void DownPart(PlayerNo player, state::Fields &fields) {
    if (g_downs.down[player.row()]) {
        const unsigned char down = g_downs.leaves[player.row()] ? 2 : 1;
        fields.Field("down", &down, sizeof down);
    }
    if (const int broken = FloorRow(player).broken; broken != 0) {
        fields.Field("broken", &broken, sizeof broken);
    }
    if (g_downs.help[player.row()] != 0) {
        fields.Field("help", &g_downs.help[player.row()], sizeof g_downs.help[player.row()]);
    }
}

// CONST. The reach of a revive: the game's own check reach on a floor (dng_main.cpp:2325, a treasure box's or a random stone's, 30; the
// Ridepod's 50 is no hero's). DC1's was 30 in its units (death-rule.md rule 2: DC2's from DC2's own).
constexpr float kReviveReach = 30.0f;

} // namespace

bool LiesDown(PlayerNo player) {
    return g_downs.down[player.row()];
}

std::uint32_t DownWordOf(PlayerNo player) {
    return !InPlace(player) ? SessionRow(player).away.down
                            : g_downs.help[player.row()] * PlayerAway::kCall + (g_downs.down[player.row()] && !g_downs.leaves[player.row()] ? PlayerAway::kLies : 0u) + (g_defeat ? PlayerAway::kDefeat : 0u);
}

bool LiesAnywhere(PlayerNo player) {
    return (DownWordOf(player) & PlayerAway::kLies) != 0;
}

bool RevivedFromAnywhere(PlayerNo fallen) {
    return ReviveFromAnywhere() && roster::In(fallen) && (DownWordOf(fallen) & (PlayerAway::kLies | PlayerAway::kDefeat)) == PlayerAway::kLies &&
            life::RecordOf(fallen).has_value();
}

// The hero of a player at rest while the others play on (its game stopped, or in a long load) is safe, as a broken-down form is (downs.cpp): its player
// cannot turn it away. By its input alike on every copy, from the first frame it did not give to its own first one after the replay: its picture is
// at now again by then (s12-stops-play-on).
bool HeroSafe(PlayerNo player) {
    return TickRow(player).held.away;
}

// The game takes life with no hit in two passes: poison's count (CheckStatusError) and the Ridepod's and the monster form's drain of every tick
// (CBattleCharaInfo::Step), which can break the form down. For a safe hero they stand still, and go on after from where they were.
void SafePass(PlayerNo player, void (*pass)()) {
    CBattleCharaInfo *info = HeroSafe(player) ? GetBattleCharaInfo() : nullptr;
    if (info == nullptr) {
        pass();
        return;
    }
    const float robo = std::exchange(info->robo_hp_drain, 0.0f), monster = std::exchange(info->monster_hp_drain, 0.0f);
    const s16   poison = std::exchange(info->poison_count, s16{0});
    pass();
    info->robo_hp_drain = info->robo_hp_drain == 0.0f ? robo : info->robo_hp_drain; // (else the pass worked it out anew)
    info->monster_hp_drain = info->monster_hp_drain == 0.0f ? monster : info->monster_hp_drain;
    info->poison_count = poison;
}

bool BreaksDown(PlayerNo player) {
    return FloorRow(player).broken != 0;
}

bool BreakdownWaits(PlayerNo player) {
    return FloorRow(player).broken == kBreakTicks + 1;
}

bool InMonsterForm(PlayerNo player) { // (read where the player's own battle values are held now: a draw asks with no pass begun)
    const unsigned char *held = swap::ValueAt(player, &BattleParamater);
    return held != nullptr && reinterpret_cast<const CBattleCharaInfo *>(held)->chr_no == USER_CHARA_MONSTER;
}

bool LiesForNobody(PlayerNo player) {
    return g_downs.down[player.row()] && !StanderFor(player);
}

bool GetsUp(PlayerNo player) {
    if (!g_downs.down[player.row()] || !BeginOwnPass(player)) {
        return false;
    }
    CBattleCharaInfo           *info = GetBattleCharaInfo();
    const std::optional<HeroId> hero = roster::PersonOf(player);
    const bool up = info != nullptr && (!AtItsEnd(*info) || (FormIn() && hero && MayChangeHero(player, *hero)));
    EndOwnPass();
    return up;
}

void ResetDown(PlayerNo player) {
    g_downs.down[player.row()] = false; // (a smoke goes at the next tick, with its floor row's broken: TidySmoke)
    g_downs.help[player.row()] = 0;
    g_downs.leaves[player.row()] = false;
}

bool DefeatRuns() {
    return g_defeat;
}

std::uint32_t HelpCalls(PlayerNo player) {
    return DownWordOf(player) / PlayerAway::kCall;
}

bool BagHolds(PlayerNo player, int item_no) {
    bool holds = false;
    AddBagItems(player, [&](int item) { holds = holds || item == item_no; });
    return holds;
}

std::optional<PlayerNo> FallenBeside(PlayerNo reviver) {
    CActionChara *body = BodyOf(reviver);
    if (body == nullptr || !Stands(reviver) || BreaksDown(reviver) || g_defeat) { // (a broken-down form's press is its breakdown's)
        return std::nullopt;
    }
    sceVu0FVECTOR at;
    body->GetPosition(at);
    for (PlayerNo fallen : AllPlayers()) {
        CActionChara *lying = fallen != reviver && g_downs.down[fallen.row()] && InPlace(fallen) ? BodyOf(fallen) : nullptr;
        if (lying == nullptr) {
            continue;
        }
        sceVu0FVECTOR there;
        lying->GetPosition(there);
        if (mgDistVector(at, there) <= kReviveReach) {
            return fallen;
        }
    }
    return std::nullopt;
}

// DC1's rule (DCO-280, coop_interact_marks.ipp ReviveTakesCross): offered, the Cross is the revive, no swing; a chest or a door in reach has it
// first, which here the game's own check has said already. As that check, only when the hero is free for one (CheckRunEvent, no eye view): a press in
// a blow goes on to the blow's. The step decides, on every copy alike; the button held on is no press of the ticks after (PlayerInput.previous).
void ReviveCheck(PlayerNo player) {
    if (MainChara__2 == nullptr) {
        return;
    }
    const ReviveLook  look{FallenBeside(player), DngStatus.eye_view != 0, MainChara__2->CheckRunEvent() != 0, NotFree(player, Question::kRevive) != nullptr,
                          TickRow(player).held != PlayerHeld{}};
    const ReviveOffer offer = OfferRevive(look, PadCtrl.Btn(PAD_BTN_CONFIRM) != 0);
    if (offer.mark) {
        RedMarkModel->draw_request = true;
    }
    if (!offer.asks) {
        return;
    }
    const int confirm = PadCtrl.btn[PAD_BTN_CONFIRM].config & PAD_CTRL_BUTTON_MASK; // (the button, as CPadControl::Update reads it)
    GamePad__2.pad[0].button &= ~confirm;
    for (auto &entry : PadCtrl.btn) { // (every name the game has for it: the blow's, the charge's)
        entry.value = (entry.config & PAD_CTRL_BUTTON_MASK) == confirm ? 0 : entry.value;
    }
    TickRow(player).revive_asks = offer.asks;
}

void DownLeave(PlayerNo player, int pay) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || !g_downs.down[player.row()] || g_defeat) { // (up again, or everyone down, before its act ran: nothing)
        LogLine("players: player %d's way out from lying down: not lying any more\n", player.number());
        return;
    }
    const bool     by_powder = pay == static_cast<int>(DownPay::kEscapePowder);
    const WayPrice price = by_powder ? WayPrice::kEscapePowder : WayPrice::kHalfPurse;
    // The escape item's way out (menusys.cpp: result 1, 1, 0 on MENU_END_DNG_MOVE), as the player's own menu's close makes it (view menu.cpp
    // CoopSeamMenuMove: loop 0 on a floor, map 1, floor 0): the dungeon's town, arrival event 100 (dng_main.cpp). Paid as it is taken
    // (leave.hpp LeavePays): everyone may be asked first, and the defeat may come before their answer.
    if (!LeaveByMenu(player, 0, 1, 0, price)) {
        return;
    }
    g_downs.leaves[player.row()] = true;
    LogLine("players: player %d asks to leave lying down by %s\n", player.number(), by_powder ? "an Escape Powder" : "Leave");
}

std::optional<int> ReviveHero(PlayerNo reviver, int fallen) {
    const std::optional<PlayerNo> beside = FallenBeside(reviver);
    if (!beside || beside->number() != fallen) {
        LogLine("players: player %d's revive of player %d: not beside it now\n", reviver.number(), fallen);
        return std::nullopt;
    }
    const std::optional<int> hero = life::RecordOf(*beside);
    if (!hero) {
        return std::nullopt;
    }
    LogLine("players: player %d revives player %d\n", reviver.number(), fallen);
    return hero; // (down in the Ridepod or the monster form: its own hero, whom it goes back to then)
}

std::optional<int> PowderReaches(PlayerNo fallen) {
    CBattleCharaInfo           *info = GetBattleCharaInfo();
    const std::optional<int>    hero = life::RecordOf(fallen);
    if (!InPlace(fallen) || !g_downs.down[fallen.row()] || g_defeat || info == nullptr || !AtItsEnd(*info) || !hero) {
        return std::nullopt;
    }
    return hero;
}

void CallForHelp(PlayerNo player) {
    if (g_downs.down[player.row()] && !g_defeat) {
        ++g_downs.help[player.row()];
        LogLine("players: player %d calls for help (%u)\n", player.number(), g_downs.help[player.row()]);
    }
}

void ResetDefeat() {
    g_defeat = false;
    g_picture_past = false;
    g_downs.smoke = {}; // (the floor's effects are the new floor's)
}

void SetDefeatWord(void (*word)()) {
    g_defeat_word = word;
}

void DefeatPictureAsked() {
    if (!Resident() || CurrentPlace() != Place::kDungeon) { // (the plain game shows it)
        return;
    }
    if (g_defeat && HeroLeft()) {
        g_defeat = false; // (no defeat: the script offers that hero, and the floor goes on)
        LogLine("players: a hero nobody plays can go on: no defeat\n");
        return;
    }
    if (!g_defeat) {
        g_defeat = true;
        LeaveEndsInDefeat();
        LogLine("players: the floor's own game over: the defeat's way out\n");
    }
}

bool DefeatPicturePast(std::string_view name) {
    if (g_defeat && name == "gameover1") { // (its sheet in the picture's file, which every one of those scripts names)
        g_picture_past = true;
    }
    return g_defeat;
}

bool SceneLost() {
    if (!Resident() || g_defeat) { // (g_defeat: everyone down's own, its way out known)
        return false;
    }
    if (CurrentPlace() == Place::kDungeon) {
        g_defeat = true; // (the way out is CoopSeamDefeatExit's, as everyone down's: one defeat, whoever falls meanwhile)
        LogLine("players: the floor's own game over: the defeat's way out\n");
        return false;
    }
    CScene *const     scene = PlaceScene();
    const char *const map = scene != nullptr ? scene->GetMapName(scene->active_map) : nullptr;
    if (map == nullptr || std::strcmp(map, "s03") != 0) {
        return false;
    }
    // The script's own way to s08 (s03.luau leave_to_s08), its arrival the place's own (event 100). The jump is nobody's event's: everyone goes.
    GetSaveData()->SetBitFlag(kChaseBegun, 0);
    if (CCharacter2 *const body = BodyOf(Resident()->player()); body != nullptr) { // (as s07.luau's way into s08: before the jump; the others: scene_place.hpp)
        sceVu0FVECTOR at;
        std::copy_n(kLocomotiveSpot, 4, at);
        body->SetPosition(at);
        body->SetRotation(0.0f, 0.0f, 0.0f);
    }
    EdEventInfo.jump_point = -1;
    std::snprintf(EdEventInfo.jump_map_name, sizeof EdEventInfo.jump_map_name, "s08");
    EdEventInfo.event_no = 100;
    EdEventInfo.request = EVENT_REQUEST_MAP_JUMP;
    LogLine("players: the train is lost and nobody goes to the title: the locomotive before the chase\n");
    return true;
}

void DownsStart() {
    state::AddPlayerPart("down", DownPart);
}

} // namespace coop

using namespace coop;

// RunScript's death (recipe 1890: its event line moved unchanged into ActionDeadEvent), in the falling player's script pass, after the
// game's own lines started the death program: the floor's event 1200 only when no other member stands.
void CoopSeamPlayerFalls(void (*event)(CScene *), CScene *scene) {
    if (Plain()) {
        event(scene);
        return;
    }
    const PlayerNo player = *PassingPlayer();
    if (const std::optional<HeroId> hero = roster::PersonOf(player); FormIn() && hero && MayChangeHero(player, *hero)) {
        FloorRow(player).broken = 1;
        LogLine("players: player %d's form breaks down\n", player.number());
        return;
    }
    if (const std::optional<PlayerNo> stander = StanderFor(player)) {
        g_downs.down[player.row()] = true;
        LogLine("players: player %d falls and lies down: player %d stands\n", player.number(), stander->number());
        return;
    }
    if (g_defeat) { // (the defeat runs already: a second fall before its way out, in the same tick or later, lies down; DCO-284)
        g_downs.down[player.row()] = true;
        LogLine("players: player %d falls while the defeat runs: it lies down\n", player.number());
        return;
    }
    g_defeat = true;
    LeaveEndsInDefeat(); // (its goer's purse is halved once: by the defeat's way out)
    LogLine("players: player %d falls with everyone down: the defeat runs\n", player.number());
    event(scene);
}

// DngPlayerScriptPass (script 1) and DngPlayerEventCheck (0), first (recipe 1891): non-zero while the passing player lies down, so
// neither runs for it. Life above 0 gets it up first, by the game's own back-to-normal program, run by its script pass. With nobody
// standing for it any more (StanderFor), for any reason (the last stander fell, left the session, the floor or the group), its script pass hands the
// hero the game's own death again, as DC1's PlayerDownStep runs the game's death each tick nobody stands to revive (coop_combat_attack.ipp
// ReviverStands): its RunScript then runs the fall's one rule (CoopSeamPlayerFalls), nobody stands, and the defeat runs. Once it runs,
// every player lying keeps lying and a later fall lies down: one defeat (DCO-284), whoever was the last to fall or to leave.
int CoopSeamPlayerLies(CActionChara *body, int script) {
    if (Plain()) {
        return 0;
    }
    const PlayerNo player = *PassingPlayer();
    if (script != 0) {
        TidySmoke();
    }
    if (CBattleCharaInfo *info = GetBattleCharaInfo(); script != 0 && body != nullptr && HeroSafe(player) && info != nullptr && !AtItsEnd(*info)) {
        body->muteki_time = 2; // (as HeldBroken's; one who falls just then falls)
        body->damage_req = ACTION_DAMAGE_REQ_NONE;
    }
    if (BreaksDown(player) && body != nullptr) {
        return HeldBroken(player, *body, script) ? 1 : 0;
    }
    if (!g_downs.down[player.row()]) {
        return 0;
    }
    if (!LeaveUnderWay() && DngStatus.mode != DNG_STATUS_EXIT) { // (its way out was given up: it lies on)
        g_downs.leaves[player.row()] = false;
    }
    CBattleCharaInfo *info = GetBattleCharaInfo();
    if (info == nullptr || body == nullptr) {
        return 1;
    }
    if (FormIn() && AtItsEnd(*info) && !g_defeat && GoesBack(player)) { // (its hero can take over again)
        g_downs.down[player.row()] = false;
        return 1;
    }
    if (AtItsEnd(*info)) {
        if (script == 0 || g_defeat || StanderFor(player)) { // (the defeat runs already: it keeps lying, one defeat; DCO-284)
            return 1;
        }
        g_downs.down[player.row()] = false;
        body->damage_req = ACTION_DAMAGE_REQ_DEAD;
        LogLine("players: player %d lies with nobody standing: its fall runs again\n", player.number());
        return 0;
    }
    g_downs.down[player.row()] = false;
    body->damage_req = ACTION_DAMAGE_REQ_NONE; // (the death IsRunDeadEvent asked while it lay, never run)
    body->prog_no = ACTION_PROG_RESET;
    LogLine("players: player %d gets up: life %d\n", player.number(), info->GetNowHp_i());
    return 0;
}

// LoopDungeonMain, before its exit flag is acted on (recipe 1891): the defeat of everyone down leaves for the dungeon's town by the
// floor menu's own lines (DngMenuMove: the town's map, its entry event, the exit), each member's purse halved by the game's AddMoney.
void CoopSeamDefeatExit(void (*move)(), int exit_flag) {
    if (!g_defeat || exit_flag == 0) {
        return;
    }
    g_defeat = false;
    CUserDataManager *user = GetUserDataMan();
    for (PlayerNo player : AllPlayers()) {
        if (user == nullptr || !InPlace(player)) {
            continue;
        }
        RunAs(player, [&] {
            const int before = static_cast<int>(user->money);
            user->AddMoney(-(before / 2));
            LogLine("players: player %d leaves with half its purse: %d to %d\n", player.number(), before, static_cast<int>(user->money));
        });
    }
    before::EveryoneFell(); // (before the move: the town is entered in the story as it was)
    move();
    FloorLeft();
    if (g_defeat_word != nullptr) {
        g_defeat_word();
    }
    LogLine("players: everyone down: the way out is the dungeon's town\n");
}

// _SPRITE_SET_DRAW (event_func.cpp): GAME OVER's sprites are never drawn in a session.
void CoopSeamEventSpriteDraw(int *draw) {
    if (g_picture_past) {
        *draw = 0;
    }
}

// _CHK_PAD_CTRL (event_func.cpp), a script's question whether a button is pressed: the one after GAME OVER is answered for everyone.
void CoopSeamEventPadAsked(int *pressed) {
    if (g_picture_past) {
        g_picture_past = false;
        *pressed = 1;
        LogLine("players: the defeat goes on past its picture and its press\n");
    }
}

// EventLoop, once the event's script ran for this frame: one at GAME OVER's picture runs on in the same tick, on every copy alike, to its press.
void CoopSeamEventScriptRan(CRunScript *script) {
    for (int turn = 0; g_picture_past && script->end == 0 && turn < kPictureTurns; ++turn) {
        script->resume();
    }
}

// LoadDungeonMain (recipe 2020), once the game has loaded the floor's own effects and before its stage takes the memory left: the
// Ridepod's smoke with them, by the game's own loader, on every copy and in every game alike (a floor may get its players later). It
// takes a texture block of the floor's effects only if one is free (the loader's own check): else there is no smoke.
void CoopSeamFloorEffects(CEffectScriptMan *effects) {
    const int loaded = effects->LoadBaseEffSpt(kSmokeName, nullptr, -1);
    LogLine("players: the Ridepod's smoke: loaded %d, texture blocks %d of %d\n", loaded, effects->texb_used, effects->texb_num);
}
