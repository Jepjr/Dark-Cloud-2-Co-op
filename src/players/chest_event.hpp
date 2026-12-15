// chest_event.hpp: the floor's event that runs, as its chests see it (s9-drop-kept). Jep, 2026-12-17.
// A floor's chest is opened by its event's script, which marks it opened (its state) as the scene starts and gives its item when the scene
// has shown it, seconds later or as the scene ends (lib\event\english\treasure_chest.luau, inventory.luau, dungeon_system_scripts_item.luau).
// In between the chest is open and its item in nobody's bag. Who tells a chest (sync-world floor.cpp) tells it as the item is given, or at the
// end of an event that gives none (a full bag), never as it is marked: the giving is the script's own call (CoopSeamScriptItemGiven).
#pragma once

#include <cstdint>

#include "coop/core/player_types.hpp"

namespace coop {

struct ChestEvent {
    bool          runs = false;          // an event runs on this floor
    bool          gave = false;          // ... and its script gave an item since it began
    std::uint32_t opened_before = 0;     // the chests (a bit each, by slot) opened before it began: none of them is this event's
    std::uint32_t own = 0;               // the chests players' own events open (event_slot.hpp), whose item is not given yet
};
ChestEvent ChestEventNow();
// The record registry's line (start.cpp).
void ResetChestOpenings(PlayerNo player);

} // namespace coop
