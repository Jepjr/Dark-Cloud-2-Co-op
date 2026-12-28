// form_guard.cpp: every monster form blocks with R1 as Max and Monica do, in its own block pose. Jep, 2026-12-22; here 12-28.
// The block is the engine's: one flag of the body (CActionChara::guard_flag) that CheckDamage reads for any actor. A hero's script
// raises it in its program 900 and lowers it as R1 is let go (max.luau run_guard_and_catch). No form's script has a 900, and none of the
// 16 uses a program over 299: so one place for all, around RunScript's run of the script (actionchara.cpp), sets the 900 and the flag. In 900 a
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
// is asked, by the motions' names. All 57 forms have one that shows a block; a model
// with none would stand.
// A strike's effect is not known by its base and owner: every form's are made in slot 0's name and share one texture block. The run of the
// script that makes one marks it with the monster that struck (kStrikeValue): the mark is in the effect, so it goes with it.
#include "mods/monster-badges/form_guard.hpp"

#include <algorithm>
#include <iterator>

#include "actionchara.hpp"
#include "actscript.hpp"
#include "colprim.hpp"
#include "dng_main.hpp"
#include "effscript.hpp"
#include "gamepad.hpp"
#include "maintex.hpp"
#include "mg_math.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "mods/monster-badges/badges_log.hpp"
#include "mods/monster-badges/form_strikes.hpp"
#include "padcontrol.hpp"
#include "runscript.hpp"
#include "scene.hpp"
#include "userdata.hpp"

