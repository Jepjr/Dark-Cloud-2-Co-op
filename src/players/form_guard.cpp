// form_guard.cpp: every monster form blocks with R1 as Max and Monica do, behind a shield of light (s14-form-block).
// Jep, 2026-12-22.
// The block is the engine's: one flag of the body (CActionChara::guard_flag) that CheckDamage reads for any actor. A hero's script
// raises it in its program 900 and lowers it as R1 is let go (max.luau run_guard_and_catch). No form's script has a 900, and none of the
// 16 uses a program over 299: so one place for all, around RunScript's run of the script (recipe 2130), sets the 900 and the flag. In 900 a
// form's script does nothing: no walk, no turn, no press read, as a hero's.
//   it starts from standing and out of a melee strike, not out of a shot (form_strikes.hpp), and only in the main program.
//   out of a strike: the strike's hit goes as a stagger's does (AllDeleteDamage), with the effect that strike itself made (a Himarra's spin has a
//     hit of its own), and the main program starts anew, the game's own way out of anything. A strike left waiting would write its own next
//     program over the 900 when it wakes. That start reads the stick and the buttons once: they are at rest for it.
//   while held the flag is not raised again: a hit that ignores the block takes it down for the rest of the hold, as a hero's (901).
//   it goes down in every other case (let go, a stagger, a throw, stone, the fall, another program): the flag is set from the one question
//     each pass, so no ending is listed. A new body starts with it down (CActionChara::Initialize); a scene runs no pass, and the first after it asks
//     again; the shield goes as the scene begins (EndFormShields).
// It takes the form's own block pose: raised once where its model has that motion, then held; let go, it walks on at once, as a hero.
// The shield is the game's own giltoni_shield at the size the game draws it (the owner, 2026-12-22), loaded with every floor (downs.cpp
// CoopSeamFloorEffects), made by every copy's step, so nothing is sent. Its script raises it, holds it 30 ticks, fades it and ends: a block held
// longer raises the next. It is known by its base and its owner, the player's alias slot, so a floor cleared or a copy joined needs no word.
// A strike's effect is not known so: every form's are made in slot 0's name and share one texture block. The run of the script that makes one
// marks it as that player's (kStrikeValue): the mark is in the effect, so it goes with it and no later effect in its memory has it.
// A boss that raises the same shield (gaspard, gaspard_boss, sun) finds the base loaded, at the floor's level: its shield gets the monsters' own
// level before the floor's effects step (CoopSeamFloorEffectsStep), so it is paused and cleared with them as in the plain game.
// With no member in the place (the plain game) only that last runs. The twins: form-guard-off (R1 does nothing for a form, as before),
// form-strike-all, form-guard-stays, form-shield-stays (switches.inc).
#include "coop/players/form_guard.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/form_shot.hpp"
#include "coop/players/form_strikes.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/hero_effects.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

constexpr int kBlockProg = 900; // the heroes' own number for it (max.luau)
char          kStand[] = "\x97\xA7\x82\xBF"; // CONST. "standing", as MonsterMoveIF sets it
char          kRaise[] = "\x83\x4B\x81\x5B\x83\x68in", kRaiseToo[] = "\x83\x4B\x81\x5B\x83\x68\x93\xFC\x82\xE8";  // CONST. raising the block: the models' two names for it
char          kHold[] = "\x83\x4B\x81\x5B\x83\x68", kHoldToo[] = "\x83\x4B\x81\x5B\x83\x68\x83\x8B\x81\x5B\x83\x76"; // CONST. ... holding it
constexpr int kStrikeValue = EFF_SPT_VALUE_MAX - 1;   // the value of an effect a strike made that holds its mark (the one there is, himarra_spin_attack, reads value 0 alone)
constexpr int kStrikeMark = 0x46470000;               // ... with the player's number in it
constexpr int kMonsterLevel = 3;                      // the level a monster's script loads its effects at (runscript_opcodes.cpp _LOAD_EFFECT_SCRIPT)
char          kSpin[] = "\x83\x71\x83\x7D\x81\x5B\x83\x89\x89\xF1\x93\x5D\x8D\x55\x8C\x82"; // CONST. ... its himarra_spin_attack

