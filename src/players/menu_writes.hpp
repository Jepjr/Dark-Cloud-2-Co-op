// menu_writes.hpp: what a menu writes into an item in place, as acts: a spectrum put into a weapon, a boiled fish, a new name (menu_writes.cpp). Jep, 2026-12-25.
#pragma once

#include <cstdint>

#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"

class CGameDataUsed;

namespace coop::writes {

// The acts' note: the item as the menu saw it, by its number (the place holds another by the act's tick: nothing is done), and the name written.
// A name's text is the writer's copy's: a boiled fish's is put together in that copy's language, and typed letters are that copy's.
struct WriteNote {
    static constexpr int kName = 32; // (the game takes a name under 32 bytes, CGameDataUsed::SetName; its last byte here stays zero)
    char                 name[kName] = {};
    std::int16_t         was = 0;
    std::int16_t         becomes = 0; // a weapon given another weapon's name becomes that weapon (the game's rule), 0: it stays what it is
};

PlayerAct FuseAct(const ActPlace &weapon, const CGameDataUsed &seen);
PlayerAct BoilAct(const ActPlace &place, const CGameDataUsed &fish);
PlayerAct NameAct(const ActPlace &place, int was, int becomes, const char *name);

// The act on its tick, in the player's pass: a its item, b the spectrum in the player's hand.
void Run(PlayerNo player, const PlayerAct &act, CGameDataUsed *a, CGameDataUsed *b);

} // namespace coop::writes
