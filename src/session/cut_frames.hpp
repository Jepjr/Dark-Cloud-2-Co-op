// cut_frames.hpp: a copy cut off from its group: where, and what that group said of it since (lockstep_cut.ipp); and a lockstep's counts. Values only.
// Jep, 2026-12-23 (out of lockstep.hpp). Two facts, never one flag (s14-three-ends): that this copy is a group of its own players alone (`off`), and whom it
// was cut from (the rest). Meeting a third player ended both, and the old group's word that it was named gone there was never heard.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"
#include "coop/session/command.hpp"
#include "coop/wire/datagram.hpp"

namespace coop::session {

// Where a cut copy's own play began (s9-drop-kept): its first frame in a group of its own, and the first frame of its own players' its
// old group lacks, as a range: that group says what it holds a trip late, and may have had all this copy gave it. What this copy's
// players did in the range is perhaps in both worlds, perhaps in this one alone. One frame once that group's leader's hold or gone
// word is heard, as the link is there again (HeardLacks).
struct CutFrames {
    bool off = false; // it is cut off now
    Tick own = 0, apart = 0; // (`apart`: its world is its own from here, before `own` where it took frames past its hold: OwnWorld)
    Tick lacks_from = 0;
    Tick lacks_to = 0;
    std::optional<PlayerNo> leader; // who led that group
    wire::PlayerSet         session, in; // the players of the session before the cut; ... of the group it was cut from
    bool heard = false, lost = false, dropped = false, restarted = false; // a word of it came; its leader and all of it gone from here (CutLost); it named this copy's gone; its copy restarted. How it went, and none of it says who takes in whom (who_serves.hpp)
    bool stale = false; // its world was judged wrong: put out to catch up, or outvoted as it led
    bool past_gone = false; // it was out past the gone rule, by its own count or that group's word: kept though it parts in place after all (link link_town.ipp)
    Tick counts = -1; // the frame this copy's own input counted from in that group (GoneWord::counts)
    wire::PlayerSet gone; // the players whose copies were heard by nothing for kHoldMost of this copy's frames (CutLost; `lost`: all of them, and no word of that group ever came)
    // It is in a group with others since (it took one in, or came to one): `off` is over, and what stands here is the record alone of the group it was cut from,
    // who of that is still outside in `in` (Lockstep::CutFrom, CutOver).
    bool company = false;
    struct Heard { long long count = -1; Tick at = 0; bool anew = false; } from[kMaxPlayers]; // ... each one's copy: what came of it so far, this copy's frame then; a friend new in the seat since the cut
};

struct LockstepCounts {
    long long frames = 0;      // frames taken
    long long waits = 0;       // of those, frames whose inputs were not all here when asked
    long long wait_ms_max = 0; // the longest wait
    long long wait_ms = 0;     // every wait summed (a test row's stand per frame: src\testhooks\link_row.cpp)
    long long sent = 0;        // frame messages sent
    long long sent_bytes = 0, apart = 0, apart_bytes = 0; // ... their bytes; of those, to copies too far behind for the message to all (Send)
    long long resent = 0;      // of those, sent again while waiting
    long long heard = 0;       // frame messages read whole
    long long refused = 0;     // messages refused (the checked reader's, or a rule of the lockstep's)
    long long checked = 0;     // frames whose total another copy told and this copy compared: equal
    long long differ = 0;      // ... differing
    long long asks = 0;        // "say your parts" asked
    long long says = 0;        // frames of parts said to an asker
    long long rests = 0;       // rest words of this group taken (another copy in a load, s7-loads)
    long long leaves = 0;      // Leave words read whole (s7-leave)
    long long gones = 0;       // gone words read whole
    long long probes = 0;      // probes sent to a silent member's link
    long long silence_holds = 0;    // members held for their silence (the leader's copy)
    long long silence_answers = 0;  // ... answered by their copy (it plays the hold)
    long long silence_releases = 0; // ... released again
    long long silence_words = 0;    // silence words read whole
    long long silence_said_ms = 0;  // the silence time its leader last said it would hold this copy by (0: none said)
    long long held_here = 0;        // holds of this copy's own players it played (their held frames at rest)
    long long delay_changes = 0;    // the input delay's changes (delay.hpp)
    long long presses = 0;          // own presses taken (a button down that was not on the frame before) ...
    long long press_ms_max = 0;     // ... the longest from its read to its frame's take
    long long press_ms = 0;         // ... all of them summed
};

} // namespace coop::session
