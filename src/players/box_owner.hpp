// box_owner.hpp: whose each number of the game's monster box is while players are apart. Jep, 2026-12-28.
// The box is the save's: one for everybody, whoever is played. Together there is one box and one step. Apart, each group has its copy, what
// changed in it is told by the cell (sync-world tell.cpp), and a cell has one owner, asked alike by who tells it and by who hears it:
//   a record somebody plays is that player's, whole;
//   of any other the life is Monica's player's, who alone turns into it in the plain game (else a cure in one place would heal the form she
//   fights in elsewhere), and the rest is whoever's changed it: the newest.
// Before, every cell was Monica's player's: what anyone else changed was told to nobody and refused where it was heard. DC1 has no such box;
// its rule for an ally's numbers is followed, one owner each (its words are the hero cells', world_word.hpp).
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

namespace coop::box {

inline constexpr int kRecordCells = 0xBC / 4; // four bytes each; checked against the game's (sync-world words.cpp)
inline constexpr int kLifeCell = 16 / 4;      // the life left

// The character a record is played as: the first ones of the box, in the box's order; nothing: nobody can be it.
constexpr std::optional<Character> CharacterAt(int record) {
    return record < 0 ? std::nullopt : Character::FromNumber(Character::kHeroes + record);
}

// The cell's owner; nothing: whoever changed it. keeper(character): the player who plays it, or nothing.
template <class Keeper> std::optional<PlayerNo> OwnerOf(int cell, Keeper keeper) {
    const std::optional<Character> character = CharacterAt(cell / kRecordCells);
    if (const std::optional<PlayerNo> plays = character ? keeper(*character) : std::nullopt) {
        return plays;
    }
    return cell % kRecordCells == kLifeCell ? keeper(Character::Monica()) : std::nullopt;
}

// Whether a cell heard from that player goes in.
template <class Keeper> bool Takes(int cell, PlayerNo from, Keeper keeper) {
    const std::optional<PlayerNo> owner = OwnerOf(cell, keeper);
    return !owner || *owner == from;
}

// Every cell that differs, told as its teller's: its owner's, else that of `here`, a player of the group it changed in. cells: the box's
// count of them; now, was: a cell's value by its number.
template <class Now, class Was, class Keeper, class Say> void Tell(int cells, Now now, Was was, PlayerNo here, Keeper keeper, Say say) {
    for (int cell = 0; cell < cells; ++cell) {
        if (const auto value = now(cell); value != was(cell)) {
            say(OwnerOf(cell, keeper).value_or(here), cell, value);
        }
    }
}

} // namespace coop::box