struct FormGuard {
    bool interrupted = false; // a program that is not the main one runs (a stagger, a throw, stone, the fall)
    bool raised = false;      // its pose is raised: held from now on
    int  shield = -1;         // its shield's owner in the floor's effects (the player's alias slot); -1 it has none
};
// SHARED, lifetime: floor. Each player's block, by row: written by its own passes, the same on every copy.
std::array<FormGuard, kMaxPlayers> g_form_guards{};

// SHARED, lifetime: tick (set and cleared around one run of a form's script, alike on every copy). Whether the form blocks in it, whether
// the block begins there, whether a strike runs in it and the effect made last before it, and the stick and the two presses put to rest for it.
struct FormPass {
    bool blocks = false, begins = false, at_rest = false, strikes = false;
    const _EFF_SCRIPT *last = nullptr;
    int  x = 0, y = 0, cross = 0, square = 0;
};
FormPass g_form_pass;

// The base of that name the floor has loaded, or nullptr.
const EFF_SPT_BASE *BaseOf(char *name) {
    CEffectScriptMan *const fx = FxScriptMan;
    const int               number = fx != nullptr ? fx->SearchBaseNo(name) : -1;
    if (number < 0) {
        return nullptr;
    }
    const auto found = std::ranges::find_if(fx->base, [&](const EFF_SPT_BASE *base) { return base != nullptr && base->base_no == number; });
    return found != std::end(fx->base) ? *found : nullptr;
}

// The first running effect of that name from `from` on (nullptr: the list's head) in that owner's name (-1: anyone's), or nullptr: known by
// its base's own texture block.
_EFF_SCRIPT *EffectOf(char *name, int owner, _EFF_SCRIPT *from = nullptr) {
    const EFF_SPT_BASE *const base = BaseOf(name);
    for (_EFF_SCRIPT *effect = base == nullptr ? nullptr : from != nullptr ? from : FxScriptMan->head; effect != nullptr; effect = effect->next) {
        if (effect->texb == base->texb && (owner < 0 || effect->user_id == owner)) {
            return effect;
        }
    }
    return nullptr;
}

void EndEffects(char *name, int owner) {
    while (_EFF_SCRIPT *const effect = EffectOf(name, owner)) {
        FxScriptMan->DeleteEffSpt(effect);
    }
}

// Whether the player's own strike made the effect.
bool StrikeOf(const _EFF_SCRIPT &effect, PlayerNo player) {
    return effect.value[kStrikeValue].i == (kStrikeMark | player.number());
}

// The strike's script has run: the effect it made in that run is marked the player's. (An effect that ends is never the one made last:
// UnlinkEffectScript. So the one made last changes only if one was made.)
void MarkStrike(PlayerNo player) {
    _EFF_SCRIPT *const made = FxScriptMan != nullptr ? FxScriptMan->now : nullptr;
    if (g_form_pass.strikes && made != nullptr && made != g_form_pass.last) {
        made->value[kStrikeValue].i = kStrikeMark | player.number();
    }
}

// What the player's strike made, gone. The twin: every form's effect, whoever's and whatever, as before.
void EndStrike(PlayerNo player) {
    if (SwitchOn(TestSwitch::kFormStrikeAll)) {
        EndEffects(kSpin, 0);
        return;
    }
    for (_EFF_SCRIPT *effect = FxScriptMan != nullptr ? FxScriptMan->head : nullptr; effect != nullptr;) {
        _EFF_SCRIPT *const next = effect->next;
        if (StrikeOf(*effect, player)) {
            FxScriptMan->DeleteEffSpt(effect);
        }
        effect = next;
    }
}

