// step_time.hpp: the step's time in linked play is the world's frames (plan.md stage 7 task 7; M1b; stage5-review Root 6).
// Jep, 2026-12-09. What the step reads of time comes from the ticks of the frames it stepped, the same on every copy; the wall
// clock and the sound device only pace and play what those ticks made (output).
// The game runs work once a tick: the platform clock's tick callback (the VSync routine: the saved play time, which the floor's
// timer, a script's stopwatch and the save read) and the mixer's render (it advances the voice streams whose state and level a
// script's wait, a message window and the robot read). Unlinked, a tick is the platform clock's, which a windowed copy takes from
// the wall (a slow frame is caught up with several ticks at once), and the mixer renders on the sound device's thread in real
// time (or, with sound off, a stream moves one tick a sound step: EzBgmStep); every copy also pumps ticks outside the world's
// frames (a menu's own loops, the options' syncs, a load). Linked, each frame the world stepped runs its own ticks here and
// nothing else does: the platform's tick callback is set to none and run here, the mixer renders here on the game thread (its
// sound handed to this copy's device: view's SoundOut, output only), the stream fallback is off (CoopSeamStepAudio), and the
// movie's clock counts these ticks (CoopSeamMovieStart, CoopSeamMovieClock). An event movie plays in its own frame loop inside a
// frame the step runs, on every copy: each of its frames runs the world's ticks too (CoopSeamMovieFrame, link.cpp), and it ends
// when its clock says, so after as many frames on every copy. A copy's own frames (a menu's pace, its open's grab, a sync wait)
// run none: the world's frames carry the time. A load runs no world frame: linked, nothing sounds while a copy loads (s7-loads
// gives loads their frames).
// Twin: DC2_MUTATE=av-platform-clock (link.cpp: from the row's ticks the platform's clock and this copy's audio drive them again).
#pragma once

namespace coop::state {

// The link's open, after view's SoundOutStart took the mixer from the platform: the platform clock's tick callback is the step's.
void StepTimeStart();

// A frame the step ran (link: after its sums), or an event movie's frame inside one: `ticks` ticks (the world's ticks a frame,
// the link's part "rate"), each the tick callback and one tick of the mixer, its sound handed to `out` (none: not played).
void StepTimeFrame(int ticks, void (*out)(const float *samples, int frames));

// A test's stand-in for a long movie (testhooks DC2_ROW_ENDING): linked, an event movie's clock runs `times` as fast, on every copy alike,
// so a row sees its start, its end and what follows and never sits through it. 1: as it is.
void MovieSpeedForTest(int times);

// The link's close (or the twin): the tick callback back to the platform clock.
void StepTimeEnd();

} // namespace coop::state
