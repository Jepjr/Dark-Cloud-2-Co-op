// small_files.hpp: this copy's own small files (the profiles, the join's texts, a seat's profile), written beside the game and never in its
// frame (DCO2-NEW-coop-s9-small-files-thread). Jep, 2026-12-27.
// The game's FilesWrite waits until the disk has the bytes (Kazarov platform\files.cpp SyncAndClose: FlushFileBuffers): 2 ms as a rule,
// 17 to 60 ms one time in six, and in a session a long frame here makes the friends wait too. So the frame hands the bytes over and one
// thread of ours writes them, by the game's own FilesWrite still: a new file beside, on the disk, then moved into place.
// netlint's file_write refuses a FilesWrite anywhere else in src\, but a save's own files.
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace coop::lobby::small_files {

// Told once a write is over, on the writer's thread: say a line there, touch nothing else.
using Over = std::function<void(bool written, long long ms)>;

// The whole of the file's new text; returns at once. The newest text of a file wins: an older one not begun yet is never written, and its
// Over never told. Files go in the order they were first asked for. The process's exit waits for what is still to be written.
void Write(const std::filesystem::path &path, std::string text, Over over);

// The text of a write that is not over yet: what a reader takes in place of the file's (none: the file is as it will be). So a read after a
// write sees it, and no frame waits for the disk to read either.
std::optional<std::string> Coming(const std::filesystem::path &path);

} // namespace coop::lobby::small_files
