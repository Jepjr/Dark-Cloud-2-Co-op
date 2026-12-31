// gap_waits.cpp: see gap_waits.hpp. Jep, 2026-12-17. Test hook only: nothing here runs unless the link row starts it.
#include "coop/testhooks/gap_waits.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>

#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/sleep_probe.hpp"
#include "coop/testhooks/stack_samples.hpp"
#include "coop/view/view.hpp"

namespace {

using Clock = std::chrono::steady_clock;

// LOCAL, lifetime: process. The row's own look at its copy's frames.
struct Watch {
    bool              on = false;
    bool              pacing = false; // the frame clock's wait goes on
    std::int64_t      base = 0;       // the clock's count as the last wait ended (mglib's old_vcount)
    Clock::time_point from{};         // the last moment counted into pace_us
    long long         pace_us = 0;
    std::int64_t      ticks = 0; // the wait that ended last: its ticks, and how late
    long long         late_us = 0;
    std::int64_t      frame_ticks = 0; // ... as the last look took them
    long long         frame_late_us = 0;
    gfx::FrameTimings card;      // the renderer's since the look before
    std::string       frame_off; // this frame's switches and their reasons (sleep_probe.hpp OffCore)
    long long         frame_beside_us = 0;
};
Watch g_watch;

// LOCAL, lifetime: process. The other thread's longest hold since it was last read.
std::atomic<long long> g_beside_us{0};

long long Us(Clock::duration length) {
    return std::chrono::duration_cast<std::chrono::microseconds>(length).count();
}

void WaitOver() {
    g_watch.pacing = false;
    g_watch.ticks = ClockTickCount() - g_watch.base;
    g_watch.late_us = std::llround(ClockTickFraction() * 1e6 / ClockTickRate());
    g_watch.base = ClockTickCount();
    coop::testhooks::StacksStepBegins();
}

// The clock's pump, after each tick waited for. A load's waits inside a step pump too: no wait goes on then.
void Pumped() {
    if (!g_watch.pacing) {
        return;
    }
    const Clock::time_point now = Clock::now();
    g_watch.pace_us += Us(now - g_watch.from);
    g_watch.from = now;
    if (ClockTickCount() - g_watch.base >= mgFrameRate) {
        WaitOver();
    }
}

std::string Ms(const char *name, double ms) {
    return " " + std::string(name) + "_ms=" + std::to_string(std::lround(ms));
}

} // namespace

void coop::testhooks::StoodStart() {
    if (g_watch.on) {
        return;
    }
    g_watch.on = true;
    g_watch.base = ClockTickCount();
    gfx::SetFrameTimingEnabled(true);
    ClockAddPumpHook(Pumped);
    std::thread([] { // (the copy's whole life, touching one atomic of no destructor)
        for (Clock::time_point last = Clock::now();;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            const Clock::time_point now = Clock::now();
            const long long         held = Us(now - last);
            for (long long most = g_beside_us.load(); held > most && !g_beside_us.compare_exchange_weak(most, held);) {
            }
            last = now;
            StacksLook();
        }
    }).detach();
}

coop::testhooks::Stood coop::testhooks::StoodNow() {
    return Stood{.pace = g_watch.pace_us, .move = PaceMovedUs()};
}

void coop::testhooks::StoodFrame() {
    if (!g_watch.on) {
        return;
    }
    StacksStepEnds();
    g_watch.frame_off = OffCore();
    g_watch.frame_beside_us = g_beside_us.exchange(0);
    g_watch.card = gfx::TakeFrameTimings();
    g_watch.frame_ticks = g_watch.ticks;
    g_watch.frame_late_us = g_watch.late_us;
    g_watch.from = Clock::now();
    g_watch.pacing = true;
    if (ClockTickCount() - g_watch.base >= mgFrameRate) { // (the step itself ran past its ticks: the clock waits for nothing)
        WaitOver();
    }
}

std::string coop::testhooks::StoodLine(const Stood &was, const Stood &now, long long gap_ms, long long link_ms) {
    if (!g_watch.on) {
        return {};
    }
    const double             pace = static_cast<double>(now.pace - was.pace) / 1000.0, move = static_cast<double>(now.move - was.move) / 1000.0;
    const gfx::FrameTimings &card = g_watch.card;
    return Ms("pace", pace) + Ms("move", move) + " link_ms=" + std::to_string(link_ms) +
           Ms("rest", std::max(static_cast<double>(gap_ms - link_ms) - pace - move, 0.0)) + " ticks=" + std::to_string(g_watch.frame_ticks) +
           Ms("late", static_cast<double>(g_watch.frame_late_us) / 1000.0) + " draws=" + std::to_string(card.display_cpu.count) +
           Ms("draw", card.display_cpu.total_ms) + Ms("draw_max", card.display_cpu.max_ms) + Ms("fence", card.fence_wait.total_ms) +
           Ms("fence_max", card.fence_wait.max_ms) + Ms("card", std::max(card.display_gpu.max_ms, card.canonical_gpu.max_ms)) +
           " oneshot=" + std::to_string(card.sync_waits) + " frames=" + std::to_string(card.canonical_cpu.count) + Ms("frames", card.canonical_cpu.total_ms) +
           Ms("beside", static_cast<double>(g_watch.frame_beside_us) / 1000.0) + " " + g_watch.frame_off;
}
