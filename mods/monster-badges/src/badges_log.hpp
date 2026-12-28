// badges_log.hpp: a line of the mod's in the game's log. Jep, 2026-12-28.
#pragma once

#include <cstdarg>
#include <cstdio>

#include "log/log.hpp"

namespace badges {

[[gnu::format(printf, 1, 2)]] inline void Log(const char *format, ...) {
    char    line[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    CT_LOG_INFO(Main, "{}", line);
}

} // namespace badges
