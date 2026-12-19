// rod_away.hpp: where a rod that is put away goes, and the changes of place that put it there (rod.cpp; s10-rod-points). Jep, 2026-12-22.
// Two sides reckon it: the group that takes its player's departure, and the player's own copy, apart, whose look at what changed sees the
// record as that group has it. One rule for both, or a rod is told to a second place. No game header: players-selftest.cpp plays both sides.
#pragma once

#include <algorithm>
#include <utility>
#include <vector>

namespace coop::rod {

// The bag's first free place, those beyond a full bag last (the game's own finds go over to them: ITEM_BOARD_ALL), or nullptr.
template <typename Item, typename Free> Item *FreePlace(Item *board, int places, Free &&free) {
    Item *const found = std::find_if(board, board + places, free);
    return found != board + places ? found : nullptr;
}

// The pairs that change places, in turn (undone the last first). kept: where the weapon the rod took the place of is, a place of the bag or
// the menu's hand. Out of the hand the rod goes on to the first free place: no one sees that hand once its player is gone.
template <typename Item, typename Free>
std::vector<std::pair<Item *, Item *>> AwaySwaps(Item *slot, Item *kept, Item *hand, Item *board, int places, Free &&free) {
    std::vector<std::pair<Item *, Item *>> swaps{{slot, kept}};
    if (Item *const place = kept == hand ? FreePlace(board, places, free) : nullptr; place != nullptr) {
        swaps.emplace_back(hand, place);
    }
    return swaps;
}

} // namespace coop::rod
