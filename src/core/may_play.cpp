// may_play.cpp: may_play.hpp's one answer. Jep, 2026-12-28.
#include "coop/core/may_play.hpp"

namespace coop {
namespace {
// LOCAL, lifetime: process. Set once at the copy's start (GameAnswersMayPlay, from PlayersStart), the same on every copy.
bool (*g_game_lets)(Character) = nullptr;
int (*g_game_monster)(Character) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersMonster).
WornItems (*g_game_worn)(Character) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersWorn).
} // namespace

void GameAnswersMonster(int (*monster)(Character)) {
    g_game_monster = monster;
}

int GamesMonster(Character character) {
    return character.Person() || g_game_monster == nullptr ? kNoMonster : g_game_monster(character);
}

void GameAnswersWorn(WornItems (*worn)(Character)) {
    g_game_worn = worn;
}

WornItems GamesWorn(Character character) {
    return !character.Person() || g_game_worn == nullptr ? kWornUnknown : g_game_worn(character);
}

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
