// hand_over.cpp: this copy hands its picture to a split window it starts itself (local-seats). Jep, 2026-12-28. DC1's coop_split_view.ipp
// SplitStartSession on: the host starts with players on Split Screen, so a game starts for each of them and the one window; this copy's
// own window stays up, the lobby in it, till the session begins; then its renderer draws offscreen into the session's ring
// (split_view.cpp BecomeView, GoOffscreen), and once the split window shows the first of those pictures, this window is hidden under it.
// The first load is then across the split window, till every player's game is in its own (split_window.cpp AcrossNow).
// A Multiwindow player's own window is started here too, at once.
#include "coop/present/local_games.hpp"

#include <cstdlib>
#include <string>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/present/game_api.hpp"
#include "coop/present/present.hpp"
#include "coop/split/local_play.hpp"
#include "coop/split/ring.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: process. The split session this copy started.
struct HandingOver {
    int                 sessions = 0;
    std::vector<HANDLE> games; // the players' and, last, the window
    bool                offscreen = false;
    bool                hidden = false;
};
HandingOver g_handing;

void Begin(const split::SplitAsk &ask) {
    HandingOver      &h = g_handing;
    const std::string session = "h" + std::to_string(GetCurrentProcessId()) + "x" + std::to_string(++h.sessions);
    unsigned          views = 1;
    bool              ok = BecomeView(session);
    for (const split::LocalPlayer &player : ask.players) {
        if (ok) {
            views |= 1u << (player.seat - 1);
            SplitViewRing()->SetPad(player.seat - 1, player.pad);
            h.games.push_back(StartPlayerGame(session, ask, player));
            ok = h.games.back() != nullptr;
        }
    }
    if (ok) {
        h.games.push_back(StartSplitWindow(session, views));
        ok = h.games.back() != nullptr;
    }
    split::SetHandOver(ok ? split::HandOver::kStarting : split::HandOver::kFailed);
}

void GiveUp() {
    LogLine("local: the split screen is given up: this copy keeps its own window");
    if (SplitViewRing() != nullptr) {
        SplitViewRing()->Close(); // (each game and the window end by it)
    }
    for (HANDLE game : g_handing.games) {
        if (game != nullptr) {
            if (WaitForSingleObject(game, 2000) == WAIT_TIMEOUT) {
                TerminateProcess(game, 0);
            }
            CloseHandle(game);
        }
    }
    g_handing.games.clear();
    LeaveView();
    split::SetHandOver(split::HandOver::kNone);
}

} // namespace

bool OwnWindowStands() {
    return g_handing.offscreen && !g_handing.hidden;
}

void HandOverStep() {
    HandingOver &h = g_handing;
    if (const auto own = split::TakeOwnWindowAsk()) {
        for (const split::LocalPlayer &player : own->players) {
            if (HANDLE window = StartOwnWindow(own->join, player)) {
                AllowSetForegroundWindow(GetProcessId(window));
                CloseHandle(window);
            }
        }
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); // (two windows, one in front: each player's controller is heard in its own)
    }
    if (const auto ask = split::TakeSplitAsk()) {
        Begin(*ask);
    }
    const split::HandOver now = split::HandOverNow();
    if (now == split::HandOver::kStarting) {
        for (HANDLE game : h.games) {
            if (WaitForSingleObject(game, 0) == WAIT_OBJECT_0) {
                LogLine("local: a game or the window ended before the session began");
                split::SetHandOver(split::HandOver::kFailed); // (the lobby says so: local_seats.cpp Starting)
                break;
            }
        }
    } else if (now == split::HandOver::kFailed && !h.offscreen) {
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
