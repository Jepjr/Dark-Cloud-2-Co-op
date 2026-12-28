// config_write.hpp: config.json written whole (DCO2-NEW-coop-s7-settings-write-whole; DC1's DCO-4217, its recipe 0093). Jep, 2026-12-27.
// The port wrote config.json.tmp and renamed it with no flush: a power cut could leave the new name empty, and two panes on one
// save folder shared the .tmp name. FilesWrite, the game's own, writes a temporary file of its own name, flushes it, then moves it.
// A header, for window_copies.cpp (the seam) and the build selftest: no unit of its own.
#pragma once
#include <filesystem>
#include <string_view>

#include "coop/view/game_api.hpp"

namespace coop {

inline bool ConfigWriteWhole(const std::filesystem::path &path, std::string_view text) {
    return FilesWrite(path, text.data(), text.size(), true) == FilesResult::kWritten;
}

} // namespace coop
