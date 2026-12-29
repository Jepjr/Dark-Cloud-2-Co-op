// scene_place.hpp: a scene of everyone's that moved its player leaves nobody behind (s11-scene-place; DC1 DCO-64, DCO-234). Jep, 2026-12-26.
// A script puts "the player" alone on the spot where play goes on (a boss's arena, the town's gate). As such a scene ends, whoever then
// stands far from that player is put on the ground beside them, before anyone has control. A scene that moved nobody moves nobody, and an
// event of one player's moves its player alone.
// The first step of play in a place is such an end too, whatever ran before it: a town's arrival script stands "the player" alone, after everyone was
// stood by them (bodies.cpp JoinPlace) or, after a jump in the town's loop, brought from another map (DC1 coop_town.cpp SeatPlaceRound). Not sooner:
// the script says where, and a scene shows whom the game shows. Who stands well by that player already is not moved.
#pragma once

#include <array>
#include <optional>

#include "coop/core/player_types.hpp"

class CActionChara;
class CCharacter2;

namespace coop::scene_place {

// The one way a player's body is stood somewhere: put there, turned, and its hair and cloth with it.
void StandOn(CActionChara &body, const float *spot, float yaw);
// ... and the one way it is stood by somebody or something: on the free spot by `at` (bodies.hpp FreeSpotBeside), turned by yaw. With none free, on
// `at` itself (ground at least). False: none was free.
struct Stands {
    float drop = 40.0f;      // how far below `at` its ground may lie
    bool  only_free = false; // with none free it stays where it is
    bool  stays = false;     // one who stands on such a spot by `at` already is not moved
    bool  camera = false;    // its player's own camera behind it
};
bool StandBeside(PlayerNo player, CActionChara &body, const float *at, float yaw, Stands how = {});
bool StandBeside(PlayerNo player, CActionChara &body, CCharacter2 &whom, Stands how = {}); // (turned as that one is)

// One step of the world, before the bodies' own and outside every pass: on a floor and in a town (passes.cpp).
void Step();

// The town's own loop loads another map and keeps the bodies (link CoopSeamLoadTown, EditMapJump): everyone's place is the last map's till that one's
// arrival script has stood its player.
void MapJumps();

// Where the floor's own opening left the player it moved, by the game's script (map\d\d0N\*.luau: each dungeon walks them out ahead of the way in);
// on a floor with no opening, where the game stood them. Who comes to the floor later comes in there (bodies.cpp). Nothing before play began on it.
struct WayIn {
    std::array<float, 3> at{};
    float                yaw = 0.0f;
};
std::optional<WayIn> FloorsWayIn();

// The record registry's lines (start.cpp), and the module's start.
void ResetStood(PlayerNo player);
void ResetScene();
void ResetWayIn();
void Start();

} // namespace coop::scene_place
