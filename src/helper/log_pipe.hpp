// log_pipe.hpp: the Steam helper's standard output and error, its own lines and the Steam library's, to a pipe of its own
// whose lines main.cpp sends to the game whole, as kLog frames: written to one file by both processes, the lines came out
// mixed letter by letter (DC1). Jep, 2026-12-09. Opened before Steam is loaded (the library takes the standard handles it
// finds then). netlint: the one place in the helper a handle becomes a C runtime descriptor (raw_read's home for that cast).
#pragma once

#include <optional>

namespace coop::helper {

struct LogPipe {
    void *read = nullptr; // the end main.cpp's forwarder reads
    int   fd = -1;        // the descriptor the write end became (CloseLogPipe closes it)
};

// Standard output and error, of the process and of its C runtime, to a new pipe; none when one could not be made.
std::optional<LogPipe> OpenLogPipe();
// Every write end this process holds closed (its standard output and error with them): the forwarder reads to the end.
void CloseLogPipe(const LogPipe &log);

} // namespace coop::helper
