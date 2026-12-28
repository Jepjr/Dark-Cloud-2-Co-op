// lock_on.cpp: who has locked on to what (s6-lock-on-corners; mockup debug\notes\mockups\lock-on, frames 01 to 04). Jep, 2026-12-27.
// Every player's corners are on every screen in that player's colour, the others' at 5/8 strength (Dark Cloud Co-op's
// coop_combat_attack.ipp and coop_lockhud.cpp). Each is the game's own draw of a lock-on, with that player's actor in; how near the
// monsters are stays the drawn player's (monster_near.hpp), so the game itself leaves out a monster that is not near this one.
// On one monster each further player's stand a step outside the last one's, one's own at the game's place. The yellow diamond over the
// monster one would lock on to is each player's own. One player alone has the game's red. View only: nothing of the step reads it.
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/trade.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: process. What this copy's last HUD drew of the lock-ons; nothing of the step reads it.
LockOnShown g_lock_ons;

// The scene slot of the monster the player is locked on to here; -1: none.
int LockedOn(PlayerNo player) {
    const CActionChara *body = roster::In(player) && InPlace(player) ? BodyOf(player) : nullptr;
    return body != nullptr && body->lock_on != 0 && body->target_no >= DNG_CHARA_SLOT_MONSTER ? body->target_no : -1;
}

// Whose corners on the same monster are inside the player's: the drawn player's, then the others' by number.
int StepOf(PlayerNo player, PlayerNo view) {
    if (player == view || SwitchOn(TestSwitch::kLockOnOnePlace)) {
        return 0;
    }
    int step = 0;
    for (PlayerNo inner : AllPlayers()) {
        const bool within = inner != player && (inner == view || inner.row() < player.row());
        step += within && LockedOn(inner) == LockedOn(player) ? 1 : 0;
    }
    return step;
}

// Its own menu, its pause or a question of ours is up: the others' corners would shine through it (coop_lockhud.cpp's under_modal and paused).
bool Covered(PlayerNo view) {
    const PlayerOwnRow &own = OwnRow(view);
    return own.menu.open || own.menu.paused || own.asked || own.trade.question || own.ready.up || own.along.up || own.give.up || own.down.up ||
           own.revive.up || trade::AskOf(view).has_value(); // (the last: "Waiting for <name> to answer the swap.")
}

void DrawBeside(PlayerNo player) {
    LockOnShown::Of &of = g_lock_ons.of[player.row()];
    of.corners = ui::BesideLockCorners(player, of.step);
}

} // namespace

const LockOnShown &LockOnsShown() {
    return g_lock_ons;
}

void LockOnsBegin() {
    g_lock_ons = LockOnShown{};
}

} // namespace coop

using namespace coop;

void CoopSeamViewLockOn(int start) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view) { // the plain game
        return;
    }
    LockOnShown::Of &own = g_lock_ons.of[view->row()];
    if (start == 0) {
        own.corners = ui::OwnLockCornersOut();
        return;
    }
    g_lock_ons.view = view;
    own.monster = LockedOn(*view);
    const bool company = NotAlone(*view) && !SwitchOn(TestSwitch::kLockOnOwnAlone);
    if (company && !Covered(*view)) {
        for (int row = kMaxPlayers - 1; row >= 0; --row) { // (the outermost first: the inner ones lie over them)
            const std::optional<PlayerNo> player = PlayerNo::FromRow(row);
            if (player && player != view && LockedOn(*player) >= 0) {
                LockOnShown::Of &of = g_lock_ons.of[row];
                of.monster = LockedOn(*player);
                of.step = StepOf(*player, *view);
                BesideViewPass(*player, DrawBeside);
            }
        }
    }
    ui::OwnLockCornersIn(company ? view : std::nullopt);
}
