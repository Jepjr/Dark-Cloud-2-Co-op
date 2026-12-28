// stand_watch.cpp: a copy whose game thread ends no frame for a second says where it stands (core\stands.hpp's marks), each second
// (DCO2-NEW-coop-stands-still: two games of the test PC stood still 19 and 27 s with no line, and nothing said in what).
// Ported from DC1's stall watch (coop_crashlog.cpp CoopStallSample, StallStack, StallWhere). Jep, 2026-12-23.
//   stands: no frame for <ms> ms, past "<mark>": <ms> ms of it worked, <ms> in the kernel; the watch itself late <ms> ms[; the renderer's
//   thread past "<mark>"][; at <module>+0x<offset> ...]
//   stands: a frame again after <ms> ms
// Worked near 0: it waited for something. The watch late by as much: the whole copy stood, or the PC. The call chain is a test copy's alone
// (DC2_ROW_LOG): it stops the game's thread for a moment, and one stopped inside the system's own unwind lock would hold the watch for good.
// Beside it, at the end of a frame over 100 ms, by the game's own thread: one line (core\long_frame.hpp), which the game's logger writes.
// No line of the watch in a load (it ends no frame) nor while a test holds the copy (stands::Held). Its own unit: windows.h and the game's
// headers name the same things.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <thread>

#include <windows.h>

#include "coop/core/log_line.hpp"
#include "coop/core/long_frame.hpp"
#include "coop/core/stands.hpp"

namespace {

constexpr int kLookMs = 100;
constexpr int kStandsMs = 1000;
constexpr int kEachSecond = 30; // so many lines a second apart, then one in ten seconds: a copy left standing fills no log
constexpr int kFrames = 32;     // of a call chain

// LOCAL, lifetime: process. The watch's own: set on the game's thread before the watch's starts.
struct GameThread {
    HANDLE    handle = nullptr;
    ULONG_PTR stack_low = 0, stack_high = 0;
    bool      chain = false;
};
GameThread        g_game;
struct Passed {
    std::atomic<const char *>    past{nullptr};      // the last mark of the game's thread
    std::atomic<const char *>    card_past{nullptr}; // the renderer's thread's, where it has one
    std::atomic<unsigned>        frames{0};          // counts on with each frame begun or ended
    std::atomic<int>             loads{0};           // under way
    std::atomic<bool>            held{false};
    std::atomic<std::thread::id> thread{};           // the game's
};
Passed            g_passed;      // LOCAL, lifetime: process. This copy's marks; nothing of the step reads one.
std::atomic<bool> g_over{false}; // LOCAL, lifetime: process. The process ends: no line of a frame that never comes.
coop::LongFrame   g_long_frame;  // LOCAL, lifetime: process. This copy's frames as its game's thread times them, that thread's alone; nothing of the step reads it.

struct Worked {
    long long all_ms = 0, kernel_ms = 0;
};

Worked WorkedNow() {
    FILETIME made, ended, kernel, user;
    if (GetThreadTimes(g_game.handle, &made, &ended, &kernel, &user) == 0) {
        return {};
    }
    const auto ms = [](const FILETIME &at) { return static_cast<long long>(((static_cast<std::uint64_t>(at.dwHighDateTime) << 32) | at.dwLowDateTime) / 10000); };
    return {ms(kernel) + ms(user), ms(kernel)};
}

// The stopped thread's call chain: addresses alone are kept while it is stopped, nothing that takes the heap or a file.
int Chain(ULONG_PTR *at) {
    CONTEXT context{};
    context.ContextFlags = CONTEXT_FULL;
    if (SuspendThread(g_game.handle) == static_cast<DWORD>(-1)) {
        return 0;
    }
    int count = 0;
    if (GetThreadContext(g_game.handle, &context) != 0) {
        while (count < kFrames && context.Rip != 0) {
            at[count++] = context.Rip;
            if (context.Rsp < g_game.stack_low || context.Rsp + sizeof(DWORD64) > g_game.stack_high) {
                break;
            }
            DWORD64           image = 0;
            PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(context.Rip, &image, nullptr);
            if (entry == nullptr) { // (a leaf: its return address is at the stack's top)
                context.Rip = *reinterpret_cast<const DWORD64 *>(context.Rsp);
                context.Rsp += sizeof(DWORD64);
                continue;
            }
            PVOID   data = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, context.Rip, entry, &context, &data, &frame, nullptr);
        }
    }
    ResumeThread(g_game.handle);
    return count;
}

std::string ChainWords() {
    ULONG_PTR   at[kFrames] = {};
    const int   count = Chain(at);
    std::string words;
    for (int i = 0; i < count; ++i) {
        HMODULE module = nullptr;
        char    name[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const char *>(at[i]), &module) != 0) {
            GetModuleFileNameA(module, name, sizeof name);
        }
        const std::string path = name;
        char              one[96];
        std::snprintf(one, sizeof one, " %.60s+0x%llx", path.substr(path.find_last_of("\\/") + 1).c_str(),
                      static_cast<unsigned long long>(at[i] - reinterpret_cast<ULONG_PTR>(module)));
        words += one;
    }
    return words;
}

const char *Words(const char *mark) {
    return mark == nullptr ? "nothing" : *mark == '-' ? mark + 1 : mark; // (a part every menu frame has starts with a dash: frame_parts.cpp)
}

