// records.hpp: the registry of co-op's records and the steps made from it (design-principles B1: one struct per lifetime,
// set to {} at its start; B3: the leave). Jep, 2026-12-08. Every static of co-op's that holds something of a player (a row of
// a [kMaxPlayers] table, a PER_ACTOR block, a block that names a PlayerNo) has one line here: its name, its lifetime and the
// function that sets one player's part of it to {} (and, where the player holds something in the world through it, the function
// that lets that go). statelint refuses such a static with no line, so a new per-player record
// (a fishing line, a parked event, a Spheda shot) cannot be left out of the leave (DC1 DCO-885: PlayerForget's hand list).
// And every static of a place's or a session's lifetime that names no player (a place's words, the session's options) has one
// line too, a WholeRecord: one left out outlives its session (DC1 DCO-798; DCO2-NEW-coop-s7-second-session-crash). Every line
// has its reset: statelint refuses a nullptr (the own menu's said its place's end ends it, and one way out of a town did not).
// The steps: StartLifetime sets every player's part of every record of that lifetime to {} (a tick's, a place's, a session's
// start: a session's start, and its end on the way to the title, runs every line); LeaveStep sets one player's part of every
// record to {}, in the registry's order, on the tick of the Roster's leave command (roster.hpp), except a line that says why it is kept.
// The registry is the build's: players' own lines first (records.cpp's callers hand them in at the copy's start), then each
// module above players by its start function, in one fixed order on every copy (never at first use). Game-free.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

enum class Lifetime : unsigned char { kTick, kFloor, kSession }; // statelint's tick, floor, session

struct PlayerRecord {
    const char *name;      // the static (statelint matches it; "g_rows.field" names one part of a static with two fates)
    Lifetime    lifetime;  // the mark's
    void      (*reset)(PlayerNo player); // the player's part to {}
    const char *kept = nullptr;          // why the leave leaves it (else nullptr: the leave resets it)
    void      (*leave)(PlayerNo player) = nullptr; // what the leaving player held in the world through it, let go as its own
                                                   // quit lets it go (the leave runs it before the line's reset)
    void      (*enter)(PlayerNo player) = nullptr; // what a player coming in from outside the session starts with, if anything
    void      (*put)(PlayerNo player) = nullptr;   // what it says of a world that is over once another copy's state is put in (StatePutStep)
};

// A record that is no one player's: whole to {} at its lifetime's start; a leave leaves it.
struct WholeRecord {
    const char *name;      // the static (statelint matches it)
    Lifetime    lifetime;  // the mark's
    void      (*reset)();
    void      (*put)() = nullptr; // as a PlayerRecord's
};

// Adds a module's lines after those already there (once per name: a second call for a name does nothing).
void AddPlayerRecords(const PlayerRecord *lines, int count);
void AddWholeRecords(const WholeRecord *lines, int count);
int  PlayerRecordCount();

// A lifetime's start: every player's part of every record of that lifetime (kSession: of every record) to {}, then the whole ones.
void StartLifetime(Lifetime lifetime);
// The leave: the player's part of every record not kept, in the registry's order. The Roster's leave command calls it (and
// nothing else does: one leave; not of a player who is only elsewhere, till that is over: roster.hpp Leave::elsewhere).
void LeaveStep(PlayerNo player);
// A player comes in from outside the session: each record's enter, in order.
void EnterStep(PlayerNo player);
// Another copy's state was put in here (a return, link link_state.ipp): each record's put. A copy's own memory (LOCAL) of what it said or
// did is of the world it left: kept, it holds for said what the world it is in now never heard (DC1 coop_mestext.cpp ApplyAfter).
void StatePutStep();

} // namespace coop
