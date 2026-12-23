// form_shot.cpp: every monster form shoots with L1 and Cross, as Max and Monica do, and strikes with Cross alone (s14-form-ranged). The badge
// mod's (form_shot.hpp): one body, the game's own globals. Jep, 2026-12-23.
// A form's script starts its programs itself, Cross one and Square the other, and which of them is the shot differs from form to form. So while a
// form's main program runs its script reads both buttons at rest, and the program is started here, where the script would, by one table
// (form_buttons.hpp): Cross the melee; L1 held, from standing or out of a strike, the aim (800, the heroes' own number), in which the form walks and
// turns by the heroes' own HumanGunMoveIF in its own motions, and a new press of Cross the shot, the script's own program as it is. Then it aims
// again, till L1 is let go. A form with no shot has no aim. Any other program (its fall waits for Cross) reads the buttons as they are.
// A table's move (FormMove) is a program no script has: the script stands still in it, and it runs here: its motion, its rush, its hit.
// The effects. The game loads a form's in one place, its menus' transform (menuchr.cpp MonsterEffectRead, MonsterEffectEnter). Whoever is a monster
// with no such menu shot with no effect: nothing to see, nothing that hits (CreateEffSpt: no base).
//   loaded: with the dungeon, each once, by the game's own loader, in a block of their own, in every game alike. They are held here, not in the
//     floor's list, which has 64 places and wild monsters that need them.
//   in the list: those of the form about to act. A new floor takes the monsters' level out of the list (monster.cpp ClearBaseFromLevel(3)); the next
//     run puts them back. A wild monster's own of the same name serves as well. One a menu loaded (level 2) gives way: it lies in the menus' block,
//     which the next menu empties.
// The twins: form-shot-off, form-effects-unloaded (switches.inc).
#include "coop/players/form_shot.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/form_buttons.hpp"
#include "coop/players/form_strikes.hpp"
#include "coop/players/game_api.hpp"

