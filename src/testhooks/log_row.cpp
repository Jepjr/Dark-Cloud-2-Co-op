// log_row.cpp: the log rows' hooks (debug\test\tests\test_logs.py; DCO2-NEW-coop-s7-logq). Jep, 2026-12-14. Test hook only:
// with DC2_LOG_ROW unset nothing here runs. Each frame's end on a link row's copy (LinkRowFrame), from the row's tick 0.
//   DC2_LOG_ROW=held:<ms>   stderr's writes held <ms> every 2 s: a thread of this hook takes stderr's own lock (_lock_file) and keeps
//                           it <ms>, so every write to stderr waits, whichever thread makes it, as on a disk or a scanner that holds
//                           the log file's write, or a console in its select mode (DC1's DC_QA_LOG_STALL_MS: Jep's 12-09 split
//                           playtest, 65-127 ms frames, DCO-960); and the copy's game thread says 4 lines of ours a frame
//                           (coop::LogLine), as DC1's per-frame split trace did. "row: log held ms=<ms> tick=<t> n=<n>" after each.
//   DC2_LOG_ROW=race:<rounds> at the row's tick 30 two threads of this hook, a and b, each say <rounds> lines of ours as fast as
//                           they can (coop::LogLine, "log-race: <who> <round> <0 to 6 x> end"), beside the game's own lines; each
//                           then settles the log (coop::LogSettle: its lines written) and says "row: log race done who=<who>
//                           rounds=<n>" (DC1's log-race, DC_QA_LOG_RACE, test_split.py: a thread of the process and another's).
//   DC2_LOG_ROW=make:<c>:<ms> copy c's partner-log.txt takes <ms> more to make, as on a disk a scanner holds (DC1's
//                           DC_NETPLAY_TEST_PARTNERLOG_OPEN_MS, DCO-580: session\partner_log.cpp WriteOut). Set at this hook's
//                           first call, before the copy's link opens (LinkRowFrame).
//   DC2_LOG_ROW=stand:<c>:<ms> copy c's game thread stands <ms> twice, for core\stands.hpp's lines: at the row's tick 150 asleep in this hook,
//                           at tick 300 waiting for the arenas' map guard, which a thread of this hook reads under for <ms>. "row: log
//                           stand over how=<sleep|guard> tick=<t>" after each.
// In every row, with nothing set: the row asks for this copy's log whole by adding a byte to settle.txt beside the row's log
//   (dcq\game.py Run.settled). The game's logger writes its file out only every 200 ms, the row's log is written at once, so a
//   row that has read a "row: " line may not yet find a line of ours said before it. A thread of this hook settles the log
//   (coop::LogSettle) and says "row: log settled n=<the bytes asked>" in settled.log there, a file of its own: two streams
//   that append to one file write over each other. Without a row's log no thread starts.
// Lines go to the row's log (DC2_ROW_LOG), never stderr: a hold of stderr holds none of them.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/link/log_link.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/snapshot_prep.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

constexpr int kHoldEveryMs = 2000;
constexpr int kLinesAFrame = 4;
constexpr long long kRaceTick = 30;
constexpr long long kStandTicks[] = {150, 300};

// LOCAL, lifetime: process. The hook's setting and its threads' state; a test copy's own. `lock` guards `stopping` and the
// row's log between this hook's threads and the game thread.
struct LogRow {
    bool        configured = false;
    int         held_ms = 0;     // DC2_LOG_ROW=held:<ms>
    int         rounds = 0;      // DC2_LOG_ROW=race:<rounds>
    int         stand_ms = 0;    // DC2_LOG_ROW=stand:<c>:<ms>, this copy's
    int         stands = 0;      // done
    bool        started = false;
    long long   tick = -1;       // the row's tick the game thread last ended (the hold's lines name it)
    bool        stopping = false; // the process ends: no hold after this (a hold's thread ended in it would keep stderr's lock)
    std::mutex  lock;
    std::FILE  *log = nullptr;
};
LogRow g_log_row;

void Say(const std::string &line) {
    std::lock_guard<std::mutex> hold(g_log_row.lock);
    if (g_log_row.log != nullptr) {
        std::fprintf(g_log_row.log, "%s\n", line.c_str());
        std::fflush(g_log_row.log);
    }
}

void Configure() {
    if (g_log_row.configured) {
        return;
    }
    g_log_row.configured = true;
    const char *setting = std::getenv("DC2_LOG_ROW");
    if (int copy = 0, ms = 0; setting != nullptr && std::sscanf(setting, "make:%d:%d", &copy, &ms) == 2) {
        if (copy == coop::testhooks::ThisCopy() && ms > 0) {
            coop::link::SlowLogFileForTest(ms);
        }
        return;
    }
    if (int copy = 0, ms = 0; setting != nullptr && std::sscanf(setting, "stand:%d:%d", &copy, &ms) == 2) {
        g_log_row.stand_ms = copy == coop::testhooks::ThisCopy() ? ms : 0;
        if (const char *log = std::getenv("DC2_ROW_LOG"); log != nullptr && *log) {
            g_log_row.log = std::fopen(log, "a");
        }
        return;
    }
    if (setting == nullptr || (std::sscanf(setting, "held:%d", &g_log_row.held_ms) != 1 && std::sscanf(setting, "race:%d", &g_log_row.rounds) != 1) ||
        g_log_row.held_ms < 0 || g_log_row.held_ms >= kHoldEveryMs || g_log_row.rounds < 0) {
        g_log_row.held_ms = g_log_row.rounds = 0;
        return;
    }
    if (const char *log = std::getenv("DC2_ROW_LOG"); log != nullptr && *log) {
        g_log_row.log = std::fopen(log, "a");
    }
}

