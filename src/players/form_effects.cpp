// form_effects.cpp: whose a monster form's effect is, with more than one player (s14-form-ranged). Co-op's part of the badges' shots: the shot itself
// and its data are form_shot.cpp's, which knows one body. Jep, 2026-12-23.
// Every form's effect is made in slot 0's name, and scene character 0 and collision owner 0 are the player's only inside its pass. So the run that
// makes one marks it (kOwnerValue), and it steps in that player's pass, right after its script: its hit is that player's, it follows that player's
// body. What it makes itself is marked too. For the floor's own step they stand still; PauseFromLevel(3, 0) right after that one frees them, as it
// frees every effect of the monsters' level (dng_main.cpp DngStep).
// Of a player with no such pass (it lies down, it left the place): the floor's step takes them to their end.
// The twin: form-shot-unowned (switches.inc).
#include "coop/players/form_effects.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/form_shot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

constexpr int kOwnerValue = EFF_SPT_VALUE_MAX - 2;  // the value of an effect that holds whose it is (no form's effect reads it: they use 0 and 1)
constexpr int kOwnerMark = 0x464F0000;              // ... with the player's number in it
constexpr int kMonsterLevel = 3;                    // the level of a monster's effects (runscript_opcodes.cpp _LOAD_EFFECT_SCRIPT)

bool Marked(const _EFF_SCRIPT &effect, PlayerNo player) {
    return effect.value[kOwnerValue].i == (kOwnerMark | player.number());
}

void Mark(_EFF_SCRIPT &effect, PlayerNo player) {
    effect.value[kOwnerValue].i = kOwnerMark | player.number();
    effect.level = kMonsterLevel;
}

template <class Do> void EachEffect(Do what) {
    for (_EFF_SCRIPT *effect = FxScriptMan != nullptr ? FxScriptMan->head : nullptr; effect != nullptr; effect = effect->next) {
        what(*effect);
    }
}

} // namespace

void MarkFormEffects(PlayerNo player) {
    if (SwitchOn(TestSwitch::kFormShotUnowned)) {
        return;
    }
    // (a wild monster's effects of this level bear its own scene number, never 0)
    EachEffect([&](_EFF_SCRIPT &effect) {
        if (effect.user_id == 0 && effect.level == kMonsterLevel && effect.value[kOwnerValue].i == 0) {
            Mark(effect, player);
        }
    });
}

void StepFormEffects(PlayerNo player) {
    if (FormEffectsOf(player) == 0) {
        return;
    }
    std::vector<std::pair<_EFF_SCRIPT *, int>> stopped;
    EachEffect([&](_EFF_SCRIPT &effect) {
        if (!Marked(effect, player)) {
            stopped.emplace_back(&effect, effect.state);
            effect.state = EFF_SPT_STATE_STOP;
        }
    });
    FxScriptMan->Step();
    EachEffect([&](_EFF_SCRIPT &effect) { // (one that stands still is never ended: what is not among them is the player's, its own or made by it now)
        const auto kept = std::ranges::find(stopped, &effect, &std::pair<_EFF_SCRIPT *, int>::first);
        if (kept != stopped.end()) {
            effect.state = kept->second;
            return;
        }
        Mark(effect, player);
        if (effect.state == EFF_SPT_STATE_RUN) {
            effect.state = EFF_SPT_STATE_STOP;
        }
    });
}

void FormEffectsStart() {
    AsFloorBinds([] {
        int         size = 0;
        void *const kept = FormShotKept(&size);
        swap::Bind(kept, size, "form shot");
    });
}

int FormEffectsOf(PlayerNo player) {
    int count = 0;
    EachEffect([&](const _EFF_SCRIPT &effect) { count += Marked(effect, player) ? 1 : 0; });
    return count;
}

} // namespace coop

using namespace coop;

// LoadDungeonMain, once the game has loaded the floor's own effects and before its stage takes the memory left (recipe 2020): ours after them.
void CoopSeamFloorEffects(CEffectScriptMan *effects) {
    LoadDownsEffects(effects);
    LoadFormEffects(*effects);
}
