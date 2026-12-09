// session.hpp: where this copy stands in a session, one phase with its changes in one table (design-principles B3, G1).
// Jep, 2026-12-09. A phase names what the copy is doing, never which way it came to it (B3: join, rejoin, resync and merge
// are one operation, so one phase):
//   off       no session: the title, or single player
//   linking   a link asked for (an address, a friend), its Hello not answered yet
//   arriving  the one way in: the group's state set at a tick, then the replay to live behind this copy's loading card;
//             a first join, a rejoin, a desync's catch-up (B6) and a meeting (a merge) alike
//   playing   in a group's lockstep at live; a group of one too: a player apart, the session's first before anyone came (G1)
//   dropped   its link gone, the drop asked before it was decided (C6): it plays on as a group of one; the way back is the
//             one way in
// Every change is said, "session: <from> -> <to> (<why>)"; one the table does not allow is refused, said "session: refused
// <from> -> <to> (<why>)", and the phase stays. A change to the phase it is in is refused: each change is an event.
// The phase is this copy's own (LOCAL): the link, the lobby and the loading card read it; the step never does (B3: an
// arrival is an argument, never a mode a tick can ask about; replaylint). An object, not a global: the link holds the one.
// DC1's netplay_session.* taken and changed (reuse.md): its title, hosting, joining, linked, apart, dropped and rejoining
// were three ways in and a role; apart is no phase (G1: a group of one plays), hosting no role (the first player plays).
// Game-free: built alone by debug\build\selftest\session-selftest.cpp.
#pragma once

#include <cstdint>

namespace coop::session {

enum class Phase : std::uint8_t { kOff, kLinking, kArriving, kPlaying, kDropped, kCount };
const char *PhaseName(Phase phase);
// The table: whether a copy in `from` may go to `to`.
bool PhaseMayGo(Phase from, Phase to);

class Session {
public:
    Phase now() const {
        return now_;
    }
    // The change, said; false (said, the phase kept) when the table refuses it.
    bool      To(Phase next, const char *why);
    long long refused() const { // how many changes this session refused (a row's number)
        return refused_;
    }

private:
    Phase     now_ = Phase::kOff;
    long long refused_ = 0;
};

} // namespace coop::session
