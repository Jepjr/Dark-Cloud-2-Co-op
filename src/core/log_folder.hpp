// log_folder.hpp: the folder of this copy's own log, the file its stderr goes to (DC1's PartnerLogOwnFolder, coop-desyncfiles;
// DCO2-NEW-coop-s7-desync-files). Jep, 2026-12-14. A test copy's stderr is its stdout.txt in its run folder; a player's, the
// file its launcher sends it to. What goes beside the log finds it here, one way: a desync's files (session desync_files.hpp).
// (The copies' logs, session partner_log.hpp, go beside the game's own session log: link\log_link.cpp.)
#pragma once

#include <filesystem>

namespace coop {

// The folder of the file this process's stderr goes to; empty when it goes to no file (a console, a pipe, NUL). Any thread: it
// asks the system about the handle and reads nothing of the game.
std::filesystem::path LogFolder();

} // namespace coop