namespace coop {
namespace {

constexpr int kAimProg = 800;       // the heroes' own number for it (max.luau)
constexpr int kStickRest = 128;
char          kStand[] = "\x97\xA7\x82\xBF"; // CONST. "standing", as MonsterMoveIF sets it
char          kWalk[] = "\x95\xE0\x82\xAB";  // CONST. "walking", the same
constexpr int kForms = 512;         // past the last monster with a form (userdata.cpp: 240)
constexpr int kMonsterLevel = 3;    // the level of a monster's effects (runscript_opcodes.cpp _LOAD_EFFECT_SCRIPT)
constexpr int kMenuLevel = 2;       // the level of what a menu loaded (menuchr.cpp)

// PER_ACTOR, lifetime: floor. What is kept of the body between two runs (the swap line "form shot"; all zeros: its main program, no move).
struct Kept {
    int apart = 0; // a program that is not the main one runs (a stagger, a throw, stone, the fall)
    int ticks = 0; // how long its move has run
};
static_assert(std::is_trivially_copyable_v<Kept>);
Kept g_form_kept;

// SHARED, lifetime: tick (set and cleared round one run of a form's script, alike on every copy). Whether it aims in it, whether that begins there,
// whether it stands (its script would read the buttons), and the stick and the two presses put to rest for it.
struct ShotPass {
    bool aims = false, begins = false, stands = false;
    bool stick_rests = false, buttons_rest = false;
    int  x = 0, y = 0, cross = 0, square = 0;
};
ShotPass g_shot_pass;

// SHARED, lifetime: process; sum: none (addresses). The forms' effects as the dungeon's load built them, alike on every copy, in the game's own memory
// (pinned at one address on every copy: arena_pin.hpp), whose list they are for, and whether that list was said to be full. Each dungeon's load sets
// them whole. No record of a place or a session: both begin after that load (bodies.cpp NewPlace, at CoopSeamDngReady), and would empty them.
struct FormBases {
    const CEffectScriptMan *floor = nullptr;
    EFF_SPT_BASE *base[EFF_SPT_BASE_MAX]{};
    int           count = 0;
    bool          said_full = false;
};
FormBases g_form_bases;

// SHARED, lifetime: process; sum: none (set once, before any place; read only in a game with no session). The shot in the plain game.
bool g_form_shot_alone = false;

EFF_SPT_BASE *HeldBase(int base_no) {
    EFF_SPT_BASE **const end = g_form_bases.base + g_form_bases.count;
    EFF_SPT_BASE **const found = std::find_if(g_form_bases.base, end, [&](const EFF_SPT_BASE *base) { return base->base_no == base_no; });
    return found != end ? *found : nullptr;
}

const MOS_HENGE_PARAM *Form() {
    return GetMonsterHengeParam(GetUserDataMan()->monster_id);
}

// What its buttons do; none: its script reads them itself (a mod's form; the twin: every form's, as before).
std::optional<FormButtons> Buttons() {
    const MOS_HENGE_PARAM *const form = Form();
    return SwitchOn(TestSwitch::kFormShotOff) || form == nullptr || form->script_name == nullptr ? std::nullopt : FormButtonsOf(form->script_name);
}

// The form's effects are in the floor's list.
void PutEffects() {
    const MOS_HENGE_PARAM *const form = Form();
    // (the twin is asked here, not at the load: a row's switches are held off until its moment's tick, after the floor's load)
    if (SwitchOn(TestSwitch::kFormEffectsUnloaded) || form == nullptr || FxScriptMan == nullptr || g_form_bases.floor != FxScriptMan) {
        return;
    }
    for (char *name : form->effect_name) {
        EFF_SPT_BASE *const held = name != nullptr ? HeldBase(FxScriptMan->SearchBaseNo(name)) : nullptr;
        if (held == nullptr) {
            continue;
        }
        const auto there = std::ranges::find_if(FxScriptMan->base, [&](const EFF_SPT_BASE *base) { return base != nullptr && base->base_no == held->base_no; });
        if (there != std::end(FxScriptMan->base)) {
            if ((*there)->level == kMenuLevel) {
                *there = held;
            }
            continue;
        }
        const auto free = std::ranges::find(FxScriptMan->base, nullptr);
        if (free != std::end(FxScriptMan->base)) {
            *free = held;
            ++FxScriptMan->base_num;
        } else if (!std::exchange(g_form_bases.said_full, true)) {
            LogLine("form: the floor's effects are full: monster %d has not all of its own\n", static_cast<int>(form->monster_id));
        }
    }
}

void RestStick() {
    PAD_STATUS &pad = GamePad__2.pad[0];
    g_shot_pass.stick_rests = true;
    g_shot_pass.x = pad.left_x;
    g_shot_pass.y = pad.left_y;
    pad.left_x = pad.left_y = kStickRest;
}

void RestButtons() {
    int &cross = PadCtrl.btn[PAD_BTN_ACTION_CONFIRM].value, &square = PadCtrl.btn[PAD_BTN_ACTION_SQUARE].value;
    g_shot_pass.buttons_rest = true;
    g_shot_pass.cross = cross;
    g_shot_pass.square = square;
    cross = square = 0;
}

void PadBack() {
    if (g_shot_pass.stick_rests) {
        GamePad__2.pad[0].left_x = g_shot_pass.x;
        GamePad__2.pad[0].left_y = g_shot_pass.y;
    }
    if (g_shot_pass.buttons_rest) {
        PadCtrl.btn[PAD_BTN_ACTION_CONFIRM].value = g_shot_pass.cross;
        PadCtrl.btn[PAD_BTN_ACTION_SQUARE].value = g_shot_pass.square;
    }
}

mgCFrame *HitFrame(CActionChara &body, const FormMove &move) {
    return body.SearchObject(const_cast<char *>(move.frame)); // (the game's own routines take a name so, and only read it)
}

// The move is over, cut off or not: what is left of its hit goes.
void EndMove(CActionChara &body, const FormMove &move) {
    if (g_form_kept.ticks == 0) {
        return;
    }
    g_form_kept.ticks = 0;
    const mgCFrame *const frame = HitFrame(body, move);
    for (CColPrim &prim : ColPrimMan.prim) {
        if (prim.active && prim.owner == 0 && frame != nullptr && prim.frame[0] == frame) {
            prim.Delete(-1);
        }
    }
}

// As every form's own strike turns to the monster near it, locked on or not (turn_toward_target(40, 5) in each script): the script's own command.
// Without it the form slides round the monster it runs into, and its hit goes by.
void TurnToNear(CActionChara &body) {
    RS_STACKDATA how[2]{};
    how[0].type = how[1].type = RS_FLOAT;
    how[0].val.f = 40.0f;
    how[1].val.f = 5.0f;
    dc2::script::InvokeRunFunction(body.script.ext_func_table[ACTION_EXT_SET_TRG_ANGLE],
                                    dc2::script::RunArguments(std::span<RS_STACKDATA>(how)), 2, ACTION_EXT_SET_TRG_ANGLE);
}

// One tick of the move: its motion from the start, its hit in its ticks, straight on and turning to a target near it, till it stands by it.
void RunMove(CActionChara &body, const FormMove &move) {
    const int tick = g_form_kept.ticks;
    if (tick >= move.ticks) {
        EndMove(body, move);
        body.prog = 0;
        return;
    }
    if (tick == 0) {
        body.SetMotion(const_cast<char *>(move.motion), CHARA_MOTION_HOLD | CHARA_MOTION_RESTART, 1);
        LogLine("form: monster %d moves (program %d)\n", static_cast<int>(Form()->monster_id), move.prog);
    }
    if (tick == move.hit_from) { // (as RunScript makes a script's own hit: actionchara.cpp, its damage entries)
        mgCFrame *const frame = HitFrame(body, move);
        CColPrim *const prim = frame != nullptr ? ColPrimMan.GetPrim() : nullptr;
        if (prim != nullptr && prim->SetDamage(move.row, 0)) {
            prim->SetCoord(frame, move.reach);
            prim->life = move.hit_to - move.hit_from;
            SetDamageParam(prim, 0);
        } else {
            LogLine("form: the move has no hit (part %d, hit %d)\n", frame != nullptr ? 1 : 0, prim != nullptr ? 1 : 0);
            if (prim != nullptr) {
                prim->Delete(-1);
            }
        }
    }
    body.menu_flag = 0;
    float at[4]{}, turn[4]{};
    body.GetPosition(at);
    TurnToNear(body);
    bool near = false;
    if (CCharacter2 *const target = body.target_no != -1 ? nowScene__2->GetCharacter(body.target_no) : nullptr; target != nullptr) {
        float to[4]{};
        target->GetPosition(to);
        const float x = to[0] - at[0], z = to[2] - at[2];
        near = x * x + z * z <= move.stop * move.stop;
    }
    body.GetRotation(turn);
    const float speed = near ? 0.0f : move.speed * mgFrameRate;
    body.velocity[0] = speed * sinf(turn[1]);
    body.velocity[2] = speed * cosf(turn[1]);
    ++g_form_kept.ticks;
}

// The aim, as a hero's 800: it walks and turns; L1 let go ends it, else a new press of Cross shoots.
void Aim(CActionChara &body, const FormButtons &buttons) {
    body.prog = kAimProg; // (a main program that began set its own 0)
    body.dir_gun = true;
    body.menu_flag = 0;
    body.HumanGunMoveIF(kStand, kWalk);
    if (g_shot_pass.begins) {
        LogLine("form: monster %d aims\n", static_cast<int>(Form()->monster_id));
    }
    if (PadCtrl.Btn(PAD_BTN_L1_HELD_2) == 0) {
        body.prog = 0;
    } else if (!g_shot_pass.begins && PadCtrl.Btn(PAD_BTN_ACTION_CONFIRM) != 0) {
        body.prog = buttons.shot;
        LogLine("form: monster %d shoots (program %d)\n", static_cast<int>(Form()->monster_id), buttons.shot);
    }
}

} // namespace

void LoadFormEffects(CEffectScriptMan &floor) {
    const auto from = std::chrono::steady_clock::now();
    const int  textures = mgTexManager.texture_num, rest = floor.memory->stGetRest();
    // A manager of its own for the time of the load: the game's loader fills a manager's list, and shares a model among the effects of one.
    const auto builder = std::make_unique<CEffectScriptMan>();
    builder->Initialize(floor.memory, kFormEffectBlock, 1);
    builder->load_buffer = floor.load_buffer;
    builder->level = kMonsterLevel;
    int failed = 0;
    mgTexManager.DeleteBlock(kFormEffectBlock);
    for (int monster = 0; monster < kForms; ++monster) {
        const MOS_HENGE_PARAM *const form = GetMonsterHengeParam(monster);
        if (form == nullptr) {
            continue;
        }
        for (char *name : form->effect_name) {
            failed += name != nullptr && builder->LoadBaseEffSpt(name, nullptr, kFormEffectBlock) < 0 ? 1 : 0;
        }
    }
    g_form_bases = {};
    g_form_bases.floor = &floor;
    for (EFF_SPT_BASE *base : builder->base) {
        if (base != nullptr) {
            g_form_bases.base[g_form_bases.count++] = base;
        }
    }
    const auto took = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - from).count();
    LogLine("form: effects: loaded %d failed %d us=%lld, textures %d of %d (%d theirs), memory %d of %d left\n", g_form_bases.count, failed,
            static_cast<long long>(took), mgTexManager.texture_num, mgTexManager.texture_max, mgTexManager.texture_num - textures,
            floor.memory->stGetRest(), rest);
}

