// way_ahead.hpp: when a way out asked at its menu's YES is gone by (DCO2-NEW-coop-powder-frames). Jep, 2026-12-28.
// The menu fades for some twenty frames after the YES. The ask goes out at its start, so the link has answered it (the players parted, its price paid)
// when the menu shuts, and its player goes on that very frame, as alone. Asked at the shut, the frames of the answer were waited for after it.
// Game-free: players-selftest.cpp, WayAheadSelftest.
#pragma once

namespace coop {

struct MenuShut {
    bool ahead = false; // asked at the YES, and by the group's frames the menu has not shut yet
    bool alone = false; // no other copy steps this place any more: this copy's own menu says when, with no frames between
    bool fades = false; // this copy: that menu is still open, or only its frame ran in this loop (the world's next one goes)
};

// Whether a way out the link has answered with "goes" is gone by now. Several copies that go together do it by the group's frames alone.
constexpr bool GoesNow(const MenuShut &now) {
    return !now.ahead || (now.alone && !now.fades);
}

// Whether that way ends the world's hold on this copy. Alone, its player's own menu held the world, and by the frames it does so for the input delay
// after the shut: a held frame leaves the loop before its way out is come to, so without this the leaver stood those frames all the same.
constexpr bool GoesHeld(const MenuShut &now) {
    return now.ahead && now.alone && GoesNow(now);
}

} // namespace coop
