// stack_samples.hpp: where the game's thread is in a long step, looked at once a millisecond from beside (DC2_ROW_STACKS=1, with
// DC2_ROW_GAP_SAY; debug\test\stacks_read.py names the places). For a PC with no profiler: a Steam Deck. Jep, 2026-12-31. Test hook only.
#pragma once

#include <string>
#include <vector>

namespace coop::testhooks {

// On the game's thread: the step begins (what was taken before goes), and ends. Without DC2_ROW_STACKS=1 nothing is done.
void StacksStepBegins();
void StacksStepEnds();

// From the thread beside, each millisecond: the game's thread is held, its calls are noted, and it goes on. Only in a step past its first 10 ms.
void StacksLook();

// The ended step's looks: " <address in the exe, hex> <its caller's> ..." each, the innermost first; no more than 200.
std::vector<std::string> StacksTaken();

} // namespace coop::testhooks
