// scene_place.cpp: who a scene of everyone's left behind stands beside the player it moved (scene_place.hpp). Jep, 2026-12-26.
// The end of the scene is the one moment: within it a body moved would be a body added to its picture, and at its end each copy goes from the
// scene's camera to its player's own. A boss's script begins its fade in on that same tick, so the screen is still black.
#include "coop/players/scene_place.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/players/beside.hpp"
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

constexpr float kFar = kBesideFar; // further than this is not beside: the furthest spot bodies.cpp FreeSpotBeside gives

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
    bool                    jumped = false; // the place is one the town's loop jumped to, and play has not begun there
};
// SHARED, lifetime: floor. The place's event that runs, as the last step saw it. Written by the step and a map's load, the same on every copy. sum: carried.
Scene g_scene;

struct Entry {
    bool  known = false;
    WayIn in;
};
// SHARED, lifetime: floor. Where play began on this floor. Written by the step alone, once a floor, the same on every copy. sum: carried.
Entry g_way_in;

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

// began: play begins in the place. A town's start stands everyone's camera itself (editctrl.cpp, on its hero from the front in some), and nothing
// turns the lead's after it: the others keep that view as the lead does. A jump in the town's loop stands the lead's alone, a floor's start none, and a
// boss's script turns the lead's alone.
void PutBeside(PlayerNo player, CCharacter2 *lead, PlayerNo leads, bool began) {
    CActionChara *const body = BodyOf(player);
    const Spot          was = PlaceOf(player);
    StandBeside(player, *body, *lead, {.stays = began, .camera = !began || g_scene.jumped || CurrentPlace() != Place::kTown});
    if (const Spot now = PlaceOf(player); !std::equal(now.at, now.at + 3, was.at)) {
        LogLine("players: %s player %d: player %d, left behind, stands beside, at %.1f %.1f %.1f", began ? "play begins with" : "a scene moved", leads.number(),
                player.number(), now.at[0], now.at[1], now.at[2]);
    }
}

// A town's event of everyone's holds the control that gives each body its motion (editctrl.cpp), and its script stands its own player alone: who was
// walking or running then stands too, or it ran on the spot for as long as a question was up. Any other motion (a ladder's) is held as it is.
void Halts(PlayerNo player) {
    constexpr const char *kMoves[] = {"\x95\xE0\x82\xAB", "\x91\x96\x82\xE8", "\x90\x85\x92\x86\x91\x96\x82\xE8"}; // walk, run, wade
    CActionChara *const   body = InPlace(player) ? BodyOf(player) : nullptr;
    if (body == nullptr || body->next_key == nullptr || Fishes(player) || Builds(player) || HasEvent(player)) {
        return;
    }
    const char *const plays = body->next_key->name;
    if (std::any_of(std::begin(kMoves), std::end(kMoves), [&](const char *moves) { return std::strcmp(plays, moves) == 0; })) {
        char stand[] = "\x97\xA7\x82\xBF";
        static_cast<CCharacter2 *>(body)->SetMotion(stand, 0); // (as the town's control does for a stick let go)
        body->SetStep(body->GetDefaultStep());
    }
}

// A step of play. leads: whom the scene that ended moved; none ended: the first player here.
void Plays(std::optional<PlayerNo> leads) {
    CCharacter2 *const lead = leads ? BodyOf(*leads) : nullptr;
    const bool         began = std::ranges::none_of(g_stood, &Spot::known);
    if (lead == nullptr || (!began && (!g_scene.runs || g_scene.lead != leads || !SceneIsEveryones(g_scene.taken)))) {
        return;
    }
    const Spot there = PlaceOf(*leads), &stood = StoodOf(*leads);
    if (stood.known && !Far(stood, there)) {
        return; // (it moved nobody)
    }
    for (PlayerNo player : AllPlayers()) {
        const Spot here = PlaceOf(player);
        // (who still walks in goes its own way there: entrance.cpp; a fisher, a builder and who talks or shops by an
        // event of their own are at their own thing, which goes on where they stand)
        if (player != *leads && here.known && (began || Far(here, there)) && !entrance::WalksOn(player) && !Fishes(player) && !Builds(player) &&
            !HasEvent(player)) {
            PutBeside(player, lead, *leads, began);
        }
    }
}

