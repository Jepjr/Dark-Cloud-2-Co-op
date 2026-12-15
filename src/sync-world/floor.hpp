// floor.hpp: what a group did to the dungeon floor it stands on, in words (sync-world's own; s9-drop-kept). Jep, 2026-12-17. DC1's answer:
// coop_interact_doors.ipp FloorKeep (kWhatFloorKeep: the cells of the map seen, the chests opened) and coop_worlds.cpp kWhatGate (a floor's
// gate opened): told a word as each changes, put on a hearer's floor only where it is the same build of the same floor. A floor's chests,
// gates and map lie in the floor, never in the save, so a copy that takes another group's floor had them all back as that group left them:
// the chest shut, and what was in it in the finder's bag already.
// One thing DC1 has no word for: what the floor's Map and Magic Crystal show. They go in no bag (CUserDataManager::GetItemNotOver sets a bit of
// the floor), so with their chests open and nothing said of them they were gone for good.
// Monsters are each group's own, as in DC1 (their kills are a word each: kFloorKills, kMonsterKills).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "coop/core/world_word.hpp"

namespace coop::sync {

inline constexpr int kFloorChests = WorldWhatPlaces(WorldWhat::kFloorChest);
inline constexpr int kFloorGates = WorldWhatPlaces(WorldWhat::kFloorGate);
inline constexpr int kFloorShows = WorldWhatPlaces(WorldWhat::kFloorShown);
inline constexpr int kSeenParts = WorldWhatPlaces(WorldWhat::kFloorSeen); // ... of sixteen cells each

// The floor as a look sees it. All zero: no floor here.
struct FloorSeen {
    std::uint32_t                            key = 0;    // this build of this floor
    std::array<std::uint32_t, kFloorChests>  chests{};   // each chest still shut, by what it is (0: none, opened, or with the floor's own key in it)
    std::uint32_t                            gates = 0;  // the gates opened, a bit each
    std::uint32_t                            shown = 0;  // what its Map and its Magic Crystal show, a bit each
    std::array<std::uint16_t, kSeenParts>    cells{};    // the cells the small map shows
    friend bool                              operator==(const FloorSeen &, const FloorSeen &) = default;
};
static_assert(sizeof(FloorSeen) == 4 + 4 * kFloorChests + 4 + 4 + 2 * kSeenParts); // (an arriver is told it by its bytes: ShadowBehind)

FloorSeen FloorNow();
// What changed on the floor since `was`, which is the floor as it is after: nothing where it is another floor.
void FloorChanges(FloorSeen &was, std::vector<WorldWord> &into);
bool FloorWordFits(const WorldWord &word);
// A word put on this group's floor: nothing where it is of another, or of another build of it.
void PutFloor(const WorldWord &word);

} // namespace coop::sync
