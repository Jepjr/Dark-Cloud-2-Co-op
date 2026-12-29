// may_play.cpp: may_play.hpp's one answer. Jep, 2026-12-28.
#include "coop/core/may_play.hpp"

namespace coop {

bool MayPlay(Character character, const Playing &game) {
    if (character == Character::Monica()) {
        return game.monica_met || game.in > 1; // (alone, the story begins with Max)
    }
    return character.Person().has_value(); // (the game's two heroes)
}

} // namespace coop
