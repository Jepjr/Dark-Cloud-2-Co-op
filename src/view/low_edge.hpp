// low_edge.hpp: what stands at the foot of the screen stands at the foot of a pane taller than 4:3 too (DCO2-NEW-coop-low-to-the-edge; mockups 1229, 08
// and 09). The port centres the game's 4:3 frame in a taller pane, and moves the panels at the top to the pane's own top edge, but nothing at the foot:
// the big enemy's bar, the MoonFalls clock, the bottom line, the help line, a floor's title and the photo's words stood a sixth of a side by side pane
// too high. One rule: while the pane shows more than the frame, what the game draws there in the frame's lower half goes to the pane's bottom edge (DC1's
// game has the same for its weapon panel: gameloop.cpp kStatusAnchor, bottom_from 240). Here too: the places of a fallen player's box over them.
// Game-free: built into the selftest (debug\build\selftest\low-edge-selftest.cpp). Jep, 2026-12-29.
#pragma once

namespace coop {

// The frame's line from which a piece is one of its foot. A piece goes by its middle.
constexpr float LowFrom(float frame_h) {
    return frame_h * 0.5f;
}
// Whether the foot moves: only a pane that shows more than the frame above and below. (With another UI size the port's anchor would move it on a whole
// screen as well: there nothing may change.)
constexpr bool LowMoves(float visible_h, float frame_h) {
    return visible_h > frame_h + 0.5f;
}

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

// CONST. The small line's own top and height (ClsMes in window mode 7: 0.95 of the way down); our notice stands kLineUp over it, clear of the game's own,
// and while the box is up over the choices: the prompt is where it was.
inline constexpr int kSmallTop = 433, kSmallH = 24, kLineUp = 26, kOverChoices = 4;
constexpr int        NoticeUp(bool box, float choices_top) {
    return box ? kSmallTop + kSmallH + kOverChoices - static_cast<int>(choices_top) : kLineUp;
}

} // namespace coop
