// form_guard.cpp: every monster form blocks with R1 as Max and Monica do, in its own block pose (s14-form-block, s14-form-shield-only).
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
//     again.
// It takes the form's own block pose: raised once where its model has that motion, then held; let go, it walks on at once, as a hero. The model
// is asked, by the motions' names. All 57 forms have one that shows a block (debug\notes\issues.d, s14-form-shield-only: the table); a model
// with none would stand. No light is shown: the shield of the first version is kept in debug\notes\kept\form-shield, and nothing loads it.
// A strike's effect is not known by its base and owner: every form's are made in slot 0's name and share one texture block. The run of the
// script that makes one marks it as that player's (kStrikeValue): the mark is in the effect, so it goes with it and no later effect in its
// memory has it.
// The twins: form-guard-off (R1 does nothing for a form, as before), form-strike-all, form-guard-stays (switches.inc).
#include "coop/players/form_guard.hpp"

#include <algorithm>
#include <array>
#include <iterator>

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
char          kSpin[] = "\x83\x71\x83\x7D\x81\x5B\x83\x89\x89\xF1\x93\x5D\x8D\x55\x8C\x82"; // CONST. ... its himarra_spin_attack

struct FormGuard {
    bool interrupted = false; // a program that is not the main one runs (a stagger, a throw, stone, the fall)
    bool raised = false;      // its pose is raised: held from now on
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

// Every effect of that name in slot 0's name, gone: known by its base's own texture block.
void EndEffects(char *name) {
    const EFF_SPT_BASE *const base = BaseOf(name);
    for (_EFF_SCRIPT *effect = base != nullptr ? FxScriptMan->head : nullptr; effect != nullptr;) {
        _EFF_SCRIPT *const next = effect->next;
        if (effect->texb == base->texb && effect->user_id == 0) {
            FxScriptMan->DeleteEffSpt(effect);
        }
        effect = next;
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
        EndEffects(kSpin);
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
}

} // namespace

int FormStrikesUp(PlayerNo player) {
    int count = 0;
    for (const _EFF_SCRIPT *effect = FxScriptMan != nullptr ? FxScriptMan->head : nullptr; effect != nullptr; effect = effect->next) {
        count += StrikeOf(*effect, player) ? 1 : 0;
    }
    return count;
}

void ResetFormGuard(PlayerNo player) {
    g_form_guards[player.row()] = {};
}

void FormGuardStart() {
    state::AddPlayerPart("form guard", FormGuardPart);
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