void FormShotBefore(CActionChara &body, bool blocks, void (*end_strike)()) {
    const bool starts = body.prog_no == ACTION_PROG_MAIN; // (the main program begins in this run)
    if (body.prog_no != ACTION_PROG_RUNNING) {
        g_form_kept.apart = starts ? 0 : 1;
    }
    PutEffects();
    const std::optional<FormButtons> buttons = Buttons();
    if (!buttons) {
        return;
    }
    const bool held = PadCtrl.Btn(PAD_BTN_L1_HELD_2) != 0 && buttons->shot != 0;
    const bool aimed = !starts && body.prog == kAimProg;
    const bool strikes = !starts && IsFormStrike(Form()->script_name, body.prog);
    if (g_form_kept.apart != 0 || blocks || starts || held || !strikes) {
        EndMove(body, buttons->move);
    }
    if (g_form_kept.apart != 0 || blocks) {
        return;
    }
    RestButtons();
    g_shot_pass.stands = starts || body.prog == 0;
    if (aimed || (held && !starts && (strikes || body.prog == 0))) {
        g_shot_pass.aims = true;
        g_shot_pass.begins = !aimed;
        if (strikes) { // (the main program starts anew, the game's own way out of anything; that start reads the stick once)
            body.AllDeleteDamage();
            end_strike();
            body.prog_no = ACTION_PROG_MAIN;
            RestStick();
        }
        body.prog = kAimProg;
    } else if (held && !g_shot_pass.stands) {
        RestStick(); // (a shot runs: as it ends the script would walk once with the whole stick before the form aims again)
    }
}