// The process ends (std::exit's handlers, this one before the game logger's own): no hold begins after it, and one under way
// ends before the C runtime's own stream flush, which waits for stderr's lock.
void StopHolds() {
    std::lock_guard<std::mutex> hold(g_log_row.lock);
    g_log_row.stopping = true;
}

void HoldLoop(int ms) {
    for (int n = 1;; ++n) {
        std::this_thread::sleep_for(std::chrono::milliseconds(kHoldEveryMs - ms));
        long long tick = -1;
        {
            std::lock_guard<std::mutex> hold(g_log_row.lock);
            if (g_log_row.stopping) {
                return;
            }
            _lock_file(stderr);
            tick = g_log_row.tick;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        _unlock_file(stderr);
        Say("row: log held ms=" + std::to_string(ms) + " tick=" + std::to_string(tick) + " n=" + std::to_string(n));
    }
}

void Race(const char *who, int rounds) {
    for (int round = 0; round < rounds; ++round) {
        const std::string pad(static_cast<std::size_t>(round % 7), 'x'); // (odd and even lengths)
        coop::LogLine("log-race: %s %d %s end", who, round, pad.c_str());
    }
    coop::LogSettle();
    Say(std::string("row: log race done who=") + who + " rounds=" + std::to_string(rounds));
}

constexpr int kAskEveryMs = 10; // (how soon an ask is seen: a row asks a few times, and each waits this long at most)

void SettleLoop(const std::filesystem::path &folder) {
    const std::filesystem::path ask = folder / "settle.txt";
    const std::filesystem::path answer = folder / "settled.log";
    for (std::uintmax_t said = 0;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(kAskEveryMs));
        std::error_code      error;
        const std::uintmax_t asked = std::filesystem::file_size(ask, error);
        if (error || asked == said) {
            continue;
        }
        if (!coop::SwitchOn(coop::TestSwitch::kLogSettledEarly)) {
            coop::LogSettle();
        }
        if (std::FILE *log = std::fopen(answer.string().c_str(), "a"); log != nullptr) {
            std::fprintf(log, "row: log settled n=%llu\n", static_cast<unsigned long long>(asked));
            std::fclose(log);
            said = asked;
        }
    }
}

// CONST: started as the game's units are initialised, on a row's copy alone. Its own thread, so it answers while the game's is in a load.
[[maybe_unused]] const bool g_settle_asked = [] {
    const char *log = std::getenv("DC2_ROW_LOG");
    if (log == nullptr || *log == 0) {
        return false;
    }
    std::thread(SettleLoop, std::filesystem::path(log).parent_path()).detach();
    return true;
}();

void Stand(long long row_tick) {
    const bool guard = g_log_row.stands++ == 1;
    if (guard) {
        std::atomic<bool> reads{false};
        std::thread       reader([&reads] {
            coop::state::HoldMapGuardForTest(g_log_row.stand_ms, reads);
        });
        while (!reads.load()) {
            std::this_thread::yield();
        }
        CoopSeamArenaAway(1);
        CoopSeamArenaAway(0);
        reader.join();
    } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(g_log_row.stand_ms));
    }
    Say(std::string("row: log stand over how=") + (guard ? "guard" : "sleep") + " tick=" + std::to_string(row_tick));
}

} // namespace

void coop::testhooks::LogRowFrame(long long row_tick) {
    Configure();
    LogRow &row = g_log_row;
    if (row.stand_ms > 0 && row.stands < static_cast<int>(std::size(kStandTicks)) && row_tick >= kStandTicks[row.stands]) {
        Stand(row_tick);
    }
    if ((row.held_ms <= 0 && row.rounds <= 0) || row_tick < 0) {
        return;
    }
    {
        std::lock_guard<std::mutex> hold(row.lock);
        row.tick = row_tick;
    }
    if (row.held_ms > 0) {
        if (!row.started) {
            row.started = true;
            std::atexit(StopHolds);
            std::thread(HoldLoop, row.held_ms).detach();
        }
        for (int i = 1; i <= kLinesAFrame; ++i) {
            coop::LogLine("log-row: tick %lld line %d of %d, said by the game's thread", row_tick, i, kLinesAFrame);
        }
    }
    if (row.rounds > 0 && !row.started && row_tick >= kRaceTick) {
        row.started = true;
        std::thread(Race, "a", row.rounds).detach();
        std::thread(Race, "b", row.rounds).detach();
    }
}
