// open_tick.hpp: whether a pad read starts a tick or belongs to the one before it. Jep, 2026-12-31.
// A tick's work at its read (the tick's records, the hero loans: pads.cpp) is done once for each frame of the world on every copy. Beside a player's own
// menu a copy also runs loops of the menu alone, in which no frame ran: a read after one of those is still the tick's. A frame the world is held at has
// run as well, though nothing stepped in it: the next read starts a tick there as on a copy with no menu open. Before, it did not, and a friend's hero
// was lent two frames later on the copy whose menu was open than on the friend's own (DCO2-NEW-coop-loan-tick).
#pragma once

namespace coop {

struct OpenTick {
    bool beside_menu = false; // the tick's read was made while a player's own menu was open on this copy (the read just after its close is still beside it)
    bool held_ran = false;    // the tick's frame was a held one, and ran (HeldFrameRan)

    // stepped: the world has stepped since the tick's read. own_menu: a player's own menu is open on this copy now.
    bool Goes(bool stepped, bool own_menu) const {
        return !stepped && !held_ran && (own_menu || beside_menu);
    }
    void Starts(bool own_menu) {
        *this = OpenTick{own_menu, false};
    }
};

} // namespace coop
