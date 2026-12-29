// countdown.cpp: the clock an event counts down (the palace's falling moon, EdEventInfo.stopwatch_limit) goes down once in each step of the floor, never
// in a draw (DCO2-NEW-coop-small-roots). Jep, 2026-12-29. The game counts it where it draws it (EventTimeDraw, event_func.cpp), and its monster reads it
// in its step (moon.luau:114). A copy draws a standing world too (a question over a held frame, another player's save screen), so there a draw is no
// step's. The game's two lines run unchanged (EventTimeCount), after the monsters have thought: the draw after it shows the number it always showed.
#include "coop/seam/coop_seam.hpp"
#include "coop/state/game_api.hpp"

namespace {
using Count = void (*)(std::uint64_t &elapsed);

// CONST: the game's own two lines, handed in as a place's events begin (EdEventMapInit), so before its first step; the same on every copy of a build.
Count g_countdown_count = nullptr;
} // namespace

void CoopSeamCountdownReady(void (*count)(std::uint64_t &elapsed)) {
    g_countdown_count = count;
}

void CoopSeamCountdownDraw(void (*)(std::uint64_t &elapsed), std::uint64_t &elapsed) {
    elapsed = static_cast<std::uint64_t>(EdEventInfo.stopwatch_limit);
}

void CoopSeamCountdownStep() {
    if (g_countdown_count != nullptr && EdEventInfo.stopwatch_start != 0 && EdEventInfo.stopwatch_style == EVENT_STOPWATCH_STYLE_COUNTDOWN) {
        std::uint64_t elapsed = 0;
        g_countdown_count(elapsed);
    }
}
