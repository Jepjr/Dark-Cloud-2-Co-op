// may_play.cpp: may_play.hpp's one answer. Jep, 2026-12-28.
#include "coop/core/may_play.hpp"

namespace coop {
namespace {
// LOCAL, lifetime: process. Set once at the copy's start (GameAnswersMayPlay, from PlayersStart), the same on every copy.
bool (*g_game_lets)(Character) = nullptr;
} // namespace

void GameAnswersMayPlay(bool (*lets)(Character)) {
    g_game_lets = lets;
}

bool MayPlay(Character character, const Playing &game) {
    if (character == Character::Monica()) {
        return game.monica_met || game.in > 1; // (alone, the story begins with Max)
    }
    return character.Person().has_value() || (g_game_lets != nullptr && g_game_lets(character)); // (the game's two heroes; of any other the game is asked)
}

} // namespace coop
