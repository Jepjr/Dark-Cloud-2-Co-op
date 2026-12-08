// log_folder.cpp: the folder of this copy's own log (log_folder.hpp). Jep, 2026-12-14. DC1's PartnerLogOwnFolder
// (coop_partnerlog.cpp, coop-desyncfiles), taken as it was.
#include "coop/core/log_folder.hpp"

#include <cstdio>

#if defined(_WIN32)
#include <cwchar>
#include <io.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace coop {

std::filesystem::path LogFolder() {
#if defined(_WIN32)
    const HANDLE handle = reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stderr)));
    if (handle == INVALID_HANDLE_VALUE || handle == nullptr || GetFileType(handle) != FILE_TYPE_DISK) {
        return {};
    }
    wchar_t        path[MAX_PATH * 2];
    const DWORD    n = GetFinalPathNameByHandleW(handle, path, MAX_PATH * 2, FILE_NAME_NORMALIZED);
    const wchar_t *from = path;
    if (n == 0 || n >= MAX_PATH * 2) {
        return {};
    }
    if (std::wcsncmp(from, L"\\\\?\\", 4) == 0) {
        from += 4; // (the long-path prefix: a plain path for the log's lines)
    }
    return std::filesystem::path(from).parent_path();
#else
    struct stat info;
    char        path[4096];
    if (fstat(fileno(stderr), &info) != 0 || !S_ISREG(info.st_mode)) {
        return {};
    }
    const ssize_t n = readlink("/proc/self/fd/2", path, sizeof path - 1);
    if (n <= 0) {
        return {};
    }
    path[n] = '\0';
    return std::filesystem::path(path).parent_path();
#endif
}

} // namespace coop
