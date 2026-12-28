// before_fight.hpp: everyone fell at a boss: the story is as it was before the fight, so the boss stands there again (s10-boss-again-after-defeat).
// Jep, 2026-12-27. DC1's answer: DCO-284, the defeat rule (everyone wakes in town, nothing gained is lost); DC1's bosses can be entered again as
// they are, DC2's scripts take a second entry for the fight done or under way (d01b01.luau:1694, s20.luau:222), so here their marks go back.
// One rule for every boss, no flag's number: core story_kept.hpp. The fight is the game's own word: its bar on leaving the floor
// (CSaveData's control bit 1), which every boss's script puts up as the fight begins and takes away as it is won. Not up (a won fight, any
// other floor): nothing is put back. debug\test\selftest\test_boss_marks.py reads every boss's script for it.
// Back go the story's flags, its party and who may be changed to, and the story's items used up on that floor (the Starglass, without which no
// way leads to the ship). What was gained stays: items, weapons, experience, chests, the counters; the purse is halved as at every defeat.
#pragma once

#include <span>
#include <vector>

namespace coop::before {

void FloorLoads();                    // a floor's load starts (link CoopSeamLoadFloor)
void Step();                          // each step of the world, before anything of it (passes.cpp)
void Spent(int item_no);              // this group used up an item of the story's (key_items.cpp Look)
bool Heard(int flag, bool set);       // another group's word of a story flag (sync-world words.cpp): whether it goes in
void EveryoneFell();                  // the defeat's way out, before its move (downs.cpp)
void Forget();                        // a save's load, a new game: another world

// As an arriver's anchor carries it, and the checksum sums it.
std::vector<unsigned char> Bytes();
bool                       Fits(std::span<const unsigned char> bytes);
bool                       Take(std::span<const unsigned char> bytes);

void Start(); // the checksum's part

} // namespace coop::before
