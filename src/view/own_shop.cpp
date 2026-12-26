// own_shop.cpp: a shop's page that a player's own town talk opened, on that player's copy alone: what it buys and sells told as its acts
// (players shop_acts.cpp runs them in every copy's step), and a purchase the step refused said on the page by the game's own words (seams
// coop_seam.hpp CoopSeamShopBuy to CoopSeamShopRefused; own-event.md). Jep, 2026-12-25. Nothing here draws.
// The page's own lines run on at once, on the menu's view of the world (acts_view.cpp), as every own menu's do.
#include <cstdint>
#include <optional>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/shop_acts.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

using namespace coop;

namespace {

// LOCAL, lifetime: session. How many of the player's refused purchases its pages here have said, or were before the page that is open. Never read by the step.
struct OwnShop {
    int said[kMaxPlayers] = {};
};
OwnShop g_own_shop;

shop::ShopNote NoteOf(int item_no, int count, int total, int mode) {
    return shop::ShopNote{static_cast<std::int16_t>(item_no), static_cast<std::int16_t>(count), static_cast<std::int16_t>(mode), 0, total};
}

} // namespace

void coop::OwnShopOpens(PlayerNo player) {
    g_own_shop.said[player.row()] = shop::LastRefused(player).times;
}

void CoopSeamShopBuy(int item_no, int count, int total, int mode) {
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    LogLine("players: own menu: player %d's shop is told yes to %d of item %d for %d", owner->number(), count, item_no, total);
    if (!SwitchOn(TestSwitch::kShopUntold)) {
        AskAct(*owner, shop::BuyAct(NoteOf(item_no, count, total, mode)));
    }
}

void CoopSeamShopSell(CGameDataUsed *item, int count, int total, int mode) {
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner || item == nullptr) {
        return;
    }
    LogLine("players: own menu: player %d's shop is told yes to the sale of %d of item %d for %d", owner->number(), count, item->item_no, total);
    if (SwitchOn(TestSwitch::kShopUntold)) {
        return;
    }
    if (const std::optional<ActPlace> place = MenuPlaceOf(item)) {
        AskAct(*owner, shop::SellAct(ActPlace{place->kind, place->no, 0}, NoteOf(item->item_no, count, total, mode)));
    } else {
        SayUnnamedAct(*owner, "sale");
    }
}

void CoopSeamShopRefused(int &refuse, int &item_no, const CShop &goods, short &back) {
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    const shop::Refused &why = shop::LastRefused(*owner);
    if (std::exchange(g_own_shop.said[owner->row()], why.times) != why.times) {
        refuse = why.why;
        item_no = why.item;
        back = goods.item_num > 0 ? 0 : 1; // (where the page goes back to from its words: the goods, or the bag when none are left)
        coop::LogLine("players: own menu: player %d's shop says why (%d) item %d is not theirs", owner->number(), why.why, why.item);
    }
}
