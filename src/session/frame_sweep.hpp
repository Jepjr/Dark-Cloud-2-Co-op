#pragma once
// frame_sweep.hpp: which of a copy's missing frames go in the next message to it, when it lacks more than one message takes (s7-group-stands-far-friend).
// Jep, 2026-12-27. A copy in a load says nothing of what it holds, and one far away says it late. Sent the oldest it may lack each time (before), it was
// told the same half second of frames again and again, and had the next only a whole way there and back after it asked: out of a load of 1.5 s at 100 ms
// each way it stood three times, and its group for it. So they go on from the last sent, to the newest, then from the oldest again: nothing needs an answer.
// (DC1 netplay_hold.cpp:1482 HostlessRestBy: every frame past the last sent.) A copy that talks and still lacks the oldest once its answer has had the time
// to come is sent from there again: that message was lost.
#include "coop/session/members.hpp"

namespace coop::session {

class FrameSweep {
public:
    void Heard() { // a frame message of that copy's came: what it says it lacks is new
        heard_ = true;
    }
    // The first frame to send now: `lacks` the oldest it may lack, `last` the newest there is; `back_ms`: how long its answer takes.
    Tick From(Tick lacks, Tick last, long long now, long long back_ms) {
        const bool lost = heard_ && lacks <= lacked_ && now - since_ms_ >= back_ms;
        if (lacks > lacked_ || lost) { // (it goes on well, or is sent the oldest again: its answer's time counts anew)
            since_ms_ = now;
            heard_ = false;
        }
        lacked_ = lacks;
        if (lost || on_ < lacks || on_ > last) {
            on_ = lacks;
        }
        return on_;
    }
    void Sent(Tick next) { // sent up to before `next`
        on_ = next;
    }

private:
    Tick      on_ = -1, lacked_ = -1;
    long long since_ms_ = 0; // when it last had an older frame come, or was sent the oldest again
    bool      heard_ = false;
};

} // namespace coop::session
