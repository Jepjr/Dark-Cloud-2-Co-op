// hero_effects.cpp: whose an effect made in a hero's name is, with more than one player (s14-form-ranged for the monster forms, s14-bullet-owner for
// every hero). Jep, 2026-12-25.
// A thrown item, a spell, a charge, a heal, a bullet: each is an effect script made in slot 0's name, and scene character 0 and collision owner 0
// are the player's only inside its pass. The game steps them all at once, outside every pass, where slot 0 is the place's first player: a later
// player's bomb lay in the first one's hand and flew from there, and its hit was the first one's.
// So what a pass makes is its player's: marked as the pass ends (kOwnerValue; what was there before and unmarked is nobody's: a splash under a
// monster), and it steps in that player's own pass, just before the floor's step of the rest (CoopSeamFloorEffectsStep). What it makes itself
// is made in that pass, so it is marked too. For the floor's step they stand still; CoopSeamFloorEffectsStepped gives each its state back.
//   a scene: the step does not run, or runs as ever; one that clears the floor's effects clears these, and their hits (CoopSeamEffectEnds).
//   a leave: they go with the player's body (EndEffectsOf), as its other hits do. A death: its passes go on, so they fly to their end.
//   a new floor: the game's own clearing of effects and hits.
// An effect's hit bears the player's alias between passes, so the game's delete of it as its effect ends (owner 0's) missed it wherever that was
// not in the pass: a Final Bomb's hit stayed for good. CoopSeamEffectEnds gives it back its 0 first.
// The game ends a hero's effects by that name, all of them (a form taken or left, menuchr.cpp DeleteMonsterEffect) or one by its number (a script's glow,
// kept in the script after the glow is over; the item in a hand): in a player's pass another player's are left out (Anothers).
// With no member in the place (the plain game) nothing here runs. The twins: effects-unowned, form-clears-all (switches.inc).
#include "coop/players/hero_effects.hpp"

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

constexpr int kOwnerValue = EFF_SPT_VALUE_MAX - 2; // the value that holds whose it is (no effect made in a hero's name reads it: the item in a hand uses 0 to 4)
constexpr int kOwnerMark = 0x464F0000;             // ... with the player's number in it, 0: nobody's
constexpr int kHeld = 0x8000;                      // ... and, while the floor's step runs, that it stands still and the state it had
constexpr int kStateShift = 8;
constexpr int kNumberMask = 0xFF;

bool OnFloor() {
    return Resident() && ResidentHolds() && CurrentPlace() == Place::kDungeon && FxScriptMan != nullptr;
}

template <class Do> void EachEffect(Do what) {
    for (_EFF_SCRIPT *effect = FxScriptMan->head; effect != nullptr; effect = effect->next) {
        what(*effect);
    }
}

std::optional<PlayerNo> MakerOf(const _EFF_SCRIPT &effect) {
    const int mark = effect.value[kOwnerValue].i;
    return effect.user_id == 0 && (mark & ~0xFFFF) == kOwnerMark ? PlayerNo::FromNumber(mark & kNumberMask) : std::nullopt;
}

// Every effect in the hero's name with no mark yet. (A wild monster's bear its own scene number, never 0.)
void MarkNew(int number) {
    EachEffect([&](_EFF_SCRIPT &effect) {
        if (effect.user_id == 0 && effect.value[kOwnerValue].i == 0) {
            effect.value[kOwnerValue].i = kOwnerMark | number;
        }
    });
}

bool Steps(const _EFF_SCRIPT &effect) {
    return effect.state != EFF_SPT_STATE_STOP && effect.state != EFF_SPT_STATE_HIDE_STOP;
}

// Whether another player made it than the one whose pass this is.
bool Anothers(const _EFF_SCRIPT *effect) {
    const std::optional<PlayerNo> player = effect != nullptr && OnFloor() ? PassingPlayer() : std::nullopt;
    const std::optional<PlayerNo> maker = player ? MakerOf(*effect) : std::nullopt;
    return maker && maker != player && !SwitchOn(TestSwitch::kFormClearsAll);
}

