// may_play.hpp: who may be played (count-is-a-variable). Jep, 2026-12-28. One question, MayPlay, and what follows from it: how many may be, and the
// one a pick moves to. The seats a game has, the lobby's picks and the character a comer gets without one all ask here; none lists them
// itself (before, the seats counted the heroes and the free characters were a list by hand: a third player was seated with nobody to play).
// The same on every copy of a session: the step asks it too (players roster.cpp FreeCharacter).
// Monica may be played in a story that has met her, and in any by two players or more (Jep, 12-28): a player alone begins the story as Max.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"

namespace coop {

// The game that is asked about: how many are in it, who asks among them, and whether its story has met Monica.
struct Playing {
    int  in = 1;
    bool monica_met = false;
    std::uint32_t told = 0; // whom its host says may be played, a bit each (the lobby's joiner, who has no game of the host's to ask); 0: not told, this copy's own game is asked
};

// Whether a player may play this character in this game (may_play.cpp): a hero by the rule above; any other as the game's own rule of who may be
// changed to has it (players own_life.cpp GameLets): nobody more in the plain game, more where a mod changed that rule.
bool MayPlay(Character character, const Playing &game);
void GameAnswersMayPlay(bool (*lets)(Character)); // (players' start alone)
// The monster, by the game's number, that a character stands in this copy's game as: the one it was last played as, its first in a new game (players
// own_life.cpp MonsterNow). kNoMonster: a hero, or nobody to be played.
int  GamesMonster(Character character);
void GameAnswersMonster(int (*monster)(Character)); // (players' start alone)

// What a hero has on, the game's item numbers by its equipment's slot (CHARA_EQUIP_SLOT: weapon, second weapon, head, feet, clothes; 0: nothing there),
// and all of it kNotWorn: not known. The heroes' records are the one world's, never a profile's (players bags.hpp).
inline constexpr std::int16_t kNotWorn = -1;
using WornItems = std::array<std::int16_t, 5>;
inline constexpr WornItems kWornUnknown{kNotWorn, kNotWorn, kNotWorn, kNotWorn, kNotWorn};
// What a hero wears in this copy's own game (players body_files.cpp HeroItemsNow); kWornUnknown of anybody else.
WornItems GamesWorn(Character character);
void GameAnswersWorn(WornItems (*worn)(Character)); // (players' start alone)

// What a character may be changed in at the lobby (mockup lobby-costumes): its boxes, each a name, the part of the body it is on, and the pieces it may wear
// there. The lobby and its screen know this list alone, never a hat or a hero: a character with no list has no boxes, and a mod's character gives its own.
struct OutfitBox {
    const char                 *name = "";
    std::array<const char *, 2> part{};       // the frames of the body the lobby's camera aims at, the middle between them (one alone: the second is nullptr)
    float                       shows = 1.0f; // how much of the character's height is seen from near
    float                       wide = 0.0f; // ... and how wide the piece is there, in the same: all of it is in the frame, beside the boxes
};
inline constexpr int kOutfitBoxesMost = 4; // boxes a character has at most
// Whose clothes are asked about before the game begins: the profile its player picked, whether it is the host's own (a save whose bag no profile is known to
// have is the host's), and whether the game is a new one, whose pieces are the game's own offer and not a bag's. In play: the player by its number, in its own
// menu on its own copy, whose bag is in the game's record there (0: before the game begins).
struct Wearer {
    std::string profile;
    bool        host = false, new_game = false;
    int         in_play = 0;
};
// By a pick's number, as the lobby has it (-1: none yet, no boxes).
std::vector<OutfitBox> OutfitOf(int number);
std::string            OutfitWorn(int number, int box, const WornItems &worn); // the name of what is on there
// On the copy that has the game (the host's): whether the player has another piece for this box; and the change, so many pieces on or back in their order,
// the piece taken off going where the new one was. False: nothing was changed.
bool OutfitMayChange(int number, int box, const Wearer &who);
bool OutfitStep(int number, int box, int steps, const Wearer &who);
// What the character would have on after so many pieces: `worn` with the box's piece changed.
WornItems OutfitAfter(int number, int box, int steps, const Wearer &who, const WornItems &worn);
void GameAnswersOutfit(std::vector<OutfitBox> (*boxes)(Character), std::string (*worn)(Character, int, const WornItems &), bool (*may)(Character, int, const Wearer &),
                       bool (*step)(Character, int, int, const Wearer &), WornItems (*after)(Character, int, int, const Wearer &, const WornItems &)); // (players' start alone)

// The same of a pick's number, as the lobby and the wire have it; -1 (none yet) may not.
inline bool MayPlay(int number, const Playing &game) {
    const std::optional<Character> character = Character::FromNumber(number);
    return character && (game.told != 0 && !character->Person() ? (game.told >> number & 1) != 0 : MayPlay(*character, game));
}
inline int PlayableCount(const Playing &game) {
    int count = 0;
    for (int number = 0; number < Character::kCount; ++number) {
        count += MayPlay(number, game) ? 1 : 0;
    }
    return count;
}
// The next number that may be played from `number` in the way `step` goes (1 or -1), round the end; from -1 up the first. `number` itself: no other.
inline int NextPlayable(int number, int step, const Playing &game) {
    int at = number;
    for (int tries = 0; tries < Character::kCount; ++tries) {
        at = (at + step + Character::kCount) % Character::kCount;
        if (MayPlay(at, game)) {
            return at;
        }
    }
    return number;
}

} // namespace coop
