// split_row.cpp: the split ring's row (debug\test\tests\test_split.py; s11-split-ring, M6 of plan.md stage 4). Jep, 2026-12-20.
// Both copies are views of one ring (DC2_SPLIT, present\split_view.cpp); copy 1 also reads it as the window will, at 144 Hz
// (split\reader.hpp), and says its lines in its row log with "row: " before them. Test hook only: with neither switch set it
// returns at once.
//   DC2_ROW_SPLIT=<frame>        copy 1 reads the ring from its first picture to that frame, then says its totals
//   DC2_ROW_SPLIT_SLOW=<ms>:<f>  then it reads on, one look every <ms>, to frame <f>, says those totals, and reads no more (a window
//                                that is slow, then gone: s11-split-pace)
//   DC2_ROW_SPLIT_KILL=<c>:<f>   copy c, at the end of its frame f, says in the ring that it ends now and kills itself (exit 0:
//                                no crash to the runner), as a player's copy ended from outside
//                                "v<view>:<f>": the copy that is that view (the views are taken as the copies come)
//   DC2_ROW_SPLIT_WINDOW=<w>x<h>:<layout>  copy 1 starts the split window (present\split_window.cpp) beside the row's two copies, at
//                                its first frame with a view: offscreen, no game in it, its panes the views that come; its log is under
//                                copy 1's folder, window\ (s11-split-window)
//   DC2_ROW_SPLIT_AWAY=<v>:<f1>:<f2>  from frame f1 to f2 view v's player is as one on another PC: its copy says it has left the window
//   DC2_ROW_SPLIT_LAYOUT=<v>:<f>:<key>[,...]  view v's player chooses that layout at its frame f, as the lobby's row will
//                                (split::ChooseLayout); every copy says the layout it reads whenever it changes
//   DC2_ROW_SPLIT_BESIDE=<c>:<f1>:<f2>  copy c is a pane of a window nobody draws (a ring of its own, no picture in it), alone in it
//                                but for frames f1 to f2: a second pane is there. The other copy is in no split screen
//   DC2_ROW_SPLIT_FOLLOW=<c>     copy c is the first pane of a window nobody draws, alone in it, until its player has joined a game and left
//                                it; from then on it is the second pane, and the first one's word is again what it was in that game (two
//                                copies, always: a host elsewhere and both panes would be three)
// Frames are the copy's own from its start, or a made moment's row ticks (moment.cpp RowsFrame).
// DC2_SPLIT_VERIFY=1 (the views') makes the reader check every picture's bytes; the twin split-heartbeat-only sees a copy gone
// only by its silence (switches.inc).
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "coop/core/switches.hpp"
#include "coop/present/present.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/reader.hpp"
#include "coop/split/ring.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

// LOCAL, lifetime: process. The row's own: nothing of the step reads it.
struct SplitRow {
    bool                                 configured = false;
    long long                            read_until = -1; // DC2_ROW_SPLIT
    long long                            slow_ms = 0, slow_until = -1; // DC2_ROW_SPLIT_SLOW
    int                                  kill_copy = 0;
    int                                  kill_view = -1;
    int                                  window_w = 0, window_h = 0; // DC2_ROW_SPLIT_WINDOW
    char                                 window_layout[16] = "";
    int                                  away_view = -1; // DC2_ROW_SPLIT_AWAY
    long long                            away_from = -1, away_to = -1;
    long long                            kill_frame = -1;
    std::string                          choices; // DC2_ROW_SPLIT_LAYOUT
    int                                  layout_seen = -1;
    int                                  beside_copy = 0; // DC2_ROW_SPLIT_BESIDE
    long long                            beside_from = -1, beside_to = -1;
    std::unique_ptr<coop::split::Ring>   beside;
    int                                  follow_copy = 0; // DC2_ROW_SPLIT_FOLLOW
    coop::split::Ring::Game              followed;        // the first pane's word while it was in its game
    bool                                 stopped = false;
    std::FILE                           *log = nullptr;
    std::mutex                           lock; // (the reader's thread and the game's both write the log)
    std::unique_ptr<coop::split::Reader> reader;
};
SplitRow g_split_row;

void Say(const std::string &line) {
    SplitRow                   &row = g_split_row;
    std::lock_guard<std::mutex> hold(row.lock);
    if (row.log != nullptr) {
        std::fprintf(row.log, "row: %s\n", line.c_str());
        std::fflush(row.log);
    }
}

