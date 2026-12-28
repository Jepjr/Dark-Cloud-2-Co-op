// may_play.hpp: who may be played (count-is-a-variable). Jep, 2026-12-28. One question, MayPlay, and what follows from it: how many may be, and the
// one a pick moves to. The seats a game has, the lobby's picks and the character a comer gets without one all ask here; none lists them
// itself (before, the seats counted the heroes and the free characters were a list by hand: a third player was seated with nobody to play).
// The same on every copy of a session: the step asks it too (players roster.cpp FreeCharacter).
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

namespace coop {

// Whether a player may play this character in this game (may_play.cpp: Max and Monica).
bool MayPlay(Character character);

// The same of a pick's number, as the lobby and the wire have it; -1 (none yet) may not.
inline bool MayPlay(int number) {
    const std::optional<Character> character = Character::FromNumber(number);
    return character && MayPlay(*character);
}
inline int PlayableCount() {
    int count = 0;
    for (int number = 0; number < Character::kCount; ++number) {
        count += MayPlay(number) ? 1 : 0;
    }
    return count;
}
// The next number that may be played from `number` in the way `step` goes (1 or -1), round the end; from -1 up the first. `number` itself: no other.
inline int NextPlayable(int number, int step) {
    int at = number;
    for (int tries = 0; tries < Character::kCount; ++tries) {
        at = (at + step + Character::kCount) % Character::kCount;
        if (MayPlay(at)) {
            return at;
        }
    }
    return number;
}

} // namespace coop
