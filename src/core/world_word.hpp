// world_word.hpp: a world's word: one value of the shared record that changed while players are apart (s9-world-words;
// design-principles B1, C1, C4, G1). Jep, 2026-12-16. DC1's coop_worlds.cpp enum What and its Progress: a kind, a place in the
// record and a value; DC2's kinds are its own record's. Here in core, each kind with its name and how many places it has, so
// that session (the command, checked as it is read) and sync-world (the record and each kind's rule) read the one list.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "coop/core/player_types.hpp"

namespace coop {

enum class WorldWhat : std::uint8_t {
    // the world's, said by the group's leading player's copy
    kStoryBit,     // a story flag, on or off
    kMapBit,       // a map's flag (a chest opened), on or off: the map times 128, and its flag
    kFloorBit,     // a floor's mark (open, clear, its medals), on or off: the floor times 16, and its bit
    kCounter,      // a story counter: the newest value (the scripts set it up and down), and in the high half the one it was
    kCounterStill, // ... of a frame both sides of a cut may have: only where it is still what it was (s9-drop-kept)
    kProgress,     // the story's point: the greatest (the scripts set a chapter's number)
    kClock,        // the world's clock, its day and its hour in one number (ClockWord): the furthest (s10-time-of-day)
    kVisits,       // a floor's visits: the greatest
    kFloorKills,   // a floor's kills: so many more
    kBestTime,     // a floor's best time: the least
    kSpheda,       // a floor's Spheda cleared: the greatest
    kMonsterKills, // a monster's kills in the book: so many more
    kQuestTaken,   // a request taken on: the newest value (the scripts set it), and in the high half the one it was
    kQuestStill,   // ... as kCounterStill
    kQuestCleared, // a request fulfilled: the greatest
    kIdea,         // an idea learnt, by its number
    kInvention,    // an invention made, by its item
    kScoop,        // a scoop known, or had: the greatest
    kTownBegun,    // a town's first parts are put (its save count past 0): the greatest
    kTownTold,     // a town's request or condition the players were told of: on (80 a town: 16 requests, 64 conditions)
    kTownMet,      // a town's condition met or not: the newest (its next load works it out again from the layout)
    kTownCulture,  // a town's culture points: the newest (the same)
    kPhotoSubject, // a subject photographed, by its number
    kPhotosTaken,  // how many photos were taken: so many more
    kMedals,       // medals: so many more or fewer (a shop spends them)
    kFishSize,     // a fish's largest size: the greatest (a float's bits: none is below 0, so they order alike)
    kFishWeight,   // a fish's largest weight: the same
    kFishCaught,   // how many of a fish were caught: so many more
    kContestFish,  // a fish entered in the fishing contest, by its item, its size and its weight: one more (sync-world contest.cpp)
    kContest,      // of the contest: the story's first one, its list emptied by the result, its end, the rank won (contest.cpp Said)
    kCostume,      // a costume had: on
    kTownsfolk,    // a townsperson's number and status, without whose pick it is (each player's own): the newest
    kTownsfolkSpent, // ability points of a townsperson spent: so many fewer (they come back by each group's own clock)
    kSpecialBought, // special shop items bought: the greatest
    kBaitCell,     // four bytes of the bait on a rod: the newest (the rod times 27, and which; any player's menu fits it)
    kStoryParty,   // whether the story has that person or form in its party, and with a hero whether it can be changed to, in one word: the newest, as the
                   // story flag its scene sets, so the two agree on every copy (s9-joined-hero-kept)
    kKeyFound,     // a key item found: its number, and its id, or of one that is counted how many (s9-key-items)
    kKeyGone,      // a key item spent: the same
    kModWorldCell, // four bytes of a world value of another mod's (state mod_door.hpp) that lasts the session: the newest
    // what a floor holds, of no meaning on another floor or another build of it (s9-drop-kept; sync-world floor.hpp)
    kFloorChest,   // a chest opened: its slot where it was opened, and which chest it was
    kFloorGate,    // a gate opened with its key: which, and the floor's build
    kFloorShown,   // what the floor's Map or Magic Crystal shows of it: which, and the floor's build
    kFloorSeen,    // the small map's cells shown: which sixteen, half the build's number, and a bit a cell
    kPickup,       // a thing that lay about in a place for one visit, taken: which (sync-world town_things.cpp has the list)
    kTalkHalf,     // whether that row's player has a town's own talk half done (players event_slot.hpp TalkIsHalf): the world's mark of it, among the flags
                   // such a talk sets; kOwnTalkHalf is the one among its player's own words. Each is the first of its stream then, and the last as the talk is
                   // over, so no copy has a part of the half without a mark (s10-own-event-town-menus)
    // a player's own, said by its copy: its owner's value
    kGilda,        // its money
    kBagCell,      // four bytes of its bag: the place times 27, and which
    kHeroCell,     // ... of its hero's numbers, weapons and clothes: the hero times 227, and which
    kRidepodCell,  // ... of the Ridepod (Max's player's)
    kBoxCell,      // ... of the monster badges (whose each is: players box_owner.hpp)
    kModOwnCell,   // ... of its own values of other mods' that last the session, in name order
    kWhere,        // where it stands while apart: index 0 the map (players PlaceWord); 1 and up its arrival's number plus one, and the
                   // exact place in the same word, so no copy has one without the other (s9-part-house, s9-meet)
    kTrade,        // its hero trade with a player in another place (players trade.hpp WordOf): 0 its ask, 1 and up its group's answer to
                   // that row's player, and last the character it took in its own place
    kFloorStood,   // the floor it stands on (its record's place in the save plus one; 0: none), and the random state that floor was built from;
                   // place 0 (no floor): in a town, the door of the house it stands behind (0: outdoors; players PlayerAway::house)
    kFound,        // a find the others hear of (s9-notices-apart; DC1 kWhatNotice): the item's number, and 0 every player, else the floor whose
                   // players alone hear (its record's place plus one, as kFloorStood's). Nothing of the record: a notice only
    kStory,        // a story scene's question to those in other places (players story_call.hpp): 0 its call, 1 and up its answer to that
                   // row's player's call
    kVillagers,    // in a town, whether the villagers loaded there are the day's or the night's (PlayerAway::villagers; s10-time-of-day)
    kPart,         // in Palm Brinks, the part of the town read there (PlayerAway::part; s10-part-given)
    kDown,         // it lies down with no life, and its calls for help (PlayerAway::down; s10-revive-from-afar)
    kItems,        // its items on their way to other players, its receipts, its ask and its answers (players items_between.hpp WordOf)
    kPaidFor,      // what it paid for a thing the world has one of (players key_items.hpp PaidCells): which cell of its notes, and its value
    kOwnTalkHalf,  // whether a town's talk of its own is half done, around what that talk changed of its bag and its numbers (kTalkHalf)
    kCount
};
inline constexpr int kWorldWhats = static_cast<int>(WorldWhat::kCount);

inline constexpr int kTownsKept = 5; // the Georama towns a save keeps a layout of (sync-world holds it to the game's own)

// every value a mod may register, each as large as it may be, and the mods' variables the build found (sync-world holds both to state's)
inline constexpr int kModCells = 16 * 4096 / 4 + (32768 + 64 * 4) / 4;

struct WorldWhatLine {
    const char *name;
    int         places; // its index is 0 to this less one (sync-world holds each to the game's own record)
};
inline constexpr WorldWhatLine kWorldWhatLines[kWorldWhats] = {
    {"story bit", 0x800},
    {"map bit", 0x100 * 128},
    {"floor mark", 162 * 16},
    {"counter", 0x80},
    {"counter still", 0x80},
    {"story point", 1},
    {"clock", 1},
    {"floor visits", 162},
    {"floor kills", 162},
    {"floor best time", 162},
    {"floor Spheda", 162},
    {"monster kills", 0x180},
    {"request taken", 0x40},
    {"request still", 0x40},
    {"request cleared", 0x40},
    {"idea", 1},
    {"invention", 1},
    {"scoop", 0x80 * 2},
    {"town begun", kTownsKept},
    {"town hint", kTownsKept * 80},
    {"town condition", kTownsKept * 64},
    {"town culture", kTownsKept},
    {"photo subject", 1},
    {"photos taken", 1},
    {"medals", 1},
    {"fish size", 24},
    {"fish weight", 24},
    {"fish caught", 24},
    {"contest fish", 0x200},
    {"contest", 4},
    {"costume", 64},
    {"townsperson", 32},
    {"townsperson's points", 32},
    {"special items bought", 1},
    {"bait cell", 2 * 27},
    {"story party", 4},
    {"key item found", 0x200},
    {"key item spent", 0x200},
    {"mods' world cell", kModCells},
    {"floor chest", 24},
    {"floor gate", 5},
    {"floor shown", 2},
    {"floor map seen", 64},
    {"thing taken", 3},
    {"talk half done", kMaxPlayers},
    {"gilda", 1},
    {"bag cell", 150 * 27},
    {"hero cell", 2 * 227},
    {"Ridepod cell", 136},
    {"badge cell", 3008},
    {"mods' own cell", kModCells},
    {"where", 0x10000},
    {"hero trade", 2 + kMaxPlayers},
    {"floor stood on", 1 + 162},
    {"find", 0x200},
    {"story call", 1 + kMaxPlayers},
    {"villagers", 1},
    {"part of the town", 1},
    {"lies down", 1},
    {"items between", 4 * 30 + 4 * (kMaxPlayers + 1) + 5 + 5 + 2 * kMaxPlayers + 1}, // (players items_between.hpp kWords; words.cpp checks it)
    {"paid for", 4 * 6},
    {"its talk half done", 1},
};
constexpr const char *WorldWhatName(WorldWhat what) {
    return what < WorldWhat::kCount ? kWorldWhatLines[static_cast<int>(what)].name : "?";
}
// Whether the word says where its player stands, and what its copy has loaded there.
constexpr bool SaysWhere(WorldWhat what) {
    return what == WorldWhat::kWhere || what == WorldWhat::kFloorStood || what == WorldWhat::kVillagers || what == WorldWhat::kPart;
}
constexpr int WorldWhatPlaces(WorldWhat what) {
    return what < WorldWhat::kCount ? kWorldWhatLines[static_cast<int>(what)].places : 0;
}
// A player's own (its owner's value), else the world's.
constexpr bool OwnersWord(WorldWhat what) {
    return what >= WorldWhat::kGilda && what < WorldWhat::kCount;
}

struct WorldWord {
    WorldWhat     what = WorldWhat::kStoryBit;
    std::uint16_t index = 0;
    std::uint32_t value = 0;
    friend bool   operator==(const WorldWord &, const WorldWord &) = default;
};

// What the scripts set up and down: of a frame both sides of a cut may have, such a word holds only where the value is still the one it was.
constexpr bool SetsAnew(WorldWhat what) {
    return what == WorldWhat::kCounter || what == WorldWhat::kQuestTaken;
}
constexpr WorldWord StillWord(WorldWord word) {
    word.what = word.what == WorldWhat::kCounter ? WorldWhat::kCounterStill : word.what == WorldWhat::kQuestTaken ? WorldWhat::kQuestStill : word.what;
    return word;
}

// The world's clock as one number that only grows as time goes by: the day, and the hour in 1024 parts (some frame of the game's).
inline constexpr std::uint32_t kClockHour = 1024;
inline constexpr std::uint32_t kClockDay = 24 * kClockHour;
inline constexpr std::uint32_t kClockDaysMost = 0x7FFF'FFFFu / kClockDay;
constexpr std::uint32_t ClockWord(std::int32_t day, float hour) {
    const std::uint32_t days = day < 0 ? 0u : static_cast<std::uint32_t>(day) < kClockDaysMost ? static_cast<std::uint32_t>(day) : kClockDaysMost - 1;
    const std::uint32_t part = hour > 0.0f && hour < 24.0f ? static_cast<std::uint32_t>(hour * static_cast<float>(kClockHour)) : 0u;
    return days * kClockDay + (part < kClockDay ? part : kClockDay - 1);
}
constexpr std::int32_t ClockDay(std::uint32_t clock) {
    return static_cast<std::int32_t>(clock / kClockDay);
}
constexpr float ClockHour(std::uint32_t clock) {
    return static_cast<float>(clock % kClockDay) / static_cast<float>(kClockHour);
}

static_assert(ClockWord(3, 0.0f) > ClockWord(2, 23.99f) && ClockDay(ClockWord(2, 23.99f)) == 2 && ClockHour(ClockWord(2, 21.0f)) == 21.0f);

// So many words go together at most: one command's (session command.hpp, kWorld).
inline constexpr int kWorldWordsMost = 7;

// A thing with an id never given twice (s9-items-by-id; DC1 coop_items.cpp:1): what is said is the thing, never the place it lies
// in, since each copy of another group keeps it in a place of its own. Here what is said of a Georama town; the bytes' meaning by
// kind is sync-items' (things.cpp).
enum class ThingSay : std::uint8_t {
    kHere,  // this building stands, so it is now
    kGone,  // this building is gone for good
    kRests, // this building rests on that one too, at that turn of it (the first it rests on is said with it)
    kGrid,  // a river grid of a town the hearer may not have been to
    kCell,  // river cells, each with how often it was turned
    kHeld,  // so many more or fewer of a part held, past what the buildings above took and gave back
    kApart, // who is still apart from this group (its leader's copy to its own group alone: never from another)
    kPhotoGone, // this picture of the album is gone for good
    // A thing larger than one command (s9-photos-apart): its head (what it is, its size and its sum), then its bytes in parts of kThingBytes,
    // in order, each with the thing's id and its number (rev). Put together in the shared table, and in once the last part is.
    kPhoto,     // a picture of the album: its record and its pixels' sum
    kPhotoPart, // ... its pixels
    // A player's own pictures in its own group (s9-photos-together), in its own input, never a word between groups: its camera's shot (its
    // record alone: the shutter's end), a picture for the album as the head and parts above (town 0: its shot's; 1: one its own menu brought
    // in), one its own menu took out of it, by its id and what it shows, and its menu's sort of it (rev: by what).
    kOwnShot,
    kOwnPicture,
    kOwnPicturePart,
    kOwnPictureOut,
    kOwnPictureSort,
    // An aquarium's fish (s9-aquarium-apart; fish.cpp): a large thing too, its head (its tank as the town, its place, how often it was
    // changed by an act, its bytes' sum) and its 108 bytes in parts; and one gone for good (taken out, given away, died).
    kFish,
    kFishPart,
    kFishGone,
    kTalkSilent, // a player apart whose copy answers nothing any more (id: its row): its half-done talk holds no save (its leader's copy to its own group alone)
    kStood, // to a copy cut off, by the group it was cut from: a player's counts in the epoch (id) as that copy's first missed frame began (session KeptWords::Stood); to its own group it is that copy's own word
    kCount
};
// Said in a stream of their own beside the plain words' (words_had.hpp LargeEpoch), so no word waits behind some hundreds of them.
constexpr bool LargeThing(ThingSay say) {
    return say == ThingSay::kPhoto || say == ThingSay::kPhotoPart || say == ThingSay::kOwnPicture || say == ThingSay::kOwnPicturePart ||
           say == ThingSay::kFish || say == ThingSay::kFishPart;
}
// An aquarium's word (fish.cpp), told between groups.
constexpr bool FishThing(ThingSay say) {
    return say == ThingSay::kFish || say == ThingSay::kFishPart || say == ThingSay::kFishGone;
}
// A player's own word to its own group (its input), never told between groups.
constexpr bool OwnThing(ThingSay say) {
    return say == ThingSay::kApart || say == ThingSay::kTalkSilent || say == ThingSay::kStood || (say >= ThingSay::kOwnShot && say <= ThingSay::kOwnPictureSort);
}
inline constexpr std::size_t kThingBytes = 40;
struct WorldThing {
    ThingSay                               say = ThingSay::kHere;
    std::uint8_t                           town = 0; // 0 to kTownsKept - 1
    std::uint16_t                          rev = 0;  // how often it changed
    std::uint64_t                          id = 0;
    std::array<unsigned char, kThingBytes> bytes{};
    friend bool                            operator==(const WorldThing &, const WorldThing &) = default;
};

} // namespace coop
