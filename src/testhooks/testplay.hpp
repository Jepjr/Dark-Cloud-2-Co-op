#pragma once

struct INIT_LOOP_ARG;

// Plays a copy of the game for debug\test\tests\test_together.py (from the restarted project's src\testplay, 12-27): hosts or joins
// as the lobby does, presses buttons, and writes down every frame. Does nothing unless DC2_PLAY<copy> is set. Jep.
namespace coop::testplay {
bool Start(int *loop_no, INIT_LOOP_ARG *arg); // true: this copy joined, and loop_no and arg are its host's game
void AreaStart(int loop_no);
void FrameEnd(int frame);
} // namespace coop::testplay