// Whether that owner's shield is a player's.
bool OwnShield(int owner) {
    return std::ranges::any_of(g_form_guards, [&](const FormGuard &guard) { return guard.shield >= 0 && guard.shield == owner; });
}

char *ShieldName() {
    return const_cast<char *>(kFormShield); // (the game's own routines take a name so, and only read it)
}

// The shield in front of the body, made if none stands: at its target point, forward by twice its width and a little, turned as it is.
void ShowShield(PlayerNo player, CActionChara &body) {
    FormGuard                    &guard = g_form_guards[player.row()];
    const std::optional<BodySlot> owner = AliasOf(player);
    if (!owner || BaseOf(ShieldName()) == nullptr || EffectOf(ShieldName(), owner->slot()) != nullptr) {
        return;
    }
    const int slot = FxScriptMan->CreateEffSpt(ShieldName(), owner->slot(), 1);
    if (slot < 0) {
        return;
    }
    guard.shield = owner->slot();
    sceVu0FVECTOR at, turn;
    body.GetEntryObjectPos(CHARA_ENTRY_GROUP_TARGET, 0, at);
    body.GetRotation(turn);
    const float ahead = 2.0f * body.body_width + 4.0f;
    at[0] += ahead * sinf(turn[1]);
    at[2] += ahead * cosf(turn[1]);
    at[3] = 1.0f;
    FxScriptMan->SetScriptVect1(at, owner->slot(), slot);
    FxScriptMan->SetScriptVect2(turn, owner->slot(), slot);
}

// The form's own block pose, or its standing if its model has none.
void Pose(PlayerNo player, CActionChara &body, bool begins) {
    FormGuard  &guard = g_form_guards[player.row()];
    const auto  first = [&](char *name, char *too) { return body.GetKeyListPtr(name, nullptr) != nullptr ? name : body.GetKeyListPtr(too, nullptr) != nullptr ? too : nullptr; };
    char *const raise = first(kRaise, kRaiseToo), *const hold = first(kHold, kHoldToo);
    if (begins) {
        guard.raised = raise == nullptr;
        LogLine("players: player %d's form blocks (its pose: raised %d, held %d)\n", player.number(), raise != nullptr ? 1 : 0, hold != nullptr ? 1 : 0);
    } else if (!guard.raised) {
        guard.raised = body.now_key == body.GetKeyListPtr(raise, nullptr) && body.motion_status == CHARA_MOTION_STATUS_END;
    }
    if (guard.raised) {
        body.SetMotion(hold != nullptr ? hold : kStand, 0, 1);
    } else {
        body.SetMotion(raise, CHARA_MOTION_HOLD | CHARA_MOTION_RESTART, 1);
    }
}

// The shields of players whose block ended with no pass of their own form (its hero is in, it lies down, it went elsewhere).
void TidyShields() {
    for (PlayerNo player : AllPlayers()) {
        const CActionChara *const body = InPlace(player) ? BodyOf(player) : nullptr;
        if (body == nullptr || body->move_type != ACTION_MOVE_MONSTER || !body->guard_flag || LiesDown(player) || BreaksDown(player)) {
            EndFormShield(player);
        }
    }
}

bool Off() {
    return !Resident() || !ResidentHolds() || !InPass() || !PassingPlayer();
}

void RestPad() {
    PAD_STATUS &pad = GamePad__2.pad[0];
    int        &cross = PadCtrl.btn[PAD_BTN_ACTION_CONFIRM].value, &square = PadCtrl.btn[PAD_BTN_ACTION_SQUARE].value;
    g_form_pass.at_rest = true;
    g_form_pass.x = pad.left_x;
    g_form_pass.y = pad.left_y;
    g_form_pass.cross = cross;
    g_form_pass.square = square;
    pad.left_x = pad.left_y = PlayerStick{}.lx;
    cross = square = 0;
}

