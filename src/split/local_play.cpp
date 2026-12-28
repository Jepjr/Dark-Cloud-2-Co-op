// local_play.cpp: local_play.hpp. Jep, 2026-12-28.
#include "coop/split/local_play.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace coop::split {
namespace {

// LOCAL, lifetime: process. What this copy's lobby asked for its other players, and how far it is.
struct LocalPlay {
    std::optional<SplitAsk>  split, window;
    HandOver                 now = HandOver::kNone;
    std::vector<std::string> held;
    std::vector<LocalGame>   games;
    int                      copy = 1;
    bool                     own_split = false;
    bool                     ends = false; // this copy closes
};
LocalPlay g_local;

void Asked(const SplitAsk &ask, bool window) {
    for (const LocalPlayer &player : ask.players) {
        g_local.games.push_back({.seat = player.seat, .window = window, .pad = player.pad});
    }
}

} // namespace

void AskSplit(SplitAsk ask) {
    Asked(ask, false);
    g_local.split = std::move(ask);
    g_local.now = HandOver::kAsked;
}

std::optional<SplitAsk> TakeSplitAsk() { return std::exchange(g_local.split, std::nullopt); }
HandOver                HandOverNow() { return g_local.now; }
std::optional<SplitAsk> TakeOwnWindowAsk() { return std::exchange(g_local.window, std::nullopt); }

void SetHandOver(HandOver now) {
    g_local.now = now;
    if (now == HandOver::kFailed || now == HandOver::kNone) {
        g_local.split.reset();
        std::erase_if(g_local.games, [](const LocalGame &game) { return !game.window && game.pid == 0; });
    }
}

void AskOwnWindow(SplitAsk ask) {
    Asked(ask, true);
    if (g_local.window) { // (another player's, not begun yet)
        g_local.window->players.insert(g_local.window->players.end(), ask.players.begin(), ask.players.end());
    } else {
        g_local.window = std::move(ask);
    }
}

void SetOwnSplit(bool own) { g_local.own_split = own; }
bool OwnSplit() { return g_local.own_split; }

const std::vector<LocalGame> &LocalGames() { return g_local.games; }

void GameStarted(int seat, bool window, std::uint32_t pid) {
    const auto at = std::find_if(g_local.games.begin(), g_local.games.end(),
                                 [&](const LocalGame &game) { return game.seat == seat && game.window == window && game.pid == 0; });
    if (at != g_local.games.end() && pid == 0) {
        g_local.games.erase(at);
    } else if (at != g_local.games.end()) {
        at->pid = pid;
    }
}

void GameGone(std::uint32_t pid) {
    std::erase_if(g_local.games, [pid](const LocalGame &game) { return game.pid == pid; });
}

bool PaneGameThere(int seat) {
    return std::any_of(g_local.games.begin(), g_local.games.end(), [seat](const LocalGame &game) { return game.seat == seat && !game.window && !game.ends; });
}

bool AnyGameEnds() {
    return std::any_of(g_local.games.begin(), g_local.games.end(), [](const LocalGame &game) { return game.ends; });
}

void EndGames(bool windows_too) {
    for (LocalGame &game : g_local.games) {
        game.ends = game.ends || (!game.stays && (windows_too || !game.window));
    }
}

void EndPaneGame(int seat) {
    for (LocalGame &game : g_local.games) {
        game.ends = game.ends || (game.seat == seat && !game.window);
    }
}

void KeepGamesPlaying() {
    bool pane = false;
    for (LocalGame &game : g_local.games) {
        game.stays = !game.ends && game.pid != 0;
        pane = pane || (game.stays && !game.window);
    }
    if (pane) {
        EndThisCopy();
    }
}

void EndLocalPlay() {
    g_local.window.reset();
    std::erase_if(g_local.games, [](const LocalGame &game) { return game.pid == 0; });
    EndGames(true);
    SetHandOver(HandOver::kNone);
}

void EndThisCopy() { g_local.ends = true; }
bool ThisCopyEnds() { return g_local.ends; }

void SetCopyNumber(int number) { g_local.copy = number; }
int  CopyNumber() { return g_local.copy; }

void HoldPad(const std::string &path) {
    if (!path.empty() && !PadHeld(path)) {
        g_local.held.push_back(path);
    }
}

void LetPadGo(const std::string &path) { std::erase(g_local.held, path); }

bool PadHeld(const std::string &path) {
    return std::find(g_local.held.begin(), g_local.held.end(), path) != g_local.held.end() ||
           std::any_of(g_local.games.begin(), g_local.games.end(), [&path](const LocalGame &game) { return !path.empty() && game.pad == path; });
}

bool HandedSeat() {
    return std::getenv("DC2_LOCAL_JOIN") != nullptr;
}

bool PaneSeen() {
    const char *seen = std::getenv("DC2_LOCAL_SEEN");
    return HandedSeat() && seen != nullptr && *seen == '1';
}

bool OwnWindowSeat() {
    return std::getenv("DC2_LOCAL_WINDOW") != nullptr;
}

bool EndingPlaysHere() {
    if (HandedSeat() || OwnWindowSeat()) {
        EndThisCopy();
        return false;
    }
    return true;
}

} // namespace coop::split
