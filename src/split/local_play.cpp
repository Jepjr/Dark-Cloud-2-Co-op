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
    int                      copy = 1;
};
LocalPlay g_local;

} // namespace

void AskSplit(SplitAsk ask) {
    g_local.split = std::move(ask);
    g_local.now = HandOver::kAsked;
}

std::optional<SplitAsk> TakeSplitAsk() { return std::exchange(g_local.split, std::nullopt); }
HandOver                HandOverNow() { return g_local.now; }
void                    SetHandOver(HandOver now) { g_local.now = now; }
void                    AskOwnWindow(SplitAsk ask) { g_local.window = std::move(ask); }
std::optional<SplitAsk> TakeOwnWindowAsk() { return std::exchange(g_local.window, std::nullopt); }

void SetCopyNumber(int number) { g_local.copy = number; }
int  CopyNumber() { return g_local.copy; }

void HoldPad(const std::string &path) {
    if (!path.empty() && !PadHeld(path)) {
        g_local.held.push_back(path);
    }
}

void LetPadGo(const std::string &path) { std::erase(g_local.held, path); }

bool PadHeld(const std::string &path) {
    return std::find(g_local.held.begin(), g_local.held.end(), path) != g_local.held.end();
}

bool HandedSeat() {
    return std::getenv("DC2_LOCAL_JOIN") != nullptr;
}

} // namespace coop::split
