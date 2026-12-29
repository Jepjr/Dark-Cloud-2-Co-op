// fish.cpp: the aquarium's fish as things with an id (things.hpp; s9-aquarium-apart; decision 55). Jep, 2026-12-19.
// A fish one group puts in, moves, feeds or takes out is so in every group's aquarium once, and one taken out is gone from all.
// DC1's answer: coop_items.cpp (an id never given twice, found by looking; gone for good), its PutTown (two told for one place: the lower id
// keeps it), coop_items_tell.cpp:222 (told till answered: the link's stream, as photos.cpp's). DC1 has no aquarium: what a fish and a tank
// are is DC2's (userdata.hpp CFishAquarium: tanks of 6, 4 and 2 places, each an item of 108 bytes), and it is told as a head and its parts,
// as a picture is (world_word.hpp LargeThing).
// A fish's bytes change by themselves (userdata.cpp CFishAquarium::RefreshParam: the timer at every refresh, the second tank's tiring of
// hp and battle; menuaqua.cpp's feeding even turns its sex), so it is never named by its bytes: a place keeps its id while the same kind of
// fish lies in it, one that leaves a place and turns up in another on one look moved, and what the clock alone changed is no change
// (KeptSum). What an act changed counts (rev): changed in two groups apart, the one changed more often stands, then the higher bytes; gone
// wins. A fish told goes into its place, or its tank's first free one; with none (a full tank, or the breeding tank's place for its sex
// taken: the game's CheckHaigouTankSex) it waits in the table, kept beside a save, and goes in as a place gets free. None is lost.
// The aquarium's clock (last_time, last_day, last_hour) is the world clock's, the group's already there; a fish's own travels inside it.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/item_rule.hpp"
#include "coop/players/beside_save.hpp"
#include "coop/sync-items/table.hpp"
#include "coop/sync-items/things.hpp"

