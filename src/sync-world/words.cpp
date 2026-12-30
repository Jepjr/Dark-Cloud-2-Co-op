// words.cpp: a word put into the record, each kind by its rule (words.hpp). Jep, 2026-12-16.
#include "coop/sync-world/words.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/town_map.hpp"
#include "coop/players/before_fight.hpp"
#include "coop/players/box_owner.hpp"
#include "coop/players/item_rule.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/records.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/trade.hpp"
#include "coop/sync-world/contest.hpp"
#include "coop/sync-world/floor.hpp"
#include "coop/sync-world/record.hpp"
#include "coop/sync-world/town_things.hpp"

namespace coop::sync {
namespace {

constexpr int kPlaceCells = static_cast<int>(sizeof(CGameDataUsed) / 4);
constexpr int kPlaces = static_cast<int>(sizeof(CUserDataManager::used_data) / sizeof(CGameDataUsed));
constexpr int kMapBits = static_cast<int>(sizeof(CMapFlagData) * 8);
constexpr int kTownHints = EDIT_ANALYZE_DATA_MAX + EDIT_ANALYZE_CONDITION_MAX; // a town's of kTownTold
// What the fields hold: the game's own bounds are its own routines' (AddMoney, AddYarikomiMedal, AddShutterNum), asked, so a mod's stand.
constexpr int kMoneyMost = 0x7FFFFFFF;
constexpr int kMedalsMost = 0x3FFF;
constexpr int kCaughtMost = 999999; // (FISH_RECORD::num's)
constexpr int kPhotosMost = 0x3FFFFFFF;
constexpr int kProgressMost = 100; // (the scripts set 2 to 10; past this it is no story's point)

// The list in core is the game's own record, place for place.
static_assert(WorldWhatPlaces(WorldWhat::kStoryBit) == SAVE_BIT_FLAG_MAX && WorldWhatPlaces(WorldWhat::kCounter) == SAVE_SHORT_FLAG_MAX &&
              WorldWhatPlaces(WorldWhat::kMapBit) == SAVE_MAP_FLAG_MAX * kMapBits && WorldWhatPlaces(WorldWhat::kFloorBit) == SAVE_DUNGEON_FLOOR_NUM * 16 &&
              WorldWhatPlaces(WorldWhat::kVisits) == SAVE_DUNGEON_FLOOR_NUM && WorldWhatPlaces(WorldWhat::kFloorStood) == 1 + SAVE_DUNGEON_FLOOR_NUM && WorldWhatPlaces(WorldWhat::kFloorKills) == SAVE_DUNGEON_FLOOR_NUM &&
              WorldWhatPlaces(WorldWhat::kBestTime) == SAVE_DUNGEON_FLOOR_NUM && WorldWhatPlaces(WorldWhat::kSpheda) == SAVE_DUNGEON_FLOOR_NUM &&
              WorldWhatPlaces(WorldWhat::kMonsterKills) == MONSTER_BOOK_ENTRY_MAX && WorldWhatPlaces(WorldWhat::kQuestTaken) == QUEST_PLAY_DATA_MAX &&
              WorldWhatPlaces(WorldWhat::kQuestCleared) == QUEST_PLAY_DATA_MAX &&
              WorldWhatPlaces(WorldWhat::kKeyFound) == ITEM_NO_MAX && WorldWhatPlaces(WorldWhat::kFound) == ITEM_NO_MAX && WorldWhatPlaces(WorldWhat::kContestFish) == ITEM_NO_MAX && WorldWhatPlaces(WorldWhat::kKeyGone) == ITEM_NO_MAX &&
              WorldWhatPlaces(WorldWhat::kScoop) == static_cast<int>(sizeof(CScoopDataManager) / sizeof(SCOOP_INFO)) * 2);
static_assert(WorldWhatPlaces(WorldWhat::kBagCell) == kPlaces * kPlaceCells && WorldWhatPlaces(WorldWhat::kHeroCell) == kHeroesKept * kHeroCells &&
              WorldWhatPlaces(WorldWhat::kRidepodCell) == static_cast<int>(kRidepodBytes / 4) &&
              WorldWhatPlaces(WorldWhat::kBoxCell) == static_cast<int>(kBoxBytes / 4));
static_assert(sizeof(MOS_CHANGE_PARAM) == box::kRecordCells * 4 && offsetof(MOS_CHANGE_PARAM, hp) + offsetof(COMMON_GAGE, now) == box::kLifeCell * 4);
static_assert(kTownsKept == SAVE_EDIT_DATA_MAX && WorldWhatPlaces(WorldWhat::kTownTold) == kTownsKept * kTownHints &&
              WorldWhatPlaces(WorldWhat::kTownMet) == kTownsKept * EDIT_ANALYZE_CONDITION_MAX &&
              WorldWhatPlaces(WorldWhat::kFishSize) == static_cast<int>(std::extent_v<decltype(CFishingRecord::record)>) &&
              WorldWhatPlaces(WorldWhat::kCostume) == 64 && sizeof(CUserDataManager::costume_bit) * 8 == 64 &&
              WorldWhatPlaces(WorldWhat::kTownsfolk) == static_cast<int>(std::extent_v<decltype(CUserDataManager::party_chara)>) &&
              WorldWhatPlaces(WorldWhat::kBaitCell) == static_cast<int>(sizeof(CUserDataManager::esa) / 4));
static_assert(WorldWhatPlaces(WorldWhat::kItems) == between::kWords, "a player's words of its items between are players' own");
static_assert(kModCells == mods::kMostValues * static_cast<int>(mods::kMostBytes / 4) + static_cast<int>(mods::kMostFoundBytes / 4) + mods::kMostFound);
static_assert(WorldWhatPlaces(WorldWhat::kPaidFor) == keys::kPaidCells);
static_assert(WorldWhatPlaces(WorldWhat::kStoryParty) == USER_CHARA_NUM);
static_assert(sizeof(CGameDataUsed) % 4 == 0 && kHeroBytes % 4 == 0 && kRidepodBytes % 4 == 0 && kBoxBytes % 4 == 0);
static_assert(offsetof(CGameDataUsed, used_type) == 0 && offsetof(CGameDataUsed, item_no) == 2, "a place's first cell holds its item's number");

// The words in the record of this copy's group (core words_had.hpp), its own finds too. SHARED, lifetime: session (carried by an
// anchor and the state, so an arriver that replays the frames after it puts each in once too).
WordsHad g_had;

void ResetHad() {
    g_had = {};
}

// Whether a cell is the first of an item's place, inside a hero's record or the Ridepod's or a bag's: it holds the item's number.
bool HeadOfPlace(std::size_t at, std::size_t places_at, std::size_t places_size) {
    return at >= places_at && at < places_at + places_size && (at - places_at) % sizeof(CGameDataUsed) == 0;
}
bool HoldsItemNumber(const WorldWord &word) {
    const std::size_t at = static_cast<std::size_t>(word.index) * 4;
    switch (word.what) {
        case WorldWhat::kBagCell:
        case WorldWhat::kBaitCell: return word.index % kPlaceCells == 0;
        case WorldWhat::kHeroCell:
            return HeadOfPlace(at % kHeroBytes, offsetof(CHARA_DATA, active_item), sizeof(CHARA_DATA::active_item)) ||
                   HeadOfPlace(at % kHeroBytes, offsetof(CHARA_DATA, equip), sizeof(CHARA_DATA::equip));
        case WorldWhat::kRidepodCell: return HeadOfPlace(at, offsetof(ROBO_DATA, parts), sizeof(ROBO_DATA::parts));
        default: return false;
    }
}

// Whether the word is one the record can take: its place in the record, its value in its range, an item the game has.
bool WordFits(const WorldWord &word) {
    if (word.what >= WorldWhat::kCount || word.index >= WorldWhatPlaces(word.what)) {
        return false;
    }
    const std::uint32_t v = word.value;
    switch (word.what) {
        case WorldWhat::kStoryBit:
        case WorldWhat::kMapBit:
        case WorldWhat::kFloorBit:
        case WorldWhat::kTalkHalf:
        case WorldWhat::kOwnTalkHalf:
        case WorldWhat::kTownMet: return v <= 1;
        case WorldWhat::kTownTold:
        case WorldWhat::kPickup:
        case WorldWhat::kCostume: return v == 1;
        case WorldWhat::kStoryParty: return v <= (word.index < kHeroesKept ? 3u : 1u);
        case WorldWhat::kTownBegun:
        case WorldWhat::kTownCulture:
        case WorldWhat::kPhotosTaken:
        case WorldWhat::kFishCaught:
        case WorldWhat::kTownsfolkSpent: return v <= 0x7FFF'FFFF;
        case WorldWhat::kPhotoSubject:
        case WorldWhat::kSpecialBought: return v > 0 && v <= 0x7FFF;
        case WorldWhat::kMedals: return static_cast<std::int32_t>(v) >= -kMedalsMost && static_cast<std::int32_t>(v) <= kMedalsMost;
        case WorldWhat::kContestFish: return ContestWordFits(word) && IsGameItem(word.index);
        case WorldWhat::kContest: return ContestWordFits(word);
        case WorldWhat::kFishSize:
        case WorldWhat::kFishWeight: return v < 0x7F80'0000; // (a number, not below 0)
        case WorldWhat::kTownsfolk: return (v >> 16) == 0 || (v >> 16) == word.index + 1u || (v >> 16) == 0xFFFF; // (its place is its number less one; -1 none)
        case WorldWhat::kCounter:
        case WorldWhat::kCounterStill: return true;
        case WorldWhat::kVisits:
        case WorldWhat::kFloorKills:
        case WorldWhat::kSpheda: return v <= 0xFFFF;
        case WorldWhat::kMonsterKills: return v <= MONSTER_BOOK_KILL_MAX;
        case WorldWhat::kProgress: return v <= static_cast<std::uint32_t>(kProgressMost);
        case WorldWhat::kClock: return ClockDay(v) < static_cast<std::int32_t>(kClockDaysMost);
        case WorldWhat::kBestTime: return v > 0 && v <= 0x7FFFFFFF;
        case WorldWhat::kQuestTaken:
        case WorldWhat::kQuestStill: return (v & 0xFF00FF00) == 0;
        case WorldWhat::kQuestCleared:
        case WorldWhat::kScoop: return v <= 0x7F;
        case WorldWhat::kIdea: return v > 0 && v < INVENT_NETA_ID_SCOOP_END;
        case WorldWhat::kInvention: return v > 0 && v <= 0x7FFF && IsGameItem(static_cast<int>(v));
        case WorldWhat::kKeyFound:
        case WorldWhat::kKeyGone: return keys::WordFits(word.index, v);
        case WorldWhat::kModWorldCell: return swap::ModCellFits(false, word.index, v);
        case WorldWhat::kModOwnCell: return swap::ModCellFits(true, word.index, v);
        case WorldWhat::kFloorChest:
        case WorldWhat::kFloorGate:
        case WorldWhat::kFloorShown:
        case WorldWhat::kFloorSeen: return FloorWordFits(word);
        case WorldWhat::kGilda: return v <= static_cast<std::uint32_t>(kMoneyMost);
        case WorldWhat::kBaitCell:
        case WorldWhat::kBagCell:
        case WorldWhat::kHeroCell:
        case WorldWhat::kRidepodCell: {
            const int item_no = static_cast<std::int16_t>(v >> 16); // (a place's first cell: its family, then its item's number)
            return !HoldsItemNumber(word) || item_no == 0 || IsGameItem(item_no);
        }
        case WorldWhat::kBoxCell: return true; // (numbers only)
        case WorldWhat::kWhere: return word.index != 0 || v == 0 || PlaceOfWord(v).has_value();
        case WorldWhat::kTrade: return trade::WordFits(word.index, v);
        case WorldWhat::kStory: return story_call::WordFits(word.index, v);
        case WorldWhat::kItems: return between::WordFits(word.index, v);
        case WorldWhat::kFloorStood: return true; // (place 0, no floor: its value the house's door in a town, 0 outdoors)
        case WorldWhat::kVillagers: return HoursWord::Fits(v);
        case WorldWhat::kPart: return PartsWord::Fits(v);
        case WorldWhat::kDown: return true; // (two bits and a count)
        case WorldWhat::kPaidFor: return keys::PaidFits(word.index, v);
        case WorldWhat::kFound: return IsGameItem(word.index) && v <= static_cast<std::uint32_t>(SAVE_DUNGEON_FLOOR_NUM);
        case WorldWhat::kCount: break;
    }
    return false;
}

template <typename T> void Greatest(T &into, std::uint32_t value) {
    into = std::max(into, static_cast<T>(value));
}
void More(u16 &into, std::uint32_t value, std::uint32_t most) {
    into = static_cast<u16>(std::min(into + value, most));
}
void Bit(u32 &word, int bit, bool on) {
    word = on ? word | (1u << bit) : word & ~(1u << bit);
}
void PutCell(unsigned char *into, int index, std::uint32_t value) {
    std::memcpy(into + static_cast<std::size_t>(index) * 4, &value, sizeof value);
}
std::uint32_t CellOf(const unsigned char *from, int index) {
    std::uint32_t value = 0;
    std::memcpy(&value, from + static_cast<std::size_t>(index) * 4, sizeof value);
    return value;
}

// A mark of a player's half-done talk elsewhere, on or off.
void PutHalf(PlayerNo player, std::uint32_t mark, bool on) {
    std::uint32_t &half = SessionRow(player).away.half;
    half = on ? half | mark : half & ~mark;
}

// A player's own word: into its bag where it lives, or into the person it plays. False: it has none here, or another player
// of this group plays that person (one owner: never over the numbers of a hearing group's own player).
bool PutOwn(const Record &record, PlayerNo owner, const WorldWord &word) {
    if (word.what == WorldWhat::kWhere) {
        PlayerAway &away = SessionRow(owner).away;
        const std::uint32_t number = word.index - 1u;
        const bool          older = word.index != 0 && number < away.number; // (a player's arrivals only grow: of one before its last)
        if (word.index != 0 && !older) {
            if (number != away.number) {
                away.floor = away.build = 0; // (it left the floor it stood on; it says the next one once that is built)
            }
            away.number = number;
        }
        // (of one that is in here too: its copy went on before its out was taken, or went and came back; StepOut keeps it for the first,
        // the join starts anew for the second)
        if (word.index == 0 && word.value != 0) { // (another place than this group's: what mods keep for a place is over for it)
            std::uint32_t here = 0;
            for (PlayerNo player : AllPlayers()) {
                here = BodyOf(player) != nullptr ? PlaceWord(WhereIs(player)) : here;
            }
            if (here != 0 && here != word.value) {
                swap::ModPlaceValuesOver(owner);
            }
        }
        const std::uint32_t parts_town = PlaceWord(PlayerPlace{Place::kTown, kTownOfParts});
        if (word.index == 0 && word.value != away.map && away.map != 0 && away.map != parts_town && away.house == 0 && away.part == 0) {
            away.last_part = 0; // (it was in another place, no house, and goes on: its part of Palm Brinks is no more)
        }
        if (!older) {
            (word.index == 0 ? away.map : away.stands) = word.value;
        }
        return true;
    }
    if (word.what == WorldWhat::kFound) {
        return true; // (a notice only: the link tells it once it is in, on a frame not replayed)
    }
    if (word.what == WorldWhat::kFloorStood) {
        PlayerAway &away = SessionRow(owner).away;
        away.floor = word.index;
        away.build = word.index != 0 ? word.value : 0;
        away.house = word.index != 0 ? 0 : word.value; // (no floor: in a town, the door behind it; s9-town-record)
        if (word.index != 0) {
            Had().Built(word.index, word.value);
        }
        return true;
    }
    if (word.what == WorldWhat::kVillagers) {
        SessionRow(owner).away.villagers = word.value;
        return true;
    }
    if (word.what == WorldWhat::kPart) {
        PlayerAway &away = SessionRow(owner).away;
        away.part = word.value;
        LogLine("sync-world: player %d's copy says it is in part %d of the town (0: elsewhere), with parts %d %d %d there\n", owner.number(), PartsWord::From(word.value).own,
                PartsWord::From(word.value).rooms.part[0], PartsWord::From(word.value).rooms.part[1], PartsWord::From(word.value).rooms.part[2]);
        away.last_part = word.value != 0 ? static_cast<std::uint32_t>(PartsWord::From(word.value).own) : away.last_part;
        return true;
    }
    if (word.what == WorldWhat::kDown) {
        SessionRow(owner).away.down = word.value;
        return true;
    }
    if (word.what == WorldWhat::kOwnTalkHalf) {
        PutHalf(owner, PlayerAway::kHalfOwn, word.value != 0);
        return true;
    }
    if (word.what == WorldWhat::kTrade) {
        trade::PutWord(owner, word.index, word.value);
        if (const std::optional<PlayerNo> asker = trade::TakeYesPutIn(); asker && GetUserDataMan() != nullptr) {
            MenuItemsHome(*asker); // (while the hero it may be from is still its player's)
            trade::HandHome(*asker);
        }
        return true;
    }
    if (word.what == WorldWhat::kStory) {
        story_call::PutWord(owner, word.index, word.value);
        return true;
    }
    if (word.what == WorldWhat::kItems) {
        between::PutWord(owner, word.index, word.value);
        return true;
    }
    if (word.what == WorldWhat::kModOwnCell) {
        swap::PutModCell(owner, word.index, word.value, Had().apart.Of(owner));
        return true;
    }
    if (word.what == WorldWhat::kPaidFor) {
        keys::PutPaid(owner, word.index, word.value);
        return true;
    }
    if (word.what == WorldWhat::kGilda || word.what == WorldWhat::kBagCell) {
        const std::optional<LiveBag> bag = LiveBagOf(owner);
        if (!bag) {
            return false;
        }
        if (word.what == WorldWhat::kGilda) {
            *bag->gilda = static_cast<int>(word.value);
        } else {
            PutCell(bag->board, word.index, word.value);
        }
        return true;
    }
    if (word.what == WorldWhat::kBoxCell) {
        if (!box::Takes(word.index, owner, [](Character character) { return trade::KeeperOf(character); })) {
            return false;
        }
        PutCell(record.monster_box, word.index, word.value);
        return true;
    }
    const int                     chr_no = word.what == WorldWhat::kHeroCell ? word.index / kHeroCells : 0;
    const std::optional<HeroId>   person = HeroId::FromChrNo(chr_no);
    const std::optional<PlayerNo> here = person ? trade::KeeperOf(*person) : std::nullopt;
    if (!person || (here && *here != owner)) {
        return false;
    }
    PutCell(word.what == WorldWhat::kHeroCell ? record.heroes : record.ridepod, word.index, word.value);
    return true;
}

// A larger fish than the record: the record before stays beside it, as the game keeps it (CFishingRecord::CheckRecordFish).
void Largest(float &best, float &before, std::uint32_t bits) {
    const float size = std::bit_cast<float>(bits);
    if (best < size) {
        before = std::exchange(best, size);
    }
}

void PutWorld(const Record &record, const WorldWord &word) {
    const int         i = word.index;
    CUserDataManager &user = *GetUserDataMan();
    CInventUserData  &ideas = user.invent_data;
    CEditData        *towns = GetSaveData()->edit_data;
    switch (word.what) {
        case WorldWhat::kStoryBit:
            if (before::Heard(i, word.value != 0)) {
                Bit(record.story[i / 32], i % 32, word.value != 0);
            }
            break;
        case WorldWhat::kMapBit:
            Bit(record.maps[i / kMapBits].flag[i % kMapBits / 32], i % 32, word.value != 0);
            if (word.value != 0) {
                ChestTaken(i / kMapBits, i % kMapBits);
            }
            break;
        case WorldWhat::kFloorBit: {
            u32 marks = record.floors[i / 16].flag;
            Bit(marks, i % 16, word.value != 0);
            record.floors[i / 16].flag = static_cast<u16>(marks);
            break;
        }
        case WorldWhat::kCounterStill:
        case WorldWhat::kQuestStill:
            if (const WorldWhat what = word.what == WorldWhat::kCounterStill ? WorldWhat::kCounter : WorldWhat::kQuestTaken; ValueAt(record, what, i) == word.value >> 16) {
                PutWorld(record, WorldWord{what, word.index, word.value});
            }
            break;
        case WorldWhat::kTalkHalf: PutHalf(*PlayerNo::FromRow(i), PlayerAway::kHalfOfWorld, word.value != 0); break;
        case WorldWhat::kCounter: record.counters[i] = static_cast<s16>(word.value); break;
        case WorldWhat::kProgress: Greatest(*record.progress, word.value); break;
        case WorldWhat::kClock: Greatest(g_had.clock, word.value); break; // (into the record by SettleClock)
        case WorldWhat::kVisits: Greatest(record.floors[i].visit_count, word.value); break;
        case WorldWhat::kFloorKills: More(record.floors[i].kill_count, word.value, 0xFFFF); break;
        case WorldWhat::kBestTime: {
            s32 &best = record.floors[i].fast_destroy_time; // (0: the floor has none)
            best = best == 0 ? static_cast<s32>(word.value) : std::min(best, static_cast<s32>(word.value));
            break;
        }
        case WorldWhat::kSpheda: Greatest(record.floors[i].spheda_clear, word.value); break;
        case WorldWhat::kMonsterKills: More(record.book[i].kill_count, word.value, MONSTER_BOOK_KILL_MAX); break;
        case WorldWhat::kQuestTaken: record.quests[i].accepted = static_cast<s8>(word.value); break;
        case WorldWhat::kQuestCleared: Greatest(record.quests[i].cleared, word.value); break;
        case WorldWhat::kIdea:
            if (ideas.CheckNetaFlag(static_cast<int>(word.value)) < 0) {
                ideas.SetNetaFlag(static_cast<int>(word.value));
            }
            break;
        case WorldWhat::kInvention:
            if (ideas.IsAlreadyCreatedItem(static_cast<int>(word.value)) < 0) {
                ideas.SetCreateItemFlag(0, static_cast<int>(word.value)); // (its slot taken: the first empty one, the game's own)
            }
            break;
        case WorldWhat::kScoop: Greatest(i % 2 == 0 ? record.scoops[i / 2].known : record.scoops[i / 2].obtained, word.value); break;
        case WorldWhat::kTownBegun: Greatest(towns[i].save_count, word.value); break;
        case WorldWhat::kTownTold: {
            EditDataAnalyze &analyze = towns[i / kTownHints].analyze;
            const int        hint = i % kTownHints;
            (hint < EDIT_ANALYZE_DATA_MAX ? analyze.data_open[hint] : analyze.condition_open[hint - EDIT_ANALYZE_DATA_MAX]) = 1;
            break;
        }
        case WorldWhat::kTownMet:
            towns[i / EDIT_ANALYZE_CONDITION_MAX].analyze.condition[i % EDIT_ANALYZE_CONDITION_MAX] = static_cast<s8>(word.value);
            break;
        case WorldWhat::kTownCulture: towns[i].culture_point = static_cast<s32>(word.value); break;
        case WorldWhat::kPhotoSubject: {
            USER_PICTURE_INFO photo{};
            photo.neta_id = static_cast<short>(word.value);
            ideas.LevelCheck(&photo); // (the game's own: a subject had once, and the inventor's level with it)
            break;
        }
        case WorldWhat::kPhotosTaken: ideas.AddShutterNum(static_cast<int>(std::min<std::uint32_t>(word.value, kPhotosMost))); break;
        case WorldWhat::kMedals: user.AddYarikomiMedal(static_cast<std::int32_t>(word.value)); break;
        case WorldWhat::kFishSize: Largest(user.fish_record.record[i].size, user.fish_record.record[i].prev_size, word.value); break;
        case WorldWhat::kFishWeight: Largest(user.fish_record.record[i].weight, user.fish_record.record[i].prev_weight, word.value); break;
        case WorldWhat::kFishCaught: {
            int &caught = user.fish_record.record[i].num;
            caught = static_cast<int>(std::min<std::uint32_t>(static_cast<std::uint32_t>(caught) + std::min<std::uint32_t>(word.value, kCaughtMost), kCaughtMost));
            break;
        }
        case WorldWhat::kContestFish:
        case WorldWhat::kContest: PutContest(word); break;
        case WorldWhat::kCostume: user.costume_bit |= 1ull << i; break;
        case WorldWhat::kTownsfolk: {
            PARTY_CHARA_INFO &person = user.party_chara[i];
            const auto        number = static_cast<s16>(word.value >> 16);
            if (number > 0 && person.chara_no != number) {
                user.JoinPartyChara(number, 0, 0); // (one who joined with the others: its points whole, the game's own)
            }
            person.chara_no = number;
            // (whose pick it is stays: that is each player's own, and the word has none)
            const bool picked = (person.status & PARTY_CHARA_STATUS_IN_PARTY) != 0;
            const auto status = static_cast<u16>(word.value);
            person.status = picked ? static_cast<u16>((status & PARTY_CHARA_STATUS_IN_HOUSE) | PARTY_CHARA_STATUS_IN_PARTY) : status;
            break;
        }
        case WorldWhat::kTownsfolkSpent:
            user.party_chara[i].point = static_cast<s16>(std::max(user.party_chara[i].point - static_cast<int>(std::min<std::uint32_t>(word.value, 0x7FFF)), 0));
            break;
        case WorldWhat::kSpecialBought: Greatest(user.special_item_bought, word.value); break;
        case WorldWhat::kBaitCell: PutCell(reinterpret_cast<unsigned char *>(user.esa), i, word.value); break;
        case WorldWhat::kStoryParty: loan::PartyHeard(i, word.value); break; // (before the words behind it: they are of the record the story's hero has from here)
        case WorldWhat::kKeyFound: keys::PutFound(i, word.value); break;
        case WorldWhat::kKeyGone: keys::PutSpent(i, word.value); break;
        case WorldWhat::kModWorldCell: swap::PutModCell(std::nullopt, i, word.value, Apart::kHere); break;
        case WorldWhat::kFloorChest:
        case WorldWhat::kFloorGate:
        case WorldWhat::kFloorShown:
        case WorldWhat::kFloorSeen: PutFloor(word); break;
        case WorldWhat::kPickup: PutPickup(i); break;
        default: break; // (an owner's: PutOwn)
    }
}

} // namespace

bool GameRecord(Record &record) {
    CSaveData        *save = GetSaveData();
    CUserDataManager *user = GetUserDataMan();
    if (save == nullptr || user == nullptr) {
        return false;
    }
    record.story = save->bit_flag;
    record.maps = save->map_flag;
    record.floors = save->save_dungeon.floor_info;
    record.counters = save->short_flag;
    record.progress = &save->game_progress;
    record.day = &save->day;
    record.hour = &save->now_time;
    record.book = save->monster_book.entry;
    record.quests = save->quest_data.play;
    record.scoops = user->invent_data.scoop.info;
    record.heroes = reinterpret_cast<unsigned char *>(user->chara_data);
    record.ridepod = reinterpret_cast<unsigned char *>(&user->robo_data);
    record.monster_box = reinterpret_cast<unsigned char *>(&user->monster_box);
    return true;
}

void GamePlain(Plain &plain) {
    std::memset(static_cast<void *>(&plain), 0, sizeof plain); // (compared whole, its padding too)
    CSaveData              *save = GetSaveData();
    const CUserDataManager &user = *GetUserDataMan();
    for (int town = 0; town < kTownsKept; ++town) {
        const CEditData &data = save->edit_data[town];
        plain.begun[town] = data.save_count != 0 ? 1 : 0; // (begun or not: how often it was saved is each group's own)
        plain.culture[town] = data.culture_point;
        for (int i = 0; i < EDIT_ANALYZE_DATA_MAX; ++i) {
            plain.told[town][i] = data.analyze.data_open[i] != 0;
        }
        for (int i = 0; i < EDIT_ANALYZE_CONDITION_MAX; ++i) {
            plain.told[town][EDIT_ANALYZE_DATA_MAX + i] = data.analyze.condition_open[i] != 0;
            plain.met[town][i] = data.analyze.condition[i] != 0;
        }
    }
    plain.photos = user.invent_data.shutter_num;
    plain.medals = user.yarikomi_medal;
    for (std::size_t i = 0; i < std::size(plain.size); ++i) {
        const FISH_RECORD &fish = user.fish_record.record[i];
        plain.size[i] = std::bit_cast<u32>(fish.size);
        plain.weight[i] = std::bit_cast<u32>(fish.weight);
        plain.caught[i] = fish.num;
    }
    plain.costumes = user.costume_bit;
    for (std::size_t i = 0; i < std::size(plain.folk); ++i) {
        const PARTY_CHARA_INFO &person = user.party_chara[i];
        plain.folk[i] = static_cast<u32>(static_cast<u16>(person.chara_no)) << 16 |
                        static_cast<u16>(swap::UnpickedStatus(person.status));
        plain.points[i] = person.point;
    }
    plain.special = user.special_item_bought;
    std::memcpy(plain.bait, static_cast<const void *>(user.esa), sizeof plain.bait);
}

std::uint32_t ValueAt(const Record &record, WorldWhat what, int i) {
    switch (what) {
        case WorldWhat::kStoryBit: return record.story[i / 32] >> (i % 32) & 1u;
        case WorldWhat::kMapBit: return record.maps[i / kMapBits].flag[i % kMapBits / 32] >> (i % 32) & 1u;
        case WorldWhat::kFloorBit: return static_cast<std::uint32_t>(record.floors[i / 16].flag) >> (i % 16) & 1u;
        case WorldWhat::kCounter: return static_cast<u16>(record.counters[i]);
        case WorldWhat::kProgress: return static_cast<std::uint32_t>(*record.progress);
        case WorldWhat::kClock: return ClockWord(*record.day, *record.hour);
        case WorldWhat::kVisits: return record.floors[i].visit_count;
        case WorldWhat::kFloorKills: return record.floors[i].kill_count;
        case WorldWhat::kBestTime: return static_cast<std::uint32_t>(record.floors[i].fast_destroy_time);
        case WorldWhat::kSpheda: return record.floors[i].spheda_clear;
        case WorldWhat::kMonsterKills: return record.book[i].kill_count;
        case WorldWhat::kQuestTaken: return static_cast<u8>(record.quests[i].accepted);
        case WorldWhat::kQuestCleared: return static_cast<u8>(record.quests[i].cleared);
        case WorldWhat::kScoop: return static_cast<u8>(i % 2 == 0 ? record.scoops[i / 2].known : record.scoops[i / 2].obtained);
        case WorldWhat::kTownBegun: return static_cast<std::uint32_t>(record.plain->begun[i]);
        case WorldWhat::kTownTold: return record.plain->told[i / kTownHints][i % kTownHints];
        case WorldWhat::kTownMet: return record.plain->met[i / EDIT_ANALYZE_CONDITION_MAX][i % EDIT_ANALYZE_CONDITION_MAX];
        case WorldWhat::kTownCulture: return static_cast<std::uint32_t>(record.plain->culture[i]);
        case WorldWhat::kPhotosTaken: return static_cast<std::uint32_t>(record.plain->photos);
        case WorldWhat::kMedals: return static_cast<std::uint32_t>(record.plain->medals);
        case WorldWhat::kFishSize: return record.plain->size[i];
        case WorldWhat::kFishWeight: return record.plain->weight[i];
        case WorldWhat::kFishCaught: return static_cast<std::uint32_t>(record.plain->caught[i]);
        case WorldWhat::kCostume: return static_cast<std::uint32_t>(record.plain->costumes >> i & 1u);
        case WorldWhat::kTownsfolk: return record.plain->folk[i];
        case WorldWhat::kTownsfolkSpent: return static_cast<std::uint32_t>(record.plain->points[i]);
        case WorldWhat::kSpecialBought: return static_cast<std::uint32_t>(record.plain->special);
        case WorldWhat::kBaitCell: return CellOf(record.plain->bait, i);
        case WorldWhat::kHeroCell: return CellOf(record.heroes, i);
        case WorldWhat::kRidepodCell: return CellOf(record.ridepod, i);
        case WorldWhat::kBoxCell: return CellOf(record.monster_box, i);
        default: return 0;
    }
}

WordsHad &Had() {
    return g_had;
}

bool PutWords(PlayerNo player, std::uint32_t epoch, std::uint32_t number, std::span<const WorldWord> words) {
    Record record;
    if (!GameRecord(record) || !g_had.Put(player, epoch, number)) {
        return false;
    }
    if (!SessionRow(player).away.away && std::any_of(words.begin(), words.end(), [](const WorldWord &word) { return OwnersWord(word.what) && word.what != WorldWhat::kFound; })) {
        keys::Moved(); // (one of this group by now: a word on its way since finds and spends nothing)
    }
    for (const WorldWord &word : words) {
        bool put = WordFits(word);
        if (put && OwnersWord(word.what)) {
            put = PutOwn(record, player, word);
        } else if (put) {
            PutWorld(record, word);
        }
        if (!put) {
            coop::LogLine("sync-world: player %d's word %u refused: %s %d = %u\n", player.number(), static_cast<unsigned>(number), WorldWhatName(word.what),
                          static_cast<int>(word.index), static_cast<unsigned>(word.value));
        }
    }
    return true;
}

void SettleClock() {
    Record record;
    if (g_had.clock == 0 || !GameRecord(record)) {
        return;
    }
    if (g_had.clock <= ClockWord(*record.day, *record.hour)) {
        g_had.clock = 0; // (this group's is as far)
        return;
    }
    const CScene *scene = GetMainScene();
    if (scene == nullptr || (SceneRuns() && !OwnEventsAlone()) || scene->time_step == 0 || GetSaveData()->time_stop != 0) {
        return;
    }
    const bool day = ClockDay(g_had.clock) != *record.day;
    *record.day = ClockDay(g_had.clock);
    *record.hour = ClockHour(g_had.clock); // (the main loop gives the scene the save's hour and day each frame: mainloop.cpp:1813-1817)
    if (day) {
        GetSaveData()->CheckTourBoot(*record.day); // (as the game's own midnight: CScene::TimeStep)
    }
    g_had.clock = 0;
}

std::vector<unsigned char> AwayBytes() {
    PlayerAway rows[kMaxPlayers];
    for (PlayerNo player : AllPlayers()) {
        rows[player.row()] = SessionRow(player).away;
    }
    return AwayBytes(rows);
}

std::vector<unsigned char> AwayBytes(const PlayerAway (&rows)[kMaxPlayers]) {
    std::vector<unsigned char> bytes;
    for (const PlayerAway &away : rows) {
        for (const std::uint32_t value : {away.away ? 1u : 0u, away.map, away.stands, away.number, away.door, away.floor, away.build, away.house, away.villagers, away.part, away.last_part, away.half, away.down}) {
            for (int shift = 0; shift < 32; shift += 8) {
                bytes.push_back(static_cast<unsigned char>(value >> shift));
            }
        }
    }
    return bytes;
}

void TakeAway(const unsigned char *bytes) {
    for (PlayerNo player : AllPlayers()) {
        PlayerAway   &row = SessionRow(player).away;
        std::uint32_t away = 0;
        for (std::uint32_t *value : {&away, &row.map, &row.stands, &row.number, &row.door, &row.floor, &row.build, &row.house, &row.villagers, &row.part, &row.last_part, &row.half, &row.down}) {
            *value = 0;
            for (int shift = 0; shift < 32; shift += 8) {
                *value |= static_cast<std::uint32_t>(*bytes++) << shift;
            }
        }
        row.away = away != 0;
    }
}

std::optional<std::uint32_t> FloorBuilt() {
    const CSaveData *save = GetSaveData();
    return save != nullptr ? FloorOf(save->save_dungeon.stage_id, save->save_dungeon.floor_id[save->save_dungeon.stage_id]) : std::nullopt;
}

std::optional<std::uint32_t> FloorOf(int stage, int floor_no) {
    CSaveData *save = GetSaveData();
    if (save == nullptr || stage < 0) {
        return std::nullopt;
    }
    CSaveDataDungeon     &dungeon = save->save_dungeon; // (as LoadDungeonMapFile asks it for the floor it loads)
    const DNG_FLOOR_SAVE *floor = dungeon.GetFloorInfoPtr(stage, floor_no);
    const std::ptrdiff_t  at = floor != nullptr ? floor - dungeon.floor_info : -1;
    if (at < 0 || at >= SAVE_DUNGEON_FLOOR_NUM) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(at + 1);
}

namespace {
// A floor's own load told (CoopSeamLoadFloor). SHARED, lifetime: tick (around one game call that runs alike on every copy of the
// group: told before LoadDungeonMapFile's start, untold at a
// load's end); a floor-to-floor load stays in the dungeon's loop, so the next loop never names it (s9-come-along, job 31540).
bool g_floor_load = false;
// A town's place's own load told (CoopSeamLoadTown): its map and house, as told; none: untold. SHARED, lifetime: tick (as g_floor_load:
// told before EditMapJump's, EditGotoInterior's or EditExitInterior's start, which run alike on every copy of the group; untold at a load's end).
std::optional<PlaceKey> g_town_load;
} // namespace

void FloorLoadTold(bool told) {
    g_floor_load = told;
    if (!told) {
        g_town_load.reset();
    }
}

void TownLoadTold(int map_no, int interior_no) {
    g_town_load = TownKeyAhead(map_no, interior_no);
}

std::optional<std::uint32_t> FloorLoading() {
    if (g_floor_load) {
        return FloorBuilt();
    }
    if (PortNextLoopNo != LOOP_DUNGEON) {
        return std::nullopt;
    }
    // (a mode change into a dungeon: the save names the floor left until InitDungeonMain puts the one it is given, where it is given one)
    return NextInitArg.floor_no >= 0 ? FloorOf(NextInitArg.map_no, NextInitArg.floor_no) : FloorBuilt();
}

std::optional<PlaceKey> PlaceLoading() {
    if (const std::optional<std::uint32_t> floor = FloorLoading()) {
        return PlaceKey{.floor = *floor};
    }
    if (g_town_load) {
        return g_town_load;
    }
    // (a mode change into a town: MainLoop's load, before LoopInit's EditInit jumps to the map it is given; outdoors)
    return PortNextLoopNo == LOOP_EDIT ? std::optional<PlaceKey>(TownKeyAhead(NextInitArg.map_no, -1)) : std::nullopt;
}

std::optional<PlaceKey> KeyAhead(const PlaceAhead &place) {
    if (place.kind == PlaceAhead::Kind::kFloor) {
        const std::optional<std::uint32_t> floor = FloorOf(place.stage, place.floor);
        return floor ? std::optional<PlaceKey>(PlaceKey{.floor = *floor}) : std::nullopt;
    }
    return place.map >= 0 ? std::optional<PlaceKey>(TownKeyAhead(place.map, -1)) : std::nullopt;
}

bool MapBit(int map, int bit) {
    Record record;
    return map >= 0 && map < SAVE_MAP_FLAG_MAX && bit >= 0 && bit < kMapBits && GameRecord(record) &&
           ValueAt(record, WorldWhat::kMapBit, map * kMapBits + bit) != 0;
}

void SetMapBit(int map, int bit) {
    Record record;
    if (map >= 0 && map < SAVE_MAP_FLAG_MAX && bit >= 0 && bit < kMapBits && GameRecord(record)) {
        record.maps[map].SetFlag(bit, 1);
    }
}

void RowPlain(int subject, int medals) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    USER_PICTURE_INFO photo{};
    photo.neta_id = static_cast<short>(subject);
    user->invent_data.LevelCheck(&photo);
    user->invent_data.AddShutterNum(1);
    user->AddYarikomiMedal(medals);
}

std::string RowPlainSaid(std::span<const int> subjects) {
    const CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return {};
    }
    std::string said = " subjects=";
    for (const int subject : subjects) {
        said += std::ranges::find(user->photo_subject, static_cast<s16>(subject)) != std::end(user->photo_subject) ? '1' : '0';
    }
    return said + " photos=" + std::to_string(user->invent_data.shutter_num) + " medals=" + std::to_string(user->yarikomi_medal);
}

void Start() {
    static constexpr WholeRecord kRecords[] = { // (of no player's leave: a player out is whose words come)
        {"g_had", Lifetime::kSession, ResetHad},
    };
    AddWholeRecords(kRecords, static_cast<int>(std::size(kRecords)));
}

} // namespace coop::sync
