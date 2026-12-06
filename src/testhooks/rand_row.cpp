// rand_row.cpp: the rand-caller probe (desync-triage; DCO2-NEW-coop-s7-p2-attack). Jep, 2026-12-10. Test hook only: without DC2_ROW_RAND
// nothing here runs and the world's generator calls nothing (rand_streams.hpp RandWatchWorld stays unset).
//   DC2_ROW_RAND=<from>:<to>  from the row's tick <from> to <to>, each read or write of the world's stream (srand or rand with no
//                     copy's own scope open: rand_streams.hpp) is kept with the addresses of its callers, and said at the frame's
//                     end, in the order made: "row: rand tick=<t> frame=<f> n=<i> state=<the state
//                     before it> at=<rva>/<rva>/..." (each caller's address relative to the exe's base, innermost first; one
//                     outside the exe "-"), then "row: rand tick=<t> frame=<f> draws=<n> lost=<past the frame's keep>". f is
//                     the first frame of the lockstep whose sum holds the generator after them, as "row: link desync frame=<f>"
//                     and "row: link tick=<t> frame=<f>" name frames: the frame summed at this frame end when the step ran in it,
//                     else the next (a loop of a menu alone steps no world); -1 before the first sum.
// Two copies of a linked row run with it give, for the first frame their "random" part differs, the draw one made and the other
// did not: debug\test\probes\rand_callers.py lines the copies up and names each address's function and source line from the build.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "coop/link/link.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

constexpr int         kCallers = 12;   // callers kept per draw: the seam, rand, the game's helper (mgRnd, GetRandF) and the rest
constexpr std::size_t kKeep = 20000;   // draws kept per frame (a menu drew 14,780 in one: M8)

struct Draw {
    std::uint32_t state = 0;
    unsigned      callers = 0;
    void         *at[kCallers] = {};
};

// LOCAL, lifetime: process. The probe's window and the draws of the frame running, said at its end; a test copy's own.
struct RandRow {
    bool              configured = false;
    long long         from = -1;
    long long         to = -1;
    bool              watching = false;
    std::uintptr_t    base = 0;     // the exe's base
    std::uintptr_t    end = 0;      // ... and its end
    std::vector<Draw> draws;
    long long         lost = 0;
    std::FILE        *log = stderr;
    long long         summed = -1;  // the last frame summed at a frame end before this one
};
RandRow g_rand_row;

void Say(const std::string &line) {
    std::fprintf(g_rand_row.log, "%s\n", line.c_str());
    std::fflush(g_rand_row.log);
}

// The world's generator is about to be read or written (rand_streams.cpp CoopSeamRandState): its state and callers, kept.
void Watch() {
    RandRow &row = g_rand_row;
    if (row.draws.size() >= kKeep) {
        ++row.lost;
        return;
    }
    Draw &draw = row.draws.emplace_back();
    draw.state = coop::RandWorldState();
    draw.callers = RtlCaptureStackBackTrace(1, kCallers, draw.at, nullptr); // (1: this function left out)
}

void Configure() {
    if (g_rand_row.configured) {
        return;
    }
    g_rand_row.configured = true;
    const char *window = std::getenv("DC2_ROW_RAND");
    if (window == nullptr || std::sscanf(window, "%lld:%lld", &g_rand_row.from, &g_rand_row.to) != 2 || g_rand_row.from < 0 ||
        g_rand_row.to < g_rand_row.from) {
        g_rand_row.from = g_rand_row.to = -1;
        return;
    }
    if (const char *log = std::getenv("DC2_ROW_LOG"); log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_rand_row.log = file;
        }
    }
    const auto *base = reinterpret_cast<const unsigned char *>(GetModuleHandleW(nullptr));
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    g_rand_row.base = reinterpret_cast<std::uintptr_t>(base);
    g_rand_row.end = g_rand_row.base + nt->OptionalHeader.SizeOfImage;
}

} // namespace

void coop::testhooks::RandRowFrame(long long row_tick) {
    Configure();
    RandRow &row = g_rand_row;
    if (row.from < 0) {
        return;
    }
    const auto      ran = coop::link::Status().ran; // (the last frame summed)
    const long long frame = !ran ? -1 : *ran != row.summed ? *ran : *ran + 1;
    row.summed = ran ? *ran : -1;
    if (row.watching) {
        char line[96];
        for (std::size_t i = 0; i < row.draws.size(); ++i) {
            const Draw &draw = row.draws[i];
            std::string text = "row: rand tick=" + std::to_string(row_tick) + " frame=" + std::to_string(frame) + " n=" + std::to_string(i);
            std::snprintf(line, sizeof line, " state=%08x at=", draw.state);
            text += line;
            for (unsigned c = 0; c < draw.callers; ++c) {
                const auto at = reinterpret_cast<std::uintptr_t>(draw.at[c]);
                if (at >= row.base && at < row.end) {
                    std::snprintf(line, sizeof line, "%s%llx", c ? "/" : "", static_cast<unsigned long long>(at - row.base));
                } else {
                    std::snprintf(line, sizeof line, "%s-", c ? "/" : "");
                }
                text += line;
            }
            Say(text);
        }
        Say("row: rand tick=" + std::to_string(row_tick) + " frame=" + std::to_string(frame) + " draws=" +
            std::to_string(row.draws.size()) + " lost=" + std::to_string(row.lost));
        row.draws.clear();
        row.lost = 0;
    }
    // (the window covers the loop frames that end at ticks <from> to <to>: the watch is set at the frame end before the first)
    row.watching = row_tick + 1 >= row.from && row_tick + 1 <= row.to;
    coop::RandWatchWorld(row.watching ? Watch : nullptr);
}
