// free.hpp: the one answer to "is this player free" (design-principles A5; s9-one-busy-question; DC1 coop_worlds.cpp CallFree, one question for
// all its callers). Jep, 2026-12-27.
// Everything that asks a player something asks here first: what the player does is one table (free.cpp), and what a question comes up over on
// purpose is said there, at its line. A new question is a new name below, and its box comes up by BoxComesUp alone (player_table.hpp BoxOnScreen).
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

// Who asks. A player is asked one thing at a time: a box waits for those named before it (BoxComesUp).
enum class Question : unsigned char {
    kStory,      // the step's: a story scene's ready question, and a call to one from another place
    kFloorCall,  // the step's: a floor for one hero, its player elsewhere
    kReadyBox,   // the box of either, and of who opened the door: whether its player may be asked, the step has judged (the two above)
    kTrade,      // the hero trade
    kTradeWaits, // ... its asker's own box, "Waiting for ..."
    kAlong,      // "Come along?"
    kDown,       // the box of one who lies down
    kRevive,     // the question beside one who lies down
    kGive,       // an item asked of the player
    kCount
};

// Why the player cannot be asked that now, in words for a line of the log; nullptr: it is free. The same on every copy (the step may ask). A
// box asks BoxFree, which adds what its copy alone knows.
const char *NotFree(PlayerNo player, Question asks);
// A box of ours may come up for the player on this copy, or stay up: it plays here, NotFree has no word against it, and no menu, pause or box
// named before that one is up on its screen. Each copy's own: never the step's.
bool BoxFree(PlayerNo player, Question asks);

// Why the player's hero cannot change now, though the game was asked before and let it (a trade said yes to, a change picked): the change waits.
// nullptr: it runs. A player who is not in this place waits for nothing: a leave, a cut and a scene end its event, and with that the wait. A
// player's own change that waits holds nobody else's; a trade that does lets no other trade be made until it ran (trade.cpp AnyDue).
const char *HoldsChange(PlayerNo player);

} // namespace coop
