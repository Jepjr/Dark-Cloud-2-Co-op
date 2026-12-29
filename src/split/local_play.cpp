// local_play.cpp: local_play.hpp. Jep, 2026-12-28.
#include "coop/split/local_play.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <utility>

namespace coop::split {
namespace {

// LOCAL, lifetime: process. What this copy's lobby asked for its other players, and how far it is.
struct LocalPlay {
    std::optional<SplitAsk>  split, window;
    HandOver                 now = HandOver::kNone;
    std::vector<std::string> held;
    std::string              own_pad; // this copy's own player's controller, claimed
    std::vector<LocalGame>   games;
    int                      copy = 1;
    bool                     own_split = false;
    bool                     ends = false; // this copy closes
};
LocalPlay g_local;

// A controller nobody here has any more is any window's to take.
void Settle(const std::string &pad) {
    if (!pad.empty() && pad != g_local.own_pad && !PadHeld(pad)) {
        PadClaims().Free(pad, GetCurrentProcessId());
    }
}

std::string RunsKey(std::uint32_t pid) { return "window " + std::to_string(pid); }

// Games asked for that will not start, out of the list.
template <class Which> void Drop(const Which &which) {
    std::vector<LocalGame> gone;
    std::copy_if(g_local.games.begin(), g_local.games.end(), std::back_inserter(gone), which);
    std::erase_if(g_local.games, which);
    for (const LocalGame &game : gone) {
        Settle(game.pad);
    }
}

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
        Drop([](const LocalGame &game) { return !game.window && game.pid == 0; });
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

std::optional<OwnWindow> OwnWindowNow(const std::string &pad) {
    for (const LocalGame &game : g_local.games) {
        if (game.window && game.pad == pad) {
            return game.pid != 0 && PadClaims().OwnerOf(RunsKey(game.pid)) == game.pid ? OwnWindow::kStarted : OwnWindow::kAsked;
        }
    }
    return std::nullopt;
}

void SayOwnWindowRuns(std::uint32_t pid) {
    PadClaims().Claim(RunsKey(pid), pid);
}

void SetOwnSplit(bool own) { g_local.own_split = own; }
bool OwnSplit() { return g_local.own_split; }

const std::vector<LocalGame> &LocalGames() { return g_local.games; }

void GameStarted(int seat, bool window, std::uint32_t pid) {
    const auto at = std::find_if(g_local.games.begin(), g_local.games.end(),
                                 [&](const LocalGame &game) { return game.seat == seat && game.window == window && game.pid == 0; });
    if (at == g_local.games.end()) {
        return;
    }
    const std::string pad = at->pad;
    if (pid == 0) {
        g_local.games.erase(at);
        Settle(pad);
    } else {
        at->pid = pid;
        PadClaims().Hand(pad, GetCurrentProcessId(), pid);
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
    Drop([](const LocalGame &game) { return game.pid == 0; });
    EndGames(true);
    SetHandOver(HandOver::kNone);
}

void EndThisCopy() { g_local.ends = true; }
bool ThisCopyEnds() { return g_local.ends; }

void SetCopyNumber(int number) { g_local.copy = number; }
int  CopyNumber() { return g_local.copy; }

std::uint32_t OwnPid() { return GetCurrentProcessId(); }

PcClaims &PadClaims() {
    static PcClaims claims([] { // LOCAL, lifetime: process. Every copy this one starts reads the same table: its name goes with their environment (DC1 Claims)
        constexpr char kName[] = "DC2_PAD_CLAIMS";
        char           name[96] = "";
        const DWORD    size = GetEnvironmentVariableA(kName, name, sizeof name);
        if (size == 0 || size >= sizeof name) {
            const std::string made = "dc2coop-claims-" + std::to_string(GetCurrentProcessId());
            SetEnvironmentVariableA(kName, made.c_str());
            return made;
        }
        return std::string(name);
    }());
    return claims;
}

bool PadElsewhere(const std::string &path) {
    const std::uint32_t owner = path.empty() ? 0 : PadClaims().OwnerOf(path);
    return owner != 0 && owner != GetCurrentProcessId();
}

void OwnPad(const std::string &path) {
    if (path == g_local.own_pad) {
        return;
    }
    const std::string was = std::exchange(g_local.own_pad, std::string());
    Settle(was);
    if (!path.empty() && PadClaims().Claim(path, GetCurrentProcessId())) { // (another's still: asked again)
        g_local.own_pad = path;
    }
}

bool HoldPad(const std::string &path) {
    if (path.empty() || PadHeld(path)) {
        return true;
    }
    if (!PadClaims().Claim(path, GetCurrentProcessId())) {
        return false;
    }
    g_local.held.push_back(path);
    return true;
}

void LetPadGo(const std::string &path) {
    std::erase(g_local.held, path);
    Settle(path);
}

bool PadHeld(const std::string &path) {
    return std::find(g_local.held.begin(), g_local.held.end(), path) != g_local.held.end() ||
           std::any_of(g_local.games.begin(), g_local.games.end(), [&path](const LocalGame &game) { return !path.empty() && game.pad == path; });
}

std::string FolderKey(const std::filesystem::path &folder) {
    std::error_code   error;
    std::u8string     text = std::filesystem::absolute(folder, error).lexically_normal().generic_u8string();
    while (text.size() > 1 && text.back() == u8'/') {
        text.pop_back();
    }
    std::string key(text.begin(), text.end());
    std::transform(key.begin(), key.end(), key.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return key;
}

std::optional<std::filesystem::path> TakeSeatFolder(PcClaims &claims, const std::filesystem::path &beside, int seat, std::uint32_t pid) {
    for (int n = seat; n <= kSeatFolders; n = std::max(n, kMaxPlayers) + 1) {
        const std::filesystem::path folder = (beside / ("local-p" + std::to_string(n))).lexically_normal();
        const std::string           key = FolderKey(folder);
        if (claims.OwnerOf(key) == 0 && claims.Claim(key, pid)) { // (this copy's own is in use too)
            return folder;
        }
    }
    return std::nullopt;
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
