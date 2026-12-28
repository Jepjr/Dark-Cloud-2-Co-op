// own_writes.cpp: what a player's own menu writes into an item in place, told as acts (players menu_writes.hpp; s10-spectrum-act). Jep, 2026-12-25.
// Nothing here draws.
#include <optional>
#include <utility>

#include "coop/core/log_line.hpp"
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

// LOCAL, lifetime: floor (from a menu's YES to that menu's end). The price of each player's way out, by row. Never read by the step.
struct WayPrices {
    WayPrice held[kMaxPlayers] = {};
};
WayPrices g_way_price;

std::optional<PlayerNo> WriteOwner() {
    return SwitchOn(TestSwitch::kMenuWritesOwn) ? std::nullopt : ActOwner();
}

} // namespace

void HoldWayPrice(PlayerNo player, WayPrice price) {
    g_way_price.held[player.row()] = price;
    LogLine("players: own menu: player %d's way out is to cost %d\n", player.number(), static_cast<int>(price));
}

bool WayPriceHeld(PlayerNo player) {
    return g_way_price.held[player.row()] != WayPrice::kNone;
}

void PutWayPrice(PlayerNo player, PlayerAct &act) {
    if (act.kind == ActKind::kLeave && MenuOwner() == player) { // (its menu's close; "Come along?" is no menu's and costs nothing)
        act.b.no += 10 * static_cast<int>(std::exchange(g_way_price.held[player.row()], WayPrice::kNone));
    }
}

void EndWayPrice(PlayerNo player) {
    if (std::exchange(g_way_price.held[player.row()], WayPrice::kNone) != WayPrice::kNone) {
        LogLine("players: own menu: player %d's menu ended before its way out was asked: nothing is paid\n", player.number());
        if (!ActsPending(player)) {
            ResetActsView(player); // (what it showed as paid is not)
        }
    }
}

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
    if (!SwitchOn(TestSwitch::kWayPaidFirst)) {
        HoldWayPrice(*owner, WayPrice::kEscapePowder);
        return;
    }
    if (const std::optional<ActPlace> place = MenuPlaceOf(powder)) {
        AskAct(*owner, PlayerAct{ActKind::kDelete, *place, ActPlace{}, ActPlace{}, 1});
    } else {
        SayUnnamedAct(*owner, "Escape Powder");
    }
}

void CoopSeamJumpPays() {
    if (const std::optional<PlayerNo> owner = ActOwner(); owner && !SwitchOn(TestSwitch::kWayPaidFirst)) {
        HoldWayPrice(*owner, WayPrice::kHalfPurse);
    }
}
