// snapshot_prep.cpp: see snapshot_prep.hpp. Ported from DC1's snapshot_state.cpp (PrepHold, PrepRun, PrepStart, PrepCurrent).
// Jep, 2026-12-15.
#include "coop/state/snapshot_prep.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <shared_mutex>
#include <thread>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/stands.hpp"
#include "coop/core/switches.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/image.hpp"
#include "coop/state/own_words.hpp"

using coop::state::Region;
using coop::state::SnapshotPrep;

struct coop::state::SnapshotPrep {
    struct Arena {
        unsigned char             *start = nullptr;
        std::size_t                size = 0;
        bool                       watched = false;
        std::vector<unsigned char> nonzero; // a page each
    };
    std::vector<Arena>         arenas;
    std::vector<unsigned char> room;
    std::atomic<bool>          done{false};
    unsigned                   generation = 0;  // its watch resets' number (Current)
    std::atomic<unsigned>      touched{0};      // (a sum of the reads before the reset, kept so they stay)
    std::size_t                beside = 0;      // the set's bytes outside the arenas: its globals, each whole
};

namespace {

constexpr std::size_t kPage = 4096;
constexpr std::size_t kChunkPages = 256;       // 1 MB a piece of work, and a hold of the guard
// The take's room: no smaller than the largest set yet and 1 MB (DC1's g_room, snapshot_state.cpp:974), nor than this set's arenas'
// pages, its globals and kRoomBeside (the lists, the own words, what came since). s9-same-floor: the room was the arenas' pages and
// 4 MB alone; at a floor's meeting (globals and the rest 4.2 MB) the set outgrew it, and the take's resize made a fresh 27 MB and
// copied it on the giver's frame (layout 10-15 ms, the frame 51 ms). DC1's own start, 24 MB, is under a floor's set here (27.5 MB).
constexpr std::size_t kRoomBeside = 4u << 20;
constexpr std::size_t kRoomOver = 1u << 20;

constexpr long long kGuardSaysMs = 50; // (a frame's bar)

std::shared_mutex     g_map_guard;  // LOCAL, lifetime: process. Alone while an arena's pages are away, shared by each chunk's reads.
std::mutex            g_reset_lock; // LOCAL, lifetime: process. No reset of the watches between a take's check of its number and its reads.
std::atomic<unsigned> g_resets{0};  // LOCAL, lifetime: process. One reset for all the arenas' watches: the last one's number.
std::atomic<std::size_t> g_largest{0}; // LOCAL, lifetime: process. The largest set this copy has taken (SnapshotRoomSeen), its room's floor.

// A block's pages go away for a moment as an outgrown one is mapped anew, or all are cleared, while this runs beside the game: a
// read then faults. Twin prep-unguarded: no guard (DC1's crash).
std::shared_lock<std::shared_mutex> Hold() {
    return coop::SwitchOn(coop::TestSwitch::kPrepUnguarded) ? std::shared_lock<std::shared_mutex>() : std::shared_lock<std::shared_mutex>(g_map_guard);
}

bool ZeroPage(const unsigned char *at, std::size_t size) {
    static constexpr unsigned char kZero[kPage] = {};
    return std::memcmp(at, kZero, size) == 0;
}

std::shared_ptr<SnapshotPrep> Over(const std::vector<Region> &regions) {
    auto prep = std::make_shared<SnapshotPrep>();
    for (const Region &region : regions) {
        if (region.kind == coop::state::kArena) {
            prep->arenas.push_back({region.start, region.size, false, std::vector<unsigned char>((region.size + kPage - 1) / kPage, 1)});
        } else {
            prep->beside += region.size;
        }
    }
    return prep;
}

void Run(SnapshotPrep &prep) {
    std::vector<std::pair<std::size_t, std::size_t>> chunks; // (arena, its first page)
    for (std::size_t a = 0; a < prep.arenas.size(); ++a) {
        for (std::size_t i = 0; i < prep.arenas[a].nonzero.size(); i += kChunkPages) {
            chunks.emplace_back(a, i);
        }
    }
    const auto on_two = [&](const auto &fn) { // (two threads: the giver's game goes on beside them)
        std::atomic<std::size_t> next{0};
        const auto               work = [&] {
            for (std::size_t c = next++; c < chunks.size(); c = next++) {
                SnapshotPrep::Arena &arena = prep.arenas[chunks[c].first];
                const auto           held = Hold();
                fn(arena, chunks[c].second, std::min(arena.nonzero.size(), chunks[c].second + kChunkPages));
            }
        };
        std::thread second(work);
        work();
        second.join();
    };
    // A page never touched is named written as it is first brought in, by a read too (DC1's coop-firsttick): each is read once before
    // the watches start.
    on_two([&](const SnapshotPrep::Arena &arena, std::size_t from, std::size_t to) {
        unsigned sum = 0;
        for (std::size_t i = from; i < to; ++i) {
            sum += *static_cast<const volatile unsigned char *>(arena.start + i * kPage);
        }
        prep.touched += sum;
    });
    {
        const std::lock_guard<std::mutex> lock(g_reset_lock);
        const auto                        held = Hold();
        for (SnapshotPrep::Arena &arena : prep.arenas) {
            std::vector<unsigned char> before(arena.nonzero.size(), 0);
            arena.watched = coop::state::WrittenPages(arena.start, arena.size, true, before.data());
        }
        prep.generation = ++g_resets;
    }
    // (after every reset: a page written after its arena's reset is named at the take, whatever this read of it saw)
    on_two([](SnapshotPrep::Arena &arena, std::size_t from, std::size_t to) {
        for (std::size_t i = from; arena.watched && i < to; ++i) {
            arena.nonzero[i] = ZeroPage(arena.start + i * kPage, std::min(kPage, arena.size - i * kPage)) ? 0 : 1;
        }
    });
    std::size_t pages = 0;
    for (const SnapshotPrep::Arena &arena : prep.arenas) {
        pages += static_cast<std::size_t>(std::count(arena.nonzero.begin(), arena.nonzero.end(), 1));
    }
    // (its pages touched here, not at the take; the twin room-globals-uncounted: the arenas' pages and kRoomBeside alone, as before)
    prep.room.resize(coop::SwitchOn(coop::TestSwitch::kRoomGlobalsUncounted) ? pages * kPage + kRoomBeside
                                                                             : std::max(pages * kPage + prep.beside + kRoomBeside, g_largest.load() + kRoomOver));
    prep.done.store(true, std::memory_order_release);
}

} // namespace

