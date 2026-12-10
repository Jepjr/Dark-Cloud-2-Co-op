// step_live.cpp: what the world's step sees as live (design-principles B2: a copy's own camera is LOCAL, the step reads only
// what every copy has; s7-villager; DC1 DCO-160, coop-drawwrite). Jep, 2026-12-10.
// The game asks one question of an object for its draw and its step alike, CObject::CheckDraw: shown, and in range of the
// camera (beyond its far distance or inside its near one it is not; a fading object answers by its fade's alpha). The step asks
// it too: CCharacter2::Step steps nothing of a character not drawn, CScene::StepChara the same, the town's walk (EditControl)
// bumps only into the characters drawn, and the walk's event check (EditEvent) reads the walker's own. Each copy draws from its
// own camera, so a villager drawn on one copy and past its far distance (800) on another stepped, blocked and moved on one copy
// alone: a body beside a villager far from the other copy's camera parted the copies two frames on (MoveInfo, the walk's hit
// record, first). As DC1 decided it (Jep, 11-17): every copy steps every object alike, and each copy's camera decides only what
// its own screen draws. In the world's step (outside every own scope: rand_streams.hpp InOwnScope) the game's own CheckDraw runs
// with the object's camera terms out, so it answers shown and not switched off; each copy's draw asks the game's own, by its
// camera. On in single player too, as the random streams are: a world made alone is the world a joiner replays.
// The fade holds two things in one field, fade_alpha, which the draw steps (CObject::FarClip, once a frame from the scene's
// draw: CCharacter2::DrawDirect): the distance fade (toward shown while in the camera's range, out of it away: each copy's own)
// and a script's fade (_SET_CHARA_SHOW, set_character_visible: show, the fade, its speed and its alpha's start, 1 out or
// 0.0001 in: the world's). The setter tells them apart. A script's fade-out is the world's, and the game's step reads it (the
// character steps on while it fades), so the step keeps its own alpha of it here: started from the script's (CoopSeamScriptFade)
// and stepped once a frame by the game's own FarClip with this alpha and no camera terms, after the character's step has asked
// (CoopSeamCharaStepped: the draw steps it after the frame's step on main, so each ask sees the frames before it), until it is
// out, the character shown again or its fade off. Every other fade is the camera's and leaves the step: a script's fade-in is
// shown (live from its start, as its 0.0001 is), a distance fade is shown or not. A fade-out the game starts with no script
// (Show(0) on a fading object: an inline of the game's header, no seam) is not live from its start: named open in the ledger.
// Twins: step-camera (the game's own CheckDraw everywhere), step-script-fade (no script fade kept: the first fix's behaviour).
#include "coop/state/step_live.hpp"

#include "coop/core/switches.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/rand_streams.hpp"

namespace coop {
namespace {

constexpr int kScriptFades = 16; // fade-outs running at once (the chest's scene runs two); a seventeenth starts none: Fault said

struct ScriptFade {
    int   slot = -1;    // the event scene's character slot (GetCharacter), -1: none
    float alpha = 0.0f; // the fade's alpha as the step has stepped it
};

// SHARED, lifetime: floor (its slots are the place's characters). The script fade-outs the step runs: written only from the
// world's step (the script's call, the character's step), the same on every copy; summed in the part "fades"; sum: carried.
struct ScriptFades {
    ScriptFade fades[kScriptFades];
    int        faults = 0; // fade-outs started with every record taken
};

ScriptFades g_fades;

CObject *SlotObject(int slot) {
    return GetCharacter(slot);
}

ScriptFade *FindFade(const CObject *object) {
    for (ScriptFade &fade : g_fades.fades) {
        if (fade.slot >= 0 && SlotObject(fade.slot) == object) {
            return &fade;
        }
    }
    return nullptr;
}

// The object's camera terms out for one call of the game's own routine, `alpha` as its fade's when given (else its fade off),
// and back after it.
template <typename Call>
auto WithoutCamera(CObject *object, const float *alpha, Call call) {
    const int   fade = object->fade;
    const float fade_alpha = object->fade_alpha;
    const float far_dist = object->far_dist;
    const float near_dist = object->near_dist;
    if (alpha != nullptr) {
        object->fade_alpha = *alpha;
    } else {
        object->fade = 0;
    }
    object->far_dist = 0.0f; // (not above zero: none, the game's own word for no distance)
    object->near_dist = 0.0f;
    const auto result = call();
    const float stepped = object->fade_alpha;
    object->fade = fade;
    object->fade_alpha = fade_alpha;
    object->far_dist = far_dist;
    object->near_dist = near_dist;
    return std::make_pair(result, stepped);
}

} // namespace

bool StepAsksLive() {
    return !InOwnScope() && !SwitchOn(TestSwitch::kStepCamera);
}

void ResetScriptFades() {
    g_fades = ScriptFades{};
}

bool ScriptFadeAlpha(int slot, float *alpha) {
    for (const ScriptFade &fade : g_fades.fades) {
        if (fade.slot == slot) {
            *alpha = fade.alpha;
            return true;
        }
    }
    return false;
}

} // namespace coop

