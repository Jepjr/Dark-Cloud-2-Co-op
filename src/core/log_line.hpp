// log_line.hpp: every log line of ours goes through one call (DCO2-NEW-coop-s7-logq). Jep, 2026-12-14.
// A line is never written by the thread that says it while the game's logger is there: LogLine hands it to the sink, and in
// the game the sink is ChronicleTwo's own logger (lobby\log_sink.cpp: CT_LOG_INFO, category main), whose thread (ct-log)
// writes each line whole with one write, in the order lines came from every thread, to stderr and to the session's log file
// (the one a player sends), and never waits for the disk (Quill's queue grows). DC1 built a queue and a writer thread of its
// own (coop_logq.cpp, DCO-960) because its game had none; DC2's game has one: the game's own async logger replaces coop_logq.
// With no sink (a module's selftest, a unit linked alone): one write to stderr a line, on the caller's thread.
// netlint's log_write refuses a write to stdout or stderr anywhere else in src\ (the helper exe and testhooks aside).
#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace coop {

// One line: printf's format, with its \n at the end or without (the call ends the line either way). A text with a \n inside
// is that many lines, each one of its own.
void LogLine(const char *format, ...) __attribute__((format(printf, 1, 2)));

// The same for a text made already.
void LogText(std::string_view text);

// A verdict's line for a row to read ("row: ..."): said once, in one file. Which file each kind of line belongs in:
//   a line of ours (LogLine, LogText)        the game's log: stderr and the session's log file, the one a player sends;
//   a verdict a row reads (LogTold)          the row's own log (DC2_ROW_LOG) while a row listens; a player's copy has no row,
//                                            so there it is a line of ours like any other, in the game's log;
//   a line only a row wants                  the listener called in place, its "row: " text written there: nowhere else.
// Never two of them: a row reads every .log of its copy's folder, the session's log file among them, so a line in both was
// two events to it (test_link_blip_hold_floor: "2 holds, 2 releases", each made once). netlint's row_line refuses the rest.
using RowTold = std::function<void(const std::string &)>; // a test hook's listener; empty in a player's copy
void LogTold(const RowTold &told, const std::string &line);

// Where lines go: set once, at the process's start, by game-side code (lobby\log_sink.cpp), before any thread of ours.
struct LogSink {
    void (*line)(std::string_view line) = nullptr; // one line, no \n: queued; the sink's own thread writes it
    void (*settle)() = nullptr;                    // returns once every line queued before the call is written
};
void SetLogSink(const LogSink &sink);

// Every line said before the call is in its file: before a copy reads its own log back, and before std::_Exit (which runs no
// exit handler). Never from the sink's own thread (the game's LogFlush returns at once there).
void LogSettle();

} // namespace coop
