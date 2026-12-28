// rand_streams.cpp: the world's random stream and each copy's own (rand_streams.hpp). Jep, 2026-12-08.
// The generator's state lives in runtime.cpp; srand and rand hand its address here first (CoopSeamRandState). Outside every scope
// it holds the world's stream; a scope's start parks the stream it holds and hands it the scope's, and the scope's end hands it
// back the stream of the scope around it, the world's outside every scope.
// Three blocks, by who may read them: the generator's address (CONST), the world's state before that address is known (SHARED),
// and this copy's scopes and own streams (LOCAL). The world's accessors read only the first two; this copy's scopes are read
// only by the seams its own sites call (a draw, the step's decorations, a menu) and by the generator's first call.
#include "coop/state/rand_streams.hpp"

#include <cstdint>

#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

constexpr int kScopes = static_cast<int>(RandScope::kCount);
constexpr int kWorld = static_cast<int>(RandScope::kWorld);
constexpr int kDepth = 8; // scopes open at once (two today: a menu's step beside a draw); more is a fault, not a stream

// Each stream's first state: the world's is the game's own (runtime.cpp starts it at 1, and the title seeds it); a copy's own
// start anywhere (DC1's draw stream's first state, and two more).
constexpr std::uint32_t kFirst[kScopes] = {1u, 0x2f6b9d43u, 0x5bd1e995u, 0x68e31da5u};

// CONST: the game's generator, runtime.cpp's state: the same variable on every copy, handed in by the first srand or rand and
// bound for the process.
struct Generator {
    unsigned int *state = nullptr;
};

Generator g_generator;

// SHARED, lifetime: process (read only until the copy's first generator call, at its boot). The world stream's state until the
// game's first srand or rand hands in its generator; from then the generator holds it between frames. Read and set only through
// RandWorldState and RandSetWorldState.
struct World {
    std::uint32_t unbound = kFirst[kWorld];
};

World g_world;

// LOCAL, lifetime: process. This copy's scopes and its own streams: never summed or carried. From a scope's start to its end the
// world's state waits here too, so a scope changes nothing SHARED (B1's write guard); between frames every scope is closed and
// the generator holds the world's.
struct Scopes {
    int           held = kWorld;         // the stream the generator holds, once it is bound
    std::uint32_t parked[kScopes] = {kFirst[0], kFirst[1], kFirst[2], kFirst[3]}; // each stream while the generator holds another
    int           open[kDepth] = {};     // the scopes open, innermost last
    int           depth = 0;
    int           past = 0;              // starts past kDepth, each closed by the next end
    int           faults = 0;            // ends that matched no open scope
};

Scopes g_scopes;

// LOCAL, lifetime: process. The hooks: the probe's and the guard's (a test copy's own, unset in a player's game), and who follows the own scopes.
struct Watch {
    RandWorldWatch call = nullptr;
    DrawWatch      draw = nullptr; // WatchDraws
    DrawWatch      own = nullptr;  // WatchOwnScopes: the players' in every game
};

Watch g_watch;

// The stream the generator must hold: the innermost open scope's.
int Wanted(const Scopes &scopes) {
    if (scopes.depth == 0) {
        return kWorld;
    }
    return scopes.open[scopes.depth - 1];
}

// The generator handed the stream it must hold, the one it held parked.
void Hold(Scopes &scopes) {
    const int want = Wanted(scopes);
    if (g_generator.state == nullptr || want == scopes.held) {
        return;
    }
    scopes.parked[scopes.held] = *g_generator.state;
    *g_generator.state = scopes.parked[want];
    scopes.held = want;
}

bool Known(int scope) {
    return scope > kWorld && scope < kScopes;
}

} // namespace

std::uint32_t RandWorldState() {
    if (g_generator.state != nullptr) {
        return *g_generator.state;
    }
    return g_world.unbound;
}

void RandSetWorldState(std::uint32_t state) {
    if (g_generator.state != nullptr) {
        *g_generator.state = state;
    } else {
        g_world.unbound = state;
    }
}

RandScopeCount RandScopes() {
    return {g_scopes.depth + g_scopes.past, g_scopes.faults};
}

bool InOwnScope() {
    return g_scopes.depth + g_scopes.past > 0;
}

void RandWatchWorld(RandWorldWatch watch) {
    g_watch.call = watch;
}

void WatchDraws(DrawWatch watch) {
    g_watch.draw = watch;
}

void WatchOwnScopes(DrawWatch watch) {
    g_watch.own = watch;
}

} // namespace coop

// srand and rand (runtime.cpp), first: the generator's state is about to be read or written. The first call binds it, with the
// world's state, then the stream of a scope already open; after that each scope's start and end switch it, so the step's own
// calls read nothing of this copy's.
void CoopSeamRandState(unsigned int *state) {
    if (coop::g_watch.call != nullptr && coop::g_scopes.held == coop::kWorld) {
        coop::g_watch.call();
    }
    if (coop::g_generator.state != nullptr) {
        return;
    }
    coop::g_generator.state = state;
    *state = coop::g_world.unbound;
    coop::Hold(coop::g_scopes);
}

// A scope's start (scope: RandScope's number, 1 a copy's draw, 2 the step's decorations, 3 a menu): the generator holds its stream.
void CoopSeamRandLocal(int scope) {
    coop::Scopes &scopes = coop::g_scopes;
    if (!coop::Known(scope) || scopes.depth == coop::kDepth) {
        ++scopes.past;
        ++scopes.faults;
        return;
    }
    if (scope == static_cast<int>(coop::RandScope::kDraw) && coop::g_watch.draw != nullptr) {
        coop::g_watch.draw(true);
    }
    scopes.open[scopes.depth++] = scope;
    coop::Hold(scopes);
    if (scopes.depth == 1 && coop::g_watch.own != nullptr) {
        coop::g_watch.own(true);
    }
}

// A scope's end: the generator goes back to the stream of the scope around it, the world's outside every scope.
void CoopSeamRandLocalEnd(int scope) {
    coop::Scopes &scopes = coop::g_scopes;
    if (scopes.past > 0) {
        --scopes.past;
        return;
    }
    if (scopes.depth == 0 || scopes.open[scopes.depth - 1] != scope) {
        ++scopes.faults; // the open ones stay open: the row's check that none is open between frames names the site
        return;
    }
    if (scopes.depth == 1 && coop::g_watch.own != nullptr) {
        coop::g_watch.own(false);
    }
    --scopes.depth;
    coop::Hold(scopes);
    if (scope == static_cast<int>(coop::RandScope::kDraw) && coop::g_watch.draw != nullptr) {
        coop::g_watch.draw(false);
    }
}

// The floor load's warm-up (LoadDungeonMapFile: the map effect's sixteen steps ahead, by this copy's camera; DCO2-NEW-coop-s7-
// drop-hold-warmup): in the decorations' scope, as DngStep's steps are, so a copy's camera never moves the world's numbers.
void CoopSeamFloorWarmup() {
    CoopSeamRandLocal(2);
}

void CoopSeamFloorWarmupEnd() {
    CoopSeamRandLocalEnd(2);
}
