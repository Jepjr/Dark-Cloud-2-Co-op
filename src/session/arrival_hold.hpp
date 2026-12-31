// arrival_hold.hpp: whether an arriver's screen stays black a moment longer, till the world of the friends who stand there is in here. Jep, 2026-12-30.
// It played on in its own world meanwhile, 0.7 s after a door on one PC, and then the friends' went in: what its player had walked was gone, for the body
// stands at the door again. DC1 holds the place black from its first frame till both copies run together (netplay_api.ipp ArrivalHoldNow, coop_worlds.cpp
// CoopWorldsArrivedWhereStayer). The arriver alone waits. Game-free: the selftest's (session-selftest-who.ipp).
#pragma once

namespace coop::session {

class ArrivalHold {
public:
    // A world no offer comes of shows the place, and its player walks there: after 8 s, on a floor 20 (netplay_api.ipp:1283, 1242). Once the offer's head is
    // here no clock runs (1279): it ends as the world is in, or with the ask: its giver gone, or silent for the link's silence time (who_serves.hpp AskEnds).
    static constexpr long long kMostMs = 8000;
    static constexpr long long kFloorMostMs = 20000;
    static constexpr int       kFirstFrames = 2; // the first frames it stands there alone begin it: who walks there already is never held

    struct Now {
        bool stands = false;  // this copy's group stands in a place: a floor's opening is over
        bool asks = false;    // friends stand here before this copy, heard, and it asks them (who_serves.hpp): false as they leave, or the link is lost
        bool busy = false;    // ... and their copy says it can take nobody in now (who_serves.hpp StandingWord::busy; DC1 coop_worlds.cpp:17292 peer_busy, peer_builds)
        bool floor = false;   // the place is a floor
        bool offered = false; // their offer's head is here: their world is on its way
        bool refused = false; // no state of theirs fits here as it stands: a load or a wait to come
        bool scene = false;   // a scene of this copy's own runs: it is what the player is to see
        bool takes = false;   // its player's own presses count
        bool waits = false;   // its own start of a scene is held back for who starts it (scene_goers.hpp, whose clock it is)
        bool skipped = false; // its opening is being ended by the skip button: the game fades it out
    };
    void Loaded(long long now) { // a place's load is over
        since_ms_ = now;
        frames_ = 0;
        on_ = in_ = seen_ = skipped_ = false;
    }
    void WorldIn() { // the friends' world went in
        in_ = true;
    }
    // Each frame, before its own input is given: whether its player is at rest for it, the screen black (black()).
    bool Step(long long now, const Now &at) {
        if (!at.stands && !on_ && frames_ < kFirstFrames && since_ms_ >= 0) { // (its opening runs: asked once that is over, and the wait counts from there)
            since_ms_ = now;
            skipped_ = skipped_ || at.skipped;
            seen_ = !skipped_;
        } else if (frames_ < kFirstFrames && since_ms_ >= 0) {
            ++frames_;
            on_ = on_ || at.asks;
        }
        const long long held = now - since_ms_;
        if (in_ ? at.takes : !at.asks || at.scene || (!at.waits && at.refused) || (!at.waits && !at.offered && (at.busy || held >= (at.floor ? kFloorMostMs : kMostMs)))) {
            on_ = false;
        }
        return on_;
    }
    bool on() const { // its player is at rest
        return on_;
    }
    // Its player walks the place, or did till now: where it stands is said with its ask, and it keeps standing there (core stood_at.hpp).
    bool Walks() const {
        return !on_ && frames_ >= kFirstFrames;
    }
    bool black() const { // ... and its screen black: not where the place was seen already, in a floor's opening (skipped: faded out)
        return on_ && !seen_;
    }
    long long since_ms() const {
        return since_ms_;
    }

private:
    long long since_ms_ = -1;
    int       frames_ = kFirstFrames;
    bool      on_ = false, in_ = false, seen_ = false, skipped_ = false;
};

} // namespace coop::session