void Watch() {
    using Clock = std::chrono::steady_clock;
    const auto ms = [](Clock::duration length) { return std::chrono::duration_cast<std::chrono::milliseconds>(length).count(); };
    unsigned          seen = g_passed.frames.load();
    Clock::time_point from = Clock::now(), last = from;
    Worked            worked = WorkedNow();
    long long         late = 0;
    int               said = 0;
    while (!g_over.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(kLookMs));
        const Clock::time_point now = Clock::now();
        late = std::max<long long>(late, ms(now - last) - kLookMs);
        last = now;
        const unsigned  frames = g_passed.frames.load();
        const long long stood = ms(now - from);
        if (frames != seen || g_passed.loads.load() > 0 || g_passed.held.load()) {
            if (said > 0) {
                coop::LogLine("stands: a frame again after %lld ms", stood);
            }
            seen = frames;
            from = now;
            worked = WorkedNow();
            late = said = 0;
            continue;
        }
        if (stood < static_cast<long long>(said + 1) * kStandsMs) {
            continue;
        }
        said = static_cast<int>(stood / kStandsMs);
        if (said > kEachSecond && said % 10 != 0) {
            continue;
        }
        const Worked      then = WorkedNow();
        const char *const card = g_passed.card_past.load();
        coop::LogLine("stands: no frame for %lld ms, past \"%s\": %lld ms of it worked, %lld in the kernel; the watch itself late %lld ms%s%s%s%s%s", stood,
                      Words(g_passed.past.load()), then.all_ms - worked.all_ms, then.kernel_ms - worked.kernel_ms, late,
                      card != nullptr ? "; the renderer's thread past \"" : "", card != nullptr ? Words(card) : "", card != nullptr ? "\"" : "",
                      g_game.chain ? "; at" : "", g_game.chain ? ChainWords().c_str() : "");
    }
}

// The game's thread, at its first frame.
void Begin() {
    g_game.handle = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, GetCurrentThreadId());
    if (g_game.handle == nullptr) {
        return;
    }
    GetCurrentThreadStackLimits(&g_game.stack_low, &g_game.stack_high);
    const char *row = std::getenv("DC2_ROW_LOG");
    g_game.chain = row != nullptr && *row != '\0';
    std::atexit([] { g_over.store(true); });
    std::thread(Watch).detach(); // (the copy's whole life, touching nothing with a destructor)
}

// The marks (core\stands.hpp). One made by another thread than the game's is not the game's.
bool OnGameThread() {
    return g_passed.thread.load(std::memory_order_relaxed) == std::this_thread::get_id();
}

const char *Mark(const char *past) {
    if (!OnGameThread()) {
        return nullptr;
    }
    if (past != nullptr && std::strncmp(past, "save:", 5) == 0) { // (the marks of the game's save menu and its autosave: testhooks frame_parts.cpp)
        g_long_frame.Was(coop::During::kSave);
    }
    return g_passed.past.exchange(past, std::memory_order_relaxed);
}

void CardMark(const char *past) {
    if (g_passed.thread.load(std::memory_order_relaxed) == std::thread::id{}) {
        return; // (before the first frame no thread is known as the game's: its own pictures are not the renderer's thread's)
    }
    (OnGameThread() ? g_passed.past : g_passed.card_past).store(past, std::memory_order_relaxed);
}

// A sign of life for the watch.
void Alive(const char *past) {
    if (OnGameThread()) {
        g_passed.past.store(past, std::memory_order_relaxed);
        g_passed.frames.fetch_add(1, std::memory_order_relaxed);
    }
}

void Was(coop::During during) {
    if (OnGameThread()) {
        g_long_frame.Was(during);
    }
}

void At(const coop::FramePlace &place) {
    if (OnGameThread()) {
        g_long_frame.At(place);
    }
}

void Frame(const char *past) {
    if (!OnGameThread()) {
        return;
    }
    Alive(past);
    if (g_passed.loads.load(std::memory_order_relaxed) > 0) { // (a load's own pictures)
        g_long_frame.Was(coop::During::kLoad);
    }
    const std::chrono::nanoseconds now = std::chrono::steady_clock::now().time_since_epoch();
    if (const std::optional<std::string> line = g_long_frame.End(now.count())) {
        coop::LogText(*line);
    }
}

void FrameStart() {
    if (g_passed.thread.load(std::memory_order_relaxed) == std::thread::id{}) {
        g_passed.thread.store(std::this_thread::get_id());
        Begin();
    }
    g_passed.loads.store(0, std::memory_order_relaxed); // (no load is under way here, whatever its ends said)
    Alive("frame start");
}

void Load(bool starts) {
    if (starts) {
        g_passed.loads.fetch_add(1, std::memory_order_relaxed);
    } else if (g_passed.loads.load(std::memory_order_relaxed) > 0) {
        g_passed.loads.fetch_sub(1, std::memory_order_relaxed);
    }
    Alive(starts ? "a load's start" : "a load's end");
    Was(coop::During::kLoad);
}

void Held(bool on) {
    g_passed.held.store(on);
    if (OnGameThread()) {
        g_long_frame.Drop();
    }
}

// CONST: set as the game's units are initialised, before main, as log_sink.cpp's.
[[maybe_unused]] const bool g_marks_set = [] {
    coop::stands::g_marks = {&Mark, &CardMark, &Frame, &FrameStart, &Load, &Held, &Was, &At};
    return true;
}();

} // namespace
