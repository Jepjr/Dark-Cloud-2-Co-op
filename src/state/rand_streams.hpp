// rand_streams.hpp: the world's random stream and each copy's own (design-principles B1, B2; plan.md K5; stage5-review Root 2).
// Jep, 2026-12-08. DC1's draw-only stream (DrawRng), by scope, with one stream a kind of scope.
// The game has one generator (runtime.cpp's rand and srand; mgRnd, GetRandI and GetRandF call it). The world's step draws from it
// as the game does: that is the world stream, the game's own numbers, the same on every copy. What a copy does for its own screen
// draws from a stream of this copy's own: its draw of the world, the step's decorations placed in front of its camera, and its
// menus. Turning a camera or opening a menu then moves nothing another copy's world draws (M1c: the camera moved the dungeon's
// monsters some 260 frames later; M8: a menu drew 14,780 numbers from the world's generator). On in single player too: an
// anchor made alone is replayed later by a joiner, so the history must be made on the same streams (stage5-review Root 2); single
// player's numbers differ from the plain port's, with the same odds (the owner told, K5).
// The game reaches this through three seams: CoopSeamRandState (in srand and rand: the generator is handed the stream of the
// innermost open scope before it is read or written) and CoopSeamRandLocal / CoopSeamRandLocalEnd (a scope's start and end,
// inserted around the sites; their numbers are RandScope's).
#pragma once

#include <cstdint>

namespace coop {

enum class RandScope : int {
    kWorld = 0, // the world's step and everything outside a scope: the game's own numbers (SHARED, summed and carried)
    kDraw = 1,  // a copy's draw of the world (DngMainDraw, EditDraw): sparkles, water, fire, the draw's own camera step
    kDecor = 2, // the step's decorations placed by the camera (CMapEffectsManeger::Step: dust and fireflies in front of it)
    kMenu = 3,  // a menu's own step and draw (MenuMainKey, MenuMainDraw): its sparkles, its fish
    kCount
};

// The world stream's state between frames (every scope closed: the rows check it, RandScopes), the one way to read or set it
// (the checksum, a moment's anchor, later the state set). It reads the generator: inside a scope that holds the scope's stream.
std::uint32_t RandWorldState();
void RandSetWorldState(std::uint32_t state);

// LOCAL, lifetime: process. For the rows: this copy's scopes open now (0 between frames: every start has had its end) and the
// ends seen that did not match the innermost open scope or came with none open (a site whose end is skipped would leave the
// world on a copy's own stream). A copy's own count: the step never reads it (replaylint).
struct RandScopeCount {
    int open = 0;
    int faults = 0;
};

RandScopeCount RandScopes();

// Whether a copy's own scope is open now (its draw, the step's decorations, a menu): what runs there is this copy's own; outside
// every scope runs the world's step (step_live.hpp).
bool InOwnScope();

// The rand-caller probe's hook (src\testhooks\rand_row.cpp, DC2_ROW_RAND; desync-triage): called before each read or write of the
// world's stream (srand or rand while the generator holds it), on the thread that draws. nullptr, the default: nothing is called.
using RandWorldWatch = void (*)();
void RandWatchWorld(RandWorldWatch watch);

// The own-write guard's hook (view own_part.cpp, DC2_OWN_GUARD): told as a copy's draw of the world begins and, its scope closed,
// as it has ended. A draw changes nothing the step sums.
using DrawWatch = void (*)(bool begins);
void WatchDraws(DrawWatch watch);
// Told as the outermost of a copy's own scopes begins and as it has ended (players swap_set.cpp OwnScopeTurns: what a mod's drawing or menu
// writes in a variable of its own stays this copy's).
void WatchOwnScopes(DrawWatch watch);

} // namespace coop
