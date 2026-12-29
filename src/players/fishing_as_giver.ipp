// fishing_as_giver.ipp: before a return's state with a fishing in it is put, that fishing loaded here as the copy that gives the state has it
// (part of bodies.cpp, included in place: no unit of its own). Jep, 2026-12-23 (s10-return-while-fishing). What a fishing loads (its rod, float,
// bait, sounds and pictures; from the cast on the hero's fishing moves; from the bite on the fish) no other copy has, so none could take a state
// with one in it, and a returner waited as long as anybody fished. DC1's answer: DCO-808 (a joiner's copy loads the rod and the pose itself), DCO-839
// (inside the load counted as the host's), DCO-862 (the fishing is its player's, by number); netplay_stateset.cpp:53 (a fishing is a frame it serves).
// The game's own start runs here once, in the fisher's pass, to its end, each arena counted from the giver's numbers and each picture into the
// giver's slot (own_words.hpp LoadCountedFrom); then the cast's and the bite's reads where the giver is past them. The put writes the rest.

namespace {

constexpr std::size_t kMostBegun = 32;
// The fishing of the copy that gives a state: whose (0: none), what it was started with, how far its loads are, its arenas' numbers.
enum class CastMoves : s32 { kNone, kRead, kLoaded };
struct GiverFishing {
    s32               player = 0;
    s32               rod = 0, bait = 0;
    CastMoves         moves = CastMoves::kNone;
    s32               fish = -1; // the bite's, read and not yet landed
    u32               begun = 0;
    state::LoadCounts arenas[kMostBegun]{};
};
static_assert(std::is_trivially_copyable_v<GiverFishing>, "it goes as bytes");

// CONST: where the fishing's own words lie (fishing.cpp's statics) and the memory it reads into, the same at each start (CoopSeamFishingRead).
struct FishingWords {
    const int *loop = nullptr, *mode = nullptr, *moves = nullptr, *bait = nullptr, *baits = nullptr;
    int       *fish_read = nullptr;
    FISH_DATA *fish = nullptr;
    std::span<unsigned char> (*into)() = nullptr;
};
FishingWords g_fishing_words; // CONST: set at each start to the same (above)

// One arrival's state: a fishing loaded here for a put that has not come: no routine of the game sees it run till the put gives it
// its taker (FishingHeld). kept: the state it is for is still looked at (BodiesToLoad::held).
struct HeldFishing {
    std::vector<PlayerNo> fishers;
    std::weak_ptr<void>   kept;
};
HeldFishing g_held_fishing; // LOCAL, lifetime: link (one arrival's state: above)
// SHARED, lifetime: tick. One of them loads now, beside those held: the game's routines see it run. Up inside that one load alone, so down on every
// copy whenever a step or a state reads it.
bool g_fishing_comes = false;
// LOCAL, lifetime: process. A row's act as a fishing is held (OnFishingHeldForTest); nothing in a session's play.
void (*g_on_fishing_held_for_test)() = nullptr;

struct FishingStage {
    int loop = 0, mode = 0, moves = 0, fish = -1, bait = -1;
};
FishingStage StageNow() {
    const FishingWords &at = g_fishing_words;
    if (at.loop == nullptr) {
        return {};
    }
    return {*at.loop, *at.mode, *at.moves, *at.fish_read != 0 ? at.fish->fish_no : -1, *at.bait >= 0 ? at.baits[*at.bait] : GetNowSubGameInfo()->esa_no};
}

bool PlaceFishes() { // (a town or a floor)
    return g_place.place != Place::kNone && SubGameRunning() != 0 && GetSubGameNo() == SUBGAME_FISHING;
}

// (the fisher's words in)
GiverFishing FishingOf(PlayerNo fisher) {
    GiverFishing                  out;
    const SubGameInfo *const      info = GetNowSubGameInfo();
    const bool room = info != nullptr && info->load_buff != nullptr && info->menu_buff != nullptr; // (none: the first row's on a floor, in the scene's stack 5)
    if (!PlaceFishes() || info == nullptr || (!room && info->dungeon == 0)) {
        return out;
    }
    const FishingStage             stage = StageNow();
    std::vector<state::LoadCounts> arenas = room ? state::BegunInside(info->load_buff, info->menu_buff) : state::BegunInside(g_place.scene->GetStack(5), nullptr);
    if (!room) { // (its moves' memory is a block of its own there: fishing.cpp sgInitFishing)
        const std::vector<state::LoadCounts> moves = state::BegunInside(words::FishingArenasOfGame().moves, nullptr);
        arenas.insert(arenas.end(), moves.begin(), moves.end());
    }
    // (its music lies in the scene's own memory, and the port's bank of it is this copy's: at other numbers than the state's the bank is dead, its volume
    // read as 0 the next time the fishing starts its music, a fish on the hook or the next start: scenesnd.cpp PlayBGM; job 13084's frame 1153)
    const std::vector<state::LoadCounts> music = state::BegunInside(&g_place.scene->GetActiveBgmInfo()->stack, nullptr);
    arenas.insert(arenas.end(), music.begin(), music.end());
    if (const mgCMemory *const lead = LeadArena(fisher)) { // (the hero of the fishing's words is this one: fish_body.cpp)
        const std::vector<state::LoadCounts> its = state::BegunInside(lead, nullptr);
        arenas.insert(arenas.end(), its.begin(), its.end());
    }
    out.player = fisher.number();
    out.rod = info->rod_no;
    out.bait = stage.bait;
    out.moves = stage.mode == FISHING_CHARA_MODE_CONTROL ? CastMoves::kNone : stage.mode == FISHING_CHARA_MODE_SELECT_POINT ? (stage.moves != 0 ? CastMoves::kRead : CastMoves::kNone) : CastMoves::kLoaded;
    out.fish = stage.mode == FISHING_CHARA_MODE_BATTLE ? stage.fish : -1;
    const auto add = [&](const state::LoadCounts &one) {
        if (out.begun < kMostBegun) {
            out.arenas[out.begun] = one;
        }
        ++out.begun;
    };
    std::for_each(arenas.begin(), arenas.end(), add);
    if (out.begun > kMostBegun) {
        Say("players: CHECK %u arenas lie in the fishing's memory, over %zu: the rest are not told", out.begun, kMostBegun);
        out.begun = kMostBegun;
    }
    return out;
}

// Everybody's, in the order they started; the rest of the rows nobody's.
using GiverFishings = std::array<GiverFishing, kMaxPlayers>;

GiverFishings FishingsNow() {
    GiverFishings         out{};
    std::vector<PlayerNo> fishers = Fishers();
    std::ranges::sort(fishers, {}, fisher::StartedAs);
    for (std::size_t i = 0; i < fishers.size(); ++i) {
        fisher::With(fishers[i], [&] { out[i] = FishingOf(fishers[i]); });
    }
    return out;
}

GiverFishings FishingsOf(const std::vector<unsigned char> &bytes) {
    GiverFishings fishings;
    std::memcpy(static_cast<void *>(&fishings), bytes.data() + sizeof(GiverBody) * kMaxPlayers, sizeof fishings);
    return fishings;
}

bool WellFormed(const GiverFishing &as) {
    if (as.player == 0) {
        return true;
    }
    const auto fits = [](const state::LoadCounts &one) {
        const std::uint64_t counts[] = {one.counts.generation, one.counts.lease, one.counts.text};
        return one.arena != 0 && std::all_of(std::begin(counts), std::end(counts), [](std::uint64_t count) { return count >= 1 && count <= state::kMostCount; });
    };
    return PlayerNo::FromNumber(as.player) && (as.rod == ITEM_ID_FISHING_ROD || as.rod == ITEM_ID_LURE_ROD) && as.bait >= -1 && as.bait < 0x1000 &&
           as.moves >= CastMoves::kNone && as.moves <= CastMoves::kLoaded && as.fish >= -1 && as.fish < 19 && as.begun <= kMostBegun &&
           std::all_of(as.arenas, as.arenas + as.begun, fits);
}

// (each player once, nobody's rows last)
bool WellFormed(const GiverFishings &all) {
    std::array<bool, kMaxPlayers> told{};
    bool                          over = false;
    for (const GiverFishing &one : all) {
        if (!WellFormed(one) || (over && one.player != 0) || (one.player != 0 && std::exchange(told[PlayerNo::FromNumber(one.player)->row()], true))) {
            return false;
        }
        over = one.player == 0;
    }
    return true;
}

// The block in the player's own pass, in the place or not (InWhile); false: no pass.
bool InPassHere(PlayerNo player, const std::function<void()> &block) {
    const bool out = !InPlace(player), row = out && InWhile(player);
    const bool in = BeginOwnPass(player);
    if (in) {
        block();
        EndOwnPass();
    }
    if (out) {
        OutAgain(player, row);
    }
    return in;
}

void EndHeldFishing() {
    const std::vector<PlayerNo> fishers = std::exchange(g_held_fishing, HeldFishing{}).fishers;
    for (const PlayerNo fisher : fishers) {
        fisher::Hold(fisher, false);
    }
    for (const PlayerNo fisher : fishers) { // (none held any more: the game's routines see each run)
        InPassHere(fisher, [] { sgBreakSubGame(); });
    }
}

// The game's own start to its end, and the reads after it, the fisher's values in. False: a file is not to be had, or the start gave up.
bool FishingLoads(PlayerNo player, const GiverFishing &as) {
    constexpr int kMostSteps = 4096; // (its loader takes a turn a step, some ten in all: a start that takes more never ends, and the state is asked for again)
    StartFishing(player, as.rod, as.bait);
    const FisherBodyIn in; // (a hero with no fishing clips: the lead takes the moves, as in the fishing's own step)
    for (int step = 0; step < kMostSteps && SubGameRunning() != 0 && StageNow().loop == 0; ++step) {
        sgLoopSubGame();
    }
    CScene *const scene = g_place.scene;
    if (SubGameRunning() == 0 || StageNow().loop == 0) {
        sgBreakSubGame();
        return false;
    }
    const auto read = [] {
        while (ReadBGSync() != 0) { // (as InitCasting and InitSuccess wait for theirs)
        }
    };
    bool whole = true;
    if (as.moves != CastMoves::kNone && GetNowSubGameInfo()->dungeon == 0) { // (a floor's came with the start)
        whole = LoadExMotionBG(GetNowSubGameInfo()) != 0;
        read();
    }
    if (whole && as.moves == CastMoves::kLoaded) {
        whole = InitCasting(scene) != 0;
    }
    if (whole && as.fish >= 0) {
        g_fishing_words.fish->fish_no = as.fish;
        *g_fishing_words.fish_read = FishLoadBG(g_fishing_words.fish, g_fishing_words.into()); // (as the bite reads it: UkiWaitLoop)
        read();
        whole = StageNow().fish == as.fish;
    }
    if (!whole) {
        sgBreakSubGame();
    }
    return whole;
}

// The fishing that runs here ended by the game's own way out, or the one held for an earlier state: first of all a load does, for it lies in the
// game's own body's storage, and a body that is to come there would wait for the rod (bodies.cpp WaitsForRod).
// On a floor a fisher's hand is empty (HandForRod) and its record names the weapon again as its fishing ends, or before the giver's is in: its body is as the
// giver has it, so the step loads it from no record till the state is in or let go (for_state), or none of its numbers would be the giver's.
void OwnFishingEnds() {
    EndHeldFishing();
    for (const PlayerNo fisher : Fishers()) {
        Say("players: player %d's own fishing ends here: its group's state comes", fisher.number());
        BodyRow(fisher).for_state = true;
        rod::Leaves(fisher);
    }
    if (PlaceFishes()) { // (the plain game's, nobody's own)
        sgBreakSubGame();
    }
}

// The giver's next fishing loaded, held till the put (this copy's own is over: OwnFishingEnds). True: none is due any more.
bool FishingAsGiver(BodiesToLoad &bodies) {
    const GiverFishings fishings = FishingsOf(bodies.worn);
    if (bodies.fishings >= kMaxPlayers) {
        return true;
    }
    const GiverFishing            as = fishings[static_cast<std::size_t>(bodies.fishings)];
    const std::optional<PlayerNo> player = PlayerNo::FromNumber(as.player);
    if (!player) {
        return true;
    }
    const auto        began = std::chrono::steady_clock::now();
    state::LoadRecord record;
    record.load = 1;
    record.arenas.assign(as.arenas, as.arenas + as.begun);
    state::SlotsAsGiver(bodies.arenas->textures(), record);
    bool       loaded = false;
    BodyRow(*player).for_state = true;
    g_fishing_comes = true;
    const auto counted = state::LoadCountedFrom(record, [&] {
        InPassHere(*player, [&] {
            loaded = FishingLoads(*player, as);
            if (loaded) { // (held before the pass ends: its end makes who began a sub game the taker, where the fisher still stands in this copy's own world)
                bodies.held = bodies.held ? bodies.held : std::make_shared<char>();
                fisher::Hold(*player, true);
                std::vector<PlayerNo> held;
                for (const PlayerNo each : AllPlayers()) {
                    if (fisher::Held(each)) {
                        held.push_back(each);
                    }
                }
                g_held_fishing = {held, bodies.held};
            }
        });
    });
    g_fishing_comes = false;
    if (loaded) {
        ++bodies.fishings;
        if (g_on_fishing_held_for_test != nullptr) {
            g_on_fishing_held_for_test();
        }
    }
    Say("players: player %d's fishing loaded as the giver's: rod %d, bait %d, moves %d, fish %d: %s in %.0f ms; %zu arenas begun, %zu at the giver's numbers, %zu refused%s%s", as.player, as.rod,
        as.bait, static_cast<int>(as.moves), as.fish, loaded ? "whole" : "not to be had yet", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(),
        counted ? counted->begun : 0, counted ? counted->set : 0, counted ? counted->refused : 0, counted && counted->refused != 0 ? ": " : "", counted ? counted->first_refused.c_str() : "");
    return loaded && (bodies.fishings == kMaxPlayers || fishings[static_cast<std::size_t>(bodies.fishings)].player == 0);
}

} // namespace

