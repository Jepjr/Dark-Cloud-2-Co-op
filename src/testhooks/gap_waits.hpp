// gap_waits.hpp: where the game's thread stood in a frame, for a frame gap's line (link_setup.ipp LoadLines, DC2_ROW_GAP_SAY).
// Jep, 2026-12-17. Test hook only.
#pragma once

#include <string>

namespace coop::testhooks {

// In microseconds, summed from the row's start.
struct Stood {
    long long pace = 0; // from the row's look at a frame's end to the end of the frame clock's wait. NOT a sleep alone: the frame's picture is
                        // drawn in it, and a headless copy, which has no render thread, draws its pictures between ticks in it too (present.cpp BetweenTicks)
    long long move = 0; // co-op's own move of that clock (view PaceMove)
};

// From here on the frames are timed; nothing runs before the first call, and only a row with DC2_ROW_GAP_SAY makes it. The renderer's own
// timings are on from then (gfx::FrameTimings; its zones say nothing in our build, which has Tracy), and a thread beside this one wakes each
// millisecond, so a stop of the whole copy shows as its own.
void  StoodStart();
Stood StoodNow();

// The stretch from `was` to `now`, gap_ms long, link_ms of it the lockstep's wait: " pace_ms= move_ms= link_ms= rest_ms=" (rest: the step
// before the row's look), " ticks=<the clock's, 2 a frame> late_ms=<how far past the tick it waited for the wait ended>", then the renderer's
// since the last look: " draws=<the renderer's count of pictures between ticks: 0 in every run so far, they count under frames=> draw_ms=<their time on this thread, the fences' in it> draw_max_ms= fence_ms=<waits for
// the card> fence_max_ms= card_ms=<the longest picture's time on the card, as far as known by now> oneshot=<waits for a job of its own>
// frames=<submissions: the frame's own picture and, headless, those between ticks> frames_ms=", and " beside_ms=<the longest the other thread was held: about 2,
// or the whole copy stood> switches= why=<each reason Windows took the thread off its core, in no order and without times>". Once a second
// the renderer's log takes its figures first: the renderer's figures of a line with frames=0 are too low.
std::string StoodLine(const Stood &was, const Stood &now, long long gap_ms, long long link_ms);

// What the frame's line needs since the last call: once each frame, after StoodNow.
void StoodFrame();

} // namespace coop::testhooks
