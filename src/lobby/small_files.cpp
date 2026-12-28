// small_files.cpp: the one writer of this copy's own small files (small_files.hpp). Jep, 2026-12-27. The profiles' own thread of
// s8-drop-in (lobby\profiles.cpp), made every small file's.
#include "coop/lobby/small_files.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

#include "coop/core/switches.hpp"
#include "coop/lobby/game_api.hpp"

namespace coop::lobby::small_files {
namespace {

struct Asked {
    std::filesystem::path path;
    std::string           text;
    Over                  over;
};

// LOCAL, lifetime: process. What is still to be written, and the one being written, by a thread begun at the first ask.
struct SmallFilesWriter {
    std::mutex                  lock;
    std::condition_variable_any changed;
    std::deque<Asked>           asked;
    std::optional<Asked>        writing;
    std::jthread                thread; // (last: the first to end, asked to and waited for, as the process ends)
};
SmallFilesWriter g_writer;

void WriteNow(const Asked &one) {
    const auto      began = std::chrono::steady_clock::now();
    const bool      written = FilesWrite(one.path, one.text.data(), one.text.size(), true) == FilesResult::kWritten;
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
    if (one.over) {
        one.over(written, ms);
    }
}

void Run(const std::stop_token &stop) {
    std::unique_lock<std::mutex> hold(g_writer.lock);
    while (g_writer.changed.wait(hold, stop, [] { return !g_writer.asked.empty(); })) { // (asked to end: false only once nothing is left)
        g_writer.writing = std::move(g_writer.asked.front());
        g_writer.asked.pop_front();
        hold.unlock();
        WriteNow(*g_writer.writing); // (changed by this thread alone, under the lock)
        hold.lock();
        g_writer.writing.reset();
    }
}

} // namespace

void Write(const std::filesystem::path &path, std::string text, Over over) {
    Asked next{path, std::move(text), std::move(over)};
    if (SwitchOn(TestSwitch::kSmallFilesInFrame)) { // (the twin: in the caller's frame, as before)
        WriteNow(next);
        return;
    }
    const std::lock_guard<std::mutex> held(g_writer.lock);
    const auto waits = std::find_if(g_writer.asked.begin(), g_writer.asked.end(), [&](const Asked &one) { return one.path == path; });
    if (waits != g_writer.asked.end()) {
        *waits = std::move(next);
    } else {
        g_writer.asked.push_back(std::move(next));
    }
    if (!g_writer.thread.joinable()) {
        g_writer.thread = std::jthread(Run);
    }
    g_writer.changed.notify_all();
}

std::optional<std::string> Coming(const std::filesystem::path &path) {
    const std::lock_guard<std::mutex> held(g_writer.lock);
    for (const Asked &one : g_writer.asked) { // (newer than the one being written)
        if (one.path == path) {
            return one.text;
        }
    }
    return g_writer.writing && g_writer.writing->path == path ? std::optional(g_writer.writing->text) : std::nullopt;
}

} // namespace coop::lobby::small_files
