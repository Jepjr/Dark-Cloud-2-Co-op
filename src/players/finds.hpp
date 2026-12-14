// finds.hpp (its code in world.cpp, with the pickups): a player's find that the others hear of, wherever they are (s9-notices-apart; mockup 8, debug\notes\mockups\notices).
// Jep, 2026-12-18. DC1's answer: coop_message.cpp AudienceOfKind and PickupAudience (who hears of a find, by its kind) and
// coop_worlds.cpp CoopWorldsPickupNotice (a find apart, said with where it was made: kWhatNotice). DC1 took the find from the game's
// own "acquired" message on the finder's copy; DC2's are a pickup's take (the game's CPullItem block, run as its taker: world.cpp
// CoopSeamPickupPass) and a script's gift (a chest's, a story's: CoopSeamScriptGift), so the find is taken at each, on every copy of the finder's group alike, and said to the players apart as the
// finder's own world word (sync-world tell.cpp, core world_word.hpp kFound). The players with the finder see the game's own message.
#pragma once

#include <cstdint>
#include <span>

#include "coop/core/player_types.hpp"

namespace coop::finds {

// Who hears of a find (DC1's Audience): nobody but its finder (an ordinary item), whoever stands on its floor (a floor's own key:
// of use there alone), or every player wherever they are (a weapon, a story item).
enum class Audience : std::uint8_t { kFinder, kFloor, kEveryone };
Audience AudienceOf(int item_no);

// The step's: the player took the item (the game's pickup block gave it). Nothing of one only its finder hears of.
void Found(PlayerNo player, int item_no);
// What the player found since the last look (each copy of its group alike), taken: the look after the frame's step says them.
inline constexpr int kFindsATick = 8; // (more in one frame are not said: one a pickup's block, a few a frame at most)
struct Finds {
    int          count = 0;
    std::int16_t items[kFindsATick] = {};
};
Finds TakeFinds(PlayerNo player);

void ResetFinds(PlayerNo player); // the registry's line (records.hpp): a place's start, and a leave

} // namespace coop::finds
