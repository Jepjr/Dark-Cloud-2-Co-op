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
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
    std::error_code error;
    std::filesystem::rename(from, to, error);
    return !error;
#endif
}

bool Replaceable(const std::filesystem::path &path) {
#if defined(_WIN32)
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    }
    if ((attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY)) != 0) {
        return false;
    }
    const HANDLE file = CreateFileW(path.c_str(), DELETE, 0, nullptr, OPEN_EXISTING, 0, nullptr); // (0: a move over a file anyone has open fails)
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    CloseHandle(file);
#endif
    return true;
}

std::shared_ptr<void> LockFile(const std::filesystem::path &path) {
#if defined(_WIN32)
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    return file == INVALID_HANDLE_VALUE ? nullptr : std::shared_ptr<void>(file, [](void *held) { CloseHandle(held); });
#else
    return std::make_shared<int>(0); // (this build ships for Windows alone)
#endif
}

} // namespace coop::kept
