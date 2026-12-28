// scene_word.hpp: the scene everyone here is in, and the way everyone takes into one, as a split screen's window is told of it (s11-scene-across,
// s11-way-in-across; split\moment.hpp). Jep, 2026-12-27. DC1: coop_worlds.cpp SceneKind and CoopWorldsSceneSaid (its kind 4: the way in).
#pragma once

#include <cstdint>
#include <optional>

#include "coop/core/player_types.hpp"

class CActionChara;

namespace coop {

struct SceneWord {
    std::uint32_t           players = 0; // the players of this copy's group in this place, a bit each: player 1's is bit 0
    std::optional<PlayerNo> reads;       // whose press turns its pages; a way's: who set out
    bool                    way = false; // no scene yet: they are on their way into one
};
// The way into a scene that everyone here takes: who set out, and the players on it, a bit each. No goer: none.
struct WayIn {
    std::optional<PlayerNo> goer;
    std::uint32_t           players = 0;
};
// What the asker has seen till now: whether the event that runs is a scene, and the way into one.
struct SceneSeen {
    bool  on = false;
    WayIn way;
};
// The story's scene that runs here, or one its script shows by a camera of its own; nothing: none. Asked once a frame, outside every pass, by the one
// who says it (view window_copies.cpp): it goes on until the event is over, whatever its camera looks at meanwhile, and over the step between
// two scripts of one scene. Not one: a floor's walk-in, the floor list, a save point, a door, Georama, a player's own chest or talk.
// `seen` is the asker's, as made at first.
// Before the scene, the way into it (view.hpp WayInBegins puts it in `seen`), until one of these: the scene begins; who set out is of the group no more; or nothing of the way goes
// on, no door, question or menu's way out, no arrival: it was cancelled, or its place is loaded and no scene began there. Never a time.
std::optional<SceneWord> SceneWordNow(SceneSeen &seen);

// Whether the camera that is in looks at that body (a follow camera's point is 30 above it): a scene that puts no camera leaves each copy its own
// player's view. No camera: it does.
bool SceneLooksAt(CActionChara &body);

} // namespace coop
