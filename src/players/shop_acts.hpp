// shop_acts.hpp: what a player buys and sells on a shop's page that its own town talk opened, as acts (shop_acts.cpp; s10-own-event-town). Jep, 2026-12-25.
#pragma once

#include <cstdint>

#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"

class CGameDataUsed;

namespace coop::shop {

// The acts' note: what the page said when its player answered yes.
struct ShopNote {
    std::int16_t item = 0;
    std::int16_t count = 0;
    std::int16_t mode = 0;  // what the shop is paid in (the game's SHOP_SELL_MODE)
    std::int16_t spare = 0;
    std::int32_t total = 0; // the price it showed
};

PlayerAct BuyAct(const ShopNote &note);
PlayerAct SellAct(const ActPlace &place, const ShopNote &note);
// The act on its tick, in the player's pass; sold: what lies in the place it names.
void Run(PlayerNo player, const PlayerAct &act, CGameDataUsed *sold);

// The player's last purchase refused on its tick: how many were till then, why (the game's SHOP_MENU_ERROR) and the item. Its own page says it.
struct Refused {
    int times = 0;
    int why = 0;
    int item = 0;
};
const Refused &LastRefused(PlayerNo player);
void           ResetRefused(PlayerNo player); // the registry's line (start.cpp)

} // namespace coop::shop
