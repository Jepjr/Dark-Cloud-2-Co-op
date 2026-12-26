// fish_load.cpp: where a town's fishing start spends its time (debug\test\measure\fishing_start.py; s9-fishing-start-load; DC1's
// CoopLoadMark, coop_loadprof.hpp). Jep, 2026-12-19. Test hook only: with DC2_ROW_FISH_SAY unset a mark returns at once.
//   DC2_ROW_FISH_SAY=1    from the row's tick 0, each frame's end: "row: fish frame tick=<t> at_us=<clock> us=<since the last one's end> wait_us=<the
//                         frame clock's wait at its start, its picture drawn in it>",
//                         and before it each part of the fishing's load that ended in the frame: "row: fish part <name> tick=<t>
//                         at_us=<clock> us=<since the last part's end, or the clock's wait's> faults=<page faults> kernel_ms=<ms>"
//   DC2_ROW_FISH_PACED=1  from the row's tick 0 a copy with no session runs on the real-time clock, as DC2_ROW_PACED does a linked one
// With DC2_ROW_FISH_SAY also "loads: <part>: in the pass of player <n>" as each part ends, 0 outside every pass (test_fishing_floor.py).
// The lines are written at the frame's end, after its time is taken: none of their writing is in the frame they tell of.
#include "coop/seam/coop_seam.hpp"
#include "coop/core/log_line.hpp"
#include "coop/players/players.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/testhooks/sleep_probe.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace {

struct Part {
    const char   *name = "";
    long long     at_us = 0;
    long long     us = 0;
    unsigned long faults = 0;
    long long     kernel_ms = 0;
};

// LOCAL, lifetime: process. The row's own bookkeeping; nothing of the step reads it.
struct FishLoad {
    bool                      configured = false;
    bool                      on = false;
    bool                      paced = false;
    bool                      started = false; // the row's tick 0 has been
    std::FILE                *log = nullptr;
    long long                 frame_us = 0; // the last frame's end
    long long                 last_us = 0;  // ... or the last part's, the later
    bool                      waiting = false; // the frame clock's wait goes on
    long long                 base = 0;        // the clock's count as the last wait ended (mglib's old_vcount)
    long long                 wait_us = 0;     // this frame's wait
    coop::testhooks::WorkDone last;
    std::vector<Part>         parts;
};
FishLoad g_fish_load;

long long NowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// The frame clock's wait ends as its ticks are up (gap_waits.cpp's way, for a copy with no link row too).
void Pumped() {
    if (!g_fish_load.waiting || static_cast<long long>(ClockTickCount()) - g_fish_load.base < mgFrameRate) {
        return;
    }
    g_fish_load.waiting = false;
    g_fish_load.base = static_cast<long long>(ClockTickCount());
    g_fish_load.last_us = NowUs();
    g_fish_load.wait_us = g_fish_load.last_us - g_fish_load.frame_us;
    g_fish_load.last = coop::testhooks::WorkNow();
}

void Configure() {
    if (g_fish_load.configured) {
        return;
    }
    g_fish_load.configured = true;
    const char *log = std::getenv("DC2_ROW_LOG");
    if (std::getenv("DC2_ROW_FISH_SAY") == nullptr || log == nullptr || *log == '\0') {
        return;
    }
    g_fish_load.log = std::fopen(log, "a");
    g_fish_load.on = g_fish_load.log != nullptr;
    g_fish_load.paced = std::getenv("DC2_ROW_FISH_PACED") != nullptr;
}

} // namespace

// sgLoopFishing and its loader (fishing.cpp): that part of the fishing's start has ended.
void CoopSeamFishingPart(const char *name) {
    if (std::getenv("DC2_ROW_FISH_SAY") != nullptr) {
        const std::optional<coop::PlayerNo> as = coop::InPass() ? coop::PassingPlayer() : std::nullopt;
        coop::LogLine("loads: %s: in the pass of player %d", name, as ? as->number() : 0);
    }
    if (!g_fish_load.on || !g_fish_load.started) {
        return;
    }
    const long long                 now = NowUs();
    const coop::testhooks::WorkDone work = coop::testhooks::WorkNow();
    g_fish_load.parts.push_back({name, now, now - g_fish_load.last_us, work.faults - g_fish_load.last.faults, work.kernel_ms - g_fish_load.last.kernel_ms});
    g_fish_load.last_us = now;
    g_fish_load.last = work;
}

void CoopSeamSoundPart(int part) {
    static constexpr const char *kParts[] = {"the old music stopped", "a bundle read", "its documents read and checked", "the bank document read",
                                             "the bank parsed, its samples read", "its bank entered", "its sequences parsed and entered", "its config entered"};
    if (part >= 0 && part < static_cast<int>(std::size(kParts))) {
        CoopSeamFishingPart(kParts[part]);
        CoopSeamFramePart(kParts[part]); // (... and for the lines of any frame's parts: frame_parts.cpp)
    }
}

void coop::testhooks::FishLoadFrame(long long row_tick) {
    Configure();
    if (!g_fish_load.on || row_tick < 0) {
        return;
    }
    const long long now = NowUs();
    if (!g_fish_load.started) {
        g_fish_load.started = true;
        if (g_fish_load.paced) {
            ClockSetUnbounded(false);
        }
        g_fish_load.base = static_cast<long long>(ClockTickCount());
        ClockAddPumpHook(Pumped);
    } else {
        for (const Part &part : g_fish_load.parts) {
            std::fprintf(g_fish_load.log, "row: fish part %s tick=%lld at_us=%lld us=%lld faults=%lu kernel_ms=%lld\n", part.name, row_tick, part.at_us, part.us,
                         part.faults, part.kernel_ms);
        }
        std::fprintf(g_fish_load.log, "row: fish frame tick=%lld at_us=%lld us=%lld wait_us=%lld\n", row_tick, now, now - g_fish_load.frame_us, g_fish_load.wait_us);
        std::fflush(g_fish_load.log);
    }
    g_fish_load.parts.clear();
    g_fish_load.frame_us = now;
    g_fish_load.last_us = now;
    g_fish_load.last = coop::testhooks::WorkNow();
    g_fish_load.wait_us = 0;
    g_fish_load.waiting = true;
    Pumped(); // (the step itself ran past its ticks: the clock waits for nothing)
}