void PadBack() {
    if (g_form_pass.at_rest) {
        GamePad__2.pad[0].left_x = g_form_pass.x;
        GamePad__2.pad[0].left_y = g_form_pass.y;
        PadCtrl.btn[PAD_BTN_ACTION_CONFIRM].value = g_form_pass.cross;
        PadCtrl.btn[PAD_BTN_ACTION_SQUARE].value = g_form_pass.square;
    }
}

// Before the script runs: whether the form blocks in this run, and what makes way for it.
void BeforeScript(PlayerNo player, CActionChara &body) {
    FormGuard &guard = g_form_guards[player.row()];
    bool       starts = body.prog_no == ACTION_PROG_MAIN; // (the main program begins in this run)
    if (body.prog_no != ACTION_PROG_RUNNING) {
        guard.interrupted = !starts;
    }
    const MOS_HENGE_PARAM *form = GetMonsterHengeParam(GetUserDataMan()->monster_id);
    const bool             strikes = !starts && form != nullptr && form->script_name != nullptr && IsFormStrike(form->script_name, body.prog);
    const bool             holds = !starts && body.prog == kBlockProg;
    g_form_pass.strikes = strikes;
    g_form_pass.last = FxScriptMan != nullptr ? FxScriptMan->now : nullptr;
    if (guard.interrupted || SwitchOn(TestSwitch::kFormGuardOff) || PadCtrl.Btn(PAD_BTN_R1_HELD_2) == 0 || !(starts || holds || strikes || body.prog == 0)) {
        if (body.prog == kBlockProg) {
            body.prog = 0; // (as 901 does as R1 is let go: the script walks on in this run)
        }
        if (body.guard_flag != 0 && !SwitchOn(TestSwitch::kFormGuardStays)) {
            body.guard_flag = 0;
            LogLine("players: player %d's form blocks no more\n", player.number());
        }
        return;
    }
    g_form_pass.blocks = true;
    g_form_pass.begins = !holds;
    if (strikes) {
        body.AllDeleteDamage();
        EndStrike(player);
        body.prog_no = ACTION_PROG_MAIN;
        starts = true;
    }
    if (starts) {
        RestPad();
    }
    body.prog = kBlockProg;
}

void AfterScript(PlayerNo player, CActionChara &body) {
    PadBack();
    if (!g_form_pass.blocks) {
        MarkStrike(player);
    } else {
        body.prog = kBlockProg; // (a main program that began set its own 0)
        body.menu_flag = 0;     // (no movement ran, as in a hero's block: the menu waits)
        Pose(player, body, g_form_pass.begins);
        if (g_form_pass.begins) {
            body.guard_flag = 1;
        }
    }
    g_form_pass = {};
    if (body.guard_flag != 0) {
        ShowShield(player, body);
    } else {
        EndFormShield(player);
    }
}

// The checksum's per-player part "form guard".
void FormGuardPart(PlayerNo player, state::Fields &fields) {
    const FormGuard &guard = g_form_guards[player.row()];
    if (guard.interrupted) {
        const unsigned char interrupted = 1;
        fields.Field("interrupted", &interrupted, sizeof interrupted);
    }
    const CActionChara *const body = InPlace(player) ? BodyOf(player) : nullptr;
    if (body != nullptr && body->move_type == ACTION_MOVE_MONSTER && body->guard_flag != 0) {
        const unsigned char blocks = 1;
        fields.Field("blocks", &blocks, sizeof blocks);
    }
    if (guard.raised) {
        const unsigned char raised = 1;
        fields.Field("raised", &raised, sizeof raised);
    }
    if (guard.shield >= 0) {
        fields.Field("shield", &guard.shield, sizeof guard.shield);
    }
}

} // namespace

bool FormShields(PlayerNo player) {
    const std::optional<BodySlot> owner = AliasOf(player);
    return owner && EffectOf(ShieldName(), owner->slot()) != nullptr;
}