namespace badges {
namespace {

constexpr int kStickRest = 128;
constexpr int kBlockProg = 900; // the heroes' own number for it (max.luau)
char          kStand[] = "\x97\xA7\x82\xBF"; // "standing", as MonsterMoveIF sets it
char          kRaise[] = "\x83\x4B\x81\x5B\x83\x68in", kRaiseToo[] = "\x83\x4B\x81\x5B\x83\x68\x93\xFC\x82\xE8";  // raising the block: the models' two names for it
char          kHold[] = "\x83\x4B\x81\x5B\x83\x68", kHoldToo[] = "\x83\x4B\x81\x5B\x83\x68\x83\x8B\x81\x5B\x83\x76"; // ... holding it
constexpr int kStrikeValue = EFF_SPT_VALUE_MAX - 1;   // the value of an effect a strike made that holds its mark (the one there is, himarra_spin_attack, reads value 0 alone)
constexpr int kStrikeMark = 0x46470000;               // ... with the monster's number in it

struct FormGuard {
    bool interrupted = false; // a program that is not the main one runs (a stagger, a throw, stone, the fall)
    bool raised = false;      // its pose is raised: held from now on
};
FormGuard g_form_guard;

// Set and cleared around one run of a form's script. Whether the form blocks in it, whether
// the block begins there, whether a strike runs in it and the effect made last before it, and the stick and the two presses put to rest for it.
struct FormPass {
    bool blocks = false, begins = false, at_rest = false, strikes = false;
    const _EFF_SCRIPT *last = nullptr;
    int  x = 0, y = 0, cross = 0, square = 0;
};
FormPass g_form_pass;

int StrikeMark() {
    return kStrikeMark | GetUserDataMan()->monster_id;
}

// Whether this monster's own strike made the effect.
bool StrikeOf(const _EFF_SCRIPT &effect) {
    return effect.value[kStrikeValue].i == StrikeMark();
}

// The strike's script has run: the effect it made in that run is marked its monster's. (An effect that ends is never the one made last:
// UnlinkEffectScript. So the one made last changes only if one was made.)
void MarkStrike() {
    _EFF_SCRIPT *const made = FxScriptMan != nullptr ? FxScriptMan->now : nullptr;
    if (g_form_pass.strikes && made != nullptr && made != g_form_pass.last) {
        made->value[kStrikeValue].i = StrikeMark();
    }
}

// What its strike made, gone.
void EndStrike() {
    for (_EFF_SCRIPT *effect = FxScriptMan != nullptr ? FxScriptMan->head : nullptr; effect != nullptr;) {
        _EFF_SCRIPT *const next = effect->next;
        if (StrikeOf(*effect)) {
            FxScriptMan->DeleteEffSpt(effect);
        }
        effect = next;
    }
}

// The form's own block pose, or its standing if its model has none.
void Pose(CActionChara &body, bool begins) {
    FormGuard  &guard = g_form_guard;
    const auto  first = [&](char *name, char *too) { return body.GetKeyListPtr(name, nullptr) != nullptr ? name : body.GetKeyListPtr(too, nullptr) != nullptr ? too : nullptr; };
    char *const raise = first(kRaise, kRaiseToo), *const hold = first(kHold, kHoldToo);
    if (begins) {
        guard.raised = raise == nullptr;
        Log("form: blocks (its pose: raised %d, held %d)", raise != nullptr ? 1 : 0, hold != nullptr ? 1 : 0);
    } else if (!guard.raised) {
        guard.raised = body.now_key == body.GetKeyListPtr(raise, nullptr) && body.motion_status == CHARA_MOTION_STATUS_END;
    }
    if (guard.raised) {
        body.SetMotion(hold != nullptr ? hold : kStand, 0, 1);
    } else {
        body.SetMotion(raise, CHARA_MOTION_HOLD | CHARA_MOTION_RESTART, 1);
    }
}

void RestPad() {
    PAD_STATUS &pad = GamePad__2.pad[0];
    int        &cross = PadCtrl.btn[PAD_BTN_ACTION_CONFIRM].value, &square = PadCtrl.btn[PAD_BTN_ACTION_SQUARE].value;
    g_form_pass.at_rest = true;
    g_form_pass.x = pad.left_x;
    g_form_pass.y = pad.left_y;
    g_form_pass.cross = cross;
    g_form_pass.square = square;
    pad.left_x = pad.left_y = kStickRest;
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
void BeforeScript(CActionChara &body) {
    FormGuard &guard = g_form_guard;
    bool       starts = body.prog_no == ACTION_PROG_MAIN; // (the main program begins in this run)
    if (body.prog_no != ACTION_PROG_RUNNING) {
        guard.interrupted = !starts;
    }
    const MOS_HENGE_PARAM *form = GetMonsterHengeParam(GetUserDataMan()->monster_id);
    const bool             strikes = !starts && form != nullptr && form->script_name != nullptr && IsFormStrike(form->script_name, body.prog);
    const bool             holds = !starts && body.prog == kBlockProg;
    g_form_pass.strikes = strikes;
    g_form_pass.last = FxScriptMan != nullptr ? FxScriptMan->now : nullptr;
    if (guard.interrupted || PadCtrl.Btn(PAD_BTN_R1_HELD_2) == 0 || !(starts || holds || strikes || body.prog == 0)) {
        if (body.prog == kBlockProg) {
            body.prog = 0; // (as 901 does as R1 is let go: the script walks on in this run)
        }
        if (body.guard_flag != 0) {
            body.guard_flag = 0;
            Log("form: blocks no more");
        }
        return;
    }
    g_form_pass.blocks = true;
    g_form_pass.begins = !holds;
    if (strikes) {
        body.AllDeleteDamage();
        EndStrike();
        body.prog_no = ACTION_PROG_MAIN;
        starts = true;
    }
    if (starts) {
        RestPad();
    }
    body.prog = kBlockProg;
}

void AfterScript(CActionChara &body) {
    PadBack();
    if (!g_form_pass.blocks) {
        MarkStrike();
    } else {
        body.prog = kBlockProg; // (a main program that began set its own 0)
        body.menu_flag = 0;     // (no movement ran, as in a hero's block: the menu waits)
        Pose(body, g_form_pass.begins);
        if (g_form_pass.begins) {
            body.guard_flag = 1;
        }
    }
    g_form_pass = {};
}

} // namespace

void FormGuardBefore(CActionChara &body) {
    BeforeScript(body);
}

bool FormBlocks() {
    return g_form_pass.blocks;
}

void EndFormStrike() {
    EndStrike();
}

void FormGuardAfter(CActionChara &body) {
    AfterScript(body);
}

} // namespace badges
