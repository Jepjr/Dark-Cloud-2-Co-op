// copy_number.hpp: which of the copies started from one folder on this PC this one is (DCO2-NEW-coop-s7-window-mode). Jep, 2026-12-15.
#pragma once

#include <filesystem>

namespace coop {

// This copy's number among those running from `folder` (the one that holds config.json): the lowest free of 1 to kMaxPlayers,
// held until it ends, however it ends; a copy past the last shares the last. 1 where nothing can tell.
int ClaimCopyNumber(const std::filesystem::path &folder);
// The highest number held now, this copy's own among them.
int CopiesThere();
// This copy's number (1 until it is claimed), and the folder's word (0 until then): the same for every copy started from it.
int           CopyNumberNow();
std::uint64_t CopyFolderWord();

} // namespace coop
