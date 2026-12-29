// tell.cpp: what changed in the shared record while players are apart, found by comparing (words.hpp). Jep, 2026-12-16.
#include "coop/sync-world/words.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>
#include <optional>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/box_owner.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/finds.hpp"
#include "coop/core/town_map.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/rod.hpp"
#include "coop/players/town_parts.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/trade.hpp"
#include "coop/sync-world/floor.hpp"
#include "coop/sync-world/record.hpp"
#include "coop/sync-world/town_things.hpp"

namespace coop::sync {
namespace {

constexpr std::size_t kBoardBytes = sizeof(CUserDataManager::used_data);

// What changes while apart and is not carried: each looked at with the slow parts, and said in the log once a parting. (The aquarium's
// fish are things with an id now: sync-items fish.cpp; its clock is the world clock's, the group's already there.) A fishing contest is
// one place's and one day's.
struct Uncarried {
    const char *name = nullptr;
    const void *live = nullptr;
    std::size_t size = 0;
};
constexpr int kUncarried = 1;
bool UncarriedParts(Uncarried (&parts)[kUncarried]) {
    CUserDataManager *user = GetUserDataMan();
    if (GetSaveData() == nullptr || user == nullptr) {
        return false;
    }
    const Uncarried now[] = {
        {"the fishing contest", &user->fish_tournament, sizeof user->fish_tournament},
    };
    static_assert(std::size(now) == kUncarried);
    std::copy(std::begin(now), std::end(now), parts);
    return true;
}

} // namespace

// The record as this copy's group had it at the last compare (words.hpp).
constexpr std::uint32_t kNotSaid = 0xFFFFFFFFu; // (no place's word)

constexpr int kWhereWords = 7; // CONST. a member's in Shadow::where

struct Shadow {
    u32                        story[SAVE_BIT_FLAG_MAX / 32];
    CMapFlagData               maps[SAVE_MAP_FLAG_MAX];
    DNG_FLOOR_SAVE             floors[SAVE_DUNGEON_FLOOR_NUM];
    s16                        counters[SAVE_SHORT_FLAG_MAX];
    s32                        progress;
    s32                        day; // the clock as it was last said (ClockChanges)
    float                      hour;
    MONSTER_BOOK_ENTRY         book[MONSTER_BOOK_ENTRY_MAX];
    QUEST_PLAY_DATA            quests[QUEST_PLAY_DATA_MAX];
    SCOOP_INFO                 scoops[sizeof(CScoopDataManager) / sizeof(SCOOP_INFO)];
    short                      ideas[sizeof(CInventUserData::neta_id) / sizeof(short)];
    INVENT_CREATED_ITEM        made[sizeof(CInventUserData::created_item) / sizeof(INVENT_CREATED_ITEM)];
    struct Keys { // the world's key items (players key_items.hpp), by item number
        std::uint32_t ids[ITEM_NO_MAX];
        std::int16_t  many[ITEM_NO_MAX];
    } keys;
    std::uint32_t              party[USER_CHARA_NUM]; // the story's party (loan.hpp PartyWord)
    FloorSeen                  floor;
    PickupsSeen                pickups;
    unsigned char              heroes[kHeroBytes * kHeroesKept];
    unsigned char              ridepod[kRidepodBytes];
    unsigned char              monster_box[kBoxBytes];
    Plain                      plain;
    s16                        subjects[sizeof(CUserDataManager::photo_subject) / sizeof(s16)];
    struct Bag {
        bool          has = false;
        int           gilda = 0;
        unsigned char board[kBoardBytes];
    } bags[kMaxPlayers];
    std::vector<unsigned char> mods[1 + kMaxPlayers]; // other mods' values that last the session (players ModCells): the world's, then each player's
    std::uint32_t              paid[kMaxPlayers][keys::kPaidCells]; // what each paid for the things there is one of (players key_items.hpp)
    std::vector<unsigned char> uncarried[kUncarried];
    bool                       uncarried_said[kUncarried] = {};
    std::uint32_t              trade[kMaxPlayers][trade::kWords]; // each player's words of a hero trade as last said
    std::uint32_t              calls[kMaxPlayers][story_call::kWords]; // ... of a story scene's question across places
    std::uint32_t              items[kMaxPlayers][between::kWords]; // ... of its items between players
    std::uint32_t              half[kMaxPlayers];                // whether each member's talk is half done, as last said (kNotSaid: said anew)
    std::uint32_t              keeper[Character::kCount];        // whose each character's numbers were (its number; 0: nobody's)
    std::uint32_t              where[1 + kWhereWords * kMaxPlayers]; // the map, then each member's arrival, exact place, floor and its build or its house, the villagers loaded, the town's part and its fall (kNotSaid: said at the next look)

