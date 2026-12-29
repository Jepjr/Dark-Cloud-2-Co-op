// contest.cpp: the fishing contest of the save (CUserDataManager::fish_tournament, CSaveData::tour) between groups apart (fishers-reads). Jep, 2026-12-29.
// A fish entered in one group is entered in every group's list, once; ten fill it, and past ten the heaviest stay, so two groups' lists hold the same fish
// whichever came first (their order is each one's own: the game sorts by weight before it counts). The result's emptying (i03h03 502), the end of the
// contest as its player leaves the hall, the story's first contest and the rank won are said too. DC1's answer: coop_items.cpp, a thing told once and
// gone for good; DC1 has no contest.
// Not said: what the calendar does (savedata.cpp CheckTourBoot). Each group's own clock begins and closes a contest, at the same days, and a word of it that
// came to a group whose clock is a little behind would be undone there, and the next contest begun as one of the other kind.
// Not covered: a group whose scene holds its clock back over the midnight a contest begins at (SettleClock). A fish heard meanwhile goes with its own beginning.
#include "coop/sync-world/contest.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <tuple>

namespace coop::sync {
namespace {

enum Said : std::uint16_t { kBegun, kEmptied, kOver, kRank, kSaidEnd }; // kContest's index: the story's first one (its day), the list (the contest's first day), its end (the day), the rank
static_assert(kSaidEnd == WorldWhatPlaces(WorldWhat::kContest) && std::size(ContestSeen{}.entry) == std::extent_v<decltype(CFishingTournament::entry)>);
static_assert(sizeof(ContestSeen) == sizeof(CFishingTournament::entry) + 5 * sizeof(s32));

constexpr int kRankMost = 100; // (CFishingTournament::SetRank)

auto Order(const FISH_TOURNAMENT_ENTRY &fish) {
    return std::tuple(fish.weight, fish.size, fish.item_no);
}
// Closed by its player, not by the calendar, which closes one on the fourth day of ten or later.
bool ByPlayer(int finish) {
    return finish % 10 <= 2;
}

} // namespace

ContestSeen ContestNow() {
    const SAVE_TOUR_INFO     &tour = GetSaveData()->tour;
    const CFishingTournament &contest = GetUserDataMan()->fish_tournament;
    ContestSeen               now{};
    std::memcpy(now.entry, contest.entry, sizeof now.entry);
    now.base = tour.base_day;
    now.start = tour.start_day;
    now.finish = tour.finish_day;
    now.running = tour.now_event;
    now.rank = contest.rank;
    return now;
}

void ContestChanges(ContestSeen &was, std::vector<WorldWord> &into) {
    const ContestSeen now = ContestNow();
    if (std::memcmp(&now, &was, sizeof now) == 0) {
        return;
    }
    const auto say = [&](Said what, s32 value) { into.push_back(WorldWord{WorldWhat::kContest, what, static_cast<std::uint32_t>(value)}); };
    if (now.base != was.base && now.base >= 0) {
        say(kBegun, now.base);
    }
    // The fish that were not there, however the list was sorted since.
    std::vector<FISH_TOURNAMENT_ENTRY> before, added;
    std::ranges::copy_if(was.entry, std::back_inserter(before), [](const auto &fish) { return fish.item_no > 0; });
    for (const FISH_TOURNAMENT_ENTRY &fish : now.entry) {
        const auto same = std::ranges::find(before, Order(fish), Order);
        if (fish.item_no <= 0) {
            continue;
        }
        if (same != before.end()) {
            before.erase(same);
        } else {
            added.push_back(fish);
        }
    }
    if (!before.empty() && now.entry[0].item_no <= 0 && now.start == was.start) { // (else the calendar emptied it: every group's does)
        say(kEmptied, now.start);
    }
    for (const FISH_TOURNAMENT_ENTRY &fish : added) {
        into.push_back(WorldWord{WorldWhat::kContestFish, static_cast<std::uint16_t>(fish.item_no),
                                 static_cast<std::uint32_t>(static_cast<u16>(fish.size)) << 16 | static_cast<u16>(fish.weight)});
    }
    if (was.running != 0 && now.running == 0 && ByPlayer(now.finish)) {
        say(kOver, now.finish);
    }
    if (now.rank > was.rank) {
        say(kRank, now.rank);
    }
    was = now;
}

bool ContestWordFits(const WorldWord &word) {
    if (word.what == WorldWhat::kContestFish) {
        return word.index > 0 && (word.value & 0x8000'8000u) == 0;
    }
    return word.index == kRank ? word.value <= kRankMost : word.value <= 0x7FFF'FFFFu;
}

void PutContest(const WorldWord &word) {
    CSaveData          &save = *GetSaveData();
    CFishingTournament &contest = GetUserDataMan()->fish_tournament;
    const auto          value = static_cast<s32>(word.value);
    if (word.what == WorldWhat::kContestFish) {
        const FISH_TOURNAMENT_ENTRY fish{static_cast<s16>(word.index), static_cast<s16>(value >> 16), static_cast<s16>(value & 0x7FFF), 0};
        if (contest.EntryRemain() == 0) {
            FISH_TOURNAMENT_ENTRY &least = *std::ranges::min_element(contest.entry, {}, Order);
            least = Order(least) < Order(fish) ? fish : least;
        } else {
            contest.EntryFish(fish.item_no, fish.size, fish.weight);
        }
        return;
    }
    switch (word.index) {
        case kBegun:
            if (save.tour.base_day != value) {
                save.ForceBootTour(value, 1);
            }
            break;
        case kEmptied:
            if (save.tour.start_day == value) { // (a later one's list is its own)
                contest.ResetRecord();
            }
            break;
        case kOver:
            if (save.tour.now_event != 0) { // (as CSaveData::FinishTour, at the day it was)
                save.FinishTour();
                save.tour.finish_day = value;
            }
            break;
        case kRank: contest.SetRank(std::max<int>(contest.rank, value)); break;
        default: break;
    }
}

} // namespace coop::sync
