// ending_captions.hpp: the captions over the last ending's movie, for a player taken there from another place (s10-ending-captions). Jep, 2026-12-22.
// The boss's own scene sets them just before its movie, line by line, in each language's script but the English. Map s60's event, which such a
// player is shown, sets others that miss the movie's words. So as that movie is asked for, the boss's script of this copy's language is run
// beside it up to its own movie, its caption commands the game's own, and nothing else it asks is done.
#pragma once

namespace coop {

// The boss's captions, turned on, where none are on; in English none.
void LastEndingCaptions();

} // namespace coop
