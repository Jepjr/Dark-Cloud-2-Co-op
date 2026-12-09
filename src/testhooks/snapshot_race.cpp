// snapshot_race.cpp: a take's preparation beside blocks mapped anew, a test (DC1's DC_SNAPSHOT_TEST_PREP_RACE, snapshot_state.cpp
// SnapshotTestPrepRaceAfterFrame). Jep, 2026-12-15. DC2_SNAPSHOT_PREP_RACE=N: for N frames from the row's 30th, preparations of every
// arena of the state and the hook's own blocks back to back on a thread of its own, while the game thread plays on and outgrows one of
// the hook's blocks each frame (2 MB more: unmapped, then mapped at its place again). A read in a moment a block's pages are away is
// the crash: the copy is gone before the line "snapshot: prep race: P preparations read the arenas over N frames beside R remaps".
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

#include "coop/state/game_api.hpp"
#include "coop/state/snapshot.hpp"
#include "coop/state/snapshot_prep.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

constexpr int         kBlocks = 8;                // each in its own pinned place,
constexpr int         kSteps = 32;                // grown this often (64 MB at most)
constexpr std::size_t kStep = std::size_t{2} << 20;

struct Race {
    long long                        frames = -1, from = 30; // (-1: the spec not read yet)
    std::mutex                       lock;
    std::vector<coop::state::Region> list; // what the game thread last read of the blocks, as a take's preparation is given it
    std::atomic<bool>                stop{false};
    std::atomic<int>                 preps{0};
    std::thread                      reader;
    int                              remaps = 0;
};
Race          g_race;            // LOCAL, lifetime: process. The race test's.
unsigned char g_owners[kBlocks]; // LOCAL, lifetime: process. The hook's blocks' owners, in the exe, so each is pinned as a game's.

} // namespace

void coop::testhooks::SnapshotRaceFrame(long long row_tick, void (*say)(const char *)) {
    if (g_race.frames < 0) {
        const char *spec = std::getenv("DC2_SNAPSHOT_PREP_RACE");
        g_race.frames = spec != nullptr ? std::atoll(spec) : 0;
    }
    const long long at = row_tick - g_race.from;
    if (g_race.frames == 0 || at < 0 || at > g_race.frames) {
        return;
    }
    if (at == g_race.frames) {
        g_race.stop.store(true);
        g_race.reader.join();
        char line[160];
        std::snprintf(line, sizeof line, "snapshot: prep race: %d preparations read the arenas over %lld frames beside %d remaps", g_race.preps.load(),
                      g_race.frames, g_race.remaps);
        say(line);
        return;
    }
    if (const long long block = at / kSteps; block < kBlocks) {
        ArenaBlock(&g_owners[block], static_cast<std::size_t>(at % kSteps + 1) * kStep);
        g_race.remaps += at % kSteps > 0 ? 1 : 0;
    }
    std::vector<coop::state::Region> list;
    coop::state::SnapshotRegions(list);
    for (int i = 0; i < kBlocks && i <= at / kSteps; ++i) {
        const std::size_t steps = i < at / kSteps ? kSteps : static_cast<std::size_t>(at % kSteps + 1);
        list.push_back({coop::state::kArena, 0, ArenaBlock(&g_owners[i], 0), steps * kStep, "race"});
    }
    {
        const std::lock_guard<std::mutex> hold(g_race.lock);
        g_race.list = std::move(list);
    }
    if (at == 0) {
        g_race.reader = std::thread([] {
            while (!g_race.stop.load()) {
                std::vector<coop::state::Region> now;
                {
                    const std::lock_guard<std::mutex> hold(g_race.lock);
                    now = g_race.list;
                }
                coop::state::SnapshotPrepareNow(now);
                ++g_race.preps;
            }
        });
    }
}
