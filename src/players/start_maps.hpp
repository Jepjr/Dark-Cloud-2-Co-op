// start_maps.hpp: the maps a friend's game may start in, by the game's own data (leave.cpp JoinTown). Jep, 2026-12-28. No game header:
// start-maps-selftest.cpp holds both lists against the pinned game's map list and scripts.
#pragma once

#include <algorithm>
#include <string_view>

namespace coop {

// Where the floor map's way to town leads, by dungeon, its arrival event 100 (dng_main.cpp, the menu's close on MENU_END_DNG_MOVE: the game's
// own list). A floor list's floor 0 is the dungeon's own script's (story_place.cpp ToCome).
inline constexpr const char *kTownOf[] = {"d01e01", "s02", "g02", "g03", "g04", "d06e01", "m05"};

// The maps the town's loop loads that no game starts in by event 100, so no join names them: the train's buggy ride (its event 100 stands the
// hero on the train and starts no ride: s03.luau), then the maps of the story's scenes, which have no event 100.
inline constexpr std::string_view kRideMap = "s03";
inline constexpr std::string_view kNoStart[] = {kRideMap, "s25", "s28", "s35", "s36", "s44", "s46", "s47", "s48",
                                                "s51", "s53", "s58", "s59", "s66", "s67", "s71", "s98"};
constexpr bool GameStartsIn(std::string_view map) {
    return std::ranges::find(kNoStart, map) == std::end(kNoStart);
}

} // namespace coop