namespace coop::sync {
namespace {

struct SavedFish {
    std::uint8_t  tank = 0;
    unsigned char bytes[kFishBytes] = {};
};
static_assert(sizeof(SavedFish) == 1 + kFishBytes);
// SHARED, lifetime: process (as photos.cpp g_saved_pictures: set whole at each load of a save, emptied by a new game, read as the table
// begins on the copy that opens the session). The fish a save kept that had no place in the aquarium.
std::vector<SavedFish> g_saved_fish;
// LOCAL, lifetime: session. This copy's saves alone: the fish still coming as each of the images under way was built (photos.cpp PicturesOnTheWay).
struct FishOnTheWay {
    struct Save {
        std::uint64_t              image = 0;
        std::vector<std::uint64_t> ids;
    };
    Save saves[beside::kImages];
};
FishOnTheWay g_fish_on_the_way;
// CONST: the code's own, set once at the copy's start (SetSharedAquarium), the same on every copy of a build.
CFishAquarium *(*g_shared_aquarium)() = nullptr;
// CONST: the code's own, set once at the copy's start (SetBagBoard), the same on every copy of a build.
std::span<unsigned char> (*g_bag_board)(PlayerNo) = nullptr;

CFishAquarium *Record() { // the game's record's: what its routines see (a player's own while not shared)
    CUserDataManager *user = GetSaveData() != nullptr ? GetUserDataMan() : nullptr;
    return user != nullptr ? &user->aquarium : nullptr;
}
CFishAquarium *Aquarium() { // the shared one, wherever it is
    return GetSaveData() == nullptr ? nullptr : g_shared_aquarium != nullptr ? g_shared_aquarium() : Record();
}
bool OwnInRecord() { // (decision 161: the record holds a player's own, the shared one is beside it)
    return Aquarium() != Record();
}
int TankOf(int place) {
    return place >= kTankFrom[2] ? 2 : place >= kTankFrom[1] ? 1 : 0;
}
CGameDataUsed &At(CFishAquarium &aquarium, int place) {
    const int tank = TankOf(place);
    return aquarium.GetAquariumFishTop(tank)[place - kTankFrom[tank]];
}
CGameDataUsed FishOf(const unsigned char *bytes) {
    CGameDataUsed fish;
    std::memcpy(static_cast<void *>(&fish), bytes, kFishBytes);
    return fish;
}
// A fish the game has. One in a tank that is none (a save's, of a mod that is gone) stays in the record as the save has it: it gets no id, so it is
// neither told nor taken from another copy, and no act names it (item_rule.hpp; s10-item-number-one-rule).
bool IsFish(const unsigned char *bytes) {
    const CGameDataUsed fish = FishOf(bytes);
    return fish.item_no > 0 && ItemRecordFits(bytes, USED_ITEM_TYPE_FISH);
}
const unsigned char *BytesOf(const CGameDataUsed &fish) {
    return reinterpret_cast<const unsigned char *>(&fish);
}

std::uint64_t Sum(const unsigned char *bytes) { // (never 0)
    return Mix(kHashFrom, bytes, kFishBytes) | 1;
}
// What a fish is past what its clock moves (RefreshParam's TimeCheck and the second tank's tiring): what an act changed.
std::uint64_t KeptSum(const unsigned char *bytes, int tank) {
    CGameDataUsed fish = FishOf(bytes);
    fish.data.fish.timer = 0;
    fish.data.fish.tank_day = 0;
    fish.data.fish.tank_hour = 0;
    if (tank == AQUARIUM_TANK_SECOND) {
        fish.data.fish.hp = 0;
        fish.data.fish.param[BREEDFISH_STAT_BATTLE] = 0;
    }
    return Sum(BytesOf(fish));
}
// The same fish, wherever it lies: its kind, its name and what it was born with (a sex turns, a size grows).
bool SameFish(const unsigned char *a, const unsigned char *b) {
    const CGameDataUsed one = FishOf(a), two = FishOf(b);
    return one.used_type == two.used_type && one.item_no == two.item_no && std::memcmp(one.data.fish.name, two.data.fish.name, sizeof one.data.fish.name) == 0 &&
           one.data.fish.kind == two.data.fish.kind && one.data.fish.unk_1c == two.data.fish.unk_1c && one.data.fish.color == two.data.fish.color;
}

// What SameFish compares, as one number: the words between two groups name a fish that left by it.
std::uint64_t LikeOf(const unsigned char *bytes) {
    const CGameDataUsed fish = FishOf(bytes);
    const s16           born[] = {fish.used_type, fish.item_no, fish.data.fish.kind, fish.data.fish.unk_1c, fish.data.fish.color};
    return Mix(Mix(kHashFrom, born, sizeof born), fish.data.fish.name, sizeof fish.data.fish.name) | 1;
}

int PlaceOfFish(std::uint64_t id) {
    const auto *const at = std::ranges::find(g_things.fish, id, &FishEntry::id);
    return id != 0 && at != std::end(g_things.fish) ? static_cast<int>(at - std::begin(g_things.fish)) : -1;
}
FishComing *ComingOf(std::uint64_t id) {
    FishComing *const end = g_things.fish_coming + g_things.fish_coming_count;
    FishComing *const at = std::find_if(g_things.fish_coming, end, [&](const FishComing &one) { return one.id == id; });
    return at != end ? at : nullptr;
}
void DropComing(FishComing *at) {
    std::copy(at + 1, g_things.fish_coming + g_things.fish_coming_count, at);
    g_things.fish_coming[--g_things.fish_coming_count] = FishComing{};
}

// A fish both groups have alike (as the table begins) is named by its tank and what it is; the nth of several alike.
std::uint64_t ContentId(int tank, std::uint64_t kept) {
    for (std::uint64_t nth = 0;; ++nth) {
        const std::uint64_t parts[] = {static_cast<std::uint64_t>(tank), kept, nth};
        const std::uint64_t id = Mix(Mix(kHashFrom, "fish", 4), parts, sizeof parts) | 1;
        if (PlaceOfFish(id) < 0 && ComingOf(id) == nullptr && GoneAt(id) < 0) {
            return id;
        }
    }
}

// A fish as a large thing: its head (its place, its rev, its bytes' sum and their size; town: its tank; rev: its parts) and its parts.
void SayFish(ThingsSaid &say, int place, const FishEntry &entry) {
    const int     tank = TankOf(place);
    WorldThing    head{ThingSay::kFish, static_cast<std::uint8_t>(tank), kFishParts, entry.id, {}};
    const auto    in_tank = static_cast<std::uint8_t>(place - kTankFrom[tank]);
    const auto    size = static_cast<std::uint32_t>(kFishBytes);
    std::uint64_t sum = Sum(entry.bytes);
    std::memcpy(head.bytes.data(), &entry.rev, sizeof entry.rev);
    head.bytes[2] = in_tank;
    std::memcpy(head.bytes.data() + 8, &sum, sizeof sum);
    std::memcpy(head.bytes.data() + 16, &size, sizeof size);
    say.push_back(head);
    for (std::uint16_t part = 0; part < kFishParts; ++part) {
        const std::size_t at = part * kThingBytes;
        WorldThing        one{ThingSay::kFishPart, static_cast<std::uint8_t>(tank), part, entry.id, {}};
        std::memcpy(one.bytes.data(), entry.bytes + at, std::min(kThingBytes, kFishBytes - at));
        say.push_back(one);
    }
}

// A fish is gone, into a player's bag (taker; 0: nobody's). Two groups apart may each have taken it before the word of it came: every group
// has both words in the end, and by them the same one keeps it (DC1 PutTown's rule for two at one place: the lower number stands). The other
// gives it back in its own group, whose word of that bag every group follows.
void TakenBy(std::uint64_t id, int taker, std::uint64_t like) {
    MarkGone(id, 0);
    const int at = GoneAt(id);
    if (at < 0 || taker <= 0 || taker > kMaxPlayers) {
        return;
    }
    std::uint8_t &has = g_things.gone_did[at]; // (a fish's: its taker, nothing of the parts held)
    const int     was = has;
    has = static_cast<std::uint8_t>(was == 0 ? taker : std::min(was, taker));
    const int back = std::max(was, taker);
    if (was == 0 || was == taker || (g_things.group >> (back - 1) & 1u) == 0) {
        return;
    }
    if (g_things.fish_twice_count == kFishPlaces) {
        coop::LogLine("sync-items: past %d fish were taken twice: player %d keeps one too\n", kFishPlaces, back);
        return;
    }
    g_things.fish_twice[g_things.fish_twice_count++] = FishTwice{like, static_cast<std::uint8_t>(back)};
    g_things.fish_settle = true;
}

void GiveBack(const FishTwice &twice) {
    const std::optional<PlayerNo>  player = PlayerNo::FromNumber(twice.player);
    const std::span<unsigned char> board = player && g_bag_board != nullptr ? g_bag_board(*player) : std::span<unsigned char>{};
    for (std::size_t from = 0; from + kFishBytes <= board.size(); from += kFishBytes) {
        unsigned char *const at = board.data() + from;
        if (IsFish(at) && LikeOf(at) == twice.like) {
            CGameDataUsed none;
            none.Init();
            std::memcpy(at, &none, kFishBytes);
            coop::LogLine("sync-items: a fish of the aquarium was taken twice: player %d's goes back\n", twice.player);
            return;
        }
    }
    coop::LogLine("sync-items: a fish of the aquarium was taken twice: player %d has it no more\n", twice.player);
}

// A place for a fish told into a tank: its own place if free; one a higher id took in this parting goes to the tank's first other free
// place (DC1 PutTown: the lower id stays); else the tank's first free place. -1: none, or the breeding tank has its sex already.
int PlaceFor(CFishAquarium &aquarium, int tank, int in_tank, std::uint64_t id, const unsigned char *bytes) {
    CGameDataUsed fish = FishOf(bytes);
    if (tank == AQUARIUM_TANK_BREED && aquarium.CheckHaigouTankSex(&fish) == 0) {
        return -1;
    }
    const int want = kTankFrom[tank] + in_tank;
    int       free_place = -1;
    for (int place = kTankFrom[tank]; place < kTankFrom[tank] + kTankPlaces[tank]; ++place) {
        if (place != want && free_place < 0 && At(aquarium, place).item_no <= 0) {
            free_place = place;
        }
    }
    if (At(aquarium, want).item_no <= 0) {
        return want;
    }
    if (g_things.fish[want].id > id && free_place >= 0) {
        FishPlaceSet(tank, free_place - kTankFrom[tank], g_things.fish[want].bytes);
        g_things.fish[free_place] = g_things.fish[want];
        g_things.fish[want] = FishEntry{};
        return want;
    }
    return free_place;
}

} // namespace

void SetSharedAquarium(CFishAquarium *(*shared)()) {
    g_shared_aquarium = shared;
}

void SetBagBoard(std::span<unsigned char> (*board)(PlayerNo player)) {
    g_bag_board = board;
}

void FishPlaceSet(int tank, int place, const unsigned char *fish) {
    CFishAquarium *aquarium = Aquarium();
    if (aquarium == nullptr || tank < 0 || tank >= kTanks || place < 0 || place >= kTankPlaces[tank]) {
        return;
    }
    CGameDataUsed &into = aquarium->GetAquariumFishTop(tank)[place];
    if (fish == nullptr) {
        into.Init();
        return;
    }
    CGameDataUsed from = FishOf(fish);
    into.CopyGameData(&from); // (the game's own copy of an item: FishIntoAquarium's, without the clock it starts, which the fish carries)
}

// The acts on the fish (players fish_acts.cpp), inside a step of every copy: the table follows the place the act wrote, and the next look
// (LookFish, before the next step) tells what it did. An entry's kept 0 is the mark of it: changed, whatever its bytes; and one whose
// fish left keeps its id without a fish, so it is told gone even when another like it lies there at once.
namespace {
int PlaceOfAddress(const void *address) { // (an address in the save's tanks; -1: none of them)
    CFishAquarium *aquarium = Aquarium();
    for (int place = 0; aquarium != nullptr && place < kFishPlaces; ++place) {
        if (&At(*aquarium, place) == address) {
            return place;
        }
    }
    return -1;
}
} // namespace

// A fish of a player's own aquarium (in the record while its values are: an act runs in its pass, its menu in its own part) is named by its
// place and kind: nobody else changes that aquarium, so the place its menu saw is the place its act finds, its acts in their order.
namespace {
constexpr std::uint64_t kOwnMark = 0x4F574E0000000000ull; // ("OWN": no table id is looked up in own mode, so none is mistaken for one)
std::uint64_t OwnId(int place, int item_no) {
    return kOwnMark | (static_cast<std::uint64_t>(place) << 16) | static_cast<std::uint16_t>(item_no);
}
CGameDataUsed *OwnFind(std::uint64_t id) {
    CFishAquarium *own = Record();
    const auto     place = static_cast<int>((id >> 16) & 0xFF);
    if (own == nullptr || (id & 0xFFFFFF0000000000ull) != kOwnMark || place >= kFishPlaces) {
        return nullptr;
    }
    CGameDataUsed &fish = At(*own, place);
    return IsFish(BytesOf(fish)) && static_cast<std::uint16_t>(fish.item_no) == static_cast<std::uint16_t>(id) ? &fish : nullptr;
}
std::uint64_t OwnIdOf(const void *address) {
    CFishAquarium *own = Record();
    for (int place = 0; own != nullptr && place < kFishPlaces; ++place) {
        if (const CGameDataUsed &fish = At(*own, place); &fish == address) {
            return IsFish(BytesOf(fish)) ? OwnId(place, fish.item_no) : 0;
        }
    }
    return 0;
}
} // namespace

void *FishFind(std::uint64_t id) {
    if (OwnInRecord()) {
        return OwnFind(id);
    }
    const int      place = PlaceOfFish(id);
    CFishAquarium *aquarium = Aquarium();
    if (!g_things.begun || aquarium == nullptr || place < 0 || GoneAt(id) >= 0 || !IsFish(g_things.fish[place].bytes)) {
        return nullptr;
    }
    return &At(*aquarium, place);
}

std::uint64_t FishIdOf(const void *address) {
    if (OwnInRecord()) {
        return OwnIdOf(address);
    }
    const int place = PlaceOfAddress(address);
    if (!g_things.begun || place < 0 || FishOf(g_things.fish[place].bytes).item_no != At(*Aquarium(), place).item_no || FishFind(g_things.fish[place].id) == nullptr) {
        return 0; // (none, or not the fish the table has there: a menu's own view of a move on its way)
    }
    return g_things.fish[place].id;
}

void FishChanged(const void *address) {
    if (const int place = PlaceOfAddress(address); place >= 0) {
        g_things.fish[place].kept = 0;
        std::memcpy(g_things.fish[place].bytes, address, kFishBytes); // (its kind may be another now: a child)
    }
}

void FishLeft(const void *address, int taker) {
    if (const int place = PlaceOfAddress(address); place >= 0) {
        g_things.fish[place].kept = 0;
        g_things.fish[place].taker = static_cast<std::uint8_t>(taker);
        g_things.fish[place].like = LikeOf(g_things.fish[place].bytes);
        std::memset(g_things.fish[place].bytes, 0, kFishBytes);
    }
}

// A tank's fish rest, tire and fight in each open menu that shows it, and each tells what they did: the tank's time is what one of them tells,
// the first to tell, till its word stops coming (closed, another tank, gone). A player's own aquarium has one menu.
bool FishTimeBy(const void *address, int player) {
    const int place = OwnInRecord() ? -1 : PlaceOfAddress(address);
    if (place < 0) {
        return true;
    }
    TankTime &time = g_things.tank_time[TankOf(place)];
    if (time.player != 0 && time.player != player) {
        return false;
    }
    time = TankTime{static_cast<std::uint8_t>(player), kTankTimeFrames};
    return true;
}

void TankTimePasses() {
    for (TankTime &time : g_things.tank_time) {
        if (time.player != 0 && --time.frames == 0) {
            time = TankTime{};
        }
    }
}

void FishMoved(const void *from, const void *to) {
    const int was = PlaceOfAddress(from), now = PlaceOfAddress(to);
    if (was >= 0 && now >= 0 && was != now) { // (an entry whose fish left `to` in this step stays, told from the place now empty)
        std::swap(g_things.fish[was], g_things.fish[now]);
        FishChanged(to);
    }
}

// What is in the tanks now against the table: a fish of the same kind in its place stays (changed if its kept sum moved); one that left a
// place and lies in another now moved; one not there any more is gone for good; one that was not there is new.
void LookFish(ThingsSaid &say, bool first) {
    CFishAquarium *aquarium = Aquarium();
    if (aquarium == nullptr) {
        return;
    }
    bool same = true;
    for (int place = 0; place < kFishPlaces && same; ++place) { // (kept 0: an act's mark, FishChanged)
        same = (g_things.fish[place].id == 0 || g_things.fish[place].kept != 0) && std::memcmp(&At(*aquarium, place), g_things.fish[place].bytes, kFishBytes) == 0;
    }
    if (same) {
        return;
    }
    FishEntry old[kFishPlaces];
    std::copy(std::begin(g_things.fish), std::end(g_things.fish), old);
    std::fill(std::begin(g_things.fish), std::end(g_things.fish), FishEntry{});
    bool moved[kFishPlaces] = {};
    for (int place = 0; place < kFishPlaces; ++place) {
        const CGameDataUsed &now = At(*aquarium, place);
        if (IsFish(BytesOf(now)) && old[place].id != 0 && FishOf(old[place].bytes).item_no == now.item_no) {
            g_things.fish[place] = std::exchange(old[place], FishEntry{});
        }
    }
    for (int place = 0; place < kFishPlaces; ++place) {
        const unsigned char *now = BytesOf(At(*aquarium, place));
        if (!IsFish(now) || g_things.fish[place].id != 0) {
            continue;
        }
        FishEntry *const was = std::find_if(std::begin(old), std::end(old), [&](const FishEntry &one) { return one.id != 0 && SameFish(one.bytes, now); });
        if (was != std::end(old)) {
            g_things.fish[place] = std::exchange(*was, FishEntry{});
            moved[place] = true;
        }
    }
    for (const FishEntry &gone : old) {
        if (gone.id != 0 && GoneAt(gone.id) < 0) {
            TakenBy(gone.id, gone.taker, gone.like);
            WorldThing word{ThingSay::kFishGone, 0, 0, gone.id, {}};
            word.bytes[0] = gone.taker;
            std::memcpy(word.bytes.data() + 8, &gone.like, sizeof gone.like);
            say.push_back(word);
        }
    }
    for (int place = 0; place < kFishPlaces; ++place) {
        FishEntry           &entry = g_things.fish[place];
        const unsigned char *now = BytesOf(At(*aquarium, place));
        if (!IsFish(now)) {
            continue;
        }
        const std::uint64_t kept = KeptSum(now, TankOf(place));
        bool                tell = false;
        if (entry.id == 0) {
            if (!first) {
                g_things.chain = Mix(g_things.chain, "fish", 4) | 1;
            }
            entry.id = first ? ContentId(TankOf(place), kept) : g_things.chain;
            tell = true;
        } else if (moved[place] || entry.kept != kept) {
            ++entry.rev;
            tell = true;
        }
        entry.kept = kept;
        std::memcpy(entry.bytes, now, kFishBytes);
        if (tell && !first) {
            SayFish(say, place, entry);
        }
    }
    g_things.fish_settle = true; // (a place may be free)
}

bool LargeMayCome() { // (a head or two of each may be on their way already)
    return PicturesMayCome() && g_things.fish_coming_count < kFishWait - kMaxPlayers;
}

namespace {
// A fish that was on its way as a save's image was built is all here: it goes with that save.
void FishAfterSave(const FishComing &fish) {
    SavedFish saved;
    saved.tank = fish.tank;
    std::memcpy(saved.bytes, fish.bytes, kFishBytes);
    const std::uint64_t        count = 1;
    std::vector<unsigned char> bytes{kFishFollow};
    Put(bytes, &count, 1);
    Put(bytes, &saved, 1);
    for (FishOnTheWay::Save &way : g_fish_on_the_way.saves) {
        if (std::erase(way.ids, fish.id) != 0) {
            beside::Add(way.image, bytes, true); // (before the pictures, which go to the end)
        }
    }
}
} // namespace

// One of another group's, on every copy of this one at one frame, in its stream's order (words_had.hpp).
void PutFish(const WorldThing &thing) {
    FishComing *const coming = ComingOf(thing.id);
    if (thing.say == ThingSay::kFishGone) {
        std::uint64_t like = 0;
        std::memcpy(&like, thing.bytes.data() + 8, sizeof like);
        TakenBy(thing.id, thing.bytes[0], like);
        if (coming != nullptr) {
            DropComing(coming);
        }
        g_things.fish_settle = true;
        return;
    }
    if (thing.say == ThingSay::kFish) {
        std::uint16_t rev = 0;
        std::uint64_t sum = 0;
        std::uint32_t size = 0;
        std::memcpy(&rev, thing.bytes.data(), sizeof rev);
        std::memcpy(&sum, thing.bytes.data() + 8, sizeof sum);
        std::memcpy(&size, thing.bytes.data() + 16, sizeof size);
        const int in_tank = thing.bytes[2];
        if (thing.id == 0 || sum == 0 || size != kFishBytes || thing.rev != kFishParts || thing.town >= kTanks || in_tank >= kTankPlaces[thing.town]) {
            coop::LogLine("sync-items: a fish told that is none (%u bytes in %u parts, tank %d): refused\n", size, static_cast<unsigned>(thing.rev), thing.town);
            return;
        }
        if (GoneAt(thing.id) >= 0 || (coming != nullptr && coming->rev >= rev)) {
            return;
        }
        FishComing *one = coming;
        if (one == nullptr) {
            if (g_things.fish_coming_count == kFishWait) { // (the leader holds them back before: FishMayCome)
                coop::LogLine("sync-items: a fish told past %d that wait: refused\n", kFishWait);
                return;
            }
            one = &g_things.fish_coming[g_things.fish_coming_count++];
        }
        *one = FishComing{thing.id, sum, rev, thing.town, static_cast<std::uint8_t>(in_tank), 0, {}};
        return;
    }
    if (coming == nullptr || thing.rev != coming->parts || coming->parts >= kFishParts) {
        return;
    }
    const std::size_t at = coming->parts * kThingBytes;
    std::memcpy(coming->bytes + at, thing.bytes.data(), std::min(kThingBytes, kFishBytes - at));
    if (++coming->parts < kFishParts) {
        return;
    }
    const bool whole = Sum(coming->bytes) == coming->sum;
    if (!whole || !IsFish(coming->bytes)) {
        coop::LogLine("sync-items: fish %016llx is %s (item %d): refused\n", static_cast<unsigned long long>(coming->id),
                      whole ? "no fish the game has" : "not what its head says", FishOf(coming->bytes).item_no);
        DropComing(coming);
        return;
    }
    FishAfterSave(*coming);
    g_things.fish_settle = true;
}

// At each frame's end, on every copy alike: what is gone leaves its tank, then what is all here goes in, in its order. Not while a player
// of the group has a menu open: the aquarium's menu keeps the places it shows (menuaqua.cpp CAquaFish::data).
void SettleFish(bool in_hands) {
    CFishAquarium *aquarium = Aquarium();
    if (!g_things.begun || !g_things.fish_settle || aquarium == nullptr || in_hands) {
        return;
    }
    g_things.fish_settle = false;
    std::for_each_n(g_things.fish_twice, std::exchange(g_things.fish_twice_count, 0), GiveBack);
    for (int place = 0; place < kFishPlaces; ++place) {
        if (g_things.fish[place].id != 0 && GoneAt(g_things.fish[place].id) >= 0) {
            FishPlaceSet(TankOf(place), place - kTankFrom[TankOf(place)], nullptr);
            g_things.fish[place] = FishEntry{};
        }
    }
    int wait = 0;
    for (FishComing *one = g_things.fish_coming; one != g_things.fish_coming + g_things.fish_coming_count;) {
        if (one->parts < kFishParts) {
            ++one;
            continue;
        }
        const int here = PlaceOfFish(one->id);
        if (GoneAt(one->id) >= 0 ||
            (here >= 0 && (one->rev < g_things.fish[here].rev || (one->rev == g_things.fish[here].rev && std::memcmp(one->bytes, g_things.fish[here].bytes, kFishBytes) <= 0)))) {
            DropComing(one); // (gone, or what this group has stands: changed as often, the higher bytes)
            continue;
        }
        if (here >= 0 && TankOf(here) == one->tank) { // (changed where it lies: it stays there)
            FishPlaceSet(one->tank, here - kTankFrom[one->tank], one->bytes);
            g_things.fish[here] = FishEntry{one->id, KeptSum(one->bytes, one->tank), one->rev, {}};
            std::memcpy(g_things.fish[here].bytes, one->bytes, kFishBytes);
            DropComing(one);
            continue;
        }
        const int place = PlaceFor(*aquarium, one->tank, one->place, one->id, one->bytes);
        if (place < 0) {
            ++wait;
            ++one;
            continue;
        }
        if (const int was = PlaceOfFish(one->id); was >= 0) { // (moved to another tank: out of the one it was in)
            FishPlaceSet(TankOf(was), was - kTankFrom[TankOf(was)], nullptr);
            g_things.fish[was] = FishEntry{};
        }
        FishPlaceSet(one->tank, place - kTankFrom[one->tank], one->bytes);
        g_things.fish[place] = FishEntry{one->id, KeptSum(one->bytes, one->tank), one->rev, {}};
        std::memcpy(g_things.fish[place].bytes, one->bytes, kFishBytes);
        DropComing(one);
    }
    if (wait > 0) {
        coop::LogLine("sync-items: the aquarium has no place: %d fish of players elsewhere wait for one\n", wait);
    }
}

// As the table begins: what is in the tanks, and what the save kept beside them, is every group's alike.
void BeginFish() {
    ThingsSaid none;
    LookFish(none, true);
    for (const SavedFish &saved : g_saved_fish) {
        FishComing &one = g_things.fish_coming[g_things.fish_coming_count++]; // (no more than kFishWait: GiveFish)
        one = FishComing{ContentId(saved.tank, KeptSum(saved.bytes, saved.tank)), Sum(saved.bytes), 0, saved.tank, 0, kFishParts, {}};
        std::memcpy(one.bytes, saved.bytes, kFishBytes);
    }
    g_things.fish_settle = true;
}

void FishBytes(std::vector<unsigned char> &into) {
    const std::int32_t head[] = {g_things.fish_settle ? 1 : 0, g_things.fish_coming_count};
    Put(into, head, std::size(head));
    for (const FishEntry &entry : g_things.fish) {
        const std::uint64_t ids[] = {entry.id, entry.kept};
        Put(into, ids, std::size(ids));
        Put(into, &entry.rev, 1);
        Put(into, entry.bytes, kFishBytes);
        Put(into, &entry.taker, 1);
        Put(into, &entry.like, 1);
    }
    Put(into, &g_things.fish_twice_count, 1);
    for (int i = 0; i < g_things.fish_twice_count; ++i) {
        Put(into, &g_things.fish_twice[i].like, 1);
        Put(into, &g_things.fish_twice[i].player, 1);
    }
    Put(into, g_things.tank_time, kTanks);
    for (int i = 0; i < g_things.fish_coming_count; ++i) {
        const FishComing   &one = g_things.fish_coming[i];
        const std::uint64_t ids[] = {one.id, one.sum};
        Put(into, ids, std::size(ids));
        const std::uint16_t marks[] = {one.rev, one.tank, one.place, one.parts};
        Put(into, marks, std::size(marks));
        Put(into, one.bytes, std::min(one.parts * kThingBytes, kFishBytes));
    }
}

bool TakeFish(std::span<const unsigned char> &from, Table &into) {
    std::int32_t head[2] = {};
    if (!Take(from, head, std::size(head)) || head[0] < 0 || head[0] > 1 || head[1] < 0 || head[1] > kFishWait) {
        return false;
    }
    into.fish_settle = head[0] != 0;
    into.fish_coming_count = head[1];
    for (FishEntry &entry : into.fish) {
        std::uint64_t ids[2] = {};
        if (!Take(from, ids, std::size(ids)) || !Take(from, &entry.rev, 1) || !Take(from, entry.bytes, kFishBytes) || !Take(from, &entry.taker, 1) ||
            !Take(from, &entry.like, 1) || entry.taker > kMaxPlayers) {
            return false;
        }
        entry.id = ids[0];
        entry.kept = ids[1];
        if (entry.id != 0 && FishOf(entry.bytes).item_no != 0 && !IsFish(entry.bytes)) { // (0: an act took it out, not told gone yet: FishLeft)
            coop::LogLine("sync-items: a table with fish %016llx, item %d, which the game does not have: refused\n", static_cast<unsigned long long>(entry.id),
                          FishOf(entry.bytes).item_no);
            return false;
        }
    }
    if (!Take(from, &into.fish_twice_count, 1) || into.fish_twice_count < 0 || into.fish_twice_count > kFishPlaces) {
        return false;
    }
    for (int i = 0; i < into.fish_twice_count; ++i) {
        if (!Take(from, &into.fish_twice[i].like, 1) || !Take(from, &into.fish_twice[i].player, 1)) {
            return false;
        }
    }
    if (!Take(from, into.tank_time, kTanks) || std::ranges::any_of(into.tank_time, [](const TankTime &one) { return one.player > kMaxPlayers || (one.player != 0) != (one.frames != 0); })) {
        return false;
    }
    for (int i = 0; i < into.fish_coming_count; ++i) {
        FishComing   &one = into.fish_coming[i];
        std::uint64_t ids[2] = {};
        std::uint16_t marks[4] = {};
        if (!Take(from, ids, std::size(ids)) || !Take(from, marks, std::size(marks)) || marks[1] >= kTanks || marks[2] >= kTankPlaces[marks[1]] ||
            marks[3] > kFishParts || !Take(from, one.bytes, std::min(marks[3] * kThingBytes, kFishBytes))) {
            return false;
        }
        one.id = ids[0];
        one.sum = ids[1];
        one.rev = marks[0];
        one.tank = static_cast<std::uint8_t>(marks[1]);
        one.place = static_cast<std::uint8_t>(marks[2]);
        one.parts = marks[3];
        if (one.parts == kFishParts && !IsFish(one.bytes)) { // (one not whole yet is asked as its last part comes: PutFish)
            coop::LogLine("sync-items: a table with fish %016llx on its way, item %d, which the game does not have: refused\n",
                          static_cast<unsigned long long>(one.id), FishOf(one.bytes).item_no);
            return false;
        }
    }
    return true;
}

void SaveFish(std::vector<unsigned char> &into, std::uint64_t image) {
    std::vector<SavedFish> now = g_saved_fish;
    if (g_things.begun && image != 0) {
        FishOnTheWay::Save &way = g_fish_on_the_way.saves[image % beside::kImages];
        way = {image, {}};
        for (int i = 0; i < g_things.fish_coming_count; ++i) {
            if (g_things.fish_coming[i].parts < kFishParts) {
                way.ids.push_back(g_things.fish_coming[i].id);
            }
        }
    }
    if (g_things.begun) {
        now.clear();
        for (int i = 0; i < g_things.fish_coming_count; ++i) {
            const FishComing &one = g_things.fish_coming[i];
            if (one.parts == kFishParts) {
                SavedFish &saved = now.emplace_back();
                saved.tank = one.tank;
                std::memcpy(saved.bytes, one.bytes, kFishBytes);
            }
        }
    }
    if (!now.empty()) {
        const std::uint64_t count = now.size();
        into.push_back(kFishFollow);
        Put(into, &count, 1);
        Put(into, now.data(), now.size());
    }
}

void ForgetFishOnTheWay() {
    g_fish_on_the_way = {};
}
bool FishOwed(std::uint64_t image) {
    const FishOnTheWay::Save &way = g_fish_on_the_way.saves[image % beside::kImages];
    return way.image == image && !way.ids.empty();
}

// (more than one run of them: each that came after the save's image was built is one of its own)
std::size_t GiveFish(std::span<const unsigned char> bytes) {
    if (bytes.empty()) {
        g_saved_fish.clear();
    }
    std::uint64_t count = 0;
    if (bytes.size() < kUnsettledBytes || bytes[0] != kFishFollow) {
        return 0;
    }
    std::memcpy(&count, bytes.data() + 1, sizeof count);
    std::span<const unsigned char> rest = bytes.subspan(kUnsettledBytes);
    if (count > static_cast<std::uint64_t>(kFishWait) - g_saved_fish.size() || rest.size() < count * sizeof(SavedFish)) {
        coop::LogLine("sync-items: the fish kept beside the save are not whole: none taken\n");
        return 0;
    }
    SavedFish one;
    for (std::uint64_t i = 0; i < count && Take(rest, &one, 1); ++i) {
        if (one.tank < kTanks && IsFish(one.bytes)) {
            g_saved_fish.push_back(one);
        } else { // (it alone: the save and the rest load)
            coop::LogLine("sync-items: a fish kept beside the save is none the game has (item %d): left out\n", FishOf(one.bytes).item_no);
        }
    }
    return kUnsettledBytes + count * sizeof(SavedFish);
}

// A save was loaded, alone or before a session opens: places got free since it was saved, so what waited goes in.
void FishLoaded() {
    CFishAquarium *aquarium = Aquarium();
    for (auto one = g_saved_fish.begin(); aquarium != nullptr && one != g_saved_fish.end();) {
        CGameDataUsed fish = FishOf(one->bytes);
        const int     place = aquarium->SearchAqua1NotUsed(one->tank);
        if (place < 0 || (one->tank == AQUARIUM_TANK_BREED && aquarium->CheckHaigouTankSex(&fish) == 0)) {
            ++one;
            continue;
        }
        FishPlaceSet(one->tank, place, one->bytes);
        one = g_saved_fish.erase(one);
    }
}

// ---- a test row's (things.hpp) ----

namespace {
constexpr int kRowFishItem = 310; // (Haguhagu: fishing.hpp FISH_ITEM_HAGUHAGU)

int RowNumber(const CGameDataUsed &fish) { // -1: none of a row's
    char name[sizeof fish.data.fish.name + 1] = {}; // (a fish's own name need not end in a zero)
    std::memcpy(name, fish.data.fish.name, sizeof fish.data.fish.name);
    int number = -1;
    return fish.item_no > 0 && std::sscanf(name, "row%d", &number) == 1 ? number : -1;
}
} // namespace

void RowFish(int number, int tank, int sex, bool record) {
    CFishAquarium    *aquarium = record ? Record() : Aquarium();
    CUserDataManager *user = GetSaveData() != nullptr ? GetUserDataMan() : nullptr;
    const int         place = aquarium != nullptr ? aquarium->SearchAqua1NotUsed(tank) : -1;
    if (user == nullptr || place < 0) {
        return;
    }
    CGameDataUsed fish;
    user->CopyGameData(&fish, kRowFishItem); // (the game's own, as a catch is made: GetFishInAquarium)
    std::snprintf(fish.data.fish.name, sizeof fish.data.fish.name, "row%d", number);
    fish.data.fish.sex = static_cast<s8>(sex);
    fish.data.fish.size = static_cast<u16>(100 + number);
    fish.data.fish.hp = 100;
    aquarium->GetAquariumFishTop(tank)[place].CopyGameData(&fish); // (as FishPlaceSet, into the one asked for)
}

std::uint64_t RowFishNumbers(const CFishAquarium &aquarium) {
    std::uint64_t has = 0;
    for (int place = 0; place < kFishPlaces; ++place) {
        if (const int number = RowNumber(At(const_cast<CFishAquarium &>(aquarium), place)); number >= 0 && number < 64) {
            has |= 1ull << number;
        }
    }
    return has;
}

void RowFishGone(int number) {
    CFishAquarium *aquarium = Aquarium();
    for (int place = 0; aquarium != nullptr && place < kFishPlaces; ++place) {
        if (const CGameDataUsed &fish = At(*aquarium, place); fish.item_no > 0 && (number < 0 || RowNumber(fish) == number)) {
            FishPlaceSet(TankOf(place), place - kTankFrom[TankOf(place)], nullptr);
        }
    }
}

std::string RowFishSaid() {
    CFishAquarium *aquarium = Aquarium();
    if (aquarium == nullptr) {
        return {};
    }
    std::uint64_t has = 0, sum = kHashFrom;
    int           used = 0, fed = 0;
    for (int place = 0; place < kFishPlaces; ++place) {
        const CGameDataUsed &fish = At(*aquarium, place);
        const std::uint64_t  kept = IsFish(BytesOf(fish)) ? KeptSum(BytesOf(fish), TankOf(place)) : 0;
        sum = Mix(sum, &kept, sizeof kept);
        used += kept != 0 ? 1 : 0;
        fed += kept != 0 && (fish.data.fish.flags & BREEDFISH_FLAG_RAISED) != 0 ? 1 : 0;
        if (const int number = RowNumber(fish); number >= 0 && number < 64) {
            has |= 1ull << number;
        }
    }
    const auto coming = static_cast<int>(
        std::count_if(g_things.fish_coming, g_things.fish_coming + g_things.fish_coming_count, [](const FishComing &one) { return one.parts < kFishParts; }));
    char line[160];
    std::snprintf(line, sizeof line, " used=%d has=%llx sum=%016llx wait=%d coming=%d fed=%d", used, static_cast<unsigned long long>(has),
                  static_cast<unsigned long long>(sum), g_things.fish_coming_count - coming, coming, fed);
    return line;
}

} // namespace coop::sync
