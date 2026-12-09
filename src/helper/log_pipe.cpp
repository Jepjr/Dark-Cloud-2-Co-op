// log_pipe.cpp: log_pipe.hpp. Jep, 2026-12-09.
#include "coop/helper/log_pipe.hpp"

#include <windows.h>

#include <fcntl.h>
#include <io.h>

#include <cstdint>
#include <cstdio>

namespace coop::helper {

std::optional<LogPipe> OpenLogPipe() {
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, nullptr, 64u << 10)) {
        return std::nullopt;
    }
    // The process's standard handles (the Steam library's C runtime starts from these), then the C runtime's own descriptors
    // 1 and 2 (made from the old ones when this process started).
    SetStdHandle(STD_OUTPUT_HANDLE, write);
    SetStdHandle(STD_ERROR_HANDLE, write);
    const int fd = _open_osfhandle(reinterpret_cast<std::intptr_t>(write), _O_WRONLY | _O_BINARY | _O_NOINHERIT);
    if (fd < 0) {
        CloseHandle(read);
        CloseHandle(write);
        return std::nullopt;
    }
    _dup2(fd, 1);
    _dup2(fd, 2);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    return LogPipe{read, fd};
}

void CloseLogPipe(const LogPipe &log) {
    std::fflush(stdout);
    std::fflush(stderr);
    _close(1);
    _close(2);
    _close(log.fd);
}

} // namespace coop::helper
