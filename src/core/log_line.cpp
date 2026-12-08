// log_line.cpp: every log line of ours through one call (log_line.hpp; DCO2-NEW-coop-s7-logq). Jep, 2026-12-14.
#include "coop/core/log_line.hpp"

#include "coop/core/switches.hpp"

#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <string>

namespace coop {
namespace {

using LineFn = void (*)(std::string_view);
using SettleFn = void (*)();

// CONST: the sink, set once at the process's start (lobby\log_sink.cpp's static initialisation, before main and before any
// thread of ours), read by every thread that says a line. Zero (no sink) until then: constant-initialised, so a line said in
// another unit's static initialisation finds it, set or not.
struct Sink {
    std::atomic<LineFn>   line{nullptr};
    std::atomic<SettleFn> settle{nullptr};
};
Sink g_sink;

// A line on the caller's thread, one write: the way with no sink, and the twin log-direct (every line of ours before this fix,
// fprintf(stderr) on the thread that said it: a write the disk or the console holds holds that thread's frame).
void Direct(std::string_view line) {
    std::string out(line);
    out.push_back('\n');
    std::fwrite(out.data(), 1, out.size(), stderr);
}

// The twin log-pieces: the line, then its end, two writes on the caller's thread (bags.cpp, bodies.cpp and loan.cpp wrote theirs
// so): another thread's line, the game logger's among them, can land between the two and run this one into it.
void Pieces(std::string_view line) {
    std::fwrite(line.data(), 1, line.size(), stderr);
    std::fputc('\n', stderr);
}

void One(std::string_view line) {
    if (SwitchOn(TestSwitch::kLogPieces)) {
        Pieces(line);
        return;
    }
    const LineFn sink = g_sink.line.load(std::memory_order_acquire);
    if (sink == nullptr || SwitchOn(TestSwitch::kLogDirect)) {
        Direct(line);
        return;
    }
    sink(line);
}

} // namespace

void LogText(std::string_view text) {
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        if (end == std::string_view::npos) {
            One(text);
            return;
        }
        One(text.substr(0, end));
        text.remove_prefix(end + 1);
    }
}

void LogTold(const RowTold &told, const std::string &line) {
    if (told) {
        told(line);
    } else {
        LogText(line);
    }
}

void LogLine(const char *format, ...) {
    char    small[512];
    va_list args;
    va_start(args, format);
    va_list again;
    va_copy(again, args);
    const int size = std::vsnprintf(small, sizeof small, format, args);
    va_end(args);
    if (size >= 0 && static_cast<std::size_t>(size) < sizeof small) {
        LogText(std::string_view(small, static_cast<std::size_t>(size)));
    } else if (size >= 0) {
        std::string big(static_cast<std::size_t>(size), '\0');
        std::vsnprintf(big.data(), big.size() + 1, format, again);
        LogText(big);
    }
    va_end(again);
}

void SetLogSink(const LogSink &sink) {
    g_sink.settle.store(sink.settle, std::memory_order_release);
    g_sink.line.store(sink.line, std::memory_order_release);
}

void LogSettle() {
    if (const SettleFn settle = g_sink.settle.load(std::memory_order_acquire); settle != nullptr) {
        settle();
    }
    std::fflush(stderr);
}

} // namespace coop