void Configure() {
    SplitRow &row = g_split_row;
    if (row.configured) {
        return;
    }
    row.configured = true;
    if (const char *until = std::getenv("DC2_ROW_SPLIT")) {
        row.read_until = std::atoll(until);
    }
    if (const char *slow = std::getenv("DC2_ROW_SPLIT_SLOW"); slow != nullptr && std::sscanf(slow, "%lld:%lld", &row.slow_ms, &row.slow_until) != 2) {
        row.slow_ms = 0;
    }
    if (const char *kill = std::getenv("DC2_ROW_SPLIT_KILL"); kill != nullptr && std::sscanf(kill, "v%d:%lld", &row.kill_view, &row.kill_frame) != 2 &&
                                                                 std::sscanf(kill, "%d:%lld", &row.kill_copy, &row.kill_frame) != 2) {
        row.kill_copy = 0;
    }
    if (const char *window = std::getenv("DC2_ROW_SPLIT_WINDOW");
        window != nullptr && std::sscanf(window, "%dx%d:%15s", &row.window_w, &row.window_h, row.window_layout) != 3) {
        row.window_w = 0;
    }
    if (const char *away = std::getenv("DC2_ROW_SPLIT_AWAY");
        away != nullptr && std::sscanf(away, "%d:%lld:%lld", &row.away_view, &row.away_from, &row.away_to) != 3) {
        row.away_view = -1;
    }
    if (const char *choices = std::getenv("DC2_ROW_SPLIT_LAYOUT")) {
        row.choices = choices;
    }
    if (const char *beside = std::getenv("DC2_ROW_SPLIT_BESIDE");
        beside != nullptr && std::sscanf(beside, "%d:%lld:%lld", &row.beside_copy, &row.beside_from, &row.beside_to) != 3) {
        row.beside_copy = 0;
    }
    if (const char *follow = std::getenv("DC2_ROW_SPLIT_FOLLOW")) {
        row.follow_copy = std::atoi(follow);
    }
    const char *log = std::getenv("DC2_ROW_LOG");
    if ((row.beside_copy > 0 || row.follow_copy > 0 || !row.choices.empty() || row.read_until >= 0 || row.kill_copy > 0 || row.window_w > 0) && log != nullptr) {
        row.log = std::fopen(log, "a");
    }
}

// The window of this row's session, a process of its own: this copy's exe and data, its own save folder, no row's switches of a game.
void StartWindow(const SplitRow &row) {
    const std::string session = std::getenv("DC2_SPLIT"), log = std::getenv("DC2_ROW_LOG");
    const std::string folder = log.substr(0, log.find_last_of("/\\")) + "\\window";
    int               count = 0;
    wchar_t         **words = CommandLineToArgvW(GetCommandLineW(), &count); // (__argv is null: the port's main is wmain)
    std::wstring      data;
    for (int i = 1; words != nullptr && i + 1 < count; i++) {
        data = std::wstring(words[i]) == L"--data" ? words[i + 1] : data;
    }
    LocalFree(words);
    wchar_t exe[MAX_PATH * 4] = L"";
    GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
    const std::wstring home = std::filesystem::path(folder).wstring();
    CreateDirectoryA(folder.c_str(), nullptr);
    std::wstring line = L"\"" + std::wstring(exe) + L"\" --headless --offscreen --data \"" + data + L"\" --save \"" + home + L"\\saves\" --window " +
                        std::to_wstring(row.window_w) + L"x" + std::to_wstring(row.window_h);
    SetEnvironmentVariableA("DC2_SPLIT_WINDOW", session.c_str());
    SetEnvironmentVariableA("DC2_SPLIT_PLAYERS", "0");
    SetEnvironmentVariableA("DC2_SPLIT_LAYOUT", row.window_layout);
    SetEnvironmentVariableA("DC2_SPLIT", nullptr);
    SetEnvironmentVariableA("DC2_ROW_LOG", nullptr);
    STARTUPINFOW        start{};
    PROCESS_INFORMATION made{};
    start.cb = sizeof start;
    const bool ok = CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, home.c_str(), &start, &made) != 0;
    SetEnvironmentVariableA("DC2_SPLIT_WINDOW", nullptr);
    SetEnvironmentVariableA("DC2_SPLIT", session.c_str());
    SetEnvironmentVariableA("DC2_ROW_LOG", log.c_str());
    if (ok) {
        CloseHandle(made.hThread);
        CloseHandle(made.hProcess);
    }
    Say("split: the window " + std::string(ok ? "started" : "did NOT start"));
}

void ChooseFrame(SplitRow &row, int view, long long frame) {
    for (std::size_t at = 0; at < row.choices.size(); at = row.choices.find(',', at) == std::string::npos ? row.choices.size() : row.choices.find(',', at) + 1) {
        int       of = -1;
        long long when = -1;
        char      key[16] = "";
        if (std::sscanf(row.choices.c_str() + at, "%d:%lld:%15[a-z0-9]", &of, &when, key) == 3 && of == view && when == frame) {
            const std::optional<coop::split::Layout> layout = coop::split::LayoutOf(key);
            const bool                               ok = layout && coop::split::ChooseLayout(*layout);
            Say("split: view " + std::to_string(view) + (ok ? " chose " : " could NOT choose ") + key + " at frame " + std::to_string(frame));
        }
    }
    if (const int now = static_cast<int>(coop::split::LayoutNow()); now != row.layout_seen) {
        row.layout_seen = now;
        Say("split: view " + std::to_string(view) + " reads the layout " + coop::split::LayoutKey(coop::split::LayoutNow()) + " at frame " + std::to_string(frame));
    }
}

