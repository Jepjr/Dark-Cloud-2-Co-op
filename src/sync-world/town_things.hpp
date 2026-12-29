// town_things.hpp: what a friend took of a place, on the place as it stands loaded here (sync-world's own; town-seen-same). Jep, 2026-12-29.
// The save's flag says a town's chest is opened, and the game looks at it only as it loads the town (editloop.cpp UpdateTrBoxFlag); three things
// that lie about for one visit (a story's) have no flag at all, only their point of the map. DC1's answer: coop_worlds.cpp kWhatFloorKeep, a thing
// taken apart goes from the others' place as the word comes (DCO-18: an opened chest stays open).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "coop/core/world_word.hpp"

namespace coop::sync {

// The chest of that map with that flag goes as the game itself takes an opened one away (CMap::DeleteTrBox), wherever the map stands loaded.
void ChestTaken(int map_no, int flag);

// Each thing that lies about: 0 its place is not loaded here, 1 it is there, 2 it is taken.
using PickupsSeen = std::array<std::uint8_t, static_cast<std::size_t>(WorldWhatPlaces(WorldWhat::kPickup))>;
PickupsSeen PickupsNow();
// Those taken since `was`, in one stay in their place; `was` is as they are after.
void PickupChanges(PickupsSeen &was, std::vector<WorldWord> &into);
// A friend took it: it is gone here too. Nothing where its place is not loaded.
void PutPickup(int pickup);

} // namespace coop::sync