void FormShotAfter(CActionChara &body) {
    PadBack();
    const std::optional<FormButtons> buttons = g_shot_pass.buttons_rest ? Buttons() : std::nullopt; // (none: the script read its own)
    if (buttons && g_shot_pass.aims) {
        Aim(body, *buttons);
    } else if (buttons && g_shot_pass.stands && body.prog == 0 && (buttons->shot == 0 || PadCtrl.Btn(PAD_BTN_L1_HELD_2) == 0)) {
        // From standing, where the script would read them: Square before Cross, as it has it. With L1 held it aims from its next run on.
        if (buttons->square != 0 && PadCtrl.Btn(PAD_BTN_ACTION_SQUARE) != 0) {
            body.prog = buttons->square;
        } else if (buttons->cross != 0 && PadCtrl.Btn(PAD_BTN_ACTION_CONFIRM) != 0) {
            body.prog = buttons->cross;
        }
    } else if (buttons && buttons->move.prog != 0 && body.prog == buttons->move.prog) {
        RunMove(body, buttons->move);
    }
    g_shot_pass = {};
}

void *FormShotKept(int *size) {
    *size = sizeof g_form_kept;
    return &g_form_kept;
}

void ResetFormShot() {
    g_form_kept = {};
}

void SetFormShotAlone(bool on) {
    g_form_shot_alone = on;
}

bool FormShotAlone() {
    return g_form_shot_alone;
}

} // namespace coop