int FormShieldsUp() {
    int count = 0;
    for (_EFF_SCRIPT *effect = EffectOf(ShieldName(), -1); effect != nullptr;
         effect = effect->next != nullptr ? EffectOf(ShieldName(), -1, effect->next) : nullptr) {
        ++count;
    }
    return count;
}

int FormStrikesUp(PlayerNo player) {
    int count = 0;
    for (const _EFF_SCRIPT *effect = FxScriptMan != nullptr ? FxScriptMan->head : nullptr; effect != nullptr; effect = effect->next) {
        count += StrikeOf(*effect, player) ? 1 : 0;
    }
    return count;
}

int FormShieldLevel(bool own) {
    for (const _EFF_SCRIPT *effect = EffectOf(ShieldName(), -1); effect != nullptr;
         effect = effect->next != nullptr ? EffectOf(ShieldName(), -1, effect->next) : nullptr) {
        if (OwnShield(effect->user_id) == own) {
            return effect->level;
        }
    }
    return -1;
}

void EndFormShields() {
    for (PlayerNo player : AllPlayers()) {
        EndFormShield(player);
    }
}

void EndFormShield(PlayerNo player) {
    int &owner = g_form_guards[player.row()].shield;
    if (SwitchOn(TestSwitch::kFormShieldStays)) {
        return;
    }
    if (owner >= 0) {
        EndEffects(ShieldName(), owner);
    }
    owner = -1;
}

void ResetFormGuard(PlayerNo player) {
    g_form_guards[player.row()] = {}; // (a floor's effects end with it; a leaver's shield went first: EndFormShield)
}

void FormGuardStart() {
    state::AddPlayerPart("form guard", FormGuardPart);
    AsEventBegins(EndFormShields);
    AsFloorBinds([] { // (what the shot keeps of a body, form_shot.hpp FormShotKept, is each player's own on a floor)
        int         size = 0;
        void *const kept = FormShotKept(&size);
        swap::Bind(kept, size, "form shot");
    });
}

} // namespace coop

using namespace coop;

// RunScript (recipe 2130), around its run of the body's script: before (1) and after it (0).
void CoopSeamFormScript(CActionChara *body, int before) {
    if (FormShotAlone() && !Resident() && body != nullptr && body->move_type == ACTION_MOVE_MONSTER) { // the game with no session: one body, no marks
        if (before != 0) {
            FormShotBefore(*body, false, [] {});
        } else {
            FormShotAfter(*body);
        }
        return;
    }
    if (Off()) {
        return;
    }
    const PlayerNo player = *PassingPlayer();
    if (before != 0) {
        TidyShields();
    }
    if (body == nullptr || body != BodyOf(player)) {
        return;
    }
    const bool form = body->move_type == ACTION_MOVE_MONSTER;
    if (form && before != 0) { // (R1 comes before L1: the shot is asked once the block has said whether it has this run)
        BeforeScript(player, *body);
        FormShotBefore(*body, g_form_pass.blocks, [] { EndStrike(*PassingPlayer()); });
    } else if (form) {
        FormShotAfter(*body);
        AfterScript(player, *body);
    }
}

// LoadDungeonMain, once the game has loaded the floor's own effects and before its stage takes the memory left (recipe 2020): ours after them.
void CoopSeamFloorEffects(CEffectScriptMan *effects) {
    LoadDownsEffects(effects);
    LoadFormEffects(*effects);
}

// DngStep (recipe 2171), in every game, before the monsters' effects are paused and the floor's step: a shield no player's block made is a
// boss's, so it is of the monsters' level, as its own load would have made it. Then each player's own effects step (hero_effects.hpp).
void CoopSeamFloorEffectsStep() {
    for (_EFF_SCRIPT *effect = EffectOf(ShieldName(), -1); effect != nullptr;
         effect = effect->next != nullptr ? EffectOf(ShieldName(), -1, effect->next) : nullptr) {
        if (!OwnShield(effect->user_id)) {
            effect->level = kMonsterLevel;
        }
    }
    StepHeroEffects();
}