// This copy the first pane of a ring of its own, no picture in it.
bool StandsBeside(SplitRow &row, std::uint32_t own) {
    if (row.beside == nullptr) {
        coop::split::Ring::Refused why = coop::split::Ring::Refused::kNone;
        std::uint64_t              theirs = 0;
        row.beside = coop::split::Ring::Open("beside" + std::to_string(own), 64, &why, &theirs);
        if (row.beside == nullptr || !row.beside->ClaimView(0, own)) {
            Say(std::string("split: no ring to stand in: ") + coop::split::Ring::Why(why));
            row.beside_copy = row.follow_copy = 0;
            return false;
        }
        coop::split::SetThisPane({row.beside.get(), 0});
    }
    return true;
}

void FollowFrame(SplitRow &row, long long frame) {
    const auto              own = static_cast<std::uint32_t>(GetCurrentProcessId());
    coop::split::Ring::Game now;
    if (!StandsBeside(row, own) || !row.beside->ReadGame(now) || now == row.followed) {
        return;
    }
    if (!now.typed.empty()) {
        row.followed = now;
        Say("split: the first pane is in the game " + now.typed + (now.by_code ? " by code" : " by address") + " at frame " + std::to_string(frame));
        return;
    }
    row.follow_copy = 0; // (it left: the other pane's turn)
    row.beside->ClaimView(1, own);
    row.beside->SetGame(row.followed);
    coop::split::SetThisPane({row.beside.get(), 1});
    Say("split: this copy is the second pane from frame " + std::to_string(frame));
}

void BesideFrame(SplitRow &row, long long frame) {
    const auto own = static_cast<std::uint32_t>(GetCurrentProcessId());
    if (!StandsBeside(row, own)) {
        return;
    }
    if (frame == row.beside_from || frame == row.beside_to) {
        row.beside->ClaimView(1, own);
        row.beside->SetLeft(1, frame == row.beside_to);
        Say("split: " + std::to_string(coop::split::PanesInMyWindow()) + " panes in this copy's window from frame " + std::to_string(frame));
    }
}

} // namespace

void coop::testhooks::SplitRowFrame(long long frame) {
    Configure();
    SplitRow &row = g_split_row;
    if (row.log == nullptr || frame < 0) {
        return;
    }
    const int copy = ThisCopy();
    const int view = coop::SplitViewRing() != nullptr ? coop::SplitViewIndex() : -1;
    if (copy == 1 && row.window_w > 0 && view >= 0) {
        StartWindow(row);
        row.window_w = 0;
    }
    if (copy == row.beside_copy) {
        BesideFrame(row, frame);
    }
    if (copy == row.follow_copy) {
        FollowFrame(row, frame);
    }
    if (view >= 0 && !row.choices.empty()) {
        ChooseFrame(row, view, frame);
    }
    if (view >= 0 && view == row.away_view && (frame == row.away_from || frame == row.away_to)) {
        coop::SplitViewRing()->SetLeft(view, frame == row.away_from);
        Say("split: view " + std::to_string(view) + (frame == row.away_from ? " away" : " back") + " at frame " + std::to_string(frame));
    }
    if (copy == 1 && row.read_until >= 0 && !row.stopped) {
        if (row.reader == nullptr && coop::SplitViewRing() != nullptr) {
            coop::split::ReaderOptions options;
            options.verify = std::getenv("DC2_SPLIT_VERIFY") != nullptr;
            options.heartbeat_only = coop::SwitchOn(coop::TestSwitch::kSplitHeartbeatOnly);
            row.reader = std::make_unique<coop::split::Reader>(*coop::SplitViewRing(), options, Say);
            row.reader->Start();
            Say("split: reading from frame " + std::to_string(frame) + (options.heartbeat_only ? " (heartbeat only)" : ""));
        }
        if (row.reader != nullptr && frame >= row.read_until) {
            row.reader->Stop();
            coop::split::ReaderOptions options;
            options.verify = std::getenv("DC2_SPLIT_VERIFY") != nullptr;
            if (row.slow_ms > 0) {
                options.period_ns = row.slow_ms * 1'000'000;
                row.read_until = row.slow_until;
                row.slow_ms = 0;
                Say("split: reading slower from frame " + std::to_string(frame));
                row.reader = std::make_unique<coop::split::Reader>(*coop::SplitViewRing(), options, Say);
                row.reader->Start();
            } else {
                row.stopped = true;
                Say("split: reading no more from frame " + std::to_string(frame));
            }
        }
    }
    if ((copy == row.kill_copy || (view >= 0 && view == row.kill_view)) && frame == row.kill_frame && coop::SplitViewRing() != nullptr) {
        Say("split: copy " + std::to_string(copy) + " killed at frame " + std::to_string(frame));
        coop::SplitViewRing()->Ending(coop::SplitViewIndex(), coop::split::NowNs());
        TerminateProcess(GetCurrentProcess(), 0);
    }
}
