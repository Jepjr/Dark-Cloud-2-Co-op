// menu_writes.hpp: what a menu writes in place, as acts: a spectrum put into a weapon, a boiled fish, a new name, and the marks that are each player's
// own (own_marks.hpp): its Ridepod's voice, a photo looked at (menu_writes.cpp). Jep, 2026-12-25.
#pragma once

#include <cstdint>

#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"

class CGameDataUsed;
struct USER_PICTURE_INFO;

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

PlayerAct VoiceAct(bool on);
// A photo of the album in a menu's view, as it lies there; nullptr: every one.
PlayerAct SeenAct(const USER_PICTURE_INFO *photo, int place);

// The player's own marks in place of the byte's set (own_marks.hpp), for its menu to read: what is another's alone reads as none. Only inside a part
// of the player's own, whose bytes are put back as it ends (view acts_view.cpp).
void ShowOwnMarks(PlayerNo player);
// Whether that address is such a mark's: its menu shows it unlike the world's on purpose.
bool IsOwnMark(const unsigned char *at);
// A save was loaded with nobody in a session: what player 1 has is everybody's, as the game alone asks and writes it.
void MarksOfOne();

// The two marks' acts on their tick.
void RunMark(PlayerNo player, const PlayerAct &act);

// The act on its tick, in the player's pass: a its item, b the spectrum in the player's hand.
void Run(PlayerNo player, const PlayerAct &act, CGameDataUsed *a, CGameDataUsed *b);

} // namespace coop::writes
