// split_row.cpp: the split ring's row (debug\test\tests\test_split.py; s11-split-ring, M6 of plan.md stage 4). Jep, 2026-12-20.
// Both copies are views of one ring (DC2_SPLIT, present\split_view.cpp), and say their lines in their row log with "row: " before
// them. Test hook only: with no setting of its own set it returns at once.
//   DC2_ROW_SPLIT_KILL=<c>:<f>   copy c, at the end of its frame f, says in the ring that it ends now and kills itself (exit 0:
//                                no crash to the runner), as a player's copy ended from outside
//                                "v<view>:<f>": the copy that is that view (the views are taken as the copies come)
//   DC2_ROW_SPLIT_WINDOW=<w>x<h>:<layout>  copy 1 starts the split window (present\split_window.cpp) beside the row's two copies, at
//                                its first frame with a view: offscreen, no game in it, its panes the views that come; its log is under
//                                copy 1's folder, window\ (s11-split-window)
//   DC2_ROW_SPLIT_AWAY=<v>:<f1>:<f2>  from frame f1 to f2 view v's player is as one on another PC: its copy says it has left the window
// Frames are the copy's own from its start, or a made moment's row ticks (moment.cpp RowsFrame).
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <memory>
#include <string>

#include "coop/present/present.hpp"
#include "coop/split/ring.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

// LOCAL, lifetime: process. The row's own: nothing of the step reads it.
struct SplitRow {
    bool                                 configured = false;
    int                                  kill_copy = 0;
    int                                  kill_view = -1;
    int                                  window_w = 0, window_h = 0; // DC2_ROW_SPLIT_WINDOW
    char                                 window_layout[16] = "";
    int                                  away_view = -1; // DC2_ROW_SPLIT_AWAY
    long long                            away_from = -1, away_to = -1;
    long long                            kill_frame = -1;
    std::FILE                           *log = nullptr;
};
SplitRow g_split_row;

void Say(const std::string &line) {
    if (std::FILE *log = g_split_row.log; log != nullptr) {
        std::fprintf(log, "row: %s\n", line.c_str());
        std::fflush(log);
    }
}

void Configure() {
    SplitRow &row = g_split_row;
    if (row.configured) {
        return;
    }
    row.configured = true;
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
    const char *log = std::getenv("DC2_ROW_LOG");
    if ((row.kill_copy > 0 || row.kill_view >= 0 || row.window_w > 0 || row.away_view >= 0) && log != nullptr) {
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
    if (view >= 0 && view == row.away_view && (frame == row.away_from || frame == row.away_to)) {
        coop::SplitViewRing()->SetLeft(view, frame == row.away_from);
        Say("split: view " + std::to_string(view) + (frame == row.away_from ? " away" : " back") + " at frame " + std::to_string(frame));
    }
    if ((copy == row.kill_copy || (view >= 0 && view == row.kill_view)) && frame == row.kill_frame && coop::SplitViewRing() != nullptr) {
        Say("split: copy " + std::to_string(copy) + " killed at frame " + std::to_string(frame));
        coop::SplitViewRing()->Ending(coop::SplitViewIndex(), coop::split::NowNs());
        TerminateProcess(GetCurrentProcess(), 0);
    }
}
