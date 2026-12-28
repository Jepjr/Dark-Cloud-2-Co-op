// reader.hpp: the split screen's reader of the ring (ring.hpp): each display period it takes every view's newest picture, and
// it sees a view's copy gone. Jep, 2026-12-20. DC1's window owner's read (coop_split_owner.ipp: BeginRead/EndRead each frame,
// a view gone by its process handle and exit code, "seen N ms after it exited"). The window steps it and draws what it takes
// (present\split_window.cpp); a row's copy runs it on a thread (testhooks\split_row.cpp) and says M6's numbers (plan.md stage 4).
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "coop/split/ring.hpp"

namespace coop::split {

struct ReaderOptions {
    std::int64_t period_ns = 1'000'000'000 / 144; // the display's: M6 asks 144 Hz
    bool         verify = false;                   // each picture's hash against the one its copy wrote (DC2_SPLIT_VERIFY)
    // The twin of the gone check (switch split-heartbeat-only): a view gone only when silent for silent_ns, its process never
    // asked, as a reader with no handle would know it.
    bool         heartbeat_only = false;
    std::int64_t silent_ns = 250'000'000;
    // The window's (present\split_window.cpp), which steps the reader itself, a frame at a time: each picture taken, handed over once every
    // view is asked for its next, its pixels the taker's until it returns; and a view's copy seen gone.
    std::function<void(int view, const FrameTag &tag, const std::uint8_t *pixels)> take;
    std::function<void(int view)>                                                  gone;
    std::function<bool(int view)> asked; // whether a view is asked for its next picture; empty: every one (a view the window does not show is not)
    bool totals = true; // false: the second's lines alone, nothing kept for a run's end (a window is open for hours)
};

// A line to say (no \n): the caller's sink (a row's log, the game's log).
using ReaderSay = std::function<void(const std::string &line)>;

// Its own thread from Start to Stop. Each period it takes every view's newest, then asks every live view for its next (DC1's owner
// paced by a clock, DCO-578: asked after the reads, an answer has the whole period to come), then checks and counts what it took. Lines: each second per view with a
// copy, "split: second view=<v> pid=<p> new=<n> lost=<n> repeats=<n> unequal=<n> age_max_us=<n> age_p50_us=<n> over_tick=<n> private_mb=<n> working_mb=<n> wake_late_max_us=<n>"; once a view's copy
// is gone, "split: view <v> gone pid=<p> by=<handle|heartbeat> after_end_ms=<since it said it ends, -1 unsaid>
// after_exit_ms=<since its exit time, -1 unknown>"; at Stop, per view "split: total view=<v> taken=<n> lost=<n> repeats=<n>
// unequal=<n> verified=<n> age_p50_us=<n> age_p99_us=<n> age_max_us=<n> over_tick=<n> private_mb_max=<n> working_mb_max=<n>
// card_mb_max=<n>", "split: stages view=<v> queue=<mean>/<p99> line= card= out= held= copy= ring= (us; split\ring.hpp's stamps, their sum
// the age) pickup= draw= (before the age begins) depth_mean=<n.nn> alone=<n> alone_card_p99_us=<n> (the pictures that were the only copy on the
// card) empty_piped=<n> empty_undrawn=<n> (the empty looks: a newer picture shown already but not in the ring, or none shown)"
// and "split: reader periods=<n> period_us=<n> wake_late_max_us=<n> woke_late=<n> (over 2 ms) ring_mb=<n>".
// At Stop too, "split: asks view=<v> look_to_request=<mean>/<p99> read= hash= (us: the period's look to its request sent, the take alone,
// the hash alone) answers=<n> late=<n> late_hash_first=<n>": the answers not in the ring a period after the look they were asked at, held or
// not, and how many had been so had the request waited for that period's hashes. Each of those, and each an empty look waited for,
// "split: late view=<v> seq=<n> waited=<0|1> late=<0|1> hash_first=<0|1> asked_to_published=<us> <each stage>=<us>".
// lost: a seq never taken (made by its copy, not seen here);
// repeats: a period with no new picture of a live view (an empty look); over_tick: older than its copy's tick when taken.
struct ReaderRun; // (reader.cpp's: its thread's own state)
class Reader {
public:
    Reader(Ring &ring, ReaderOptions options, ReaderSay say);
    ~Reader();
    void Start();
    void Stop(); // (its last lines said before it returns)
    // In place of its thread: one period now, on the caller's.
    void Step();

private:
    std::unique_ptr<ReaderRun> state_;
};

} // namespace coop::split
