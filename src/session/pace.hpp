// pace.hpp: where this copy's frames start against its group's inputs (s7-pacing; plan.md K10; DC1 coop-rephase and
// coop-netphase, coop_perf.cpp RephaseDue, ported). Jep, 2026-12-13.
// The port's frame scheduler (Kazarov platform/clock, port present.cpp PresentWaitFrame -> timing::WaitTicks) holds each frame
// to a fixed grid of clock ticks from its anchor: a frame ends at its start's tick + 2 (the world's frame, 30 a second); one that
// runs past it ends at once, the count jumping, and the grid stays; nothing runs frames fast. A lockstep wait shorter than the
// frame's room moves nothing, so the phase between two copies' frames is the one their start (or the last frame run over) left,
// moved only by the PCs' clocks' drift. A copy whose frames start before the group's inputs for them come (the copy that opened
// first: released by the other's first input, it starts each frame about one frame early) waits on the link every frame, and
// every late input is a late frame of its own; the other copy has the delay's whole slack twice and never waits.
// ClockPhase is the rule that says this copy's frames start before its inputs come, from the waits alone (the lockstep's, each
// frame): on most of the last kPhaseFrames frames, or on a few that sum to most of a frame. Then the copy's frame clock moves to
// where the inputs came (view PaceMove, the link's caller): only the copy that waits moves, and only later, so a group settles
// inside the delay's slack with nobody waiting. One wait alone moves nothing (DC1 net-phase's first run: a move on each of the
// other copy's hitches moved the pair later for good, 21 times in 10 s). Game-free: the session-selftest's case `phase`.
#pragma once

#include <algorithm>

namespace coop::session {

inline constexpr int       kPhaseFrames = 30;    // of the last this many frames the lockstep took (a second),
inline constexpr int       kPhaseWaits = 20;     // this many waited on the link: the copy's frames start before their inputs
inline constexpr int       kPhaseSomeWaits = 8;  // or this many waited, kPhaseSumMs together: a phase off by under a frame
inline constexpr long long kPhaseSumMs = 30;
// How far past its inputs' arrival the clock moves (view PaceMove): the frame that waited holds this much more, once, so the
// next inputs come this much before they are needed (DC1's half a tick; moved only to the inputs, DC1's pair sat on the
// slack's edge and waited 1-2.4 ms on half its ticks). Its picture then comes 33.3 ms and this after the last: 41.3 ms, under
// the 50 ms bar of a frame gap (perf-bars); a margin past 16 ms would pass it.
inline constexpr long long kPhaseMarginMs = 8;

// (Header-only: the rule is a few lines, and a unit of its own would grow every piece that reaches the session.)
class ClockPhase {
public:
    // A frame the lockstep took after waiting `waited_ms` on the link for its inputs (0: they were here when asked; a wait is
    // 1 ms at least): whether this copy's frames start before its inputs come, by the rule above. True starts the count again.
    bool Due(long long waited_ms) {
        waited_[next_] = waited_ms;
        next_ = (next_ + 1) % kPhaseFrames;
        int       count = 0;
        long long sum = 0;
        for (const long long waited : waited_) {
            if (waited > 0) {
                ++count;
                sum += waited;
            }
        }
        if (count < kPhaseWaits && !(count >= kPhaseSomeWaits && sum >= kPhaseSumMs)) {
            return false;
        }
        Reset();
        return true;
    }
    // Frames that say nothing of the phase (a catch-up taken at no clock's pace, a load, an arrival, the clock unbounded): the
    // count starts again.
    void Reset() {
        *this = ClockPhase{};
    }

private:
    long long waited_[kPhaseFrames] = {}; // the last kPhaseFrames frames' waits, a ring
    int       next_ = 0;
};

// How fast a held copy's catch-up goes (s7-slow-catchup), read by its group's leader from that copy's own words: each frame it
// takes it says its next, and the reader thread stamps when the word came. Its last kPaceWords words' span over their frames,
// the words' own lateness added whole (a link brings two words up to kPaceLateMs nearer together than they were sent): a few
// words say a slower copy than it is; never a faster one while its words come within kPaceLateMs of their time (a link later than
// that can, by the lateness over it). Two words kPaceStandMs apart or more: it stood, nothing before counts.
inline constexpr int       kPaceWords = 16;     // half a second of the group's frames
inline constexpr long long kPaceLateMs = 16;    // half a frame
inline constexpr long long kPaceStandMs = 150;  // (the silence rule's least time: kSilenceFloorMs)

class CatchUpPace {
public:
    // That copy's first word of its frame `next`, come at `at_ms`.
    void Heard(long long next, long long at_ms) {
        if (count_ > 0 && (next <= Newest().next || at_ms - Newest().at_ms >= kPaceStandMs)) {
            count_ = 0;
        }
        words_[last_ = (last_ + 1) % kPaceWords] = Word{next, at_ms};
        count_ = count_ < kPaceWords ? count_ + 1 : kPaceWords;
    }
    // The milliseconds one of its frames takes (nothing to say yet, one word or none: -1).
    double FrameMs() const {
        if (count_ < 2) {
            return -1.0;
        }
        const Word &first = words_[(last_ + kPaceWords - (count_ - 1)) % kPaceWords];
        return static_cast<double>(Newest().at_ms - first.at_ms + kPaceLateMs) / static_cast<double>(Newest().next - first.next);
    }
    // Its frame by now, at `frame_ms` a frame, by the word that puts it furthest: one that stood in a link's queue comes late and
    // says it is less far than it is, so the newest alone does not tell (s7-offer-case-steady). None heard: -1.
    double FrameBy(long long now, double frame_ms) const {
        double by = -1.0;
        for (int i = 0; i < count_; ++i) {
            const Word &word = words_[(last_ + kPaceWords - i) % kPaceWords];
            by = std::max(by, static_cast<double>(word.next) + static_cast<double>(now - word.at_ms) / frame_ms);
        }
        return by;
    }
    // When its newest word came.
    long long NewestAt() const {
        return Newest().at_ms;
    }

private:
    struct Word {
        long long next = 0;
        long long at_ms = 0;
    };
    const Word &Newest() const {
        return words_[last_];
    }
    Word words_[kPaceWords]; // a ring
    int  count_ = 0;
    int  last_ = 0;
};

} // namespace coop::session
