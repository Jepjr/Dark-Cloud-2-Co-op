// state_carry.cpp: see state_carry.hpp. Jep, 2026-12-15.
#include "coop/core/zone.hpp"
#include "coop/state/state_carry.hpp"

#include <chrono>
#include <initializer_list>

#include "coop/core/log_line.hpp"
#include "coop/core/stands.hpp"
#include "coop/core/town_map.hpp"
#include "coop/state/anchor.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/own_textures.hpp"
#include "coop/state/snapshot.hpp"
#include "coop/state/snapshot_prep.hpp"
#include "coop/state/world_hold.hpp"

namespace coop::state {

namespace {

std::uint64_t Named(std::initializer_list<long long> parts) {
    std::uint64_t name = 0xcbf29ce484222325ull;
    for (const long long part : parts) {
        name = (name ^ static_cast<std::uint64_t>(part)) * 0x100000001b3ull;
    }
    return name | 1; // (never 0: that is no place)
}

// CONST: the code's own, set once at the copy's start (SetTownBuilt), the same on every copy of a build.
bool (*g_town_built)() = nullptr;

// CONST: the code's own, set once at the copy's start (SetFishingServed), the same on every copy of a build.
bool (*g_fishing_served)() = nullptr;

// CONST: the code's own, set once at the copy's start (SetSwingRuns), the same on every copy of a build.
bool (*g_swing_runs)() = nullptr;

bool TownBuilt() {
    return g_town_built != nullptr && g_town_built();
}

const char *g_unserved = nullptr; // LOCAL, lifetime: process. The town's part no state is put in, as last said (one line a change).

// What the town does that no state is put in, or null: each uses files, or a pool's textures, this copy alone has loaded.
const char *TownUnserved(const CScene &scene) {
    if (SubGameRunning() != 0 && GetSubGameNo() != SUBGAME_BUGGY && (g_fishing_served == nullptr || !g_fishing_served())) {
        return "a sub game runs that no other copy can load as it stands";
    }
    // (each builder's editor is that player's record and the town's mode stays the walk's: s9-georama-own; the game's one editor is the town's mode)
    if (TownBuilt() && PortTownLoopMode != EDIT_LOOP_WALK) {
        return "its Georama is being built";
    }
    if (PortTownLoopMode == EDIT_LOOP_WALK_MENU) {
        return "a menu of the world's is open";
    }
    if (PortTownControlMode != EDIT_CONTROL_PLAYER && PortTownControlMode != EDIT_CONTROL_EVENT) {
        return "a debug screen is open";
    }
    if (PortTownLoopMode != EDIT_LOOP_WALK || scene.bg_load_step != 0) {
        return "a map is being read beside the play";
    }
    return nullptr;
}

// The town by its one name, and the house its players are in (-1: outdoors). Which part Palm Brinks has read is no other place (s10-part-given).
int TownHere() {
    return TownMap(GetMainMapNo(), GetSubMapNo(), InInterior() != 0);
}
int HouseHere() {
    return InInterior() != 0 ? GetSubMapNo() : -1;
}

// The maps loaded, outdoors and the house, and the scene under way (its script's own characters): the same files.
std::uint64_t TownNow(const CScene &scene) {
    const char *const unserved = TownUnserved(scene);
    if (unserved != g_unserved) {
        g_unserved = unserved;
        coop::LogLine("state: the town, main map %d, sub map %d: %s%s\n", GetMainMapNo(), GetSubMapNo(),
                      unserved != nullptr ? unserved : "a state is put here again", unserved != nullptr ? ": no state is put here" : "");
    }
    // (the buggy chase is a place of its own: its start alone loads its things, pbuggy.cpp:386 sgInitBuggy, so a state with it goes only where it runs too: to
    // one who was cut off in it. One whose game was started anew waits in the lobby, which says so: core join_wait.hpp kRide)
    const int chase = SubGameRunning() != 0 && GetSubGameNo() == SUBGAME_BUGGY ? SUBGAME_BUGGY : -1;
    return unserved != nullptr ? 0 : Named({PortLoopNo, TownHere(), HouseHere(), InInterior(), PortTownControlMode, scene.event_run != 0 ? scene.event_no : -1, chase});
}

} // namespace

void SetTownBuilt(bool (*built)()) {
    g_town_built = built;
}

void SetSwingRuns(bool (*runs)()) {
    g_swing_runs = runs;
}

void SetFishingServed(bool (*served)()) {
    g_fishing_served = served;
}

// A part of the town was read beside the play and is whole: the scene lets go of all it was made from, as every other load's end does (its info is a
// local there: CScene::LoadMap). Kept, its two owners (the effect file, and the bytes of the other files: sceneload.hpp SCN_LOADMAP_INFO2) are pointers
// into this copy's own heap within the scene, which goes along in a state as it is: the comer's next part, or its end, then let go of things that are
// not there, and crashed (s10-part-given).
void PartFileDone() {
    CScene *const scene = GetMainScene();
    if (scene == nullptr || scene->bg_load_step != 0) {
        return;
    }
    scene->bg_load_info = SCN_LOADMAP_INFO2{};
}

std::uint64_t PlaceNow() {
    const CScene *scene = GetMainScene();
    if (PortLoopNo == LOOP_EDIT && scene != nullptr) {
        return TownNow(*scene);
    }
    // (an event's menu, the floor list: its screen holds the files this copy loaded, each copy's own, as a mode being left)
    if (PortLoopNo != LOOP_DUNGEON || scene == nullptr || DngStatus.mode == DNG_STATUS_EXIT || DngStatus.mode == DNG_STATUS_EVENT_EDIT ||
        DngStatus.mode == DNG_STATUS_EVENT_MENU) {
        return 0;
    }
    if (g_swing_runs != nullptr && g_swing_runs()) { // (its unseen lead is each copy's own: who comes waits for the shot's end)
        return 0;
    }
    // (a fishing no other copy can load as it stands: its start, its catch, as in a town)
    if (SubGameRunning() != 0 && GetSubGameNo() == SUBGAME_FISHING && (g_fishing_served == nullptr || !g_fishing_served())) {
        return 0;
    }
    // (the floor by its record in the save, one address on every copy of a build)
    return Named({PortLoopNo, DngStatus.dungeon_no, static_cast<long long>(reinterpret_cast<std::uintptr_t>(NowFloorInfoPtr)), scene->now_map_no});
}

std::uint64_t PlaceStood() {
    const CScene *scene = GetMainScene();
    const bool    georama = TownBuilt();
    if (PortLoopNo != LOOP_EDIT || scene == nullptr || !georama || SubGameRunning() != 0) {
        // (an event's menu on a floor, the floor list: no state is put there either)
        if (PortLoopNo == LOOP_DUNGEON && scene != nullptr && DngStatus.mode == DNG_STATUS_EVENT_MENU) {
            return Named({PortLoopNo, DngStatus.dungeon_no, static_cast<long long>(reinterpret_cast<std::uintptr_t>(NowFloorInfoPtr)), scene->now_map_no, DNG_STATUS_EVENT_MENU});
        }
        return PlaceNow();
    }
    return TownWalked();
}

std::uint64_t TownWalked() {
    return PortLoopNo == LOOP_EDIT && GetMainScene() != nullptr ? Named({PortLoopNo, TownHere(), HouseHere(), InInterior(), EDIT_CONTROL_PLAYER, -1, -1}) : 0; // (as TownNow names it walked)
}

bool StartedByLoad() {
    const INIT_LOOP_ARG *const arg = GetNowInitArg();
    return arg != nullptr && arg->mc_load != 0;
}

void StartedByLoadAs(bool by_load) {
    if (INIT_LOOP_ARG *const arg = GetNowInitArg(); arg != nullptr) {
        arg->mc_load = by_load ? 1 : 0;
    }
}

bool MenuOpening() {
    return PortLoopNo == LOOP_DUNGEON && DngStatus.mode == DNG_STATUS_MENU;
}

bool TakeStateReady(std::shared_ptr<SnapshotPrep> &prep) {
    std::vector<Region> regions;
    if (!prep) {
        if (!SnapshotRegions(regions)) {
            return true; // (the take says why)
        }
        prep = SnapshotTakePrepare(regions);
    }
    return SnapshotPrepDone(*prep);
}

bool PutStateReady(std::shared_ptr<SnapshotPrep> &zeros) {
    std::vector<Region> regions;
    if (!zeros) {
        if (!SnapshotRegions(regions)) {
            return true; // (the put says why)
        }
        zeros = SnapshotPutPrepare(regions);
    }
    return SnapshotPrepDone(*zeros);
}

Take TakeState(std::vector<unsigned char> &set, std::shared_ptr<SnapshotPrep> prep, std::string *why) {
    COOP_ZONE("state: a state taken");
    const stands::Doing taking("taking a state");
    const auto          began = std::chrono::steady_clock::now();
    std::vector<Region> regions;
    if (!SnapshotRegions(regions)) {
        *why = "no state set on this copy";
        return Take::kNever;
    }
    if (!SnapshotPinned(regions)) {
        *why = "an arena is not at its pinned place";
        return Take::kNotNow;
    }
    coop::LogLine("state: take's regions %.1f ms (%zu)\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), regions.size());
    SnapshotTakeBytes(regions, set, prep.get());
    return Take::kMade;
}

bool PutState(const std::vector<unsigned char> &set, const std::string &pad, const BuiltAlike &alike, std::string *why, const SetRead *read, PartsMs *parts,
              const SnapshotPrep *zeros, const PicturesAhead *ahead) {
    COOP_ZONE("state: a state put in");
    if (!PadFits(pad)) {
        *why = "its pad block is not this build's";
        return false;
    }
    HoldReset(); // (this copy's own pause acts undone; refused, its next frame decides its hold again)
    OwnOptionsKeep();
    const bool put = SnapshotApplyBytes(set, *why, alike, read, parts, zeros, ahead);
    OwnOptionsBack();
    if (put) {
        OwnTexturesGone();
        HoldTaken();
        PutPad(pad);
    }
    return put;
}

int PrizeTable() {
    FISH_PRIZE_INFO info{};
    info.item_no = -1;
    (void)GetFishPrize(0, 0, &info); // (with no table it leaves what it was given)
    return info.item_no != -1 ? FishTournamentGoodsType : -1;
}

void PrizeTableAs(int kind) {
    if (kind == PrizeTable()) {
        return;
    }
    if (kind < 0) {
        InitFishPrize();
    } else {
        (void)LoadFishPrize(kind);
    }
    coop::LogLine("state: the fish prizes' table as the giver's: kind %d, here now %d\n", kind, PrizeTable());
}

} // namespace coop::state
