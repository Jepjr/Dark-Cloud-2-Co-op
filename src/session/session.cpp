// session.cpp: the phase table (session.hpp). Jep, 2026-12-09.
#include "coop/session/session.hpp"

#include <cstdio>

#include "coop/core/switches.hpp"
#include "coop/core/log_line.hpp"

namespace coop::session {

const char *PhaseName(Phase phase) {
    switch (phase) {
        case Phase::kOff: return "off";
        case Phase::kLinking: return "linking";
        case Phase::kArriving: return "arriving";
        case Phase::kPlaying: return "playing";
        case Phase::kDropped: return "dropped";
        case Phase::kCount: break;
    }
    return "?";
}

// A row a phase: the phases it may go to.
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wswitch" // (no default: a phase added without its row does not build)
bool PhaseMayGo(Phase from, Phase to) {
    using P = Phase;
    switch (from) {
        // a join asked for; or a session opened, this copy's player its first (playing as a group of one)
        case P::kOff: return to == P::kLinking || to == P::kPlaying;
        // the Hello answered and the player taken in; or refused, cancelled, never answered
        case P::kLinking: return to == P::kArriving || to == P::kOff;
        // live; or the link gone on the way (it plays on alone from where its replay stands); or the player left
        case P::kArriving: return to == P::kPlaying || to == P::kDropped || to == P::kOff;
        // into a group it met, or back in step after a desync, by the one way in; the link gone; the player left
        case P::kPlaying: return to == P::kArriving || to == P::kDropped || to == P::kOff;
        // the link back, and in by the one way in; or the player left
        case P::kDropped: return to == P::kArriving || to == P::kOff;
        case P::kCount: break;
    }
    return false;
}
#pragma GCC diagnostic pop

bool Session::To(Phase next, const char *why) {
    // (the twin, session-any-change: every change taken, as loose flags each call site combined its own way: DC1 items 9, 28)
    if (!PhaseMayGo(now_, next) && !SwitchOn(TestSwitch::kSessionAnyChange)) {
        ++refused_;
        coop::LogLine("session: refused %s -> %s (%s)\n", PhaseName(now_), PhaseName(next), why);
        return false;
    }
    coop::LogLine("session: %s -> %s (%s)\n", PhaseName(now_), PhaseName(next), why);
    now_ = next;
    return true;
}

} // namespace coop::session