    Record View() {
        Record record;
        record.story = story;
        record.maps = maps;
        record.floors = floors;
        record.counters = counters;
        record.progress = &progress;
        record.day = &day;
        record.hour = &hour;
        record.book = book;
        record.quests = quests;
        record.scoops = scoops;
        record.heroes = heroes;
        record.ridepod = ridepod;
        record.monster_box = monster_box;
        record.plain = &plain;
        return record;
    }
};

namespace {

// A part compared whole first (most frames nothing changed); its kinds are looked at only when it differs.
template <typename T> bool Same(const T &shadow, const void *live) {
    return std::memcmp(static_cast<const void *>(&shadow), live, sizeof shadow) == 0;
}
template <typename T> void Copy(T &into, const void *from) {
    std::memcpy(static_cast<void *>(&into), from, sizeof into);
}

// The kinds whose word says how many more, and those said only when the value grew (the greatest is their rule).
bool Gains(WorldWhat what) {
    return what == WorldWhat::kFloorKills || what == WorldWhat::kMonsterKills || what == WorldWhat::kPhotosTaken || what == WorldWhat::kFishCaught;
}
// ... and those whose word says how many more or fewer (medals), or how many fewer (a townsperson's points: they come back by each
// group's own clock, so only what was spent is said).
bool Counts(WorldWhat what) {
    return Gains(what) || what == WorldWhat::kMedals || what == WorldWhat::kTownsfolkSpent;
}
// A scene's villager_time or sub_villager_time as its word says it: 0 none loaded, 1 the day's, 2 the night's.
std::uint32_t VillagersOf(int loaded) {
    return loaded == 0 ? 1u : loaded == 1 ? 2u : 0u;
}
bool Grows(WorldWhat what) {
    return Gains(what) || what == WorldWhat::kProgress || what == WorldWhat::kVisits || what == WorldWhat::kSpheda ||
           what == WorldWhat::kQuestCleared || what == WorldWhat::kScoop || what == WorldWhat::kTownBegun || what == WorldWhat::kTownTold ||
           what == WorldWhat::kFishSize || what == WorldWhat::kFishWeight || what == WorldWhat::kCostume || what == WorldWhat::kSpecialBought;
}
// What a change is said as: the new value, or how many more (medals: or fewer), or how many fewer.
std::uint32_t Said(WorldWhat what, std::uint32_t now, std::uint32_t before) {
    if (Gains(what) || what == WorldWhat::kMedals) {
        return now - before;
    }
    return what == WorldWhat::kTownsfolkSpent ? before - now : SetsAnew(what) ? before << 16 | now : now;
}

// Every place of one kind that differs, said by its rule. first, count: the places looked at (one person's of the heroes').
void Differ(const Record &live, const Record &was, WorldWhat what, int first, int count, std::vector<WorldWord> &into) {
    for (int i = first; i < first + count; ++i) {
        const std::uint32_t now = ValueAt(live, what, i);
        const std::uint32_t before = ValueAt(was, what, i);
        if (now == before || (Grows(what) && static_cast<std::int32_t>(now) < static_cast<std::int32_t>(before)) ||
            (what == WorldWhat::kBestTime && now == 0) ||
            (what == WorldWhat::kTownsfolkSpent && static_cast<std::int32_t>(now) > static_cast<std::int32_t>(before))) {
            continue;
        }
        into.push_back(WorldWord{what, static_cast<std::uint16_t>(i), Said(what, now, before)});
    }
}
void Differ(const Record &live, const Record &was, WorldWhat what, std::vector<WorldWord> &into) {
    Differ(live, was, what, 0, WorldWhatPlaces(what), into);
}

// A rod's bait is one item, so it is said whole: never some cells of one group's bait in another's.
void BaitChanges(const Record &live, const Record &was, std::vector<WorldWord> &into) {
    constexpr int         kCells = static_cast<int>(sizeof(CGameDataUsed) / 4);
    constexpr std::size_t kRodBytes = sizeof(CGameDataUsed);
    for (int rod = 0; rod * kCells < WorldWhatPlaces(WorldWhat::kBaitCell); ++rod) {
        const std::size_t at = static_cast<std::size_t>(rod) * kRodBytes;
        if (std::memcmp(live.plain->bait + at, was.plain->bait + at, kRodBytes) == 0) {
            continue;
        }
        for (int cell = rod * kCells; cell < (rod + 1) * kCells; ++cell) {
            into.push_back(WorldWord{WorldWhat::kBaitCell, static_cast<std::uint16_t>(cell), ValueAt(live, WorldWhat::kBaitCell, cell)});
        }
    }
}

void BagAgain(Shadow::Bag &was, const std::optional<LiveBag> &bag) {
    was.has = bag.has_value();
    if (bag) {
        was.gilda = *bag->gilda;
        std::memcpy(was.board, bag->board, kBoardBytes);
    }
}

void BagChanges(Shadow &s, PlayerNo player, std::vector<WorldWord> &into) {
    const std::optional<LiveBag> bag = LiveBagOf(player);
    Shadow::Bag                 &was = s.bags[player.row()];
    if (bag && was.has && *bag->gilda != was.gilda) {
        into.push_back(WorldWord{WorldWhat::kGilda, 0, static_cast<std::uint32_t>(*bag->gilda)});
    }
    if (bag && was.has && std::memcmp(bag->board, was.board, kBoardBytes) != 0) {
        for (std::size_t at = 0; at < kBoardBytes; at += 4) {
            std::uint32_t now = 0;
            std::memcpy(&now, bag->board + at, 4);
            if (std::memcmp(&now, was.board + at, 4) == 0) {
                continue;
            }
            into.push_back(WorldWord{WorldWhat::kBagCell, static_cast<std::uint16_t>(at / 4), now});
        }
    }
    BagAgain(was, bag);
}

// (after its bag's: a material given back is in the bag and off the note in one step)
void PaidChanges(Shadow &s, PlayerNo player, std::vector<WorldWord> &into) {
    const keys::PaidCells now = keys::PaidOf(player);
    for (std::size_t i = 0; i < now.size(); ++i) {
        if (std::exchange(s.paid[player.row()][i], now[i]) != now[i]) {
            into.push_back(WorldWord{WorldWhat::kPaidFor, static_cast<std::uint16_t>(i), now[i]});
        }
    }
}

std::uint32_t KeeperNow(int character) {
    const std::optional<PlayerNo> keeper = trade::KeeperOf(*Character::FromNumber(character));
    return keeper ? static_cast<std::uint32_t>(keeper->number()) : 0;
}
void KeepersAgain(Shadow &s) {
    for (int character = 0; character < Character::kCount; ++character) {
        s.keeper[character] = KeeperNow(character);
    }
}
void TradeAgain(Shadow &s) {
    for (PlayerNo player : AllPlayers()) {
        for (int i = 0; i < trade::kWords; ++i) {
            s.trade[player.row()][i] = trade::WordOf(player, i);
        }
        for (int i = 0; i < story_call::kWords; ++i) {
            s.calls[player.row()][i] = story_call::WordOf(player, i);
        }
        for (int i = 0; i < between::kWords; ++i) {
            s.items[player.row()][i] = between::WordOf(player, i);
        }
    }
}
bool TradeSaid(const Shadow &s) {
    for (PlayerNo player : AllPlayers()) {
        for (int i = 0; i < trade::kWords; ++i) {
            if (s.trade[player.row()][i] != trade::WordOf(player, i)) {
                return true;
            }
        }
    }
    return false;
}
// The players' words of a trade across places, after the last of what each had of its hero until then. With a yes (or a trade in its place told) the hero the player got
// is said whole: what its player before did last there is not put in over it any more (PutOwn), so nothing else makes it one on both sides.
void TradeChanges(Shadow &s, const Record &live, Changed &changed) {
    for (PlayerNo player : AllPlayers()) {
        for (int i = 0; i < trade::kWords; ++i) {
            const std::uint32_t word = trade::WordOf(player, i);
            if (std::exchange(s.trade[player.row()][i], word) == word || word == 0) {
                continue;
            }
            std::vector<WorldWord> &into = changed.own[player.row()];
            into.push_back(WorldWord{WorldWhat::kTrade, static_cast<std::uint16_t>(i), word});
            const std::optional<HeroId> got = trade::HeroWhole(i, word) ? roster::PersonOf(player) : std::nullopt; // (a badge got: no hero's numbers)
            const int                   chr_no = got ? got->chr_no() : kHeroesKept;
            const int                   record = trade::HeroWhole(i, word) && !got && roster::CharacterOf(player) ? roster::CharacterOf(player)->number() - Character::kHeroes : -1;
            for (int cell = 0; record >= 0 && cell < box::kRecordCells; ++cell) { // (its record of the box, its owner's now)
                const auto at = static_cast<std::uint16_t>(record * box::kRecordCells + cell);
                into.push_back(WorldWord{WorldWhat::kBoxCell, at, ValueAt(live, WorldWhat::kBoxCell, at)});
            }
            for (int cell = 0; chr_no < kHeroesKept && cell < kHeroCells; ++cell) {
                const auto at = static_cast<std::uint16_t>(chr_no * kHeroCells + cell);
                into.push_back(WorldWord{WorldWhat::kHeroCell, at, ValueAt(live, WorldWhat::kHeroCell, at)});
            }
            for (int cell = 0; chr_no == 0 && cell < WorldWhatPlaces(WorldWhat::kRidepodCell); ++cell) {
                into.push_back(WorldWord{WorldWhat::kRidepodCell, static_cast<std::uint16_t>(cell), ValueAt(live, WorldWhat::kRidepodCell, cell)});
            }
        }
    }
}

// Other mods' values that last the session, by the cell: the world's the newest, each player's its own copy's word.
void ModChanges(Shadow &s, Changed &changed) {
    for (int row = -1; row < kMaxPlayers; ++row) {
        std::vector<unsigned char> &was = s.mods[1 + row];
        const std::optional<PlayerNo> player = PlayerNo::FromRow(row); // (nobody: the world's)
        for (const swap::ModCellSaid &cell : swap::ModCellsUnlike(player, was)) {
            (player ? changed.own[row] : changed.world).push_back(WorldWord{player ? WorldWhat::kModOwnCell : WorldWhat::kModWorldCell, static_cast<std::uint16_t>(cell.cell), cell.value});
        }
        was = swap::ModCells(player);
    }
}
void ModsAgain(Shadow &s) {
    for (int row = -1; row < kMaxPlayers; ++row) {
        s.mods[1 + row] = swap::ModCells(PlayerNo::FromRow(row));
    }
}

// The monster box's cells, each its owner's (players box_owner.hpp) as the last look had it; one that is whoever's changed it is told by this
// group's lowest player.
void BoxChanges(const Shadow &s, const Record &live, const Record &was, Changed &changed) {
    std::optional<PlayerNo> here;
    for (PlayerNo player : AllPlayers()) {
        here = !here && roster::In(player) && !SessionRow(player).away.away ? player : here;
    }
    if (!here || Same(s.monster_box, live.monster_box)) {
        return;
    }
    const auto cell_of = [](const Record &record) { return [&record](int cell) { return ValueAt(record, WorldWhat::kBoxCell, cell); }; };
    const auto keeper = [&](Character character) { return PlayerNo::FromNumber(static_cast<int>(s.keeper[character.number()])); };
    box::Tell(WorldWhatPlaces(WorldWhat::kBoxCell), cell_of(live), cell_of(was), *here, keeper, [&](PlayerNo teller, int cell, std::uint32_t value) {
        changed.own[teller.row()].push_back(WorldWord{WorldWhat::kBoxCell, static_cast<std::uint16_t>(cell), value});
    });
}

// The heroes', the Ridepod's and the badges' numbers, each its one owner's: the player who played that person at the last look, as these
// changes are from before (a hero that is nobody's: none).
void SlowChanges(Shadow &s, const Record &live, Changed &changed) {
    ModChanges(s, changed);
    const Record was = s.View();
    BoxChanges(s, live, was, changed);
    for (int chr_no = 0; chr_no < kHeroesKept; ++chr_no) {
        const std::optional<PlayerNo> owner = PlayerNo::FromNumber(static_cast<int>(s.keeper[chr_no]));
        if (!owner) {
            continue;
        }
        std::vector<WorldWord> &into = changed.own[owner->row()];
        Differ(live, was, WorldWhat::kHeroCell, chr_no * kHeroCells, kHeroCells, into);
        if (chr_no == 0) {
            Differ(live, was, WorldWhat::kRidepodCell, into);
        }
    }
    KeepersAgain(s);
    Copy(s.heroes, live.heroes);
    Copy(s.ridepod, live.ridepod);
    Copy(s.monster_box, live.monster_box);
    Uncarried parts[kUncarried];
    for (int i = 0; UncarriedParts(parts) && i < kUncarried; ++i) {
        if (!s.uncarried_said[i] && std::memcmp(s.uncarried[i].data(), parts[i].live, parts[i].size) != 0) {
            s.uncarried_said[i] = true;
            coop::LogLine("sync-world: %s changed while players are apart: not carried to the rest\n", parts[i].name);
        }
    }
}

// Ideas and inventions are sets packed in the order they came, so a place means nothing between groups: an id that was not there.
void SetChanges(Shadow &s, std::vector<WorldWord> &into) {
    const CInventUserData &now = GetUserDataMan()->invent_data;
    if (!Same(s.ideas, now.neta_id)) {
        for (const short idea : now.neta_id) {
            if (idea > 0 && std::find(std::begin(s.ideas), std::end(s.ideas), idea) == std::end(s.ideas)) {
                into.push_back(WorldWord{WorldWhat::kIdea, 0, static_cast<std::uint32_t>(idea)});
            }
        }
        Copy(s.ideas, now.neta_id);
    }
    const auto &subjects = GetUserDataMan()->photo_subject; // (a set packed in the order they came, as the ideas)
    if (!Same(s.subjects, subjects)) {
        for (const s16 subject : subjects) {
            if (subject > 0 && std::find(std::begin(s.subjects), std::end(s.subjects), subject) == std::end(s.subjects)) {
                into.push_back(WorldWord{WorldWhat::kPhotoSubject, 0, static_cast<std::uint32_t>(subject)});
            }
        }
        Copy(s.subjects, subjects);
    }
    if (!Same(s.made, now.created_item)) {
        for (const INVENT_CREATED_ITEM &item : now.created_item) {
            if (item.item_id > 0 && std::none_of(std::begin(s.made), std::end(s.made), [&](const auto &was) { return was.item_id == item.item_id; })) {
                into.push_back(WorldWord{WorldWhat::kInvention, 0, static_cast<std::uint32_t>(item.item_id)});
            }
        }
        Copy(s.made, now.created_item);
    }
}

void KeysNow(Shadow::Keys &now) {
    std::ranges::copy(keys::Ids(), now.ids);
    std::ranges::copy(keys::Numbers(), now.many);
}
// A key item's id found or gone is said as it is, so each group has it, or is rid of it, once; of one that is counted, how many more
// or fewer. A floor's own key is never said: it is of use on its floor alone, where its group stands; one who comes there takes the
// group's list (players BagsCarried).
void KeyChanges(Shadow &s, std::vector<WorldWord> &into) {
    Shadow::Keys now;
    KeysNow(now);
    if (Same(s.keys, &now)) {
        return;
    }
    for (int i = 1; i < ITEM_NO_MAX; ++i) {
        const auto say = [&](WorldWhat what, std::uint32_t value) {
            if (value != 0 && GetItemDataType(i) != ITEM_DATA_DUNGEON_KEY) {
                into.push_back(WorldWord{what, static_cast<std::uint16_t>(i), value});
            }
        };
        if (now.ids[i] != s.keys.ids[i]) { // (spent before found: a hearer has one of it at a time)
            say(WorldWhat::kKeyGone, s.keys.ids[i]);
            say(WorldWhat::kKeyFound, now.ids[i]);
        }
        const int more = now.many[i] - s.keys.many[i];
        say(more > 0 ? WorldWhat::kKeyFound : WorldWhat::kKeyGone, static_cast<std::uint32_t>(std::abs(more)));
    }
    s.keys = now;
}

// What each player found in the step that the others hear of (players finds.hpp; DC1 CoopWorldsPickupNotice): its own word, with the floor it
// stands on for one only that floor hears of. One of a floor's off every floor has nobody to tell (DC1's same).
void FindChanges(Changed &changed) {
    for (PlayerNo player : AllPlayers()) {
        const finds::Finds  found = finds::TakeFinds(player);
        const PlayerAway   &away = SessionRow(player).away;
        const std::uint32_t floor = CurrentPlace() == Place::kDungeon ? away.floor : 0;
        for (int i = 0; i < found.count; ++i) {
            const bool everyone = finds::AudienceOf(found.items[i]) == finds::Audience::kEveryone;
            if (everyone || floor != 0) {
                changed.own[player.row()].push_back(WorldWord{WorldWhat::kFound, static_cast<std::uint16_t>(found.items[i]), everyone ? 0 : floor});
            }
        }
    }
}

// The story's party (players loan.hpp PartyWord).
void PartyAgain(Shadow &s) {
    for (int chr_no = 0; chr_no < USER_CHARA_NUM; ++chr_no) {
        s.party[chr_no] = loan::PartyWord(chr_no);
    }
}
bool PartyChanged(const Shadow &s) {
    for (int chr_no = 0; chr_no < USER_CHARA_NUM; ++chr_no) {
        if (s.party[chr_no] != loan::PartyWord(chr_no)) {
            return true;
        }
    }
    return false;
}
// Said after the heroes' numbers of the same look: as the story takes a hero out, the hearer's loan keeps the record as the scene left it, her
// quick items in the bag already (else they are in the bag and, at that loan's end, on her too).
void PartyChanges(Shadow &s, std::vector<WorldWord> &into) {
    for (int chr_no = 0; chr_no < USER_CHARA_NUM; ++chr_no) {
        const std::uint32_t now = loan::PartyWord(chr_no);
        if (std::exchange(s.party[chr_no], now) != now) {
            into.push_back(WorldWord{WorldWhat::kStoryParty, static_cast<std::uint16_t>(chr_no), now});
        }
    }
}

// The world's clock (s10-time-of-day): said as it passes a quarter of an hour, some nine seconds, and so at every change of the time of day
// and every midnight (the game's bands begin at whole hours: mapload.cpp:71-88). Two groups' clocks run alike; what parts them is a group
// whose world stands (a menu, a scene, a load), and the other's word brings it on. One set back by a scene is that group's: nothing is said.
void ClockChanges(Shadow &s, const Record &live, std::vector<WorldWord> &into) {
    constexpr std::uint32_t kQuarter = kClockHour / 4;
    const std::uint32_t     now = ClockWord(*live.day, *live.hour), was = ClockWord(s.day, s.hour);
    if (now / kQuarter == was / kQuarter) {
        return;
    }
    if (now > was) {
        into.push_back(WorldWord{WorldWhat::kClock, 0, now});
    }
    s.day = *live.day;
    s.hour = *live.hour;
}

} // namespace

bool Changed::empty() const {
    return world.empty() && after.empty() && std::all_of(std::begin(own), std::end(own), [](const auto &words) { return words.empty(); });
}

bool AddsUp(const WorldWord &word) {
    return Counts(word.what) || ((word.what == WorldWhat::kKeyFound || word.what == WorldWhat::kKeyGone) && keys::Counted(word.index));
}

ShadowPtr ShadowStart(bool together) {
    Uncarried parts[kUncarried];
    if (!UncarriedParts(parts)) {
        return nullptr;
    }
    ShadowPtr shadow(new Shadow());
    ShadowSayWhere(*shadow); // (a hearer knows none yet)
    ShadowAgain(*shadow);
    TradeAgain(*shadow);
    for (int i = 0; i < kUncarried; ++i) {
        const auto *from = static_cast<const unsigned char *>(parts[i].live);
        shadow->uncarried[i].assign(from, from + parts[i].size);
        shadow->uncarried_said[i] = together;
    }
    return shadow;
}

void ShadowEnds::operator()(Shadow *shadow) const {
    delete shadow;
}

// While a look reads the record: what a player's menu has off its bag is told as it would lie at home, so the other groups, which hear of no hand, have it in
// that bag, where they put it as its player left them (players StepOut), and hear it move from there. DC1's menus never take an item out of its place.
// (not the words of a trade: what was put in may have been answered in the same moment, and that answer is still to be said)
void ShadowAgain(Shadow &s) {
    const rod::AsPutAway away;
    const MenusAsHome    menus;
    Record live;
    if (!GameRecord(live)) {
        return;
    }
    const CInventUserData &ideas = GetUserDataMan()->invent_data;
    Copy(s.story, live.story);
    Copy(s.maps, live.maps);
    Copy(s.floors, live.floors);
    Copy(s.counters, live.counters);
    Copy(s.progress, live.progress);
    Copy(s.day, live.day);
    Copy(s.hour, live.hour);
    Copy(s.book, live.book);
    Copy(s.quests, live.quests);
    Copy(s.scoops, live.scoops);
    Copy(s.ideas, ideas.neta_id);
    Copy(s.made, ideas.created_item);
    KeysNow(s.keys);
    PartyAgain(s);
    s.floor = FloorNow();
    s.pickups = PickupsNow();
    Copy(s.heroes, live.heroes);
    Copy(s.ridepod, live.ridepod);
    Copy(s.monster_box, live.monster_box);
    GamePlain(s.plain);
    Copy(s.subjects, GetUserDataMan()->photo_subject);
    KeepersAgain(s);
    for (PlayerNo player : AllPlayers()) {
        BagAgain(s.bags[player.row()], LiveBagOf(player));
        std::ranges::copy(keys::PaidOf(player), s.paid[player.row()]);
    }
    ModsAgain(s);
}

namespace {

// What a look compares, each part's bytes in one order.
template <typename Part> void EachPart(Shadow &s, Part &&part) {
    const auto whole = [&](auto &one) { part(reinterpret_cast<unsigned char *>(&one), sizeof one); };
    whole(s.story);
    whole(s.maps);
    whole(s.floors);
    whole(s.counters);
    whole(s.progress);
    whole(s.day);
    whole(s.hour);
    whole(s.book);
    whole(s.quests);
    whole(s.scoops);
    whole(s.ideas);
    whole(s.made);
    whole(s.keys);
    whole(s.party);
    whole(s.floor);
    whole(s.pickups);
    whole(s.heroes);
    whole(s.ridepod);
    whole(s.monster_box);
    whole(s.plain);
    whole(s.subjects);
    whole(s.trade);
    whole(s.calls);
    whole(s.items);
    whole(s.half);
    whole(s.keeper);
    whole(s.where);
    whole(s.paid);
    for (Shadow::Bag &bag : s.bags) {
        whole(bag.gilda);
        whole(bag.board);
    }
    for (std::vector<unsigned char> &cells : s.mods) { // (as long on every copy with the same mods)
        part(cells.data(), cells.size());
    }
}
std::vector<unsigned char> Flat(Shadow &s) {
    std::vector<unsigned char> bytes;
    EachPart(s, [&](const unsigned char *at, std::size_t size) { bytes.insert(bytes.end(), at, at + size); });
    return bytes;
}
constexpr std::size_t kBehindBytes = 5; // a byte's place (four bytes, low first), and what the last look saw there

} // namespace

void OwnModWords(PlayerNo player, Changed &changed) {
    for (const swap::ModCellSaid &cell : swap::ModCellsWhole(player)) {
        changed.own[player.row()].push_back(WorldWord{WorldWhat::kModOwnCell, static_cast<std::uint16_t>(cell.cell), cell.value});
    }
}

void ShadowSayWhere(Shadow &shadow) {
    std::fill(std::begin(shadow.where), std::end(shadow.where), kNotSaid);
    std::fill(std::begin(shadow.half), std::end(shadow.half), kNotSaid);
}

ShadowPtr ShadowCopy(const Shadow &shadow) {
    return ShadowPtr(new Shadow(shadow));
}

std::vector<unsigned char> ShadowBehind(const Shadow &shadow) {
    const ShadowPtr was = ShadowCopy(shadow), now = ShadowCopy(shadow);
    ShadowAgain(*now);
    TradeAgain(*now);
    ShadowSayWhere(*now); // (as an arriver's begins: where its group said it stands goes along whole)
    const std::vector<unsigned char> before = Flat(*was), live = Flat(*now);
    std::vector<unsigned char>       behind;
    for (std::size_t i = 0; i < live.size(); ++i) {
        if (before[i] != live[i]) {
            for (int shift = 0; shift < 32; shift += 8) {
                behind.push_back(static_cast<unsigned char>(i >> shift));
            }
            behind.push_back(before[i]);
        }
    }
    return behind;
}

bool ShadowPutBehind(Shadow &shadow, const unsigned char *bytes, std::size_t size) {
    std::vector<unsigned char> flat = Flat(shadow);
    for (std::size_t at = 0; at < size; at += kBehindBytes) {
        std::size_t place = 0;
        for (std::size_t i = 0; size - at >= kBehindBytes && i < 4; ++i) {
            place |= static_cast<std::size_t>(bytes[at + i]) << (8 * i);
        }
        if (size - at < kBehindBytes || place >= flat.size()) {
            return false;
        }
        flat[place] = bytes[at + 4];
    }
    const unsigned char *from = flat.data();
    EachPart(shadow, [&](unsigned char *at, std::size_t part) {
        std::memcpy(at, from, part);
        from += part;
    });
    return true;
}

bool ShadowBehindFits(const unsigned char *bytes, std::size_t size) {
    const ShadowPtr as_long(new Shadow()); // (its length alone counts: other mods' values are its only parts of no fixed one)
    as_long->mods[0] = swap::ModCells(std::nullopt);
    for (PlayerNo player : AllPlayers()) {
        as_long->mods[1 + player.row()] = swap::ModCells(player);
    }
    return ShadowPutBehind(*as_long, bytes, size);
}

PlayerAway StandsAs(PlayerNo player) {
    PlayerAway row = SessionRow(player).away;
    row.map = 0;
    for (PlayerNo each : AllPlayers()) { // (its members are in one place)
        row.map = BodyOf(each) != nullptr ? PlaceWord(WhereIs(each)) : row.map;
    }
    const CScene *const scene = CurrentPlace() == Place::kTown ? GetMainScene() : nullptr;
    HoursWord hours;
    if (scene != nullptr) {
        hours.main = VillagersOf(scene->villager_time);
        for (int slot = 1; slot <= kTownRooms; ++slot) {
            hours.slot[slot - 1] = VillagersOf(slot == 1 ? scene->sub_villager_time : RoomFolkTime(slot));
        }
    }
    row.villagers = hours.Word();
    row.part = scene != nullptr ? PartsWordOf(player).Word() : 0;
    row.last_part = static_cast<std::uint32_t>(PartsWord::From(row.part).own);
    // (after the arrival's number, which takes the floor before it back; a member's row keeps its last floor in a town)
    const bool floor = CurrentPlace() == Place::kDungeon && row.floor != 0;
    row.floor = floor ? row.floor : 0;
    row.build = floor ? row.build : 0;
    // (no floor: in a town, the door of the house its group stands behind, 0 outdoors: a place's key, players PlaceKey; s9-town-record)
    row.house = !floor && CurrentPlace() == Place::kTown ? DoorBehind() : 0;
    row.down = DownWordOf(player);
    row.half = TalkIsHalf(player) ? PlayerAway::kHalfOfWorld | PlayerAway::kHalfOwn : 0; // (a new friend's save has the half that talk did so far)
    return row;
}

// Whether a member's talk is half done, in both streams its changes are said in, each in its order (link NumberWords): the first of what a look found,
// or, as none is any more, the last of a look at everything.
static void TalkChanges(Shadow &s, Changed &into, bool begins) {
    for (PlayerNo player : AllPlayers()) {
        const std::uint32_t half = TalkIsHalf(player) ? 1 : 0;
        if (BodyOf(player) != nullptr && (half != 0) == begins && std::exchange(s.half[player.row()], half) != half) {
            into.world.push_back(WorldWord{WorldWhat::kTalkHalf, static_cast<std::uint16_t>(player.row()), half});
            into.own[player.row()].push_back(WorldWord{WorldWhat::kOwnTalkHalf, 0, half});
        }
    }
}

void Changes(Shadow &s, Changed &changed, bool slow, std::uint32_t stands) {
    const rod::AsPutAway away; // (a player cut off while it fishes: its rod's points are told of the rod, not of the weapon the others see on its hero)
    const MenusAsHome    menus;
    Record live;
    if (!GameRecord(live)) {
        return;
    }
    const Record was = s.View();
    Plain        plain;
    GamePlain(plain);
    live.plain = &plain;
    TalkChanges(s, changed, true);
    const auto look = [&](auto &part, const void *now, std::initializer_list<WorldWhat> kinds) {
        if (Same(part, now)) {
            return;
        }
        for (const WorldWhat what : kinds) {
            Differ(live, was, what, changed.world);
        }
        Copy(part, now);
    };
    look(s.story, live.story, {WorldWhat::kStoryBit});
    look(s.maps, live.maps, {WorldWhat::kMapBit});
    look(s.floors, live.floors, {WorldWhat::kFloorBit, WorldWhat::kVisits, WorldWhat::kFloorKills, WorldWhat::kBestTime, WorldWhat::kSpheda});
    look(s.counters, live.counters, {WorldWhat::kCounter});
    look(s.progress, live.progress, {WorldWhat::kProgress});
    ClockChanges(s, live, changed.world);
    look(s.book, live.book, {WorldWhat::kMonsterKills});
    look(s.quests, live.quests, {WorldWhat::kQuestTaken, WorldWhat::kQuestCleared});
    look(s.scoops, live.scoops, {WorldWhat::kScoop});
    if (!Same(s.plain, &plain)) {
        BaitChanges(live, was, changed.world);
    }
    look(s.plain, &plain,
         {WorldWhat::kTownBegun, WorldWhat::kTownTold, WorldWhat::kTownMet, WorldWhat::kTownCulture, WorldWhat::kPhotosTaken, WorldWhat::kMedals,
          WorldWhat::kFishSize, WorldWhat::kFishWeight, WorldWhat::kFishCaught, WorldWhat::kCostume, WorldWhat::kTownsfolk, WorldWhat::kTownsfolkSpent,
          WorldWhat::kSpecialBought});
    SetChanges(s, changed.world);
    KeyChanges(s, changed.world);
    FloorChanges(s.floor, changed.world);
    PickupChanges(s.pickups, changed.world);
    for (PlayerNo player : AllPlayers()) {
        BagChanges(s, player, changed.own[player.row()]);
        PaidChanges(s, player, changed.own[player.row()]);
    }
    FindChanges(changed);
    // Where this group stands (its members are in one place): each member's own word, for the copy that plays it.
    const std::uint32_t map = StandsAs(*AllPlayers().begin()).map;
    const bool          moved = std::exchange(s.where[0], map) != map;
    for (PlayerNo player : AllPlayers()) {
        std::uint32_t *const said = &s.where[1 + kWhereWords * player.row()];
        // (a member with no body here yet stands here too: at a dungeon's floor list only the game's own body is loaded)
        if (BodyOf(player) == nullptr && (stands == 0 || !roster::In(player) || SessionRow(player).away.away)) {
            continue;
        }
        std::vector<WorldWord> &own = changed.own[player.row()];
        if (moved) {
            own.push_back(WorldWord{WorldWhat::kWhere, 0, map});
        }
        constexpr auto      kMost = static_cast<std::uint32_t>(WorldWhatPlaces(WorldWhat::kWhere) - 2);
        const std::uint32_t number = std::min(SessionRow(player).away.number, kMost);
        if (said[0] != number || said[1] != stands) {
            said[0] = number;
            said[1] = stands;
            own.push_back(WorldWord{WorldWhat::kWhere, static_cast<std::uint16_t>(number + 1), stands});
        }
        const PlayerAway    as = StandsAs(player);
        const std::uint32_t stood[2] = {as.floor, as.floor != 0 ? as.build : as.house};
        // (before the place itself, so no copy finds who stands there without it)
        if (said[4] != as.villagers) {
            said[4] = as.villagers;
            own.push_back(WorldWord{WorldWhat::kVillagers, 0, as.villagers});
        }
        if (said[5] != as.part) {
            said[5] = as.part;
            own.push_back(WorldWord{WorldWhat::kPart, 0, as.part});
        }
        if (std::exchange(said[6], as.down) != as.down) {
            own.push_back(WorldWord{WorldWhat::kDown, 0, as.down});
        }
        if (said[2] != stood[0] || said[3] != stood[1]) {
            said[2] = stood[0];
            said[3] = stood[1];
            own.push_back(WorldWord{WorldWhat::kFloorStood, static_cast<std::uint16_t>(stood[0]), stood[1]});
        }
    }
    if (slow || TradeSaid(s) || PartyChanged(s)) {
        SlowChanges(s, live, changed);
    }
    TradeChanges(s, live, changed);
    PartyChanges(s, changed.after);
    for (PlayerNo player : AllPlayers()) { // (a story scene's question across places: each word as it changes, as a trade's)
        for (int i = 0; i < story_call::kWords; ++i) {
            const std::uint32_t word = story_call::WordOf(player, i);
            if (std::exchange(s.calls[player.row()][i], word) != word && word != 0) {
                changed.own[player.row()].push_back(WorldWord{WorldWhat::kStory, static_cast<std::uint16_t>(i), word});
            }
        }
        for (int i = 0; i < between::kWords; ++i) { // (its items between players, after what its bag gave or got; an id's end is told too)
            const std::uint32_t word = between::WordOf(player, i);
            if (std::exchange(s.items[player.row()][i], word) != word) {
                changed.own[player.row()].push_back(WorldWord{WorldWhat::kItems, static_cast<std::uint16_t>(i), word});
            }
        }
    }
    if (slow) { // (the heroes' numbers are in: nothing the talk changed is left to find)
        TalkChanges(s, changed, false);
    }
}

} // namespace coop::sync
