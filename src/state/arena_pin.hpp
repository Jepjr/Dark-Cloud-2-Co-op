// arena_pin.hpp: where the arenas' pinned places are (arena_pin.cpp). Jep, 2026-12-15.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace coop::state {

bool InPinPlaces(const void *at);

// Where a block of `bytes` past `lead` would lie, were it made now for the owner at `owner`: its first byte, its bytes from there and
// its lead, as CoopSeamArenaMap gives them. `held`: where that owner's outgrown block lies (0: it has none), which gives its place up
// first; `taken`: the places of blocks to be made before it. False: it would have no pinned place.
struct PinBlock {
    std::uintptr_t start = 0;
    std::size_t    size = 0, lead = 0;
};
bool PinPlaceFor(std::uintptr_t owner, std::size_t bytes, std::size_t lead, std::uintptr_t held, const std::vector<std::uintptr_t> &taken, PinBlock &out);

} // namespace coop::state
