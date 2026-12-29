// contest.hpp: the fishing contest of the save, one for every group (contest.cpp). Internal to sync-world. Jep, 2026-12-29.
#pragma once

#include <cstdint>
#include <vector>

#include "coop/core/world_word.hpp"
#include "coop/sync-world/game_api.hpp"

namespace coop::sync {

// What is compared of it. (Numbers alone, no padding: a part of the shadow's bytes.)
struct ContestSeen {
    FISH_TOURNAMENT_ENTRY entry[10];
    s32                   base, start, finish, running, rank;
};
ContestSeen ContestNow();
void        ContestChanges(ContestSeen &was, std::vector<WorldWord> &into); // (was: as it is now, after it)
bool        ContestWordFits(const WorldWord &word); // (whether the game has that item: words.cpp)
void        PutContest(const WorldWord &word);

} // namespace coop::sync
