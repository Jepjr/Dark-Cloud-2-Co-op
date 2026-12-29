// gear_stays.hpp: which acts move what a hero wears (late-yes-gear): refused while a trade that may be made elsewhere takes the hero as it is
// (trade.hpp GearStays). Game-free: players-selftest. Jep, 2026-12-29.
#pragma once

#include "coop/players/player_table.hpp"

namespace coop::gear {

// Whether an act names a place a hero wears something in: gear moved, spent, sold or built up there. A landing names none: it finds the bag instead
// (acts.cpp Land).
inline bool OnHero(const ActPlace &place) {
    return place.kind == ActPlaceKind::kEquip || place.kind == ActPlaceKind::kActiveItem || place.kind == ActPlaceKind::kRoboPart;
}
inline bool MovesGear(const PlayerAct &act) {
    return OnHero(act.a) || OnHero(act.b) || OnHero(act.c);
}

} // namespace coop::gear
