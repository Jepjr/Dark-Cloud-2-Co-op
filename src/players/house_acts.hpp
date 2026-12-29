// house_acts.hpp: who lives in a house, changed at a player's own window of it (the town's Building Info), run by every copy's step. Internal to
// players and view. Jep, 2026-12-29.
#pragma once

#include <cstdint>

#include "coop/players/player_table.hpp"

class CEditHouse;
class CEditParts;

namespace coop::house {

// The act's note: what the page showed as its player answered yes.
struct HouseNote {
    std::int32_t map = 0;
    std::int32_t part = 0;     // the placed part the house is
    std::int32_t lives = 0;    // who lived there (0: nobody)
    std::int32_t moves_in = 0; // who comes (0: the one there leaves)
};

PlayerAct MoveAct(int part, int lives, int moves_in);
// The act on its tick, in the player's pass: only if the house and the person still are as the page had them.
void Run(PlayerNo player, const PlayerAct &act);
// The part of that number in the town here, while it has a house; nullptr: there is none (any more).
CEditParts *PartAt(int part);
CEditHouse *HouseAt(int part);

} // namespace coop::house
