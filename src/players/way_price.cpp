// way_price.cpp: what a way out of a floor costs its player (way_price.hpp). Jep, 2026-12-26.
#include "coop/players/way_price.hpp"

#include "coop/core/log_line.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/menu_user_lent.hpp"
#include "coop/players/support.hpp"

namespace coop {

bool WayPayable(PlayerNo player, WayPrice price) {
    CUserDataManager *const user = GetUserDataMan();
    if (price == WayPrice::kNone) {
        return true;
    }
    if (user == nullptr) {
        return false;
    }
    if (price == WayPrice::kHalfPurse) {
        return true; // (half of nothing is nothing, as in the game)
    }
    if (price == WayPrice::kEscapePowder) {
        return user->SearchItemOnItemBrd(ITEM_ID_ESCAPE_POWDER, ITEM_BOARD_ALL) != nullptr;
    }
    const int command = static_cast<int>(price) - static_cast<int>(WayPrice::kSupport);
    return support::PickOf(player) == PARTY_NPC_PARN && user->UseNpcAbility(PARTY_NPC_PARN, command, 0) != 0;
}

void PayWay(PlayerNo player, WayPrice price) {
    CUserDataManager *const user = GetUserDataMan();
    if (price == WayPrice::kNone || user == nullptr) {
        return;
    }
    const int   before = static_cast<int>(user->money);
    const char *what = "half its purse";
    if (price == WayPrice::kHalfPurse) {
        const MenuUserLent lent; // (the lines pay from the menu's user data)
        CoopGameJumpPay(); // the game's own lines (dngmenu.cpp TREE_MAP_ACTION_JUMP, jump_pay: half the purse to jump)
    } else if (price == WayPrice::kEscapePowder) {
        what = "an Escape Powder";
        if (CGameDataUsed *const powder = user->SearchItemOnItemBrd(ITEM_ID_ESCAPE_POWDER, ITEM_BOARD_ALL)) {
            powder->DeleteNum(1); // the game's own (menusys.cpp, the item's YES)
        }
    } else {
        what = "its support character's points";
        user->UseNpcAbility(PARTY_NPC_PARN, static_cast<int>(price) - static_cast<int>(WayPrice::kSupport), 1); // the game's own (menuchr.cpp)
    }
    LogLine("players: player %d's way out is paid as it goes: %s, purse %d to %d\n", player.number(), what, before, static_cast<int>(user->money));
}

} // namespace coop
