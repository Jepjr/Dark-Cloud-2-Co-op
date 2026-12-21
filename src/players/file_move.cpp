// file_move.cpp: see file_move.hpp. Jep, 2026-12-23.
#include "coop/players/file_move.hpp"

#include <system_error>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace coop::kept {

Moved MoveToFree(const std::filesystem::path &from, const std::filesystem::path &to) {
#if defined(_WIN32)
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) {
        return Moved::kYes;
    }
    return GetLastError() == ERROR_FILE_EXISTS || GetLastError() == ERROR_ALREADY_EXISTS ? Moved::kTaken : Moved::kNo;
#else
    std::error_code error;
    std::filesystem::create_hard_link(from, to, error); // (refused where the name is taken)
    if (error) {
        return error == std::errc::file_exists ? Moved::kTaken : Moved::kNo;
    }
    std::filesystem::remove(from, error);
    return error ? Moved::kNo : Moved::kYes;
#endif
}

bool MoveOver(const std::filesystem::path &from, const std::filesystem::path &to) {
#if defined(_WIN32)
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code error;
    std::filesystem::rename(from, to, error);
    return !error;
#endif
}

} // namespace coop::kept
