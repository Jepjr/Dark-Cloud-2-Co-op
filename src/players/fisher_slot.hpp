// fisher_slot.hpp: each player's own fishing (debug\notes\fishers-own.md; DC1 DCO-02): in a pass of a player the game's globals hold that one's
// fishing, outside every pass the place's, which is none, a race or a ride. Internal to players. Jep, 2026-12-26.
#pragma once

#include <functional>
#include <optional>

#include "coop/core/player_types.hpp"

class mgCMemory;
struct SubGameInfo;

namespace coop::fisher {

// Around a player's pass, a step's or a view's: its fishing in, and out again. Whoever does not fish: nothing is moved.
void PassIn(PlayerNo player);
void PassOut(PlayerNo player);
// A fishing is about to start in the pass that runs (sgInitSubGame, first): the place's words go aside, and the player's begin as a new game's do.
// Nothing where that player fishes already: the game's own start over the one that runs.
void Begins();
// What sgInitSubGame is handed for the player whose pass runs: its own row's memory, and the song left as it is where another fishes already.
void StartsWith(SubGameInfo &info);
// A fishing's texture blocks lie from the scene's first on, five of them, by row: how far on this one's are.
inline constexpr int kFishingBlocks = 5;
int  BlocksPast();
bool AnothersBlock(int block); // a picture found by its name is never another fisher's
bool AnotherFishes(); // than the player whose pass runs
bool Fishes(PlayerNo player);
int  StartedAs(PlayerNo player); // its place among those who fish by when each started, from 1; a higher one later
// A fishing loaded here for a state that is not put yet (fishing_as_giver.ipp).
void Hold(PlayerNo player, bool held);
bool Held(PlayerNo player);
bool AnyHeld();
// Around this copy's draw of the place: the window that player's catch is shown in. WindowOwner: whose the scene's window 1 is now; nothing: the place's.
void WindowIn(PlayerNo player);
void WindowOut();
std::optional<PlayerNo> WindowOwner();
void StepWindow(); // the game's own step of it, with its fisher in: it opens, tells its words and shuts by that alone
void RoomsReserved(mgCMemory *arena); // (as a town or a dungeon is ready, a session open or not: alike on every copy)
void ResetRooms();
void ResetWindowShown();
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
void DropReads(PlayerNo player); // what its fishing has asked for and not taken yet
void ResetArenas(PlayerNo player);
void ResetIn(); // (a leave is between passes)
void Start();

} // namespace coop::fisher
