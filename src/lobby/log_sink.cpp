// log_sink.cpp: our log lines into the game's own logger (core\log_line.hpp; DCO2-NEW-coop-s7-logq). Jep, 2026-12-14.
// ChronicleTwo's logger (port\src\log\log.cpp, docs\LOGGING.md) copies a line into the calling thread's queue and returns; its
// thread, ct-log, writes it whole, one write a line, in time order across threads, to stderr and to the session's log file,
// and its queue grows rather than wait. Its crash writer flushes the queue (crash_report.cpp: LogFlushForCrash), and its exit
// (LogShutdown, at Run's end and by atexit) writes what is queued; a line said after that is written at once by the logger.
// Set here, in game-side code, so core and the modules with no game header stay game-free (they reach the sink by a pointer).
#include "coop/core/log_line.hpp"
#include "coop/lobby/game_api.hpp"

namespace {

void GameLine(std::string_view line) {
    CT_LOG_INFO(Main, "{}", line);
}

void GameSettle() {
    LogFlush();
}

// CONST: the sink set as the game's units are initialised (every unit of the layer is linked into the game as an object, so this
// runs in every game), before main: from the first line of ours.
[[maybe_unused]] const bool g_log_sink_set = [] {
    coop::SetLogSink({&GameLine, &GameSettle});
    return true;
}();

} // namespace
