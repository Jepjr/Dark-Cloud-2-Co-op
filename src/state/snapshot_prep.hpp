// snapshot_prep.hpp: a take of the state made ready beside the game (s8-desync-repair; DC1's snapshot_state.cpp TakePrep, jointake
// and coop-prepguard). Jep, 2026-12-15. On two threads of its own each arena's pages are read, its write watch started, then its
// pages tested, and the take's room made; the take then tests an arena's page only when it was not zero there or was written
// since, so its bytes are the same as testing every page, and the giver's frame is held 6 to 7 ms, not 19 to 28.
// Each 1 MB of reads holds the arenas' map guard shared; Kazarov's arena.cpp holds it alone (CoopSeamArenaAway, recipe K1593) while
// a block's pages are away (DC1: a read in that moment was a crash, c0000005).
#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <vector>

#include "coop/state/snapshot.hpp"

namespace coop::state {

struct SnapshotPrep;

// Starts one over the set's arenas (the game thread's: it reads their list). Who takes holds it; let go early, it ends by itself.
std::shared_ptr<SnapshotPrep> SnapshotTakePrepare(const std::vector<Region> &regions);
// The taker's, for a put (DC1's SnapshotApplyPrepare, coop-firsttick): a page zero there and not written since is left as it is where the set has
// none. No room of a take's.
std::shared_ptr<SnapshotPrep> SnapshotPutPrepare(const std::vector<Region> &regions);
bool                          SnapshotPrepDone(const SnapshotPrep &prep);
// The whole of one on the calling thread and its helper (the race test's, testhooks snapshot_race.cpp).
void SnapshotPrepareNow(const std::vector<Region> &regions);
// A read that takes ms, on the calling thread; `reads` once it has the guard (testhooks log_row.cpp DC2_LOG_ROW=stand).
void HoldMapGuardForTest(int ms, std::atomic<bool> &reads);

// At the take: test[first[r] + i] = 0 for each page i of region r known to be zero. Nothing is known of a global, of an arena carved
// or mapped larger since, nor of any when another preparation started the watches since this one. Says which, for the take's log.
const char *SnapshotPrepKnown(const SnapshotPrep &prep, const std::vector<Region> &regions, const std::vector<std::size_t> &first, std::vector<unsigned char> &test);
// A take's set size: the next rooms are no smaller than the largest and 1 MB (DC1's g_room).
void SnapshotRoomSeen(std::size_t set);
// Its room, its pages touched already.
std::vector<unsigned char> SnapshotPrepRoom(SnapshotPrep &prep);

} // namespace coop::state
