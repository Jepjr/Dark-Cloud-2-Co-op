// way_price.hpp: what a way out of a floor costs its player, taken on the step it goes and never otherwise (s9-way-out-price; DC1 DCO-192: an
// act is applied on its tick or refused whole). Jep, 2026-12-26.
// A menu's way out and a fallen player's: the price goes with the way out (player_table.hpp kLeave, kDownLeave), waits with it in leave.cpp
// g_leave while everyone is asked, and is paid by LeavePays as the players part. A way out refused, cancelled or never asked costs nothing.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

// kHalfPurse: the floor map's jump from a floor not cleared, and a fallen player's Leave. kEscapePowder: one from its bag. kSupport and the two
// after it: the points of its support character's first to third ability (Parn's way out).
enum class WayPrice : int { kNone = 0, kHalfPurse, kEscapePowder, kSupport, kSupportLast = kSupport + 2 };

// A number as its act carries it; one that names no price: none.
constexpr WayPrice WayPriceOf(int number) {
    return number > 0 && number <= static_cast<int>(WayPrice::kSupportLast) ? static_cast<WayPrice>(number) : WayPrice::kNone;
}

// Whether the player has it now, and the payment, by the game's own lines. Both with the player's values in the game (its pass, or RunAs).
bool WayPayable(PlayerNo player, WayPrice price);
void PayWay(PlayerNo player, WayPrice price);

} // namespace coop
