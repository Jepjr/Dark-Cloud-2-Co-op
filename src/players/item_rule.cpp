// item_rule.cpp: whether a number another copy sent is an item the game has (item_rule.hpp). Jep, 2026-12-27.
#include "coop/players/item_rule.hpp"

#include <cstring>

#include "coop/players/game_api.hpp"

namespace coop {
namespace {
CGameDataUsed RecordOf(const void *record) { // (bytes off the wire lie anywhere)
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), record, sizeof item);
    return item;
}
} // namespace

bool IsGameItem(int item_no, int used_type) {
    const int type = GetItemDataType(item_no); // (bounded by the game: GetCommonData)
    return type != ITEM_DATA_NONE && (used_type == kAnyItem || ConvertUsedItemType(type) == used_type);
}

bool ItemRecordFits(const void *record, int used_type) {
    const CGameDataUsed item = RecordOf(record);
    return item.item_no <= 0 || (IsGameItem(item.item_no, used_type) && (used_type == kAnyItem || item.used_type == used_type));
}

bool ItemInReach(const void *record) {
    return RecordOf(record).item_no < ITEM_NO_MAX;
}

} // namespace coop
