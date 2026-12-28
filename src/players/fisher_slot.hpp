// fisher_slot.hpp: each player's own fishing (debug\notes\fishers-own.md; DC1 DCO-02): in a pass of a player the game's globals hold that one's
// fishing, outside every pass the place's, which is none, a race or a ride. Internal to players. Jep, 2026-12-26.
#pragma once

#include <functional>
#include <optional>

#include "coop/core/player_types.hpp"

namespace coop::fisher {

// Around a player's pass, a step's or a view's: its fishing in, and out again. Whoever does not fish: nothing is moved.
void PassIn(PlayerNo player);
void PassOut(PlayerNo player);
// A fishing is about to start in the pass that runs (sgInitSubGame, first): the place's words go aside, and the player's begin as a new game's do.
// Nothing where that player fishes already: the game's own start over the one that runs.
void Begins();
bool Fishes(PlayerNo player);
bool AnyFishes();
std::optional<PlayerNo> First(); // the lowest who fishes
// Around the view of a player (a copy's own draw): as a pass, but a fishing neither begins nor ends in it.
void ViewIn(PlayerNo player);
void ViewOut();
// The block with that player's fishing in, whatever is in now: for what asks or draws outside its pass. Whose is in now: In.
void With(PlayerNo player, const std::function<void()> &block);
std::optional<PlayerNo> In();
// The player's line of the record registry: its fishing ended before (rod.cpp Leaves), nothing of it stays.
void Reset(PlayerNo player);
void ResetArenas(PlayerNo player);
void ResetIn(); // (a leave is between passes)
void Start();

} // namespace coop::fisher
