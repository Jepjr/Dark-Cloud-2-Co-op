// badges.cpp: the mod says that it is in this program, and its hooks round a form's script and a floor's effects. Jep, 2026-12-26.
#include "actionchara.hpp"
#include "dng_main.hpp"
#include "effscript.hpp"
#include "log/log.hpp"
#include "mods/door/door.hpp"
#include "mods/monster-badges/form_guard.hpp"
#include "mods/monster-badges/form_shot.hpp"
#include "mods/monster-badges/hooks.hpp"
#include "scene.hpp"

void HookBadgesStart() {
    CT_LOG_INFO(Main, "mods: monster-badges is in ({})", door::Hosted() ? "a host is there" : "alone");
}

void HookBadgesFormScript(CActionChara *body, int before) {
    if (body == nullptr || body != MainChara__2 || body->move_type != ACTION_MOVE_MONSTER) {
        return;
    }
    if (before != 0) { // (R1 comes before L1: the shot is asked once the block has said whether it has this run)
        badges::FormGuardBefore(*body);
        badges::FormShotBefore(*body, badges::FormBlocks(), badges::EndFormStrike);
    } else {
        badges::FormShotAfter(*body);
        badges::FormGuardAfter(*body);
    }
}

void HookBadgesFloorEffects(CEffectScriptMan *effects) {
    if (effects != nullptr) {
        badges::LoadFormEffects(*effects);
    }
}
