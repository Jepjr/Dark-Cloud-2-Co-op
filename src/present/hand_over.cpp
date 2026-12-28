// hand_over.cpp: this copy hands its picture to a split window it starts itself (local-seats). Jep, 2026-12-28. DC1's coop_split_view.ipp
// SplitStartSession on: the host starts with players on Split Screen, so a game starts for each of them and the one window; this copy's
// own window stays up, the lobby in it, till the session begins; then its renderer draws offscreen into the session's ring
// (split_view.cpp BecomeView, GoOffscreen), and once the split window shows the first of those pictures, this window is hidden under it.
// The first load is then across the split window, till every player's game is in its own (split_window.cpp AcrossNow).
// A Multiwindow player's own window is started here too, at once.
// In play it is the same, asked by the Multiplayer page's lobby as the new player is ready, the session begun already (local_seats.cpp).
// The split window stays when its session ends, this copy's title across it (DC1 SplitHostQuits, DCO-314), and the next split comes to it.
#include "coop/present/local_games.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/present/game_api.hpp"
#include "coop/present/present.hpp"
#include "coop/split/local_play.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"

namespace coop {
namespace {

constexpr std::int64_t kEndNs = 2'000'000'000; // CONST. How long a game whose session is over here has to close itself

// A game this copy started for a player here (split::LocalGame has whose it is).
struct Started {
    HANDLE        process = nullptr;
    std::uint32_t pid = 0;
    std::int64_t  ends_ns = 0; // when it was seen to be over here, 0 not yet
};

// LOCAL, lifetime: process. The split window this copy started, and the games of the players here.
struct HandingOver {
    int                  sessions = 0;
    std::string          session; // the split window's, once this copy's picture is in it: the next game's players come to that window
    std::vector<Started> games;
    unsigned             starting = 0; // the seats of the split asked last, a bit each
    HANDLE               window = nullptr;
    HANDLE               job = nullptr; // the players' own windows close with this copy, however it ends (DC1 netplay_local.cpp)
    bool                 offscreen = false;
    bool                 hidden = false;
};
HandingOver g_handing;

bool Keep(const split::LocalPlayer &player, bool window, HANDLE process) {
    const std::uint32_t pid = process != nullptr ? GetProcessId(process) : 0;
    split::GameStarted(player.seat, window, pid);
    if (process != nullptr) {
        g_handing.games.push_back({process, pid});
    }
    return process != nullptr;
}

void Begin(const split::SplitAsk &ask) {
    HandingOver &h = g_handing;
    bool         ok = true;
    if (!h.offscreen && h.window == nullptr) { // (asked again before this copy's picture is in it: to the same window)
        h.session = "h" + std::to_string(GetCurrentProcessId()) + "x" + std::to_string(++h.sessions);
        ok = BecomeView(h.session);
        split::SetOwnSplit(ok);
    }
    unsigned views = 1;
    h.starting = 0;
    const int panes = std::max(1, split::PanesInMyWindow()) + static_cast<int>(ask.players.size());
    for (const split::LocalPlayer &player : ask.players) {
        if (ok) {
            views |= 1u << (player.seat - 1);
            h.starting |= 1u << (player.seat - 1);
            SplitViewRing()->SetPad(player.seat - 1, player.pad);
            ok = Keep(player, false, StartPlayerGame(h.session, ask, player, panes));
        }
    }
    if (ok && !h.offscreen && h.window == nullptr) {
        h.window = StartSplitWindow(h.session, views);
        ok = h.window != nullptr;
    }
    split::SetHandOver(ok ? split::HandOver::kStarting : split::HandOver::kFailed);
}

// The split did not start, or its session ended before this copy's picture was in it: this copy keeps its own window.
void GiveUp() {
    LogLine("local: the split screen is given up: this copy keeps its own window");
    HandingOver &h = g_handing;
    split::EndGames(false);
    if (SplitViewRing() != nullptr) {
        SplitViewRing()->Close(); // (each game and the window end by it)
    }
    if (h.window != nullptr) {
        if (WaitForSingleObject(h.window, 2000) == WAIT_TIMEOUT) {
            TerminateProcess(h.window, 0);
        }
        CloseHandle(std::exchange(h.window, nullptr));
    }
    LeaveView();
    split::SetOwnSplit(false);
}

// Each game started here till its process is gone: its controller is free from then on. One whose session is over here is closed, by us when
// it has not closed itself (DC1 NetplayLocalCloseWindows). True: a pane's game ended that nobody had ended, one of the
// split asked last (another player's quit while one more comes in is no failed start).
bool WatchGames() {
    bool               lost = false;
    const std::int64_t now = split::NowNs();
    std::erase_if(g_handing.games, [&](Started &game) {
        const auto &all = split::LocalGames();
        const auto  its = std::find_if(all.begin(), all.end(), [&](const split::LocalGame &each) { return each.pid == game.pid; });
        const bool  ends = its == all.end() || its->ends;
        if (WaitForSingleObject(game.process, 0) == WAIT_OBJECT_0) {
            LogLine("local: a game started here is gone (pid %u): its controller is free", game.pid);
            lost = lost || (!ends && !its->window && (g_handing.starting >> (its->seat - 1) & 1u) != 0);
            split::GameGone(game.pid);
            CloseHandle(game.process);
            return true;
        }
        if (ends && game.ends_ns == 0) {
            game.ends_ns = now;
        } else if (ends && now - game.ends_ns > kEndNs) {
            LogLine("local: a game started here is closed, its session over (pid %u)", game.pid);
            TerminateProcess(game.process, 0); // (gone at a next look)
            game.ends_ns = now;
        }
        return false;
    });
    return lost;
}

void OpenOwnWindow(const split::SplitAsk &ask, const split::LocalPlayer &player) {
    HandingOver &h = g_handing;
    if (h.job == nullptr) {
        h.job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(h.job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
    }
    HANDLE window = StartOwnWindow(ask, player);
    if (Keep(player, true, window)) {
        if (!ask.elsewhere) { // (at a joining PC it plays on without this copy: DC1 DCO-586)
            AssignProcessToJobObject(h.job, window);
        }
        AllowSetForegroundWindow(GetProcessId(window));
    }
}

} // namespace

bool OwnWindowStands() {
    return g_handing.offscreen && !g_handing.hidden;
}

void HandOverStep() {
    HandingOver &h = g_handing;
    const bool   lost = WatchGames();
    if (!split::AnyGameEnds()) { // (a seat's next game takes its view, its folder and its controller once the one before is gone)
        if (const auto own = split::TakeOwnWindowAsk()) {
            for (const split::LocalPlayer &player : own->players) {
                OpenOwnWindow(*own, player);
            }
            SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); // (two windows, one in front: each player's controller is heard in its own)
        }
        if (const auto ask = split::TakeSplitAsk()) {
            Begin(*ask);
        }
    }
    const split::HandOver now = split::HandOverNow();
    if (now == split::HandOver::kStarting) {
        if (lost || (!h.offscreen && WaitForSingleObject(h.window, 0) == WAIT_OBJECT_0)) {
            LogLine("local: a game or the window ended before the session began");
            split::SetHandOver(split::HandOver::kFailed); // (the lobby says so: local_seats.cpp Starting)
        }
    } else if (!h.offscreen && split::OwnSplit() && (now == split::HandOver::kFailed || now == split::HandOver::kNone)) {
        GiveUp();
    } else if (now == split::HandOver::kBegun && !h.offscreen && SplitViewRing() != nullptr && SplitViewRing()->WindowPid() != 0 && !gfx::InFrame() &&
               !gfx::detail::RecordingCalls()) {
        AllowSetForegroundWindow(SplitViewRing()->WindowPid());
        GoOffscreen();
        h.offscreen = true;
    } else if (h.offscreen && !h.hidden && SplitViewRing() != nullptr && SplitViewRing()->Up()) {
        h.hidden = true;
        SDL_Window *own = WindowHandle();
        SDL_HideWindow(own);
        SDL_SetWindowFullscreen(own, false); // (a fullscreen or maximized window takes no pane's size)
        SDL_RestoreWindow(own);
        SDL_HideWindow(own);
        LogLine("local: the split window is up: this copy's own window is hidden");
    }
}

} // namespace coop
