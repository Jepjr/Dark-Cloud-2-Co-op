// table.hpp: the table of the towns' things (sync-items' own: things.cpp finds what changed, town.cpp puts in). Jep, 2026-12-16.
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include "coop/core/world_word.hpp"
#include "coop/sync-items/game_api.hpp"
#include "coop/sync-items/things.hpp"

namespace coop::sync {

inline constexpr std::size_t   kThingsMost = 512; // the parts of a town followed (retail's record: EDIT_DATA_PARTS_MAX's own order)
inline constexpr std::uint32_t kGoneKept = 1024;  // the last ids gone for good: far more than are on their way between two groups
inline constexpr int           kCellsMost = 16384;
inline constexpr int           kCellsASay = 16;
inline constexpr int           kWaitingMost = 256; // things heard and not in yet: the leader gives none past half of it
inline constexpr int           kPartKinds = SAVE_BUILD_PARTS_MAX;
static_assert(kTownsKept == SAVE_EDIT_DATA_MAX && kPartKinds <= 256);

// A part of the record as it is told: its number, marks, state, turn, spot (3 x 2), paint (4 x 3), its first villager (2); after
// them the id of what it rests on and where that stood (its key), so that each is whole by itself (the game's load does not show
// one that rests on nothing), and one whose base another group moved is known.
inline constexpr std::size_t kPartBytes = 24;
using PartBytes = std::array<unsigned char, kPartBytes>;
inline constexpr std::size_t   kPartAt = 0;
inline constexpr std::size_t   kMarksAt = 1;
inline constexpr std::size_t   kStateAt = 2;
inline constexpr std::size_t   kAngleAt = 3;
inline constexpr std::size_t   kPosAt = 4;
inline constexpr std::size_t   kColourAt = 10;
inline constexpr std::size_t   kVillagerAt = 22;
inline constexpr unsigned char kMarkHouse = 1; // it is a house (the only mark of the part itself; the others are the telling's)
inline constexpr unsigned char kMarkPaid = 2;  // a part held was used for it
inline constexpr unsigned char kMarkApart = 4; // put down while players were apart
inline constexpr unsigned char kMarkLost = 8;  // taken up, it is not given back (the game's EDIT_PARTS_ATR_NO_REFUND)
static_assert(kColourAt + EDIT_DATA_COLOR_MAX * 3 == kVillagerAt && kVillagerAt + 2 == kPartBytes && kPartBytes + 2 * sizeof(std::uint64_t) == kThingBytes);

// A kCell's: how often each of the 16 cells from its id's on was turned (dug or filled) since the town's first: the cell that was
// turned more often is the later one in every group, and as many turns are the same cell.
struct CellBytes {
    std::uint8_t turns[kCellsASay];
    std::uint8_t part;
    std::uint8_t free; // the game's own: no part held was moved by it
};
static_assert(sizeof(CellBytes) <= kThingBytes);

// What an id did to the parts held, each once for good; kept after it is gone.
inline constexpr std::uint8_t kDidTake = 1; // a part held was used for it (kept: counted here, or it never took one)
inline constexpr std::uint8_t kDidGive = 2; // it went back to the parts held

struct ThingEntry {
    std::uint64_t id = 0; // 0: an empty place
    std::uint64_t whole = 0;
    std::uint64_t key = 0;
    std::uint16_t rev = 0;
    std::uint8_t  part = 0;
    bool          apart = false; // its spot was taken while players were apart and is not asked yet (OneASpot)
    bool          paid = false;  // a part held was used for it, in this parting
    bool          lost = false;  // kMarkLost
};
struct TownTable {
    std::int32_t  count = 0;
    std::int32_t  saves = 0;
    std::int32_t  cells = 0;
    ThingEntry    entries[kThingsMost];
    std::uint64_t river[kCellsMost / 64] = {};
    std::uint8_t  turns[kCellsMost] = {};
};
// The album's pictures (photos.cpp; s9-photos-apart): which id lies in which place, and those another group told that are not in yet: their
// pixels still coming, or all here and no place free (the album's 30 are the game's). Every other group's album at most waits at one time.
inline constexpr int           kPictures = 30;
inline constexpr int           kPicturesWait = kPictures * (kMaxPlayers - 1);
inline constexpr std::size_t   kPicturePixels = 64 * 64 * 2;
inline constexpr std::uint16_t kPictureParts = (kPicturePixels + kThingBytes - 1) / kThingBytes;
static_assert(sizeof(CInventUserData::photo_work[0]) == kPicturePixels && sizeof(CInventUserData::photo) / sizeof(USER_PICTURE_INFO) == kPictures);
// What a picture shows, as it is told and kept: the record but its place's own pixel address and the bytes the game never uses.
struct PictureRecord {
    std::int16_t is_new = 0; // ("new" is each group's to see: no part of what the picture is)
    std::int16_t map_no = -1;
    std::int16_t npc_no = -1;
    std::int16_t monster_no = -1;
    std::int16_t unk_8 = -1;
    std::int16_t neta_id = 0;
};
static_assert(sizeof(PictureRecord) == 12 && sizeof(PictureRecord) + sizeof(std::uint64_t) + sizeof(std::uint32_t) <= kThingBytes, "a picture's head is one thing");
struct PictureEntry {
    std::uint64_t id = 0; // 0: an empty place
    std::uint64_t whole = 0;
};
struct PictureComing {
    std::uint64_t id = 0;
    std::uint64_t whole = 0;
    PictureRecord record;
    std::uint16_t parts = 0; // so many of its parts are here
    unsigned char pixels[kPicturePixels] = {};
};
// A player's own picture coming in its own group's input (things.hpp PutOwnPicture; s9-photos-together), put together part by part
// on one frame on every copy, as another group's is (PictureComing).
struct OwnComing {
    std::uint64_t serial = 0; // its head's id; 0: none comes
    std::uint64_t done = 0;   // the last one all in (a frame given again, an arriver's anchor frame, puts none twice)
    std::uint64_t whole = 0;
    PictureRecord record;
    std::uint8_t  town = 0;  // 0: the player's shot; 1: from its copy's album file
    std::uint16_t parts = 0; // so many of its parts are here
    unsigned char pixels[kPicturePixels] = {};
};
// The aquarium's fish (fish.cpp; s9-aquarium-apart): which id lies in which place of the three tanks (the game's 6, 4 and 2: userdata.cpp
// aquarium_fish_maxtbl), as the record had it at the last look, and those another group told that are not in yet: their bytes still coming,
// or all here and no place for them (a tank full, or the breeding tank's place for its sex taken). Every other group's tanks at most wait.
inline constexpr int         kTanks = 3;
inline constexpr int         kTankPlaces[kTanks] = {6, 4, 2};
inline constexpr int         kTankFrom[kTanks] = {0, 6, 10}; // (the tank's first place in the table's)
inline constexpr int         kFishPlaces = 12;
inline constexpr int         kFishWait = kFishPlaces * (kMaxPlayers - 1);
inline constexpr std::size_t kFishBytes = sizeof(CGameDataUsed);
inline constexpr std::uint16_t kFishParts = (kFishBytes + kThingBytes - 1) / kThingBytes;
static_assert(kFishBytes == 108 && kTankFrom[2] + kTankPlaces[2] == kFishPlaces && sizeof(CFishAquarium::fish_tank) / kFishBytes == 6 &&
              sizeof(CFishAquarium::sub_tank) / kFishBytes == 4 && sizeof(CFishAquarium::breed_tank) / kFishBytes == 2);
struct FishEntry {
    std::uint64_t id = 0;   // 0: an empty place
    std::uint64_t kept = 0; // what the fish is past its clock (fish.cpp KeptSum): a change of it is an act's
    std::uint16_t rev = 0;  // how often an act changed it (moved, fed, bred), in any group
    unsigned char bytes[kFishBytes] = {}; // as the record had it at the last look (or as it was put in)
    std::uint8_t  taker = 0; // the player whose bag it went to since the last look (0: nobody's), told with its going
    std::uint64_t like = 0;  // ... and what fish it was (fish.cpp LikeOf)
};
// A fish two groups apart each took out: one player keeps it, and this one, of this group, gives it back (fish.cpp TakenTwice).
struct FishTwice {
    std::uint64_t like = 0;
    std::uint8_t  player = 0;
};
// Whose open menu a tank's time runs in (fish.cpp FishTimeBy), and for how many frames more with no word of it.
struct TankTime {
    std::uint8_t player = 0; // 0: nobody's
    std::uint8_t frames = 0;
};
inline constexpr std::uint8_t kTankTimeFrames = 60; // (a menu tells about once a second: view own_aqua.cpp)
struct FishComing {
    std::uint64_t id = 0;
    std::uint64_t sum = 0; // its bytes' sum, as its head says
    std::uint16_t rev = 0;
    std::uint8_t  tank = 0;
    std::uint8_t  place = 0; // where its group has it (two told for one place: the lower id keeps it, DC1 PutTown)
    std::uint16_t parts = 0; // so many of its parts are here
    unsigned char bytes[kFishBytes] = {};
};
struct TableFields {
    bool          begun = false;
    std::uint32_t group = 0; // the players of this copy's group
    std::uint32_t seen = 0;  // ... and those apart from it, who come back (kApart: none who left for good)
    bool          parting = false;  // players are apart, or what they told each other is not all in yet
    bool          by_mode = false;  // the Georama mode was open since the last look
    bool          came = false;     // a thing came this frame: more may follow it (false between two frames)
    bool          settle = false;   // a thing came, or who is apart changed, since the last settling: what waits is tried again
    std::uint64_t chain = 0;
    std::int16_t  held[kPartKinds] = {}; // as the record has them: the sum, none at the least and the game's most at the most
    std::int32_t  owed[kPartKinds] = {}; // ... and what the sum is past that (below 0: so many more were used than there were)
    TownTable     towns[kTownsKept];
    std::uint32_t gone_count = 0;
    std::uint64_t gone[kGoneKept] = {};
    std::uint8_t  gone_did[kGoneKept] = {};
    std::int32_t  waiting_count = 0;
    WorldThing    waiting[kWaitingMost]; // heard, in their order: in together, between two frames the town is in nobody's hands
    PictureEntry  pictures[kPictures];
    bool          pictures_settle = false; // a picture is all here, one is gone or a place changed since the last settling
    std::int32_t  coming_count = 0;
    PictureComing coming[kPicturesWait]; // in the order they were told
    OwnComing     own[kMaxPlayers];      // each player's own picture coming in its input
    FishEntry     fish[kFishPlaces];     // the aquarium's places, tank by tank
    bool          fish_settle = false;   // a fish is all here or gone since the last settling
    std::int32_t  fish_coming_count = 0;
    FishComing    fish_coming[kFishWait]; // in the order they were told
    std::int32_t  fish_twice_count = 0;
    FishTwice     fish_twice[kFishPlaces];
    TankTime      tank_time[kTanks];
};
// About 1 MB with the pictures that wait: never a value on a stack. `g_things = Table{}` made one, and a join overflowed the main
// thread's stack (DCO2-NEW-coop-s9-photos-apart); it is made anew in its place by ResetTable, and a copy is only TakeFrom, in place.
struct Table : TableFields {
    Table() = default;
    Table(const Table &) = delete;
    Table &operator=(const Table &) = delete;
    void TakeFrom(const Table &from) { static_cast<TableFields &>(*this) = from; }
};
extern Table g_things;
void ResetTable(); // g_things as new, made in its place

// The table's bytes, as they are carried and summed.
template <typename T> void Put(std::vector<unsigned char> &into, const T *from, std::size_t count) {
    const auto *bytes = reinterpret_cast<const unsigned char *>(from);
    into.insert(into.end(), bytes, bytes + count * sizeof(T));
}
template <typename T> bool Take(std::span<const unsigned char> &from, T *into, std::size_t count) {
    if (from.size() < count * sizeof(T)) {
        return false;
    }
    std::memcpy(static_cast<void *>(into), from.data(), count * sizeof(T));
    from = from.subspan(count * sizeof(T));
    return true;
}

// things.cpp
bool          Apart(); // a player who was in this group is not in it now
inline constexpr std::uint64_t kHashFrom = 0xCBF29CE484222325ull;
std::uint64_t Mix(std::uint64_t h, const void *data, std::size_t size);
std::uint64_t WholeOf(const PartBytes &bytes);
void          NameEntry(ThingEntry &entry, const PartBytes &bytes);
void          SayGone(ThingsSaid &say, int town, const ThingEntry &entry, bool back);
inline constexpr int kEveryTown = -2;
void          LookNow(ThingsSaid &say, int loaded_town = -1); // loaded_town: what is new in it was put by the game
bool          ModeOpen();

// photos.cpp
void LookPictures(ThingsSaid &say, bool first = false); // first: what is there as the table begins is every group's alike
void PutPicture(const WorldThing &thing);
// in_hands: a player of this group has a menu open (things.hpp SettleTown).
void SettlePictures(bool in_hands);
void BeginPictures();
void PicturesBytes(std::vector<unsigned char> &into);
bool TakePictures(std::span<const unsigned char> &from, Table &into);
// Kept beside the save: the pictures that are all here and wait for a place (TakeUnsettled's bytes, after the towns': a town's number none
// has says they follow, so a file from before them reads as it did).
inline constexpr std::size_t   kUnsettledBytes = 1 + sizeof(std::uint64_t); // (a town, and its part's whole)
inline constexpr unsigned char kPicturesFollow = 0xFF;
// image: the save's image they go with (players beside_save.hpp): a picture whose parts are not all here then goes after it as its last one
// comes (0: none does).
void SavePictures(std::vector<unsigned char> &into, std::uint64_t image);
void ForgetPicturesOnTheWay(); // (these: the records' resets, things.cpp StartThings)
void ForgetOwnOnTheWay(PlayerNo player);
bool PicturesOwed(std::uint64_t image); // whether something is still to go after that image
void OwnOnTheWayPut(PlayerNo player);
bool GivePictures(std::span<const unsigned char> bytes); // false: not all of it could be read
void PicturesLoaded(); // a save's load: what it kept goes into the places free

// fish.cpp
void LookFish(ThingsSaid &say, bool first = false); // first: what is there as the table begins is every group's alike
void PutFish(const WorldThing &thing);
void SettleFish(bool in_hands);
void TankTimePasses(); // (at each frame's end, a menu open or not)
void BeginFish();
void FishBytes(std::vector<unsigned char> &into);
bool TakeFish(std::span<const unsigned char> &from, Table &into);
// Kept beside the save as the pictures are: a marker, then how many (in a part's whole's bytes), then each fish with its tank.
inline constexpr unsigned char kFishFollow = 0xFE;
void SaveFish(std::vector<unsigned char> &into, std::uint64_t image); // (image: as SavePictures)
void ForgetFishOnTheWay();
bool FishOwed(std::uint64_t image);
std::size_t GiveFish(std::span<const unsigned char> bytes); // the bytes it took (from the marker on); 0: none of the fish's, or not whole
void FishLoaded();

// town.cpp
TownLayout      &LayoutOf(int town);
int              TownLoaded(); // the Georama town whose map is loaded and in hand, or -1
int              TownStood();  // (the same, and played now)
CEditMap        &LoadedMap();
bool             SaveStanding(int town); // the loaded town, `town`, into its record as it stands; whether that changed it (things.cpp)
std::vector<int> PlacesLoaded(CEditMap &map); // its parts' places, in the record's order
PartBytes PartAsBytes(const TownLayout &layout, int place);
int       VillagerOf(const PartBytes &bytes); // 0: nobody
int       RiverPart(int town);                // the part a dug cell takes, or 0 where the town is not loaded
int       FindThing(int town, std::uint64_t id);
int       GoneAt(std::uint64_t id); // its place among the gone, or -1
void      MarkGone(std::uint64_t id, std::uint8_t did);
bool      NeverBack(int town, int part); // a part of the loaded town the game never gives back (EDIT_PARTS_ATR_NO_REFUND)
void      OwedToHeld();       // the parts held, as what another group's use took off them leaves them
inline bool CellOn(const TownTable &table, int cell) {
    return (table.river[cell / 64] >> (cell % 64) & 1) != 0;
}
inline void SetCell(TownTable &table, int cell, bool on) {
    std::uint64_t &word = table.river[cell / 64];
    word = on ? word | 1ull << (cell % 64) : word & ~(1ull << (cell % 64));
}

} // namespace coop::sync
