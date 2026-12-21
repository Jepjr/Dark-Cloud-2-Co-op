// file_move.hpp: a file moved to another name in one step (kept_file.cpp). A unit of its own because windows.h and the game's headers both name
// a RECT, so no unit holds the two (as state\image.cpp). Jep, 2026-12-23.
#pragma once

#include <filesystem>

namespace coop::kept {

enum class Moved { kYes, kTaken, kNo };
// To a name no file has: never over another (kTaken). Not even where another program makes one between a look and the move.
Moved MoveToFree(const std::filesystem::path &from, const std::filesystem::path &to);
// In the place of what is there, or of nothing.
bool MoveOver(const std::filesystem::path &from, const std::filesystem::path &to);

} // namespace coop::kept
