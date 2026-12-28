// scene_place.cpp: who a scene of everyone's left behind stands beside the player it moved (scene_place.hpp). Jep, 2026-12-26.
// The end of the scene is the one moment: within it a body moved would be a body added to its picture, and at its end each copy goes from the
// scene's camera to its player's own. A boss's script begins its fade in on that same tick, so the screen is still black.
#include "coop/players/scene_place.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/entrance.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/taker.hpp"
#include "coop/state/checksum.hpp"

namespace coop::scene_place {
namespace {

constexpr float kFar = 120.0f; // further than this is not beside: the furthest spot bodies.cpp FreeSpotBeside gives (four rings of 30)

struct Spot {
    bool  known = false;
    float at[3]{};
};
// SHARED, lifetime: floor. Where each player stood at the last step with no event of the place's running: as a scene begins, where it finds
// them. Unknown on a place just loaded (a scene that goes on there has moved its player). Written by the step alone, the same on every
// copy. sum: carried.
std::array<Spot, kMaxPlayers> g_stood;

struct Scene {
    bool                    runs = false;
    bool                    taken = false; // it had a player whose event it is
    std::optional<PlayerNo> lead;          // whom its script means by "the player"
};
// SHARED, lifetime: floor. The place's event that runs, as the last step saw it. Written by the step alone, the same on every copy. sum: carried.
Scene g_scene;

Spot &StoodOf(PlayerNo player) {
    return g_stood[static_cast<std::size_t>(player.row())];
}

Spot PlaceOf(PlayerNo player) {
    alignas(16) float pos[4]{};
    CCharacter2 *const body = InPlace(player) ? BodyOf(player) : nullptr;
    if (body == nullptr) {
        return {};
    }
    body->GetPosition(pos);
    return {true, {pos[0], pos[1], pos[2]}};
}

bool Far(const Spot &one, const Spot &two) {
    return std::hypot(one.at[0] - two.at[0], one.at[1] - two.at[1], one.at[2] - two.at[2]) > kFar;
}

bool PlaceEventRuns() {
    return CurrentPlace() == Place::kDungeon ? DngStatus.mode == DNG_STATUS_EVENT || DngStatus.mode == DNG_STATUS_EVENT_MENU : PlaceHoldsTalks();
}

void PutBeside(PlayerNo player, CCharacter2 *lead, const Spot &there) {
    CActionChara *const body = BodyOf(player);
    alignas(16) float   at[4] = {there.at[0], there.at[1], there.at[2], 1.0f};
    alignas(16) float   spot[4] = {there.at[0], there.at[1], there.at[2], 1.0f};
    alignas(16) float   turn[4]{};
    FreeSpotBeside(player, at, spot); // (none free: the spot itself, ground at least)
    lead->GetRotation(turn);
    body->SetPosition(spot);
    body->SetRotation(turn);
    body->ResetDAPosition();
    CameraBehind(player, spot, turn[1]);
    LogLine("players: a scene moved player %d: player %d, left behind, stands beside, at %.1f %.1f %.1f", g_scene.lead->number(), player.number(), spot[0], spot[1],
            spot[2]);
}

void Ends() {
    CCharacter2 *const lead = g_scene.lead && InPlace(*g_scene.lead) ? BodyOf(*g_scene.lead) : nullptr;
    if (lead == nullptr || SwitchOn(TestSwitch::kSceneMovesOne) ||
        (!SceneIsEveryones(g_scene.taken) && !SwitchOn(TestSwitch::kOwnEventMovesAll))) {
        return;
    }
    const Spot there = PlaceOf(*g_scene.lead), &stood = StoodOf(*g_scene.lead);
    if (stood.known && !Far(stood, there)) {
        return; // (it moved nobody)
    }
    for (PlayerNo player : AllPlayers()) {
        const Spot here = PlaceOf(player);
        // (who still walks in goes its own way there: entrance.cpp; a fisher, a builder and who talks or shops by an
        // event of their own are at their own thing, which goes on where they stand)
        if (player != *g_scene.lead && here.known && Far(here, there) && !entrance::WalksOn(player) && !Fishes(player) && !Builds(player) &&
            !HasEvent(player)) {
            PutBeside(player, lead, there);
        }
    }
}

// The checksum's per-player part "scene place".
void StoodPart(PlayerNo player, state::Fields &fields) {
    const Spot &spot = StoodOf(player);
    const int   scene[] = {spot.known, g_scene.runs, g_scene.taken, g_scene.lead == player ? 1 : 0};
    fields.Field("scene", scene, sizeof scene);
    fields.Field("stood", spot.at, sizeof spot.at);
}

} // namespace

void Step() {
    if (!ResidentHolds() || InPass()) {
        return; // (the plain game)
    }
    if (PlaceEventRuns()) {
        const std::optional<PlayerNo> taker = EventTakerNow();
        g_scene = {true, taker.has_value(), taker ? taker : ResidentPlayer()};
        return;
    }
    if (g_scene.runs) {
        Ends();
        g_scene = Scene{};
    }
    for (PlayerNo player : AllPlayers()) {
        StoodOf(player) = PlaceOf(player);
    }
}

void ResetStood(PlayerNo player) {
    StoodOf(player) = Spot{};
}

void ResetScene() {
    g_scene = Scene{};
}

void Start() {
    state::AddPlayerPart("scene place", StoodPart);
}

} // namespace coop::scene_place
