// own_writes.cpp: what a player's own menu writes into an item in place, told as acts (players menu_writes.hpp; s10-spectrum-act). Jep, 2026-12-25.
// Nothing here draws.
#include <optional>

#include "coop/core/switches.hpp"
#include "coop/players/menu_writes.hpp"
#include "coop/players/players.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: tick (one frame of the name entry). The number of the item it names, before the game's lines may make another weapon of it.
struct NamedItem {
    int was = 0;
};
NamedItem g_named_item;

std::optional<PlayerNo> WriteOwner() {
    return SwitchOn(TestSwitch::kMenuWritesOwn) ? std::nullopt : ActOwner();
}

} // namespace
} // namespace coop

using namespace coop;

void CoopSeamFuse(CGameDataUsed *weapon) {
    const std::optional<PlayerNo> owner = WriteOwner();
    if (!owner || weapon == nullptr) {
        return;
    }
    if (const std::optional<ActPlace> place = MenuPlaceOf(weapon)) {
        AskAct(*owner, writes::FuseAct(*place, *weapon));
    } else {
        SayUnnamedAct(*owner, "spectrum put into a weapon");
    }
}

void CoopSeamBoil(CGameDataUsed *fish) {
    const std::optional<PlayerNo> owner = WriteOwner();
    if (!owner || fish == nullptr) {
        return;
    }
    if (const std::optional<ActPlace> place = MenuPlaceOf(fish)) {
        AskAct(*owner, writes::BoilAct(*place, *fish));
    } else {
        SayUnnamedAct(*owner, "boiled fish");
    }
}

void CoopSeamItemNamed(CGameDataUsed *item, const char *name) {
    if (name == nullptr) {
        g_named_item.was = item != nullptr ? item->item_no : 0;
        return;
    }
    const std::optional<PlayerNo> owner = WriteOwner();
    if (!owner || item == nullptr) {
        return;
    }
    if (const std::optional<ActPlace> place = MenuPlaceOf(item)) { // (none: a fish in the aquarium, told by its id: CoopSeamFishNamed)
        AskAct(*owner, writes::NameAct(*place, g_named_item.was, item->item_no != g_named_item.was ? item->item_no : 0, name));
    }
}

void CoopSeamEscape(CGameDataUsed *powder) {
    const std::optional<PlayerNo> owner = WriteOwner();
    if (!owner || powder == nullptr) {
        return;
    }
    if (const std::optional<ActPlace> place = MenuPlaceOf(powder)) {
        AskAct(*owner, PlayerAct{ActKind::kDelete, *place, ActPlace{}, ActPlace{}, 1});
    } else {
        SayUnnamedAct(*owner, "Escape Powder");
    }
}