std::shared_ptr<SnapshotPrep> coop::state::SnapshotTakePrepare(const std::vector<Region> &regions) {
    OwnWordsAhead(); // (what of the take's lists can be made before it)
    std::shared_ptr<SnapshotPrep> prep = Over(regions);
    std::thread([prep] { Run(*prep); }).detach();
    return prep;
}

bool coop::state::SnapshotPrepDone(const SnapshotPrep &prep) {
    return prep.done.load(std::memory_order_acquire);
}

void coop::state::SnapshotPrepareNow(const std::vector<Region> &regions) {
    Run(*Over(regions));
}

const char *coop::state::SnapshotPrepKnown(const SnapshotPrep &prep, const std::vector<Region> &regions, const std::vector<std::size_t> &first, std::vector<unsigned char> &test) {
    const std::lock_guard<std::mutex> lock(g_reset_lock);
    if (!SnapshotPrepDone(prep)) {
        return "not done";
    }
    if (prep.generation != g_resets.load()) {
        return "the watches reset since";
    }
    for (std::size_t r = 0; r < regions.size(); ++r) {
        for (const SnapshotPrep::Arena &arena : prep.arenas) {
            if (regions[r].kind != kArena || arena.start != regions[r].start || arena.size != regions[r].size || !arena.watched) {
                continue;
            }
            std::vector<unsigned char> written(arena.nonzero.size(), 0);
            if (WrittenPages(arena.start, arena.size, false, written.data())) {
                for (std::size_t i = 0; i < written.size(); ++i) {
                    test[first[r] + i] = arena.nonzero[i] | written[i];
                }
            }
            break;
        }
    }
    return "used";
}

void coop::state::SnapshotRoomSeen(std::size_t set) {
    for (std::size_t was = g_largest.load(); set > was && !g_largest.compare_exchange_weak(was, set);) {
    }
}

std::vector<unsigned char> coop::state::SnapshotPrepRoom(SnapshotPrep &prep) {
    return SnapshotPrepDone(prep) ? std::move(prep.room) : std::vector<unsigned char>();
}

void coop::state::HoldMapGuardForTest(int ms, std::atomic<bool> &reads) {
    const std::shared_lock<std::shared_mutex> hold = Hold();
    reads.store(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

void CoopSeamArenaAway(int away) {
    if (away != 0) {
        if (!g_map_guard.try_lock()) { // (a preparation reads: the game's thread waits for the 1 MB in hand)
            const coop::stands::Doing waiting("waiting for the map guard");
            const auto                from = std::chrono::steady_clock::now();
            g_map_guard.lock();
            const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count();
            if (ms > kGuardSaysMs && !coop::SwitchOn(coop::TestSwitch::kStandsUnsaid)) {
                coop::LogLine("state: an arena's pages waited %lld ms for a preparation's read", ms);
            }
        }
    } else {
        g_map_guard.unlock();
    }
}
