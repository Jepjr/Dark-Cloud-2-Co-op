// record.hpp: the shared record's parts the words are of, seen alike in the game and in the shadow (sync-world's own).
// Jep, 2026-12-16.
#pragma once

#include <cstdint>

#include "coop/core/world_word.hpp"
#include "coop/sync-world/game_api.hpp"

namespace coop::sync {

// The town's, the photos', the fishing's and the townsfolk's plain numbers, gathered from all over the save (s9-items-plain).
struct Plain {
    s32           begun[kTownsKept];
    u8            told[kTownsKept][EDIT_ANALYZE_DATA_MAX + EDIT_ANALYZE_CONDITION_MAX]; // requests, then conditions
    u8            met[kTownsKept][EDIT_ANALYZE_CONDITION_MAX];
    s32           culture[kTownsKept];
    s32           photos;
    s32           medals;
    u32           size[24]; // (a float's bits)
    u32           weight[24];
    s32           caught[24];
    u64           costumes;
    u32           folk[32]; // number, then status
    s32           points[32];
    s32           special;
    unsigned char bait[sizeof(CUserDataManager::esa)];
};
void GamePlain(Plain &plain); // (the game has its save)

// Where each part lies: in the game's own record, or in the shadow's copy of it.
struct Record {
    u32                *story = nullptr;
    CMapFlagData       *maps = nullptr;
    DNG_FLOOR_SAVE     *floors = nullptr;
    s16                *counters = nullptr;
    s32                *progress = nullptr;
    s32                *day = nullptr;
    float              *hour = nullptr; // (with the day, one word: ClockWord)
    MONSTER_BOOK_ENTRY *book = nullptr;
    QUEST_PLAY_DATA    *quests = nullptr;
    SCOOP_INFO         *scoops = nullptr;
    unsigned char      *heroes = nullptr;  // (bytes: CHARA_DATA, ROBO_DATA and CMonsterBox have constructors)
    unsigned char      *ridepod = nullptr;
    unsigned char      *monster_box = nullptr;
    const Plain        *plain = nullptr; // (read only, and only by the compare: a word goes to the game itself)
};
inline constexpr std::size_t kHeroBytes = sizeof(CHARA_DATA);
inline constexpr int         kHeroCells = static_cast<int>(kHeroBytes / 4);
inline constexpr int         kHeroesKept = static_cast<int>(sizeof(CUserDataManager::chara_data) / kHeroBytes); // Max, Monica
inline constexpr std::size_t kRidepodBytes = sizeof(ROBO_DATA);
inline constexpr std::size_t kBoxBytes = sizeof(CMonsterBox);

// The game's own, or false while it has no save (its boot).
bool GameRecord(Record &record);
// One value of a record (never a bag's or an idea's: those are a player's, and a set).
std::uint32_t ValueAt(const Record &record, WorldWhat what, int index);

} // namespace coop::sync