// The checksum's per-player part "scene place".
void StoodPart(PlayerNo player, state::Fields &fields) {
    const Spot &spot = StoodOf(player);
    const int   scene[] = {spot.known, g_scene.runs, g_scene.taken, g_scene.lead == player ? 1 : 0, g_scene.jumped, g_way_in.known};
    fields.Field("scene", scene, sizeof scene);
    fields.Field("stood", spot.at, sizeof spot.at);
    fields.Field("way in", g_way_in.in.at.data(), sizeof g_way_in.in.at);
    fields.Field("way in turn", &g_way_in.in.yaw, sizeof g_way_in.in.yaw);
}

// The first step of play on a floor: lead, whom its opening moved (none ran: the first player there).
void KeepsWayIn(std::optional<PlayerNo> lead) {
    if (g_way_in.known || CurrentPlace() != Place::kDungeon || !lead) {
        return;
    }
    const Spot spot = PlaceOf(*lead);
    if (!spot.known) {
        return;
    }
    alignas(16) float turn[4]{};
    static_cast<CCharacter2 *>(BodyOf(*lead))->GetRotation(turn);
    g_way_in = {true, {{spot.at[0], spot.at[1], spot.at[2]}, turn[1]}};
    LogLine("players: play begins on this floor at %.1f %.1f %.1f: who comes later comes in there", spot.at[0], spot.at[1], spot.at[2]);
}

} // namespace

void StandOn(CActionChara &body, const float *spot, float yaw) {
    alignas(16) float at[4] = {spot[0], spot[1], spot[2], 1.0f};
    alignas(16) float turn[4] = {0.0f, yaw, 0.0f, 0.0f};
    body.SetPosition(at);
    body.SetRotation(turn);
    body.ResetDAPosition();
}

bool StandBeside(PlayerNo player, CActionChara &body, const float *at, float yaw, Stands how) {
    constexpr float   kBy = kBesideStep + 24.0f; // (by it: the nearest ring, and a step or two that the other has made since)
    alignas(16) float was[4]{};
    body.GetPosition(was);
    const bool        by = how.stays && std::hypot(was[0] - at[0], was[1] - at[1], was[2] - at[2]) < kBy;
    const float      *from = by ? was : at;
    alignas(16) float spot[4] = {from[0], from[1], from[2], 1.0f};
    const bool        found = FreeSpotBeside(player, at, yaw, spot, 0.0f, how.drop, by);
    if ((!found && how.only_free) || (found && by && std::equal(was, was + 3, spot))) {
        return found;
    }
    const float *const stands = found ? spot : at;
    StandOn(body, stands, yaw);
    if (how.camera) {
        CameraBehind(player, stands, yaw);
    }
    return found;
}

bool StandBeside(PlayerNo player, CActionChara &body, CCharacter2 &whom, Stands how) {
    alignas(16) float at[4]{}, turn[4]{};
    whom.GetPosition(at);
    whom.GetRotation(turn);
    return StandBeside(player, body, at, turn[1], how);
}

void MapJumps() {
    if (!ResidentPlayer()) {
        return; // (a place's own start: nobody stands in it yet)
    }
    for (PlayerNo player : AllPlayers()) {
        ResetStood(player);
    }
    g_scene.jumped = true;
}

void Step() {
    if (!ResidentHolds() || InPass()) {
        return; // (the plain game)
    }
    if (PlaceEventRuns()) {
        const std::optional<PlayerNo> taker = EventTakerNow();
        const Scene                   now{true, taker.has_value(), taker ? taker : ResidentPlayer(), g_scene.jumped};
        for (PlayerNo player : AllPlayers()) {
            if (!g_scene.runs && CurrentPlace() == Place::kTown && player != now.lead) {
                Halts(player);
            }
        }
        g_scene = now;
        return;
    }
    const std::optional<PlayerNo> leads = g_scene.runs && g_scene.lead && InPlace(*g_scene.lead) ? g_scene.lead : ResidentPlayer();
    KeepsWayIn(leads);
    Plays(leads);
    g_scene = Scene{};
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

void ResetWayIn() {
    g_way_in = Entry{};
}

std::optional<WayIn> FloorsWayIn() {
    return g_way_in.known ? std::optional(g_way_in.in) : std::nullopt;
}

void Start() {
    state::AddPlayerPart("scene place", StoodPart);
}

} // namespace coop::scene_place