namespace coop::state {

void FadesPart(Fields &fields) {
    for (const coop::ScriptFade &fade : coop::g_fades.fades) {
        fields.Field("slot", &fade.slot, sizeof fade.slot);
        fields.Field("alpha", &fade.alpha, sizeof fade.alpha);
    }
    fields.Field("faults", &coop::g_fades.faults, sizeof coop::g_fades.faults);
}

} // namespace coop::state

// Asked only of an object with a camera term: one without (no far or near distance, and no fade but the step's own: a script
// fade-out whose alpha is the step's) answers by the game's own rule, which then reads no camera; so the game's CheckDraw run
// below, with the terms out and the step's alpha in, answers there.
int CoopSeamStepDraw(CObject *object) {
    if (object == nullptr || !coop::StepAsksLive()) {
        return 0;
    }
    if (object->far_dist > 0.0f || object->near_dist > 0.0f) {
        return 1;
    }
    const coop::ScriptFade *fade = object->fade != 0 && object->show == 0 ? coop::FindFade(object) : nullptr;
    return object->fade != 0 && (fade == nullptr || fade->alpha != object->fade_alpha) ? 1 : 0;
}

int CoopSeamStepLive(CObject *object) {
    const coop::ScriptFade *fade = object->fade != 0 && object->show == 0 ? coop::FindFade(object) : nullptr;
    return coop::WithoutCamera(object, fade != nullptr ? &fade->alpha : nullptr, [object] { return object->CObject::CheckDraw(); }).first;
}

// _SET_CHARA_SHOW (event_func.cpp), last: the script has set the character's show, fade, speed and alpha. A fade-out (fade 1,
// show 0: its alpha 1) starts the step's own; anything else ends the one its slot had.
void CoopSeamScriptFade(CCharacter2 *character) {
    if (character == nullptr || coop::SwitchOn(coop::TestSwitch::kStepScriptFade)) {
        return;
    }
    int slot = -1;
    for (int i = 0; i < SCENE_CHARA_SLOT_NUM && slot < 0; ++i) {
        slot = coop::SlotObject(i) == character ? i : -1;
    }
    if (slot < 0) {
        return;
    }
    coop::ScriptFade *free = nullptr;
    for (coop::ScriptFade &fade : coop::g_fades.fades) {
        if (fade.slot == slot) {
            fade = {};
        }
        free = free == nullptr && fade.slot < 0 ? &fade : free;
    }
    if (character->fade != 1 || character->show != 0) {
        return;
    }
    if (free == nullptr) {
        ++coop::g_fades.faults;
        return;
    }
    *free = {slot, character->fade_alpha};
}

// CCharacter2::Step, after its CheckDraw: the character stepped this frame; its script fade-out, if one runs, takes the frame
// the draw gives it on main (one FarClip, no camera term: a fade-out loses its speed a frame wherever the camera is).
void CoopSeamCharaStepped(CCharacter2 *character) {
    if (!coop::StepAsksLive()) {
        return;
    }
    coop::ScriptFade *fade = coop::FindFade(character);
    if (fade == nullptr) {
        return;
    }
    float clip = 0.0f;
    fade->alpha = coop::WithoutCamera(character, &fade->alpha, [character, &clip] { return character->CObject::FarClip(0.0f, &clip); }).second;
    if (fade->alpha == 0.0f || character->show != 0 || character->fade == 0) {
        *fade = {};
    }
}
