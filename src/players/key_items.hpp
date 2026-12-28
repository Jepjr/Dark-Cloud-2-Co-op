// key_items.hpp: the world's key items, one list for everyone (s9-key-items; setup-decisions 142). Jep, 2026-12-16.
// DC1's answer: coop_inventory.cpp's g_key_ring (RingItem, RingAdopt): key items are the world's, in no player's bag. DC2 has one board for
// everything, and its finds, counts and windows read that board's places (userdata.cpp SearchItemOnItemBrd, GetNumSameItem; menusys.cpp
// CItemSelect::SetPtrList), so here the list is laid onto every player's board as ordinary places.
//   - Found by looking, as DC1's lists of things are (coop_items.cpp Look): what a board holds now against what was laid on it. So no
//     routine that gives, spends or moves an item has to be known (the Use Item window takes its item off the place itself).
//   - Settle, first in each step of the world on every copy: what the boards gained or lost goes to the list, and from it onto every
//     board of this copy's group. A player apart has its board from its own group, by its words (sync-world).
//   - Anything that writes a board or a hero's record but the step's play (a bag given, a loan's end, another group's word) says Moved first:
//     what play did until then is counted, and the boards are laid again, never counted.
//   - A full board: the item stands in one of the game's overflow places, and goes to the first free place of the board once there is one.
//     Four of those places stay empty for what a script gives; what finds no place is on the list all the same, and laid later.
//   - Nothing is laid into a place in use, nor moved from one (key_items.cpp PlaceInUse): a player's own open menu, an item on its way.
//   - A floor's own keys (kind 26) stay its group's: no word of them is said, so the game's own clearing as a group leaves a floor
//     (CheckItemDngKey) takes them from that group alone, and whoever stands on the floor still has them (DC1 RingLostGateKey).
//   - Each has an id, so one key two groups spend is gone once; those the game counts are a number, and both groups' count goes in.
// With nobody in (the plain game) the list follows the one board and changes nothing. The twin key-items-own: each player's own, as before.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>
#include <vector>

#include "coop/players/player_table.hpp"

namespace coop::keys {

// Whether the item is one everyone shares: the game's kinds 26 (dungeon keys), 27 (story items), 21 (the Badge Box) and 29 (the
// Aquarium), and the Camera, the Photo Album, the Help Receiver, the Cooking Stove and the Medal Holder.
bool Shared(int item_no);
// Whether the world's one list holds it now: shared, someone in, and the list not each player's own (the twin key-items-own).
bool OneForAll(int item_no);

void Settle(); // first in the world's step (passes.cpp)
void Moved();  // before a write of a board, or of a hero's record, that is no player's doing
// What play did until now goes to the list, and the boards stay looked at as they are: what it does from here on is counted too (Moved
// forgets them, for a write that is no find: a find after it, before the next Settle, is taken off again). No board is laid.
void Count();

// The list: alike on every copy of a group. An item the game lets a board have one of has an id, never 0 and never given twice; one it
// counts (the Treasure Chest Keys, the Crunchy Bread) is a number. Both by item number, 0: the world has none.
int                            CountOf(int item_no);
std::span<const std::uint32_t> Ids();
std::span<const std::int16_t>  Numbers();

// Whether an item is spent in numbers, so its words say how many more or fewer (else one of it, by its id).
bool Counted(int item_no);

// A word of another group (sync-world words.cpp), between two steps. value: the item's id, or of one that is counted how many more
// or fewer (a word goes in once, by its own number: core words_had.hpp).
bool WordFits(int item_no, std::uint32_t value);
void PutFound(int item_no, std::uint32_t value);
void PutSpent(int item_no, std::uint32_t value);
// An item this group used up is the world's again, found anew (before_fight.cpp: everyone fell in the fight it was used for).
void ComesBack(int item_no);

// What a player paid for a thing it made of which the world has one (the Aquarium; s10-unique-made-apart), kept with the thing's id under the
// player's profile, whose bag it is. Two groups apart may each make one; where they hear of each other the lower id stands, and the maker of
// the other gets its materials back (DC1 coop_items.cpp:357 PutTown: the losing building "is back in the parts menu"). They go
// back in the maker's own group alone (Refund), each as it goes in and off the note at one moment, so once. By the game's own GetItem:
// a full bag's go to its overflow places; what finds no place there either stays owed, and goes in once there is one.
// Cells, four things to a player: the item (kOwed with it: its thing gave way), its id, and each material with its amount below it; 0 none.
inline constexpr int kPaidSlotCells = 2 + static_cast<int>(std::tuple_size_v<decltype(MakeNote::material)>);
inline constexpr int kPaidCells = 4 * kPaidSlotCells;
using PaidCells = std::array<std::uint32_t, kPaidCells>;
void      Made(PlayerNo player, const MakeNote &make); // in the making's act, once it is on the maker's board
PaidCells PaidOf(PlayerNo player);
// What is owed goes into the bags of these players (as bits), between two steps: those of this group whose own input counts, with no menu
// open and no act of one coming (link FollowWords: it alone knows who is apart by a lost link, whose body still stands here).
void Refund(std::uint32_t players);
// A cell of a player of another group, its owner's word (sync-world words.cpp).
bool PaidFits(int cell, std::uint32_t value);
void PutPaid(PlayerNo player, int cell, std::uint32_t value);

// The game's record as the plain game has it: no item past the game's most over the board and both heroes' places (a save's image,
// loan.cpp; the last player gone). Nothing where no player was in since the list began.
void AsOneRecord();

// A save's load (bags.cpp): from_file: the list the save's own bags file holds (its item numbers), else nullptr: what the board in the
// game's record holds is the list (a save from before this, or one the plain port wrote over). boards: more bags whose key items go in once
// (a file from before this, where each bag had its own). New: the game's world starts anew, and what it starts with is the list.
// paid: the notes of what was paid as that file holds them (PaidForSave), empty: none.
void Loaded(const std::vector<std::int16_t> *from_file, std::span<const unsigned char *const> boards, std::span<const unsigned char> paid);
void New();
// The list as a save holds it: each item's number, with what play changed since the last step.
std::vector<std::int16_t> ForSave();
std::vector<unsigned char> PaidForSave();

// The list and what was laid, as an arriver's anchor carries it (bags.cpp BagsCarried) and the checksum sums it.
std::vector<unsigned char> Bytes();
bool                       Take(std::span<const unsigned char> bytes, bool put); // put false: only whether they are this build's

void Start(); // the checksum's part

} // namespace coop::keys
