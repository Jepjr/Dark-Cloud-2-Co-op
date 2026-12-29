// scene_fails.hpp: a scene whose hero could not be loaded, and the way back of the player whose body it was (scene_hero.ipp, taker.cpp). Jep, 2026-12-29.
// A wait for the motion of a hero who is not there never ends (event_func.cpp CEohMother::CheckMotionEnd), so such a scene is ended for everyone in it: each
// such wait is over, and where its script lets a scene be skipped it is, by the game's own skip. Every player's own hero is loaded again until it is there.
// Game-free: built into debug\build\selftest\scene-fails-selftest.cpp.
#pragma once

#include <algorithm>

namespace coop {

// The event that runs, over all its scripts.
struct SceneEnds {
    bool on = false; // its hero could not be loaded

    constexpr void Begins() { on = false; }
    constexpr void HeroLoaded(bool in) { on = on || !in; }
    // Whether the game's skip starts now. can: the script lets this part be skipped, and no skip runs (a script may have several such parts).
    constexpr bool Skips(bool can) const { return on && can; }
};

// A player's own hero after a scene that put another into their body: asked for as the place is in play again, and after a load that fails at the next step,
// then after ever longer waits, for each try reads the files anew (some 20 ms, by the log of a load).
struct HeroBack {
    static constexpr int kLongest = 9; // (512 steps between two tries at most)

    bool          due = false;
    int           failed = 0;
    unsigned long at = 0; // the step of the next try

    constexpr void Asked() { *this = {.due = true}; }
    constexpr bool Now(unsigned long step) const { return due && step >= at; }
    constexpr void Tried(bool back, unsigned long step) {
        due = !back;
        at = back ? 0 : step + (1ul << std::min(failed, kLongest));
        failed = back ? 0 : failed + 1;
    }
};

} // namespace coop
