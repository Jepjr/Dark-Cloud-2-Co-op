// sleep_probe.cpp: see sleep_probe.hpp. Jep, 2026-12-15. Test hook only: nothing here runs unless the link row calls it.
#include "coop/testhooks/sleep_probe.hpp"
#include "coop/testhooks/stack_samples.hpp"

#include <windows.h>

#include <intrin.h>
#include <psapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <thread>
#include <utility>

#include "coop/testhooks/stack_samples.ipp"

namespace {

struct Spent {
    double mean_ms = 0;
    double max_ms = 0;
};

// Windows' KWAIT_REASON, the ones a game's thread meets; the rest by number.
std::string Why(DWORD64 reasons) {
    constexpr struct { int bit; const char *name; } kNames[] = {
        {0, "kernel"}, {2, "pagein"}, {4, "sleep"}, {6, "object"}, {9, "pagein"}, {13, "object"}, {15, "queue"}, {18, "memory"}, {27, "resource"}, {28, "pushlock"},
        {30, "quantum"}, {31, "interrupt"}, {32, "preempted"}, {33, "yield"}, {37, "lock"}, {38, "preempted"}};
    std::string said;
    for (int bit = 0; bit < 64; ++bit) {
        if ((reasons >> bit & 1) == 0) {
            continue;
        }
        const auto at = std::ranges::find(kNames, bit, [](const auto &name) { return name.bit; });
        said += (said.empty() ? "" : "+") + (at != std::end(kNames) ? std::string(at->name) : std::to_string(bit));
    }
    return said.empty() ? "none" : said;
}

// LOCAL, lifetime: process. Windows' count of the thread's switches (OffCore), and the count as last read.
struct OffCoreSeen {
    bool   asked = false;
    HANDLE profile = nullptr; // (none: not given)
    DWORD  seen = 0;
};
OffCoreSeen g_off_core;

using QueryTimer = LONG(NTAPI *)(PULONG, PULONG, PULONG);

} // namespace

coop::testhooks::WorkDone coop::testhooks::WorkNow() {
    const auto ms = [](FILETIME t) { return static_cast<long long>((static_cast<unsigned long long>(t.dwHighDateTime) << 32 | t.dwLowDateTime) / 10000); };
    WorkDone   done;
    FILETIME   born{}, over{}, kernel{}, user{};
    ULONG64    cycles = 0;
    if (QueryThreadCycleTime(GetCurrentThread(), &cycles)) {
        done.cycles = cycles;
    }
    done.clock = __rdtsc();
    if (GetThreadTimes(GetCurrentThread(), &born, &over, &kernel, &user)) {
        done.kernel_ms = ms(kernel);
    }
    if (GetProcessTimes(GetCurrentProcess(), &born, &over, &kernel, &user)) {
        done.process_ms = ms(kernel) + ms(user);
    }
    PROCESS_MEMORY_COUNTERS memory{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof memory)) {
        done.faults = memory.PageFaultCount;
    }
    return done;
}

std::string coop::testhooks::OffCore() {
    if (!g_off_core.asked) {
        g_off_core.asked = true;
        // (Proton has neither of the two: a call of one ends the game there, and its frames are said without their switches)
        const bool proton = GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") != nullptr;
        if (proton || EnableThreadProfiling(GetCurrentThread(), THREAD_PROFILING_FLAG_DISPATCH, 0, &g_off_core.profile) != ERROR_SUCCESS) {
            g_off_core.profile = nullptr;
        }
    }
    PERFORMANCE_DATA data{};
    data.Size = sizeof data;
    data.Version = PERFORMANCE_DATA_VERSION;
    if (g_off_core.profile == nullptr || ReadThreadProfilingData(g_off_core.profile, READ_THREAD_PROFILING_FLAG_DISPATCHING, &data) != ERROR_SUCCESS) {
        return "switches=-1 why=unknown";
    }
    const DWORD switches = data.ContextSwitchCount - std::exchange(g_off_core.seen, data.ContextSwitchCount);
    return "switches=" + std::to_string(switches) + " why=" + Why(data.WaitReasonBitMap);
}

