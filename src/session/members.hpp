// members.hpp: one group's member table, the lockstep's (design-principles A1, B3, B4, B5, G1). Jep, 2026-12-09.
// A group is the players in one place sharing one step (G1); a player alone is a group of one, and every group begins as one
// player's. The table says, for each tick, who is in the group's step, who leads it (B4: who decides a meeting, handed over
// only between ticks) and from which tick each player's own input counts. It changes only by Apply: a tick's commands
// (command.hpp), taken in the one order (TickCommands), change it from the tick after. Every copy of the group applies the
// same commands on the same tick, so every copy's table is the same at every tick.
// The rules, one for every player:
//   - a command is judged by the table in force at its tick: a sender not in the group, or whose own input does not count
//     at the tick yet (an arriver still replaying), is refused; kIn, kLead, kSetting (a session setting's change) and kWorld (another group's world's words) are the leader's; kOut is the leader's for any player, or a player's own for itself when it left, ended, gave up or parted;
//   - a gone player's out (dropped, or left, ended or gave up with its frames missing) is taken from any player in and counting: which copy
//     decides is the silence rule's (lockstep.hpp: the lowest player in whose copy is heard, C6), which the table cannot see.
//     Loosened from "the leader's" on purpose (s7-leave): the copy that hears a silent leader's copy is not the leader;
//     a catch-up's out (B6) stays the leader's;
//   - a player's own ask of the world (kRefresh, kLoadout, kActive, kSkip, kAct, kFishing, kEyeEnd) changes nothing here: taken when its sender is in and counting,
//     handed down in the one order with the rest (the step runs it in the sender's pass);
//   - what it changes is judged by the table as the tick's commands before it (in the one order) left it: a player in is
//     not taken in again, one not in is not taken out, the lead goes only to a player in;
//   - a leader out hands the lead to the lowest player left (DC1 v0.4 kCmdLeadOut); a player coming in does not take it
//     (B4: the copy already there decides), unless no one else is in.
// Each command's outcome comes back from Apply in the one order (Applied): the caller hands the change down (the Roster's
// take-in and leave, players\roster.hpp) and to a row's log line (testhooks). Nothing here is a test's.
// DC1's netplay_members.cpp taken and changed (reuse.md): an object, not globals; one table a tick holding its players,
// leader and each player's first own tick (DC1: the copy set, its source and live_from apart); no change due ahead (each
// holds from the tick after its command); a tick older than the tables kept is "not known", never the table now (DC1's
// CopiesWere answered the set now). Game-free: built alone by debug\build\selftest\session-selftest.cpp.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/session/command.hpp"
#include "coop/wire/datagram.hpp"

namespace coop::session {

// The table in force from a tick.
struct Group {
    wire::PlayerSet         in;                          // the players in the group's step
    std::optional<PlayerNo> leader;                      // nothing only while no one is in
    Tick                    pads_from[kMaxPlayers] = {}; // a player in: the first tick its own input counts; 0 for one not in
    friend bool operator==(const Group &, const Group &) = default;
};

// The commands heard for one tick: each sender's whole list, as its frame carried it. InOrder gives them in the one order,
// by sender number from player 1, each sender's in its own order: never as heard (copies hear them in different orders).
class TickCommands {
public:
    explicit TickCommands(Tick tick) : tick_(tick) {}
    Tick tick() const {
        return tick_;
    }
    // A sender's commands for the tick. The same list again (its frame sent twice) is taken as heard already; another list
    // is refused and said: a sender says one thing for a tick.
    bool Heard(PlayerNo sender, std::span<const Command> commands);
    struct Entry {
        PlayerNo sender;
        Command  command;
    };
    std::vector<Entry> InOrder() const;

private:
    Tick                 tick_;
    std::vector<Command> lists_[kMaxPlayers];
    bool                 heard_[kMaxPlayers] = {};
    int                  rank_[kMaxPlayers] = {}; // the order each sender was heard in (read only by the twin, commands-as-heard)
    int                  heard_count_ = 0;
};

enum class Refusal : std::uint8_t {
    kNone,        // taken
    kSenderOut,      // the sender is not in the group at the tick
    kSenderArriving, // the sender's own input does not count at the tick yet: no copy waits for its frame, so one copy may
                     // hear a command in it and another not
    kNotLeader,   // the leader's command, from a player who does not lead at the tick
    kAlreadyIn,   // kIn of a player in
    kNotIn,       // kOut of a player not in (but the leader's word that one in another place left or is gone, or came into the session there), or the lead to one
    kPadsTooSoon, // kIn whose player's own input would count at or before the command's tick
    kFields,      // its bytes do not read as its kind (only under the wire twin, wire-unchecked)
};
const char *RefusalName(Refusal refusal);

struct Outcome {
    PlayerNo sender;
    Command  command;
    Refusal  refusal;
    friend bool operator==(const Outcome &, const Outcome &) = default;
};

// What one tick's commands did, each in the one order, and the tick the table changed from (the tick after) if it changed.
struct Applied {
    Tick                 from;
    bool                 changed;
    std::vector<Outcome> outcomes;
    friend bool operator==(const Applied &, const Applied &) = default;
};

class Members {
public:
    // A group's start at tick 0, the lockstep's first: one player in, leading, its own input counting from `pads_from` (the input
    // delay: no input is sent for the ticks before). The table is in force from tick 0, so every tick a lockstep takes has one
    // (an anchor at an area's first frame, the link opened there, gives an arriver the table of that frame: s8-join).
    Members(PlayerNo first, Tick pads_from);
    // A group of these players from `from` (a copy cut off from its group: its own players alone, G1), the lowest leading.
    Members(wire::PlayerSet in, Tick from);
    // The group's table as another copy has it in force at `from` (an arriver's, from the leader's offer: B3), applied from there.
    Members(const Group &group, Tick from);

    const Group &Now() const {
        return now_;
    }
    Tick Since() const { // the tick Now() holds from
        return since_;
    }
    // The table in force at a tick: nothing before the group's start, or before the oldest table kept (kKept changes back).
    std::optional<Group> At(Tick tick) const;

    // A tick's commands, the table changed from the tick after. Nothing (said; the table as it was) when the tick is not
    // after the last tick applied: each tick is applied once, in order.
    std::optional<Applied> Apply(const TickCommands &heard);

    static constexpr int kKept = 16;
    friend bool operator==(const Members &, const Members &) = default;

private:
    struct Was {
        Tick  since;
        Group group;
        friend bool operator==(const Was &, const Was &) = default;
    };
    Group            now_;
    Tick             since_;
    Tick             applied_; // the last tick applied (the one before the start, at first)
    std::vector<Was> past_;    // the tables before now_, oldest first, at most kKept
};

} // namespace coop::session
