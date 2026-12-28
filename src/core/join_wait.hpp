// join_wait.hpp: why a friend who is ready cannot start yet in a game under way (players JoinTown says it, session carries it in the
// room's word, view shows it in the lobby's line). Jep, 2026-12-28. One reason, one line of the table: a reason with no words of its own
// does not compile, so no wait is told by another's words.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>

namespace coop {

enum class JoinWait : std::uint8_t {
    kNone,     // it does not wait
    kScene,    // an event or a scene runs
    kWorldMap, // the world map is open
    kMenu,     // another menu that is the place's is open
    kShot,     // a Spheda shot is being played
    kBetween,  // a place is being left or loaded
    kRide,     // the train's buggy ride: its map starts no game (players start_maps.hpp)
    kChapter8, // chapter 8's start: Continue goes to its scene whatever the save's town
    kStory,    // the town's arrival by a load has a story scene that nothing holds (players story_place.hpp ScenesAtLoad)
    kNoTown,   // the game names no town for this place
    kCount
};

struct JoinWaitLine {
    JoinWait         wait;
    const char      *log;   // for a line of the log
    std::string_view words; // the friend's (two short lines)
};
inline constexpr JoinWaitLine kJoinWaitLines[] = {
    {JoinWait::kNone, "it does not wait", "You join now."},
    {JoinWait::kScene, "an event or a scene runs", "The host is in a scene.\nYou join as it ends."},
    {JoinWait::kWorldMap, "the world map is open", "The host has the world map open.\nYou join as it closes."},
    {JoinWait::kMenu, "a menu of the place is open", "The host has a menu open.\nYou join as it closes."},
    {JoinWait::kShot, "a Spheda shot is played", "The host is playing Spheda.\nYou join after the shot."},
    {JoinWait::kBetween, "the place is left or loaded", "The host is on the way.\nYou join as they arrive."},
    {JoinWait::kRide, "the train's ride", "The host is on the buggy ride.\nYou join as it ends."},
    {JoinWait::kChapter8, "chapter 8's start", "Chapter 8 is about to start.\nYou join after its first scene."},
    {JoinWait::kStory, "a story scene waits in the town", "A story scene waits in town.\nYou join once the host saw it."},
    {JoinWait::kNoTown, "no town to start in here", "You cannot start from here.\nYou join as the host moves on."},
};
static_assert(std::size(kJoinWaitLines) == static_cast<std::size_t>(JoinWait::kCount), "a wait with no line");
static_assert([] {
    for (std::size_t i = 0; i < std::size(kJoinWaitLines); ++i) {
        const JoinWaitLine &line = kJoinWaitLines[i];
        if (line.wait != static_cast<JoinWait>(i) || *line.log == 0 || line.words.empty() ||
            std::ranges::count(kJoinWaitLines, line.words, &JoinWaitLine::words) != 1) {
            return false;
        }
    }
    return true;
}(), "a wait out of its place, without words, or with another's");

constexpr const JoinWaitLine &JoinWaitLineOf(JoinWait wait) {
    return kJoinWaitLines[static_cast<std::size_t>(wait)];
}

} // namespace coop
