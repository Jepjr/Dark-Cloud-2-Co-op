// state_heap.hpp: the pinned block the world's heap objects and the script VM live in (s8-raw-copy; DC1's recipe 0072, the script
// VM's heap in one arena block). Jep, 2026-12-15. One arena block of its own, so it goes with the arenas into every copy of the
// state, its own bookkeeping inside it: putting the bytes back puts back which blocks are taken too.
// It has two ends. The scripts' memory and whatever else grows goes up from its start. The game's own objects (a map, a model heap)
// lie at its end, each kind in places of its own, a map in its scene slot's: two copies that came to one place by different ways have
// its objects at one address, whatever each one made on the way. A state goes in only where they do (own_words.hpp, the leases and the
// arenas name a map and its heaps by address).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "coop/seam/coop_seam.hpp"

namespace coop::state {

// object: 0, or what the object is for (coop_seam.hpp). Null: no room left, or none of its kind.
void *StateHeapTake(std::size_t bytes, int object = 0);
void  StateHeapGive(void *block);
// The scene's slot whose map the next one made for slot 1 is: a further part of the town is loaded in slot 1's place and put in its own after
// (players town_parts.cpp PutRoomIn). By the order they were made in, a copy that read that part alone had its map where another had none.
void StateHeapMapSlot(int slot);
// Whether an object lies in the block.
bool StateHeapHolds(const void *object);
// The bytes the scripts' memory ever took and those of the objects in it now, for the logs.
std::size_t StateHeapUsed();
// Of a giver's block, read through `read` (an address, where to, how many bytes; false: not in its state): the pieces given back and not
// taken again (start, bytes), sorted. What lies in one is of nothing in use.
using StateRead = std::function<bool(std::uint64_t, void *, std::size_t)>;
std::vector<std::pair<std::uint64_t, std::uint64_t>> StateHeapFree(const StateRead &read);
// The end the scripts' memory grows at, as far as it was ever taken: its start (the block's), and its bytes (a test hook's reading).
const unsigned char *StateHeapScripts(std::size_t *bytes);
// Whether the script VM makes native code: no (its code pages lie where the system puts them), but with DC2_LUA_NATIVE=1 (a
// measurement's). Asked by EnsureState's seam and by the scripts read ahead (then every load is the port's).
bool LuaNativeAsked();

// A standard container's memory from the block: state of ours that grows (the swap set's copies) is carried with the rest.
template <typename T>
struct StateMemory {
    using value_type = T;
    StateMemory() = default;
    template <typename U>
    StateMemory(const StateMemory<U> &) {}
    T *allocate(std::size_t count) {
        return static_cast<T *>(CoopSeamStateTake(count * sizeof(T)));
    }
    void deallocate(T *block, std::size_t) {
        CoopSeamStateGive(block);
    }
    template <typename U>
    bool operator==(const StateMemory<U> &) const {
        return true;
    }
};

} // namespace coop::state
