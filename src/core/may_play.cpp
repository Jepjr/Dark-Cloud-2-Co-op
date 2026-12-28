// may_play.cpp: may_play.hpp's one answer. Jep, 2026-12-28.
#include "coop/core/may_play.hpp"

namespace coop {

bool MayPlay(Character character) {
    return character.Person().has_value(); // (the game's two heroes)
}

} // namespace coop
