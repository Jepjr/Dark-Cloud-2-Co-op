// pads.hpp: each player's pad, internal to players (pads.cpp). Jep, 2026-12-08.
#pragma once

#include <cstdint>
#include <optional>

#include "coop/core/player_types.hpp"

namespace coop {

// Every player in the place gets its GamePad__2 and PadCtrl for this tick (its swap copies), made from the game's GamePad__2 as
// the frame left it with the player's PlayerInput in the first port, and the player's own PadCtrl rebuilt over it by the game's
// own CPadControl::Update. Once a read (the SHARED tick row says whether a player's is made); called by each step pass.
void BuildPadImages();

// The player whose input the game's readers outside a pass act on (an event's keys, a list nobody took, the town's doors): the globals'
// holder, but never one who is in this copy's group no more, as on a copy that was cut off (place_lead.hpp Outside). Nobody: no holder.
std::optional<PlayerNo> OutsidePlayer();
// Link's, each frame it takes (FollowApplied): who is in this copy's group, as bits, by the member table; nothing at the session's end. On every
// copy, cut off or not: a copy's own past must not decide what a step reads, as one that was cut may have company that never was.
void SetLinkGroup(std::optional<std::uint32_t> players);
bool InLinkGroup(PlayerNo player); // (unlinked: everybody is)
void ResetLinkGroup(PlayerNo player); // (the record registry's: a player that leaves is of no group)
// After the holder's pass, which leaves its own pad in the globals: that player's again, where it is another.
void PadAfterHolderPass();

// Whether this copy has handed a pad past its first to a player (then each pad is its own player's); else pad 0 reads every
// open pad, and every pad is this copy's one player's (pads.cpp; its rumble and light, pad_out.cpp, follow the same answer).
bool PadsHandedOut();
// The second port is a player's past the first on this PC, whose game is another copy (link, from the lobby's local seats): pad 0 leaves it.
void SetSecondPortKept(bool kept);

// The session's Time Speed (the save's fast_time) into the save's options, the read's first act (pads.cpp): this copy's own change
// of it is the leader's ask only when the session's leader made it in its own menu here (leader_menu_here: that leader, whose menu
// is open on this copy, a copy's own fact the read hands in, as it hands in a seat's pad).
void PutSessionOptions(std::optional<PlayerNo> leader_menu_here);

// A mode co-op ended is over (MainLoop's developer exit): the game's PadCtrl made anew from the pad as it is. A floor ends there by one more
// frame of its loop with Start and Select put in the pad for that frame; the loop puts the pad back, not the PadCtrl made from it, and
// the next place's first frame reads its Start: with no player of ours there to read a pad of its own (an ending's place) the game paused.
void ModeExitPad();

// The record registry's lines for what the pad read keeps of a session (start.cpp): its options, the asks for them, and whether
// the tick read last was read beside an own menu (a session ended with one open left every read at the title that tick's, so no
// tick began there: DCO2-NEW-coop-s7-second-session-crash).
void ResetSessionReads();

} // namespace coop
