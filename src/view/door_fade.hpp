// door_fade.hpp: whether this copy leaves the town's fade out of its picture (camera.cpp CoopSeamTownFadeDraw). Game-free: built into the
// selftest (debug\build\selftest\camera-behind-selftest.cpp). Jep, 2026-12-29.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

namespace coop {

// A door's black is its opener's: while a door is a player's, only that one sees the fade, and what is left of it as the door is done stays
// unseen for the others till it is clear (hidden: as it was a frame ago). A scene of everyone's takes the fade over at once (scene: one is
// shown; its request, event_run, is over as it starts, so the draw never sees that one).
constexpr bool DoorFadeHidden(bool hidden, std::optional<PlayerNo> opener, std::optional<PlayerNo> view, bool scene, bool clear) {
    if (opener && view) {
        return *opener != *view;
    }
    return hidden && !scene && !clear;
}

} // namespace coop
