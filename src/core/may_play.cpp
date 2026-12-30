// may_play.cpp: may_play.hpp's one answer. Jep, 2026-12-28.
#include "coop/core/may_play.hpp"

namespace coop {
namespace {
// LOCAL, lifetime: process. Set once at the copy's start (GameAnswersMayPlay, from PlayersStart), the same on every copy.
bool (*g_game_lets)(Character) = nullptr;
int (*g_game_monster)(Character) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersMonster).
WornItems (*g_game_worn)(Character) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersWorn).
std::vector<OutfitBox> (*g_game_boxes)(Character) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersOutfit).
std::string (*g_game_worn_name)(Character, int, const WornItems &) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersOutfit).
bool (*g_game_may_change)(Character, int, const Wearer &) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersOutfit).
bool (*g_game_step)(Character, int, int, const Wearer &) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersOutfit).
WornItems (*g_game_after)(Character, int, int, const Wearer &, const WornItems &) = nullptr; // LOCAL, lifetime: process. As g_game_lets (GameAnswersOutfit).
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

void GameAnswersOutfit(std::vector<OutfitBox> (*boxes)(Character), std::string (*worn)(Character, int, const WornItems &), bool (*may)(Character, int, const Wearer &),
                       bool (*step)(Character, int, int, const Wearer &), WornItems (*after)(Character, int, int, const Wearer &, const WornItems &)) {
    g_game_boxes = boxes;
    g_game_worn_name = worn;
    g_game_may_change = may;
    g_game_step = step;
    g_game_after = after;
}

std::vector<OutfitBox> OutfitOf(int number) {
    const std::optional<Character> character = Character::FromNumber(number);
    return !character || g_game_boxes == nullptr ? std::vector<OutfitBox>{} : g_game_boxes(*character);
}

std::string OutfitWorn(int number, int box, const WornItems &worn) {
    const std::optional<Character> character = Character::FromNumber(number);
    return !character || g_game_worn_name == nullptr ? std::string() : g_game_worn_name(*character, box, worn);
}

bool OutfitMayChange(int number, int box, const Wearer &who) {
    const std::optional<Character> character = Character::FromNumber(number);
    return character && g_game_may_change != nullptr && g_game_may_change(*character, box, who);
}

bool OutfitStep(int number, int box, int steps, const Wearer &who) {
    const std::optional<Character> character = Character::FromNumber(number);
    return character && g_game_step != nullptr && g_game_step(*character, box, steps, who);
}

WornItems OutfitAfter(int number, int box, int steps, const Wearer &who, const WornItems &worn) {
    const std::optional<Character> character = Character::FromNumber(number);
    return character && g_game_after != nullptr ? g_game_after(*character, box, steps, who, worn) : worn;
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
