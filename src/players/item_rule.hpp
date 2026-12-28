// item_rule.hpp: whether a number another copy sent is an item the game has (s10-item-number-one-rule). Jep, 2026-12-27.
// DC1's answer: DCO-989, coop_items.cpp ItemRecordFits: one check wherever an item's record comes in: empty, or an item the game has, of the
// kind that place holds. Each reader here had a test of its own, and a fish and what a body wears had none.
#pragma once

namespace coop {

inline constexpr int kAnyItem = -1;

// An item the game's tables have; of a kind (the game's USED_ITEM_TYPE: ConvertUsedItemType), where one is asked. Any number may be asked.
bool IsGameItem(int item_no, int used_type = kAnyItem);
// The same of an item's record (PlayerUserData::kPlaceBytes): empty (0 or below, as the game takes it), or an item the game has; of a kind: by
// its own mark too.
bool ItemRecordFits(const void *record, int used_type = kAnyItem);
// The looser one, for what a save keeps as it is: empty, or a number its item tables reach. One in reach that no table has is kept, as a save
// keeps it: a mod's that is not there now, in any bag of the host's, is no reason to refuse a friend, and the game finds nothing for it
// (GetCommonData). For the bags (CarriedBagsFit), a hero's items and the board (loan AsPlayedFits), and what a body wears that its load does not open.
bool ItemInReach(const void *record);

} // namespace coop
