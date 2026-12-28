// ability_acts.cpp: a support character's ability used in a player's own menu (CMenuChrCngMenu, menuchr.cpp; setup-decisions 157;
// DCO2-NEW-coop-s10-support-pick). Jep, 2026-12-20. Nothing here draws.
// The page runs on the copy that draws the menu alone (own_part.cpp), and what it writes there is its menu's view (acts_view.cpp): so
// the ability used is told as an act (ActKind::kAbility) and every copy's step runs it (players support.cpp RunAbility). The four that
// act on both heroes in the plain game act on the hero of the player who picked them alone (Priest Bruno on those of its whole floor,
// decision 163; HeroAlone), in the page's own checks too.
#include <cstring>
#include <optional>

#include "coop/players/own_life.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/support.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: tick (the page's reads between two of its lines). The other heroes out of the page's reach now.
struct AbilityReads {
    std::optional<support::HeroAlone> alone;
};
AbilityReads g_ability_reads;

bool ActsOnHeroes(int npc) {
    return npc == PARTY_NPC_MINA || npc == PARTY_NPC_DR_DELL || npc == PARTY_NPC_PRIEST_BRUNO || npc == PARTY_NPC_OLIVIE;
}

// Whose menu this is: an own menu's player, or the player whose pass runs the page (a menu that holds the world).
std::optional<PlayerNo> AbilityOwner() {
    const std::optional<PlayerNo> owner = ActOwner();
    return owner ? owner : InPass() ? PassingPlayer() : std::nullopt;
}

} // namespace
} // namespace coop

using namespace coop;

void CoopSeamAbilityHeroes(int npc, int open) {
    g_ability_reads.alone.reset();
    if (const std::optional<PlayerNo> owner = AbilityOwner(); open != 0 && owner && ActsOnHeroes(npc)) {
        g_ability_reads.alone.emplace(*owner, npc);
    }
}

void CoopSeamAbilityRun(void (*ability)(int &used), int *used, int npc) {
    const std::optional<PlayerNo> owner = AbilityOwner();
    if (owner && !ActOwner()) { // (a menu that holds the world: what runs here is what counts)
        support::RunLines(*owner, npc, ability, *used);
        return;
    }
    std::optional<support::HeroAlone> alone;
    if (owner) {
        alone.emplace(*owner, npc);
    }
    ability(*used);
}

void CoopSeamAbilityUsed(int npc, int command, CGameDataUsed *item, int gift, int gifts) {
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    if (npc == PARTY_NPC_PARN && command >= 0 && command <= 2) {
        HoldWayPrice(*owner, WayPriceOf(static_cast<int>(WayPrice::kSupport) + command)); // (his is a way out: paid as it is taken)
        return;
    }
    const bool repairs = npc == PARTY_NPC_CEDRIC && command != 2;
    PlayerAct  act{ActKind::kAbility, {}, ActPlace{ActPlaceKind::kNone, command, 0}, {}, npc};
    if (repairs) {
        const std::optional<ActPlace> place = MenuPlaceOf(item);
        if (!place) {
            SayUnnamedAct(*owner, "repair");
            return;
        }
        act.a = *place;
    }
    const support::AbilityNote note{gift, gifts}; // (read for a gift's townsperson alone)
    std::memcpy(act.note.data(), &note, sizeof note);
    AskAct(*owner, act);
}

int CoopSeamNearStun() {
    return ActOwner() ? 1 : 0;
}
