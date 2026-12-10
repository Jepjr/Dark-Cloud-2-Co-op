// world_hold.hpp: the world's hold and the pause's world acts at its frames (plan.md K6 and b1, as DC1: "the world only pauses
// when everyone is paused"; DCO2-NEW-coop-s7-world-hold). Jep, 2026-12-10.
// Linked, every copy decides the world's hold from the same frame's input (players HoldFrame: every member of the place held by
// its own menu, pause or question, as each member's input carries it) and hands it here once a frame the link takes, between two frames,
// so it begins and ends at one frame on every copy. Held, the world's step is left out of the frame (view's loops) while frames
// go on; a hold with a member in its pause holds what the game's pause holds of the world: the save's play-time count off
// (PauseFrame's PlayTimeCount(0), back as it was at the end: PauseEnd) and the world's sound sequences and voice stream paused
// (PauseFrame's sndPortSqPause, sndStreamPause; PauseEnd's replays). A hold of menus alone holds the step only, as the game's own
// menu (its count goes on, its music plays). A player's own pause holds none of it on its copy (view's CoopSeamPauseClock and
// CoopSeamPauseSound). Unlinked nothing here runs: a member's pause and menu hold the world as the game's own do.
#pragma once

#include "coop/state/checksum.hpp"

namespace coop::state {

// The frame's hold, as players decided it from the frame's input: its acts at the frame it begins, changes or ends.
void HoldWorld(bool held, bool paused);
// Whether the frame the step runs next is held (false unlinked).
bool WorldHeld();
// Whether the pause stopped that channel's stream (its bit of the hold: it plays on at the pause's end).
bool StreamHeld(int channel);
// The link's open and close: a hold's acts undone (the count and the sound as before it), its record {}.
void HoldReset();
// The hold came with another copy's state (state_carry.hpp): this copy's sound stands as it says.
void HoldTaken();
// The checksum's part "hold" (world_parts.cpp).
void HoldPart(Fields &fields);

} // namespace coop::state
