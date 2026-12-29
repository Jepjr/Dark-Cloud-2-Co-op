// ground_carry.cpp: see ground_carry.hpp. Jep, 2026-12-29.
// The game moves that ground at once, by up to 240, and its walk (gameutil.cpp MoveCheck) looks for ground from 10 above the feet to 10 below: under
// a walker it was gone. The game never had to carry one: alone, nobody walks while somebody builds. So the walker moves with the piece it is on, in
// the same call, and the game's own walk finds its ground again. DC1 has no ground that moves.
#include "coop/players/ground_carry.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <ranges>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

// SHARED, lifetime: tick (around the game's calls that load a place, alike on every copy of the group). How many loads this is in; sum: none: a state
// is taken and put between ticks, in no load.
int g_ground_loads = 0;

constexpr int   kPolys = 1024;                // (as many as the game's walk takes: EditMoveChara)
constexpr float kEye = 12.0f, kDrop = 400.0f; // (from the feet: GroundAt's; and far enough to be over the ground from a roof just taken away)
constexpr float kAlike = 0.5f;

// The height of the ground under a point among these polygons.
std::optional<float> HeightUnder(const float *at, CCPoly *polys, int count) {
    sceVu0FVECTOR from = {at[0], at[1] + kEye, at[2], 1.0f}, ground{};
    CCPoly        found{};
    if (count <= 0 || GetFootPoly(from, kEye + kDrop, &found, ground, polys, count, 1) == 0) {
        return std::nullopt;
    }
    return ground[1];
}

// How far the piece a point is over is about to go: the nearest ground under it is that piece's own, or that of a part which stands on it (a bridge,
// a roof, a stair). 0: over none of the four.
float RiseUnder(CEditMap &map, const float *at) {
    constexpr float                 kRound = 10.0f;
    const std::unique_ptr<CCPoly[]> polys(new CCPoly[kPolys]);
    mgVu0FBOX                       box{};
    for (int axis = 0; axis < 3; ++axis) {
        box.min[axis] = at[axis] - (axis == 1 ? kDrop : kRound);
        box.max[axis] = at[axis] + (axis == 1 ? kEye : kRound);
    }
    box.min[3] = box.max[3] = 1.0f;
    const std::optional<float> nearest = HeightUnder(at, polys.get(), map.GetColPoly(polys.get(), box, kPolys));
    for (int piece = 0; nearest && piece < EDIT_MAP_BALANCE_MAX; ++piece) {
        CMapParts *const ground = map.balance_parts[piece];
        int              count = ground->GetColPoly(polys.get(), box, kPolys);
        for (int i = 0; i < map.edit_parts_max && count < kPolys; ++i) {
            CEditParts &part = map.edit_parts[i];
            if (part.name[0] != 0 && part.state == EDIT_PARTS_STATE_PLACED && part.ground == ground) {
                count += part.GetColPoly(polys.get() + count, box, kPolys - count);
            }
        }
        if (const std::optional<float> height = HeightUnder(at, polys.get(), count); height && *height > *nearest - kAlike) {
            sceVu0FVECTOR now{};
            ground->GetPosition(now);
            return map.balance_pos[piece][1] - now[1];
        }
    }
    return 0.0f;
}

// A place of the player's that the game keeps in a static of its own, wherever the player's value of it is now.
float *PlaceNamed(PlayerNo player, const char *name) {
    return reinterpret_cast<float *>(const_cast<unsigned char *>(swap::ValueNamed(player, name))); // (as swap::PlaceOf)
}

void Raise(CEditMap &map, float *at) {
    if (at != nullptr) {
        at[1] += RiseUnder(map, at);
    }
}

void CarryBody(CEditMap &map, PlayerNo player, CActionChara &body) {
    sceVu0FVECTOR at{};
    body.GetPosition(at);
    const float rise = RiseUnder(map, at);
    if (rise == 0.0f) {
        return;
    }
    at[1] += rise;
    body.SetPosition(at);
    body.ResetDAPosition();
    for (const char *name : {"LdrPos", "LdrTopPos", "LdrBottomPos", "LdrTopWalk"}) { // (a ladder it is on goes with it; its start sets them all anew)
        if (float *const place = PlaceNamed(player, name); place != nullptr) {
            place[1] += rise;
        }
    }
    if (float *const rung = PlaceNamed(player, "LdrNext"); rung != nullptr) {
        *rung += rise;
    }
    LogLine("players: the ground goes %.1f under player %d, who goes with it, to %.1f %.1f %.1f\n", rise, player.number(), at[0], at[1], at[2]);
}

} // namespace

void GroundLoads(bool begins) {
    g_ground_loads = std::max(g_ground_loads + (begins ? 1 : -1), 0);
}

} // namespace coop

using namespace coop;

// CEditMap::GroundBalance, the four pieces weighed and not moved yet (balance_pos: where each goes).
void CoopSeamGroundMoves(CEditMap *map) {
    if (g_ground_loads > 0 || !OwnEditors() || InInterior() != 0) {
        return;
    }
    const bool moves = std::ranges::any_of(std::views::iota(0, static_cast<int>(EDIT_MAP_BALANCE_MAX)), [&](int piece) {
        sceVu0FVECTOR now{};
        map->balance_parts[piece]->GetPosition(now);
        return now[1] != map->balance_pos[piece][1];
    });
    if (!moves) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (CActionChara *const body = BodyOf(player); body != nullptr) {
            CarryBody(*map, player, *body);
        } else if (PlayerDoor &door = FloorRow(player).door; door.out) { // (it comes back to where it went, or out of the house it went from: JoinAtDoor)
            Raise(*map, door.inside == 0 ? door.at : PlaceNamed(player, "OldPos"));
        }
        if (Builds(player)) { // (its hero stands at its pointer as its build ends, which may be before its next step: EndEditMode)
            Raise(*map, PlaceNamed(player, "eCurPos"));
        }
    }
}