// The game's own step of the list, in the player's pass, with all but the player's standing still. While the floor's monsters are paused so are
// the effects of their level, as in the game's own step.
void StepEffectsOf(PlayerNo player) {
    const bool                                 paused = (BattleAreaScene->pause_flag & DNG_PAUSE_MONSTER_AI) != 0;
    std::vector<std::pair<_EFF_SCRIPT *, int>> stopped;
    EachEffect([&](_EFF_SCRIPT &effect) {
        if (Steps(effect) && (MakerOf(effect) != player || (paused && effect.level == kMonsterEffects))) {
            stopped.emplace_back(&effect, effect.state);
            effect.state = EFF_SPT_STATE_STOP;
        }
    });
    FxScriptMan->Step();
    EachEffect([&](_EFF_SCRIPT &effect) { // (looked for in the list: one of these may have been ended by another's script)
        const auto kept = std::ranges::find(stopped, &effect, &std::pair<_EFF_SCRIPT *, int>::first);
        if (kept != stopped.end()) {
            effect.state = kept->second;
        }
    });
}

} // namespace

void EffectsEnter(PlayerNo) {
    if (OnFloor() && !SwitchOn(TestSwitch::kEffectsUnowned)) {
        MarkNew(0);
    }
}

void EffectsLeave(PlayerNo player) {
    if (OnFloor() && !SwitchOn(TestSwitch::kEffectsUnowned)) {
        MarkNew(player.number());
    }
}

void EndEffectsOf(PlayerNo player) {
    if (!OnFloor()) {
        return;
    }
    for (_EFF_SCRIPT *effect = FxScriptMan->head; effect != nullptr;) {
        _EFF_SCRIPT *const next = effect->next;
        if (MakerOf(*effect) == player) {
            FxScriptMan->DeleteEffSpt(effect);
        }
        effect = next;
    }
}

bool MadeBy(const _EFF_SCRIPT &effect, PlayerNo player) {
    return MakerOf(effect) == player;
}

int EffectsOf(PlayerNo player, int level) {
    int count = 0;
    if (OnFloor()) {
        EachEffect([&](const _EFF_SCRIPT &effect) { count += MakerOf(effect) == player && (level < 0 || effect.level == level) ? 1 : 0; });
    }
    return count;
}

} // namespace coop

using namespace coop;

// DngStep (recipe 2171), before the monsters' effects are paused and the floor's step.
void CoopSeamFloorEffectsStep() {
    if (!OnFloor()) {
        return;
    }
    EachMemberPass([](std::optional<PlayerNo> player) { StepEffectsOf(*player); }, [](PlayerNo player) { return EffectsOf(player) > 0; }, true);
    EachEffect([](_EFF_SCRIPT &effect) {
        const std::optional<PlayerNo> maker = MakerOf(effect);
        if (maker && InPlace(*maker) && Steps(effect)) {
            effect.value[kOwnerValue].i |= kHeld | (static_cast<int>(effect.state) << kStateShift);
            effect.state = EFF_SPT_STATE_STOP;
        }
    });
}

// DngStep (recipe 2320), right after that step and the monsters' effects' release.
void CoopSeamFloorEffectsStepped() {
    if (!OnFloor()) {
        return;
    }
    EachEffect([](_EFF_SCRIPT &effect) {
        int &mark = effect.value[kOwnerValue].i;
        if (MakerOf(effect) && (mark & kHeld) != 0) {
            effect.state = (mark & ~kHeld & 0xFFFF) >> kStateShift;
            mark = kOwnerMark | (mark & kNumberMask);
        }
    });
}

// CEffectScriptMan::ClearEffectFromChrid, for each effect of its walk (recipe 2420): 1: another player's, and the walk is past it.
int CoopSeamEffectsPast(_EFF_SCRIPT *&effect) {
    if (!Anothers(effect)) {
        return 0;
    }
    effect = effect->next;
    return 1;
}

// CEffectScriptMan::DeleteEffSpt by a number (recipe 2420): 1: another player's has that number now, and it stays.
int CoopSeamEffectAnothers(const _EFF_SCRIPT *effect) {
    return Anothers(effect) ? 1 : 0;
}

// CEffectScriptMan::UnlinkEffectScript, before it ends the effect's hit by its owner, 0: the hit of a player's effect is that again.
void CoopSeamEffectEnds(_EFF_SCRIPT *effect) {
    const std::optional<PlayerNo> maker = effect->colprim != nullptr ? MakerOf(*effect) : std::nullopt;
    const std::optional<BodySlot> alias = maker ? AliasOf(*maker) : std::nullopt;
    if (alias && effect->colprim->owner == alias->slot()) {
        effect->colprim->owner = 0;
    }
}
