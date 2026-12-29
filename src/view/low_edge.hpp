// low_edge.hpp: what stands at the foot of the screen stands at the foot of a pane taller than 4:3 too (DCO2-NEW-coop-low-to-the-edge; mockups 1229, 08
// and 09). The port centres the game's 4:3 frame in a taller pane, and moves the panels at the top to the pane's own top edge, but nothing at the foot:
// the big enemy's bar, the MoonFalls clock, the bottom line, the help line, a floor's title and the photo's words stood a sixth of a side by side pane
// too high. One rule: while the pane shows more than the frame, what the game draws there in the frame's lower half goes to the pane's bottom edge (DC1's
// game has the same for its weapon panel: gameloop.cpp kStatusAnchor, bottom_from 240). Here too: the places of a fallen player's box over them.
// And where the picture is wider than the frame, a pane's or a whole screen's (the owner, 12-29), what of it belongs to a side stands at that side, as the
// panels over it do: the bar, the countdown, the camera's words. A line in the middle stays there. A 4:3 screen is as it was.
// Game-free: built into the selftest (debug\build\selftest\low-edge-selftest.cpp). Jep, 2026-12-29.
#pragma once

#include <optional>

namespace coop {

// The frame's line from which a piece is one of its foot. A piece goes by its middle.
constexpr float LowFrom(float frame_h) {
    return frame_h * 0.5f;
}
// Whether the foot moves down: only a pane that shows more than the frame above and below. (With another UI size the port's anchor would move it on a
// whole screen as well: up and down nothing may change there.)
constexpr bool LowMoves(float visible_h, float frame_h) {
    return visible_h > frame_h + 0.5f;
}

// Whether the sides move: a pane or a whole screen that shows more than the frame left and right.
constexpr bool SidesMove(float visible_w, float frame_w) {
    return visible_w > frame_w + 0.5f;
}
// How near the frame's middle a piece's own middle is while it is a centred line, of no side.
inline constexpr float kCentred = 20.0f; // CONST

// CONST. The fallen player's box, in the game's 2D space (512 by 480), 20 units over where the game's own defeat message stands (348): its foot is clear
// of the clock (from 411) and its prompt of the enemy's bar (from 447). Over it the choices' window, a row higher with the third choice.
inline constexpr int   kDefeatTop = 328, kPromptUp = 17;
inline constexpr float kChoicesH = 103.0f, kChoicesGap = 1.0f, kChoicePitch = 24.0f;
constexpr float        ChoicesHigh(bool third) {
    return kChoicesH + (third ? kChoicePitch : 0.0f);
}
constexpr float ChoicesTop(float defeat_top, bool third) {
    return defeat_top - kChoicesGap - ChoicesHigh(third);
}

// The top of the MoonFalls countdown, its label's (event_func.cpp EventTimeDraw), by the place its script gives it.
constexpr float ClockTop(int stopwatch_y) {
    return static_cast<float>(stopwatch_y - 0x18 + 0x40);
}

// Its left end, the longest label's (the Italian and French ones start 28 before the numbers), `aside` units further right where the sides moved.
constexpr float ClockLeft(int stopwatch_x, float aside) {
    return static_cast<float>(stopwatch_x - 28) + aside;
}

// CONST. The small line's own top and height (ClsMes in window mode 7: 0.95 of the way down); our notice stands kLineUp over it, clear of the game's own,
// and over what else it would meet there, by its top: the fallen player's choices (the prompt is where the notice was), or the countdown.
inline constexpr int kSmallTop = 433, kSmallH = 24, kLineUp = 26, kNoticeGap = 4;
constexpr int        NoticeUp(std::optional<float> over) {
    return over ? kSmallTop + kSmallH + kNoticeGap - static_cast<int>(*over) : kLineUp;
}

// The countdown's top where a notice of that width, in the middle of the frame, would run into it; nothing: they are clear of each other.
constexpr std::optional<float> ClockMet(float notice_w, float frame_w, float clock_left, float clock_top) {
    return (frame_w + notice_w) * 0.5f > clock_left ? std::optional(clock_top) : std::nullopt;
}

} // namespace coop