// A start is not served, nor the catch held up (its fish is loaded and shown by one routine that also gives it): both are over by themselves or by a press.
bool FishingServed() {
    const std::vector<PlayerNo> fishers = Fishers();
    return !fishers.empty() && PlaceFishes() && std::ranges::all_of(fishers, [](PlayerNo fisher) {
        FishingStage stage;
        fisher::With(fisher, [&] { stage = StageNow(); });
        return stage.loop != 0 && stage.mode != FISHING_CHARA_MODE_SUCCESS;
    });
}

FishingSeen FishingSeenOf(PlayerNo player) {
    FishingSeen seen;
    if (fisher::Fishes(player)) {
        fisher::With(player, [&] {
            const FishingStage stage = StageNow();
            seen = {true, stage.loop != 0, stage.mode, stage.fish, stage.bait, GetNowSubGameInfo()->rod_no};
        });
    }
    return seen;
}

bool FishingHeld() {
    return fisher::AnyHeld() && !g_fishing_comes;
}

void OnFishingHeldForTest(void (*act)()) {
    g_on_fishing_held_for_test = act;
}

void HeldFishingStep() {
    if (g_held_fishing.fishers.empty()) {
        return;
    }
    if (!fisher::Held(g_held_fishing.fishers.front())) { // (the state is in, its bytes without the mark. No player here starts one meanwhile: asks.cpp RunFishing)
        g_held_fishing = {};
    } else if (g_held_fishing.kept.expired()) {
        EndHeldFishing();
    }
}
