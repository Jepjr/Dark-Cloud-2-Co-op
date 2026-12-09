// sleep_probe.hpp: how long a 1 ms sleep lasts inside a running game copy (the link row's DC2_ROW_SLEEP_PROBE; harness-selftest-clock).
// Jep, 2026-12-15. Test hook only.
#pragma once

#include <string>

namespace coop::testhooks {

// n sleeps of 1 ms on the calling thread (the game's) and n on a thread started beside it, each timed on the steady clock, and the
// timer resolution the system is at (best, worst, now: what NtQueryTimerResolution says while this process runs, so whether it or
// SDL asked for 1 ms): "n=50 game_mean_ms=1.46 game_max_ms=2.10 thread_mean_ms= thread_max_ms= timer_ms=1.00 timer_best_ms=0.50
// timer_worst_ms=15.62".
std::string SleepProbe(int n);

// What this process did up to now, for a frame gap's cause (link_setup.ipp): the calling thread's cycles and the clock's beside them (their
// share of a stretch is its work, the rest is a wait), its milliseconds in the kernel, every thread's together, and the page faults.
struct WorkDone {
    unsigned long long cycles = 0;
    unsigned long long clock = 0;
    long long          kernel_ms = 0;
    long long          process_ms = 0;
    unsigned long      faults = 0;
};
WorkDone WorkNow();


// How often Windows took the calling thread off its core since the last call, and every reason it had, in no order and without times
// (ReadThreadProfilingData): "switches=3 why=sleep+preempted"; "switches=-1 why=unknown" where Windows does not say. One thread's: the first caller's.
std::string OffCore();

} // namespace coop::testhooks
