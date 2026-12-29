// own_life.hpp: whose life is where (design-principles A3, A4). Internal to players. Jep, 2026-12-28.
// A hero's life lies in its record (chara_data). A character that is no hero stands in a monster's body, and where that monster's life lies
// is the game's to say: GetCharaHpGage, asked with the player's own monster in. The plain game says Monica's record; another answer is a
// life of the player's own, and support, cures, falls and a revive go by it. The game's lines for those know the two heroes' records alone,
// so they run with that life in the record where they look (InRecord), and whoever's record it is has its own back after.
// DC1's allies each have a life of their own in the save's rows (coop_actor.cpp): no swap was needed there.
#pragma once

#include <cstdint>
#include <optional>

#include "coop/core/player_types.hpp"
#include "coop/players/game_api.hpp"

namespace coop::life {

// The player's life where it is its own, or nullptr: a hero's, which its record has, and where the game keeps the monster's with a hero's.
COMMON_GAGE *OwnOf(PlayerNo player);
// The hero's record the game's lines for this player's life read: its person's, or, with a life of its own, the one its body is of in the plain
// game; nothing: no line can reach it.
std::optional<int> RecordOf(PlayerNo player);

// Whether the game lets a character that is no hero be played (core may_play.hpp asks): its own rule of who may be changed to, asked for the one
// monster of the box the character is, on a floor with nobody else there; all it reads and sets is as before after.
bool GameLets(Character character);
// The monster such a character stands in the world as now, its number: the one it was last played as. kNoMonster: nobody the game lets be played.
int MonsterNow(Character character);
// The character the monster is that this player's change to that body would make it, where the game lets it be played as one (roster.hpp GameSaysWhose).
std::optional<Character> MonsterOf(PlayerNo player, HeroId body);

// While this stands the player's own life is in that record; what the lines made of it is the player's after. Nothing for a hero.
class InRecord { // (and its conditions: none, where the game gives its character none)
public:
    explicit InRecord(PlayerNo player);
    ~InRecord();
    InRecord(const InRecord &) = delete;
    InRecord &operator=(const InRecord &) = delete;

private:
    COMMON_GAGE  *own_ = nullptr;
    std::uint16_t *own_attr_ = nullptr;
    CHARA_DATA   *record_ = nullptr;
    COMMON_GAGE   was_{};
    std::uint16_t was_attr_ = 0;
    std::int16_t  was_times_[4]{};
};

} // namespace coop::life

namespace coop::support {

// Mina, Dr. Dell and Olivie act on the hero of the player who picked them alone (157), Priest Bruno on those of every player on that
// player's floor (163): while this stands, every other hero is out of the ability's reach: well (or, for Olivie's, who skips the fallen,
// fallen), its own condition put back at the end. For the page's reads: a record shows the life of who is reached there, the worst off of them.
class HeroAlone {
public:
    HeroAlone(PlayerNo player, int npc);
    ~HeroAlone();
    HeroAlone(const HeroAlone &) = delete;
    HeroAlone &operator=(const HeroAlone &) = delete;

private:
    friend void RunLines(PlayerNo player, int npc, void (*lines)(int &used), int &used);
    HeroAlone() = default;
    void Away(int person, int npc); // out of reach

    static constexpr int kPersons = Character::kHeroes;
    struct Kept {
        bool          life = false, conditions = false;
        COMMON_GAGE   hp{};
        std::uint16_t attr = 0;
        std::int16_t  times[4]{};
    };
    Kept kept_[kPersons];
};
// The game's own lines of such an ability: once on the heroes it reaches, then once for each player it reaches who has a life of its own.
void RunLines(PlayerNo player, int npc, void (*lines)(int &used), int &used);

} // namespace coop::support
