// debug_keys.cpp: the retail debug keys that leave the place, while others are in the session (ledger
// DCO2-NEW-coop-s7-debug-state). Jep, 2026-12-10.
// STAND-DOWN until (b), the session's debug keys (the coordinator's spec after s8-join lands): a stand-down, named as one, not
// the end state. While more than one player is in the session, a key that would take the game out of the place does nothing,
// and each press logs one line saying so. This file is the one place that is checked (StandsDown). The keys:
//   - the developer menu (GameDeveloperMenuRequested, test_hooks.cpp): START+SELECT on this copy's own first pad, or F1;
//   - the debug menu key (DebugModeTakeMenuKey, debug_mode.cpp): F2 on this copy's keyboard;
//   - the debug frame pause (GameDebugPauseRequested, test_hooks.cpp): L2+SELECT; inside its loop only the presser's copy reads
//     the pad that ends it, so every other copy would wait for good;
//   - the floor's debug exit (LoopDungeonMain, dng_main.cpp: START+SELECT held in debug mode) and the town's (EditLoop,
//     editloop.cpp: SELECT held, START pressed): the step's own keys, read from the holder's input on every copy, so every copy
//     would leave the place for the developer menu together, a player's game taken away by another's keys.
// The first three read a device of one copy (the presser's alone leaves: the copies part); the last two act on every copy. (b)
// makes them the session's: one press takes everyone to one place, by one copy's decision (DC1: the host's level select moved
// both players). The debug keys that act in place (the chord's DebugFlag, the floor's and town's debug moves) stay on the
// step's pads; DebugFlag is summed (state\world_parts.cpp "debug"). Alone in the session, or with nobody in (the plain game),
// every key is the game's own. The twin debug-leave-own: every key acts as the game ran it.
#include <cstdio>

#include "coop/core/switches.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

// SHARED, lifetime: process (each run of the block sets it). The step's debug exit stood down the last time its block ran: a
// held key logs its first frame only. Set from the step's values alone, so the same on every copy; only the log reads it
// (nothing to sum).
struct ExitLog {
    bool stood_down = false;
};
ExitLog g_exit_log;

// SHARED, lifetime: tick. The value the step's debug exit found as its block began (CoopSeamDebugExitBefore), until the
// block's end (CoopSeamDebugExitAfter) in the same run of the step: the same on every copy.
struct ExitBefore {
    int value = 0;
};
ExitBefore g_exit_before;

int PlayersIn() {
    int in = 0;
    for (PlayerNo player : AllPlayers()) {
        in += roster::In(player) ? 1 : 0;
    }
    return in;
}

// The one place the stand-down is checked: more than one player is in the session (the Roster, the same on every copy at the
// same tick, so the step's two keys stand down on every copy alike).
bool StandsDown() {
    return !SwitchOn(TestSwitch::kDebugLeaveOwn) && PlayersIn() > 1;
}

void SayStoodDown(const char *what) {
    coop::LogLine("coop: debug keys: %s stood down: %d players are in the session (a stand-down until the session's debug keys; "
                  "DCO2-NEW-coop-s7-debug-state)\n",
                  what, PlayersIn());
}

} // namespace

} // namespace coop

// A key read from this copy's own device, or the debug pause: 1 stands the press down (the caller answers "not requested").
int CoopSeamDebugLeave(const char *what, int pressed) {
    if (pressed == 0 || !coop::StandsDown()) {
        return 0;
    }
    coop::SayStoodDown(what);
    return 1;
}

// The step's debug exit (the floor's, the town's): the value its block may change, as the block begins.
void CoopSeamDebugExitBefore(int *value) {
    coop::g_exit_before.value = *value;
}

// The block's end: when it changed the value (the key took the place's exit) and the stand-down holds, the value goes back to
// what the block found, so the place goes on as if the key were not pressed.
void CoopSeamDebugExitAfter(int *value, const char *what) {
    if (*value == coop::g_exit_before.value || !coop::StandsDown()) {
        coop::g_exit_log.stood_down = false;
        return;
    }
    *value = coop::g_exit_before.value;
    if (!coop::g_exit_log.stood_down) {
        coop::SayStoodDown(what);
    }
    coop::g_exit_log.stood_down = true;
}
