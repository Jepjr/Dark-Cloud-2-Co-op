// crashed.hpp: this program reports a crash (the port's crash.cpp, told by CoopSeamCrash). Jep, 2026-12-26.
// The port's report holds the crashed thread, for good behind its window, while every other thread runs on: a link's reader thread would say
// that this copy lives (s12-long-stops). One store, no lock and no memory asked for: it is set from inside a crash.
#pragma once

#include <atomic>

namespace coop {

// LOCAL, lifetime: process. Set once, as a crash is reported, and never taken back (a selftest's aside).
inline std::atomic<bool> g_crashed{false};

} // namespace coop
