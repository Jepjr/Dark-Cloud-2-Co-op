// acts.hpp: a player's own menu's acts, internal to players (players.hpp has the module's part). Jep, 2026-12-11.
#pragma once

#include "coop/core/player_types.hpp"

class CGameDataUsed;

namespace coop {

// The players' start: the part "hand" in the checksum's registry.
void ActsStart();
// The item used on the game's hero of that index by the Items page's own use (CMenuItemUse::UseItem), for that player: on its own life where it has one
// (own_life.hpp), which the hero's record holds meanwhile.
void UseOnHero(CGameDataUsed &item, int hero, PlayerNo of);

} // namespace coop
