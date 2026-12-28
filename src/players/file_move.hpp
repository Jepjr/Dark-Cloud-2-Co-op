// file_move.hpp: a file moved to another name in one step (kept_file.cpp). A unit of its own because windows.h and the game's headers both name
// a RECT, so no unit holds the two (as state\image.cpp). Jep, 2026-12-23.
#pragma once

#include <filesystem>
#include <memory>

namespace coop::kept {

enum class Moved { kYes, kTaken, kNo };
// To a name no file has: never over another (kTaken). Not even where another program makes one between a look and the move.
Moved MoveToFree(const std::filesystem::path &from, const std::filesystem::path &to);
// In the place of what is there, or of nothing. Not written through, as DC1's (slot_stage.cpp Put): the bytes are on the disk already.
bool MoveOver(const std::filesystem::path &from, const std::filesystem::path &to);
// Whether a move over the file, or its removal, would work now (none there: yes).
bool Replaceable(const std::filesystem::path &path);
// A file no other copy of the game can open while this lives (DC1 slot_stage.cpp LockSlot): the system lets it go, and removes it, when its owner
// ends or dies. Null: another has it.
std::shared_ptr<void> LockFile(const std::filesystem::path &path);

} // namespace coop::kept
