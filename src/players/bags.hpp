// bags.hpp: each player's bag (plan.md stage 6 task 9, K7; design-principles B, C4), internal to players. Jep, 2026-12-08.
// One world image, a bag per profile: the game's item board (used_data) and gilda (money) are each player's own, in its
// session row's record (PlayerUserData); the heroes' records, the Ridepod, the badges and everything else of the user data
// stay the one world's. The record is the swap set's value of those two fields for the player (swap::AddKept): the game's own
// routines (GetItem, DeleteItem, AddMoney, the equip swap) act on the bag of the player whose values are in the game's record.
// The bag in the game's record between passes is the holder's; while nobody holds (before any place has a holder) it is the resting
// player's (swap::Resting: whom the last give laid it for, or whom the anchor names), whoever's body the game's own is: the first
// hand-over puts it back in that player's record and the first holder's in (DCO2-NEW-coop-s7-continue-slot: with the lowest player on
// a hero the game's body is not, the game body's player took the lowest player's bag as its own). A player who joins with no saved bag starts
// with an empty board and no gilda (DC1: a new profile starts with an empty bag).
// A bag follows its profile, never its seat (DC1 coop_inventory_profilebags.ipp:3-6, DCO2-NEW-coop-s7-profile-bags): the
// world keeps every profile's bag by name, whoever plays, and a bag nobody takes is kept for its profile (bags.cpp g_store).
// Each seat takes the bag of the profile it is named at a load, a join and the lobby's naming (one give).
// Saved with the save, in co-op's own file beside it ("<save>.coop-bags"; the game's save format is untouched): the profile
// whose bag the save's own image holds, and every other profile's bag the world keeps (seated, away, or kept), stamped with
// the save's counter; a plain save (nobody joined) keeps them too, and one with no bag to keep removes the file (DC1). A loaded
// save gives each seat the bag saved under its profile, or an empty one (none saved): the bags file beside it is read whole
// whatever save's counter it carries (DC1 reads the slot's bags file as it is). The bag size is the world's (the save's flag the
// game's GetItemBoardMaxNum reads), never a bag's: one upgrade is every profile's.
// The world's key items are one list (key_items.hpp), in that file too; every bag holds them.
// What another mod keeps with the save for each player goes with the bag, everywhere the bag does (mod_saved.hpp).
// One commit of save and bags (s6-bags-save): the bags are taken when the game builds the save's image (a floor's entry is
// built long before it is written), and go beside the save only after the game's own write of that image succeeded, through
// the game's own writer (a new file renamed into place). A save that fails, or finds its name taken, changes no bags file.
// What is left between the two renames: the save in place and the bags file not yet (a crash there, or a bags write that
// fails): that save then loads with the bags of the save before it, each profile's as that save kept them.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"

namespace coop {

// The swap set's bag fields (once the user data is there).
void AddBagFields();
// The player joins the session: its record takes the bag of its profile (kept, else empty).
void NewBag(PlayerNo player);
// The player whose bag the game's record holds now: inside a pass the passing player, between passes the holder, else the resting player
// (swap::Resting). The one answer: nobody else asks whose it is.
std::optional<PlayerNo> BagInGame();
// Runs act with the player's bag in the game's record (its item board), so the game's own routines act on that bag: the bag
// the record holds is put aside, and both are where they were after (the player's, changed, in its own record). A player
// with no bag: nothing runs.
void WithBagInGame(PlayerNo player, void (*act)(void *), void *arg);
// The bags of the profiles nobody in the session plays now: one kept for its profile, or one whose player left (s10-items-away; decision 167). The
// same on every copy of a group, in one order. key: the profile's name as a number, never 0 (its place in the list changes; a thing has an id).
struct AwayBag {
    std::uint32_t        key = 0;
    std::string          name;            // as it is shown
    std::optional<Character> hero;        // the one it played last; nothing: not known (a save from before that was kept)
    const unsigned char *board = nullptr; // its places, until the next change of a bag
};
std::vector<AwayBag> AwayBags();
// The player in the session who plays the profile of that key, or nothing.
std::optional<PlayerNo> PlayerOfProfile(std::uint32_t key);
// Runs act with that profile's bag in the game's record, as WithBagInGame does a player's. false: no such bag is away.
bool WithAwayBagInGame(std::uint32_t key, void (*act)(void *), void *arg);
void ResetBagVisit(PlayerNo player); // the player left: no board holds its bag for an act (records.hpp)
// Before a game begins: runs act with the bag of the profile of that name in the game's record. first: it is the host's, whose the record's own bag is where no
// profile is known to have it. false: that profile has no bag yet (a new one).
bool WithProfileBag(const std::string &name, bool first, const std::function<void()> &act);
// Tells add the item number of each place of the player's bag, in order (0: an empty place). A player with no bag: nothing.
void AddBagItems(PlayerNo player, const std::function<void(int)> &add);
// A thing of the player's that no bag of its has a place for: it waits for room there; past the four that may, with the save's items on their way
// (saved, and the player's again as one of the four has landed: WaitingStep).
void KeepForRoom(PlayerNo player, const std::array<unsigned char, PlayerUserData::kPlaceBytes> &item);
// Each step, on every copy of a group alike: what waits past the four of a player here goes on its way as soon as there is a place among them.
void WaitingStep();
// The player's group, elsewhere, says that this thing is on its way to it: it waits on this group's list no more (items_between.cpp PutWord).
void WaitsThere(PlayerNo player, std::span<const std::byte> item);

} // namespace coop
