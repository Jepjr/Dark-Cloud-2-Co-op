// bags.cpp: each player's bag (bags.hpp). Jep, 2026-12-08.
#include "coop/players/bags.hpp"

#include "coop/players/roster.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/players/before_fight.hpp"
#include "coop/players/beside_save.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/file_reader.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/kept_file.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/mod_saved.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/anchor.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

static_assert(sizeof(CGameDataUsed) == PlayerUserData::kPlaceBytes, "a place of the record is one CGameDataUsed");
static_assert(sizeof(CUserDataManager::used_data) == sizeof(PlayerUserData::board), "the record's board is the game's board");
static_assert(sizeof(CUserDataManager::money) == sizeof(PlayerUserData::gilda), "the record's gilda is the game's money");
static_assert(sizeof(CFishAquarium) == PlayerUserData::kAquariumBytes, "the record's aquarium is the game's");

// The file's first bytes: 6, the hero each profile played last, and the items on their way at its end (s10-items-away); 5, what was paid for the things there
// is one of, after the key items (s10-unique-made-apart); 4, each profile's own aquarium with its bag and the aquarium the save's image does not hold (s10-aquarium-setting);
// 3, the world's key items after the bags (s9-key-items); 2, each profile by its name (kProfileBytes); 1 (stage 6), by a number, read as
// that number's name.
constexpr char          kMagic[8] = {'D', 'C', '2', 'B', 'A', 'G', 'S', '6'};
constexpr char          kMagicNoHero[8] = {'D', 'C', '2', 'B', 'A', 'G', 'S', '5'};
constexpr char          kMagicNoPaid[8] = {'D', 'C', '2', 'B', 'A', 'G', 'S', '4'};
constexpr char          kMagicNoAquarium[8] = {'D', 'C', '2', 'B', 'A', 'G', 'S', '3'};
constexpr char          kMagicNoKeys[8] = {'D', 'C', '2', 'B', 'A', 'G', 'S', '2'};
constexpr char          kMagicNumbered[8] = {'D', 'C', '2', 'B', 'A', 'G', 'S', '1'};
// A file holds every profile's bag the save knows (seated or not: DC1 coop-bags.json's "kept"), each about 16 KB: a sanity
// bound on the count, and the file's size under it.
constexpr std::uint32_t  kBagsMost = 1024;
constexpr std::uint32_t  kParcelsMost = 1024; // (the items on their way as the save was made: at most a few a player)
constexpr std::uint32_t  kKeysMost = 4096; // (the key items one by one: the Treasure Chest Keys alone may be 999)
constexpr std::uint32_t  kPaidMost = 1u << 20; // (the notes' bytes; key_items.cpp reads them)
constexpr std::uintmax_t kFileMost = state::kMostCarriedBags; // (an arriver takes what a file holds: one bound)

template <class... Args> void Say(const char *format, Args... args) {
    coop::LogLine(format, args...);
}

using ProfileName = decltype(PlayerUserData::profile);
using AquariumBytes = decltype(PlayerUserData::aquarium);

// CONST. An aquarium with no fish, as the game's own constructor leaves it (its padding zero: static storage).
const CFishAquarium kNoAquarium;

AquariumBytes BytesOfAquarium(const CFishAquarium &aquarium) {
    AquariumBytes bytes{};
    std::memcpy(bytes.data(), static_cast<const void *>(&aquarium), bytes.size());
    return bytes;
}
void PutAquarium(CFishAquarium &into, const AquariumBytes &bytes) {
    std::memcpy(static_cast<void *>(&into), bytes.data(), bytes.size());
}
bool AnyFish(const CFishAquarium &aquarium) {
    for (int tank = AQUARIUM_TANK_FIRST; tank <= AQUARIUM_TANK_BREED; ++tank) {
        for (int place = 0; place < aquarium_fish_maxtbl[tank]; ++place) {
            if (const_cast<CFishAquarium &>(aquarium).GetAquariumFishTop(tank)[place].item_no > 0) {
                return true;
            }
        }
    }
    return false;
}

// SHARED, lifetime: process (set whole at each load of a save, CoopSeamSaveLoaded, and each take of an anchor, TakeCarriedBags; a new
// world empties it, CoopSeamSaveDataNew). Decision 161 (DC1 coop_fishing_shared: the setting picks which aquarium you see, switching
// loses nothing): whether the game's record holds a profile's own aquarium (own: the aquarium is not shared; PickAquarium makes it so
// between passes), and the aquarium beside it: the shared one while it does; else the own one of the player whose bag is in the game (with
// nobody in, the record's profile's). The swap set exchanges the players' own in the record while own, and moves the one in `beside`
// at a hand-over while not (its kept field "aquarium", AddBagFields).
struct Aquariums {
    bool          own = false;
    CFishAquarium beside;
};
Aquariums g_aqua;

CFishAquarium &LiveAquarium(CUserDataManager &user) { // (the in-game player's own: the record's while own, else the one beside it)
    return g_aqua.own ? user.aquarium : g_aqua.beside;
}

// A profile's name in the record: the name's bytes, cut to kProfileBytes, NUL-padded.
ProfileName NameOf(const std::string &name) {
    ProfileName named{};
    std::memcpy(named.data(), name.data(), std::min(name.size(), named.size()));
    return named;
}
std::string TextOf(const ProfileName &named) {
    return std::string(named.data(), std::find(named.begin(), named.end(), '\0'));
}

// SHARED, lifetime: process (each lobby Start names every seat again; the session's end forgets them: ForgetProfiles; nothing
// is named outside a lobby). The profile each seat plays, as the lobby's Start named it (NameProfiles), the same on every copy:
// each holds the room the host decided. (Named before the link opens, so not the record registry's session: its start would
// empty them.)
std::array<ProfileChoice, kMaxPlayers> g_profiles;

unsigned char *BoardStore(PlayerNo player) {
    return SessionRow(player).user.board.data();
}
unsigned char *GildaStore(PlayerNo player) {
    return reinterpret_cast<unsigned char *>(&SessionRow(player).user.gilda);
}
unsigned char *AquariumStore(PlayerNo player) {
    return SessionRow(player).user.aquarium.data();
}
bool AquariumApart() {
    return g_aqua.own;
}

// An empty bag: every place as the game's own constructor leaves it, no gilda, an aquarium with no fish.
void Empty(PlayerUserData &bag) {
    const CGameDataUsed place;
    for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
        std::memcpy(bag.board.data() + i * PlayerUserData::kPlaceBytes, static_cast<const void *>(&place), sizeof place);
    }
    bag.gilda = 0;
    bag.aquarium = BytesOfAquarium(kNoAquarium);
}

std::filesystem::path BagsPath(const CoopPathChar *save) {
    std::filesystem::path path(save);
    path += ".coop-bags";
    return path;
}

constexpr std::int8_t kNoHero = -1;
bool HeroFits(std::int8_t hero) {
    return hero == kNoHero || Character::FromNumber(hero).has_value();
}

struct SavedBag {
    ProfileName                    profile{};
    std::int32_t                   gilda = 0;
    decltype(PlayerUserData::board) board{};
    AquariumBytes                  aquarium = BytesOfAquarium(kNoAquarium); // (a file before 4: none, no fish)
    std::int8_t                    hero = kNoHero; // the hero (its person's chr_no) the profile played last (a file before 6: not known)
    saved::Values                  mods; // what other mods keep with the save for the profile (mod_saved.hpp; none kept: at its start)
};
// An item that was on its way from one player to another as the save was made (items_between.hpp), in no bag: whose bag it was to go to, and
// whose it came from.
struct SavedParcel {
    ProfileName                                             to{}, from{};
    std::array<unsigned char, PlayerUserData::kPlaceBytes> item{};
};
// What a file (4) says of the aquariums beside its bags: whether the save's image holds its profile's own (else the shared one), and the
// one beside it (Aquariums::beside as it was); and (6) the hero the image's profile played last.
struct SavedAquarium {
    bool          image_own = false;
    AquariumBytes beside = BytesOfAquarium(kNoAquarium);
    std::int8_t   hero = kNoHero;
};

// SHARED, lifetime: process (set whole at each load of a save, CoopSeamSaveLoaded; emptied when the game starts its world
// anew, CoopSeamSaveDataNew; taken whole by an arriver from its anchor, TakeCarriedBags). Every profile's bag the world keeps
// that no seat holds, by its name, and whose bag the game's record holds while no seat's is there (DC1:
// coop_inventory_profilebags.ipp:37-41, g_bag_owner and g_kept): a bag nobody takes is kept for its profile, whoever plays.
struct ProfileStore {
    ProfileName           record{}; // "": nobody's known (a save from before the bags, or the plain port's): whoever plays it owns it
    std::vector<SavedBag> kept;     // one bag a profile
    // What other mods keep for a profile whose bag is not in `kept`: in a seat or the game's record, the values of mods not registered here
    // (the others are the swap set's and the variables'); with no bag anywhere, all of them.
    std::vector<saved::OfProfile> left;
    saved::Values                 left_world; // and the world's values of mods not registered here
    std::int8_t           hero = kNoHero; // the hero `record` played last, as its save had it
    std::vector<SavedParcel> parcels; // of the save's items on their way, those neither of their two bags had room for, and what a full bag's menu held (KeepLeft): kept for the next load
} g_store;

saved::Values LeftOf(const ProfileName &profile) {
    const auto found = std::ranges::find(g_store.left, profile, &saved::OfProfile::profile);
    return found != g_store.left.end() ? found->values : saved::Values{};
}
saved::Values TakeLeft(const ProfileName &profile) {
    saved::Values values = LeftOf(profile);
    std::erase_if(g_store.left, [&](const saved::OfProfile &of) { return of.profile == profile; });
    return values;
}
// The profile's bag goes to a seat or the record: what of its values has no place there stays here.
void PutLeft(const ProfileName &profile, const saved::Values &values) {
    TakeLeft(profile);
    if (saved::Values rest = saved::NotHere(values); !rest.empty()) {
        g_store.left.push_back({profile, std::move(rest)});
    }
}
// The bag taken up out of a seat or the record, with every value of its profile's.
SavedBag Up(SavedBag bag) {
    bag.mods = saved::Both(std::move(bag.mods), TakeLeft(bag.profile));
    return bag;
}

// What a file or an anchor says other mods keep: each profile's into its bag there, or beside the bags (it has none); that of the profile
// whose bag the game's record holds is the answer.
saved::Values DealMods(std::vector<saved::OfProfile> all, const ProfileName &record, std::vector<SavedBag> &bags) {
    saved::Values of_record;
    for (saved::OfProfile &of : all) {
        const auto bag = std::ranges::find(bags, of.profile, &SavedBag::profile);
        if (of.profile == record) {
            of_record = std::move(of.values);
        } else if (bag != bags.end()) {
            bag->mods = std::move(of.values);
        } else {
            g_store.left.push_back(std::move(of));
        }
    }
    return of_record;
}

// The bags of a file that is whole, with the counter it was stamped with, or nothing.
// A profile as the file holds it: its name (2), or a number (1) read as the number's name.
bool ReadProfile(FileReader &reader, bool numbered, ProfileName &out) {
    if (!numbered) {
        return reader.Bytes(out.data(), out.size());
    }
    std::uint32_t number = 0;
    if (!reader.Value(number)) {
        return false;
    }
    out = NameOf(std::to_string(number));
    return true;
}

// The bags in a file's bytes (or an anchor's: counter 0) that are whole, and the counter they carry, or nothing. Whose
// save they are is the caller's to judge (CoopSeamSaveLoaded, ParseCarried). keys: the world's key items, where the file holds them.
// parcels: the items on their way, last in the file and only where there are any (a file with none is as it was before they were kept).
// paid: what was paid for the things there is one of, as the key items' own code wrote it (empty: a file from before 5).
using SavedKeys = std::optional<std::vector<std::int16_t>>;
bool ParseBags(const std::vector<unsigned char> &bytes, std::uint64_t &saved_counter, ProfileName &image_profile, std::vector<SavedBag> &bags, SavedKeys &keys,
               SavedAquarium &aquarium, std::vector<unsigned char> &paid, std::vector<SavedParcel> &parcels) {
    FileReader    reader(bytes);
    char          magic[sizeof kMagic]{};
    std::uint32_t count = 0, places = 0, place_bytes = 0, aquarium_bytes = 0;
    std::uint8_t  image_own = 0;
    saved_counter = 0;
    aquarium = SavedAquarium{};
    if (!reader.Value(magic)) {
        return false;
    }
    const bool numbered = std::memcmp(magic, kMagicNumbered, sizeof kMagic) == 0;
    const bool no_keys = std::memcmp(magic, kMagicNoKeys, sizeof kMagic) == 0;
    const bool no_aquarium = numbered || no_keys || std::memcmp(magic, kMagicNoAquarium, sizeof kMagic) == 0;
    const bool no_paid = no_aquarium || std::memcmp(magic, kMagicNoPaid, sizeof kMagic) == 0;
    const bool no_hero = no_paid || std::memcmp(magic, kMagicNoHero, sizeof kMagic) == 0;
    if ((!no_hero && std::memcmp(magic, kMagic, sizeof kMagic) != 0) || (no_hero && SwitchOn(TestSwitch::kHeroBagsRefused)) || (no_aquarium && SwitchOn(TestSwitch::kAquariumBagsThreeRefused)) ||
        !reader.Value(saved_counter) ||
        !ReadProfile(reader, numbered, image_profile) || !reader.Value(count) || !reader.Value(places) || !reader.Value(place_bytes) ||
        count > kBagsMost || places != PlayerUserData::kPlaces ||
        place_bytes != PlayerUserData::kPlaceBytes) {
        return false;
    }
    if (!no_aquarium && (!reader.Value(aquarium_bytes) || aquarium_bytes != PlayerUserData::kAquariumBytes || !reader.Value(image_own) || image_own > 1 ||
                         !reader.Bytes(aquarium.beside.data(), aquarium.beside.size()))) {
        return false;
    }
    aquarium.image_own = image_own != 0;
    if (!no_hero && (!reader.Value(aquarium.hero) || !HeroFits(aquarium.hero))) {
        return false;
    }
    bags.resize(count);
    for (SavedBag &bag : bags) {
        if (!ReadProfile(reader, numbered, bag.profile) || !reader.Value(bag.gilda) || !reader.Bytes(bag.board.data(), bag.board.size()) ||
            (!no_aquarium && !reader.Bytes(bag.aquarium.data(), bag.aquarium.size())) ||
            (!no_hero && (!reader.Value(bag.hero) || !HeroFits(bag.hero)))) {
            return false;
        }
    }
    if (!numbered && !no_keys) {
        std::uint32_t held = 0;
        if (!reader.Value(held) || held > kKeysMost) {
            return false;
        }
        keys.emplace(held);
        for (std::int16_t &item_no : *keys) {
            if (!reader.Value(item_no)) {
                return false;
            }
        }
    }
    if (!no_paid) {
        std::uint32_t size = 0;
        if (!reader.Value(size) || size > kPaidMost) {
            return false;
        }
        paid.resize(size);
        if (!reader.Bytes(paid.data(), paid.size())) {
            return false;
        }
    }
    if (std::uint32_t on_their_way = 0; !reader.AtEnd() && !no_hero) {
        if (!reader.Value(on_their_way) || on_their_way > kParcelsMost) {
            return false;
        }
        parcels.resize(on_their_way);
        for (SavedParcel &parcel : parcels) {
            if (!reader.Bytes(parcel.to.data(), parcel.to.size()) || !reader.Bytes(parcel.from.data(), parcel.from.size()) ||
                !reader.Bytes(parcel.item.data(), parcel.item.size())) {
                return false;
            }
        }
    }
    return reader.AtEnd();
}

bool ReadBags(const std::filesystem::path &path, std::uint64_t &saved_counter, ProfileName &image_profile, std::vector<SavedBag> &bags, SavedKeys &keys,
              SavedAquarium &aquarium, std::vector<unsigned char> &paid, std::vector<SavedParcel> &parcels, kept::Patience &patience) {
    std::vector<unsigned char> bytes;
    if (kept::Read(path, kFileMost, bytes, patience) != kept::Found::kRead) {
        return false;
    }
    const bool whole = ParseBags(bytes, saved_counter, image_profile, bags, keys, aquarium, paid, parcels);
    if (!whole && !SwitchOn(TestSwitch::kKeyItemsEdges)) { // (a file cut short has no list: the save's own board is it)
        keys.reset();
    }
    if (!whole) {
        paid.clear();
    }
    return whole;
}

bool IsBagsFile(const std::vector<unsigned char> &bytes) {
    std::uint64_t              counter = 0;
    ProfileName                profile{};
    std::vector<SavedBag>      bags;
    SavedKeys                  keys;
    SavedAquarium              aquarium;
    std::vector<unsigned char> paid;
    std::vector<SavedParcel>   parcels;
    return ParseBags(bytes, counter, profile, bags, keys, aquarium, paid, parcels);
}

bool Named(const ProfileName &profile) {
    return profile[0] != '\0';
}

SavedBag EmptyBag(const ProfileName &profile) {
    PlayerUserData empty;
    Empty(empty);
    return SavedBag{profile, empty.gilda, empty.board, empty.aquarium};
}

// The game's record's bag (its board and money, and the in-game player's own aquarium wherever it is: LiveAquarium), and the record
// given a bag.
SavedBag RecordBag(CUserDataManager &user, const ProfileName &profile) {
    SavedBag bag{profile, static_cast<std::int32_t>(user.money), {}, BytesOfAquarium(LiveAquarium(user)), kNoHero, saved::Record()};
    std::memcpy(bag.board.data(), static_cast<const void *>(user.used_data), bag.board.size());
    return bag;
}
void PutRecord(CUserDataManager &user, const SavedBag &bag) {
    std::memcpy(static_cast<void *>(user.used_data), bag.board.data(), bag.board.size());
    user.money = bag.gilda;
    PutAquarium(LiveAquarium(user), bag.aquarium);
    saved::PutRecord(bag.mods);
}

// The hero the seat plays, or played as it left (its person's).
std::int8_t PlayedBy(PlayerNo player) {
    const roster::Entry entry = roster::Of(player);
    return entry.state == roster::Member::kOut ? kNoHero : static_cast<std::int8_t>(entry.character.number());
}
// The hero the profile whose bag the game's record holds played last: its seat's, else as its save had it.
std::int8_t RecordHero(const ProfileName &profile) {
    for (PlayerNo player : AllPlayers()) {
        if (const PlayerUserData &row = SessionRow(player).user; row.has && row.profile == profile && PlayedBy(player) != kNoHero) {
            return PlayedBy(player);
        }
    }
    return g_store.record == profile ? g_store.hero : kNoHero;
}

// A seat's bag in its record, and the record given a bag.
SavedBag RowBag(PlayerNo player) {
    const PlayerUserData &row = SessionRow(player).user;
    return SavedBag{row.profile, row.gilda, row.board, row.aquarium, PlayedBy(player), saved::Seat(player)};
}
void PutRow(PlayerNo player, const SavedBag &bag) {
    PlayerUserData &row = SessionRow(player).user;
    row.gilda = bag.gilda;
    row.board = bag.board;
    row.aquarium = bag.aquarium;
    saved::PutSeat(player, bag.mods);
    PutLeft(row.profile, bag.mods);
}

// A name no lobby gives for a bag kept apart (DC1's "?P2", profilebags.ipp:367-376: a bag is never dropped): "?" and the
// name, then "#2", "#3", ... while the store has it.
ProfileName Apart(const ProfileName &base) {
    const std::string text = "?" + TextOf(base);
    ProfileName       name = NameOf(text);
    for (int n = 2; std::any_of(g_store.kept.begin(), g_store.kept.end(), [&](const SavedBag &kept) { return kept.profile == name; }); ++n) {
        name = NameOf(text.substr(0, PlayerUserData::kProfileBytes - 4) + "#" + std::to_string(n));
    }
    return name;
}

// The bag kept for its profile. A profile the store keeps a bag of already: that one is kept apart, never dropped.
void Keep(SavedBag bag) {
    for (SavedBag &kept : g_store.kept) {
        if (kept.profile == bag.profile) {
            Say("players: profile %s's bag is kept twice: the one kept before is kept apart", TextOf(bag.profile).c_str());
            kept.profile = Apart(kept.profile);
        }
    }
    g_store.kept.push_back(bag);
}

// The bag kept for the profile, out of the store, or nothing.
std::optional<SavedBag> TakeKept(const ProfileName &profile) {
    const auto found = std::find_if(g_store.kept.begin(), g_store.kept.end(), [&](const SavedBag &kept) { return kept.profile == profile; });
    if (found == g_store.kept.end()) {
        return std::nullopt;
    }
    SavedBag bag = *found;
    g_store.kept.erase(found);
    return bag;
}

} // namespace

void AddBagFields() {
    CUserDataManager *user = GetUserDataMan();
    swap::BindKept(&user->used_data, sizeof user->used_data, "used_data", BoardStore);
    swap::BindKept(&user->money, sizeof user->money, "money", GildaStore);
    swap::BindKept(&user->aquarium, sizeof user->aquarium, "aquarium", AquariumStore, AquariumApart, &g_aqua.beside);
}

void PickAquarium() {
    CUserDataManager *user = GetUserDataMan();
    const bool        own = !AquariumShared();
    if (user == nullptr || own == g_aqua.own) {
        return;
    }
    if (swap::Exchanging()) { // (inside a pass: the next world step's, before its passes)
        return;
    }
    const AquariumBytes was = BytesOfAquarium(user->aquarium); // the record and the one beside it change places, byte for byte
    std::memcpy(static_cast<void *>(&user->aquarium), static_cast<const void *>(&g_aqua.beside), was.size());
    PutAquarium(g_aqua.beside, was);
    g_aqua.own = own;
    Say("players: the aquarium is %s now: the game's record holds %s", own ? "each player's own" : "shared",
        own ? "the own one of the player whose bag is in, the shared one kept beside it" : "the shared one, each player's own kept with its bag");
}

CFishAquarium *SharedAquarium() {
    CUserDataManager *user = GetUserDataMan();
    return user == nullptr ? nullptr : g_aqua.own ? &g_aqua.beside : &user->aquarium;
}

bool AquariumOwnInGame() {
    return g_aqua.own;
}

// Inside another player's pass the record holds that player's bag, and the holder's is kept aside by the exchange: the holder named there
// had a save label the saver's bag as player 1's and leave player 1's out (DCO2-NEW-coop-s10-own-save-bag). The twin bag-by-holder: the
// holder, whoever's pass runs, as before.
std::optional<PlayerNo> BagInGame() {
    const CUserDataManager        *user = GetUserDataMan();
    const std::optional<HolderNo>  holder = swap::Holder();
    const std::optional<PlayerNo>  held = holder ? std::optional<PlayerNo>(holder->player()) : std::nullopt;
    const std::optional<PlayerNo>  in = user == nullptr || SwitchOn(TestSwitch::kBagByHolder) ? held : swap::ValueIn(&user->used_data);
    return in ? in : swap::Resting();
}

namespace {

// Where the player's bag is now, to read and write: the game's record while it is in there, the exchange's own bytes for the holder while
// another player's pass runs, else the player's record. The one answer for every reader and writer of a bag here. (The own aquarium is
// asked by itself: while the aquarium is shared no pass exchanges it, and the holder's is the one beside the record's.)
struct BagPlace {
    unsigned char *board;
    int           *gilda;
    CFishAquarium *aquarium;
};
BagPlace PlaceOfBag(CUserDataManager &user, PlayerNo player) {
    PlayerUserData &row = SessionRow(player).user;
    // (the twin bag-pass-stale: in a member's own pass the bag is its row's, which the pass's end writes over)
    const bool stale = SwitchOn(TestSwitch::kBagPassStale) && swap::Holder();
    const bool live = stale ? swap::Holder()->player() == player : BagInGame() == player;
    if (stale || SwitchOn(TestSwitch::kBagByHolder)) {
        return live ? BagPlace{reinterpret_cast<unsigned char *>(user.used_data), &user.money, &LiveAquarium(user)}
                    : BagPlace{row.board.data(), &row.gilda, reinterpret_cast<CFishAquarium *>(row.aquarium.data())};
    }
    const auto at = [&](const void *field, unsigned char *own) {
        unsigned char *place = swap::PlaceOf(player, field);
        return place != nullptr ? place : own;
    };
    const bool resting = live && !swap::Holder(); // (nobody holds the globals: the record is the resting player's)
    return BagPlace{live ? reinterpret_cast<unsigned char *>(user.used_data) : at(&user.used_data, row.board.data()),
                    live ? &user.money : reinterpret_cast<int *>(at(&user.money, reinterpret_cast<unsigned char *>(&row.gilda))),
                    resting ? &LiveAquarium(user) : reinterpret_cast<CFishAquarium *>(at(&user.aquarium, row.aquarium.data()))};
}
// A seat's bag as it is now, with the hero the seat plays (or played last), as RowBag has it: a save's own hero for each profile.
SavedBag BagNow(CUserDataManager &user, PlayerNo player, const ProfileName &profile) {
    const BagPlace place = PlaceOfBag(user, player);
    SavedBag       bag{profile, static_cast<std::int32_t>(*place.gilda), {}, BytesOfAquarium(*place.aquarium), SwitchOn(TestSwitch::kHeroSeatUnsaved) ? kNoHero : PlayedBy(player),
                       saved::Seat(player)};
    std::memcpy(bag.board.data(), place.board, bag.board.size());
    return bag;
}

// Whose bag the game's record holds now: the bag of the player whose bag is in the game (once that seat has its bag), else the
// store's.
ProfileName RecordOwner() {
    const std::optional<PlayerNo> in_game = BagInGame();
    return in_game && SessionRow(*in_game).user.has ? SessionRow(*in_game).user.profile : g_store.record;
}

// The profile a seat is named now (the lobby's Start), else the one its bag is (a seat named by nobody), else its number.
ProfileName NamedFor(PlayerNo player) {
    const ProfileChoice  &named = g_profiles[static_cast<std::size_t>(player.row())];
    const PlayerUserData &row = SessionRow(player).user;
    return !named.name.empty() ? NameOf(named.name) : row.has && Named(row.profile) ? row.profile : NameOf(std::to_string(player.number()));
}

// (the twin bags-seat: a bag is its seat's, as before: at a load each seat in but the one in the game takes the bag saved
// under the profile its seat was first named; the game's record keeps the save's own bag whoever plays it)
void GiveBySeat(bool loaded) {
    const std::optional<PlayerNo> in_game = BagInGame();
    for (PlayerNo player : AllPlayers()) {
        PlayerUserData &row = SessionRow(player).user;
        if (!loaded || !row.has || !roster::In(player) || player == in_game) {
            continue;
        }
        PutRow(player, TakeKept(row.profile).value_or(EmptyBag(row.profile)));
    }
}

// The item into the bag kept for the profile, by the game's own routines. false: no such bag, or no room.
bool PutKept(CUserDataManager &user, const ProfileName &profile, CGameDataUsed &item, bool overflow) {
    const auto kept = std::find_if(g_store.kept.begin(), g_store.kept.end(), [&](const SavedBag &bag) { return bag.profile == profile; });
    if (kept == g_store.kept.end() || !Named(profile)) {
        return false;
    }
    const SavedBag record = RecordBag(user, g_store.record);
    std::memcpy(static_cast<void *>(user.used_data), kept->board.data(), kept->board.size());
    const bool in = between::PutInGame(item, overflow);
    std::memcpy(kept->board.data(), static_cast<const void *>(user.used_data), kept->board.size());
    std::memcpy(static_cast<void *>(user.used_data), record.board.data(), record.board.size());
    return in;
}

// The items on their way to seats whose profile is another from now on: to that profile's new seat, else into the bag kept for it (a friend whose link
// dropped, and whose seat somebody else has: an item is its profile's, as the bag is). was: the seats' profiles before.
void ItemsFollow(CUserDataManager &user, const std::array<ProfileName, kMaxPlayers> &was) {
    for (PlayerNo seat : AllPlayers()) {
        const ProfileName &profile = was[static_cast<std::size_t>(seat.row())];
        if (!Named(profile) || SessionRow(seat).user.profile == profile) {
            continue;
        }
        std::optional<PlayerNo> now;
        for (PlayerNo player : AllPlayers()) {
            const PlayerUserData &row = SessionRow(player).user;
            now = !now && row.has && row.profile == profile ? std::optional<PlayerNo>(player) : now;
        }
        for (const auto &words : between::Reseat(seat, now)) {
            CGameDataUsed item;
            std::memcpy(static_cast<void *>(&item), words.data(), sizeof item);
            if (!PutKept(user, profile, item, true)) {
                SavedParcel &waits = g_store.parcels.emplace_back(SavedParcel{profile, profile, {}});
                std::memcpy(waits.item.data(), words.data(), waits.item.size());
            }
            Say("players: bags: item %d was on its way to %s, whose seat another has now: kept for them", static_cast<int>(item.item_no), TextOf(profile).c_str());
        }
    }
}

// What the player's menu held and its bag had no place for: it waits with the save's items on their way, for its profile.
void KeepLeft(PlayerNo player) {
    const ProfileName &profile = SessionRow(player).user.profile;
    for (const auto &item : MenuTakeLeft(player)) {
        g_store.parcels.push_back(SavedParcel{profile, profile, item});
        Say("players: bags: %s's bag has no place for what the menu held: kept for them", TextOf(profile).c_str());
    }
}

// The game's record holds that player's bag from here, while nobody holds the globals: whoever joins next, a lower one too. (Inside a pass the
// record is the passing player's until its end, and who rests is whom it was.)
void LaidFor(std::optional<PlayerNo> player) {
    if (!swap::Exchanging()) {
        swap::Rests(player);
    }
}

// The one give (DC1 ProfileBagsGive, coop_inventory_profilebags.ipp:338-415): each bag goes under its profile, then every
// seat with a bag (in or away) takes the bag of the profile it is named now, else an empty one; a bag nobody takes is kept for
// its profile. record_owner: whose bag the game's record holds now. loaded: the seats' bags are from before a load and the
// loaded world keeps its own (they are let go). entering: a seat whose bag is new (its empty board is no profile's bag). The bag the game's record holds whose owner nobody knows stays with the
// player who plays it, or is kept apart when that player's profile has a bag of its own (DC1: a nameless bag is never
// dropped). The seats' bags are where the game's own routines read them: the one in the game in the game's record (and its
// row), every other in its row.
void Give(const ProfileName &record_owner, bool loaded, const char *why, std::optional<PlayerNo> entering = std::nullopt) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    if (SwitchOn(TestSwitch::kBagsSeat)) {
        GiveBySeat(loaded);
        return;
    }
    if (!loaded) { // (a load's list is the save's already)
        keys::Moved();
    }
    // What a seat's menu has off its bag is its profile's: home before the seat is another's. A seat that stays its profile's may have that menu open. A load's
    // bags are the save's, which has those items in them.
    for (PlayerNo player : AllPlayers()) {
        const PlayerUserData &row = SessionRow(player).user;
        if (loaded) {
            MenuForget(player);
        } else if (row.has && player != entering && NamedFor(player) != row.profile && !SwitchOn(TestSwitch::kSeatHandLeft)) {
            MenuItemsHome(player);
            KeepLeft(player);
        }
    }
    const std::optional<PlayerNo> in_game = BagInGame();
    // A seat whose live bag is the game's record: its row is not its bag. With nobody in, the record stays as it is, and so
    // does the seat whose bag it is.
    const auto in_record = [&](PlayerNo player) {
        const PlayerUserData &row = SessionRow(player).user;
        return player == in_game || (Named(record_owner) && row.profile == record_owner);
    };
    std::optional<SavedBag> nameless;
    if (in_game) {
        if (Named(record_owner)) {
            SavedBag bag = RecordBag(*user, record_owner);
            bag.hero = loaded ? g_store.hero : RecordHero(record_owner);
            Keep(Up(std::move(bag)));
        } else {
            nameless = Up(RecordBag(*user, record_owner));
        }
    }
    for (PlayerNo player : AllPlayers()) {
        const PlayerUserData &row = SessionRow(player).user;
        if (row.has && !loaded && !in_record(player) && player != entering) {
            Keep(Up(RowBag(player)));
        }
    }
    std::array<ProfileName, kMaxPlayers> was{};
    for (PlayerNo player : AllPlayers()) {
        const PlayerUserData &row = SessionRow(player).user;
        was[static_cast<std::size_t>(player.row())] = row.has && !loaded && player != entering ? row.profile : ProfileName{};
    }
    std::string said;
    for (PlayerNo player : AllPlayers()) {
        PlayerUserData &row = SessionRow(player).user;
        if (!row.has || (!in_game && in_record(player))) {
            continue;
        }
        row.profile = NamedFor(player);
        std::optional<SavedBag> bag = TakeKept(row.profile);
        const char             *how = bag ? "its own" : "none kept: empty";
        if (player == in_game && nameless) {
            if (bag) {
                nameless->profile = Apart(NameOf(std::to_string(player.number())));
                Say("players: the game's bag nobody's known is kept apart as %s: player %d's profile %s has its own", TextOf(nameless->profile).c_str(),
                    player.number(), TextOf(row.profile).c_str());
                Keep(*nameless);
            } else {
                bag = nameless;
                bag->profile = row.profile;
                bag->mods = saved::Both(TakeLeft(row.profile), nameless->mods); // (what is known to be this player's goes before what nobody's bag has)
                how = "the game's, nobody's known";
            }
        }
        const SavedBag given = Up(bag.value_or(EmptyBag(row.profile))); // (a profile with no bag may have a mod's values)
        PutRow(player, given);
        if (player == in_game) {
            PutRecord(*user, RowBag(player)); // (as the seat has it now: a mod's value of another size is its start value there, said once)
        }
        said += (said.empty() ? "" : ", ") + std::to_string(player.number()) + " " + TextOf(row.profile) + " " + how;
    }
    g_store.record = in_game ? SessionRow(*in_game).user.profile : record_owner;
    LaidFor(in_game);
    ItemsFollow(*user, was);
    Say("players: bags given (%s): %s; %zu kept, the game's %s", why, said.empty() ? "no seat" : said.c_str(), g_store.kept.size(),
        Named(g_store.record) ? TextOf(g_store.record).c_str() : "nobody's known");
}

} // namespace

void NewBag(PlayerNo player) {
    PlayerUserData &bag = SessionRow(player).user;
    if (bag.has) { // (a seat back from away: the bag its profile left, or the one the lobby's naming gave it)
        return;
    }
    const ProfileName owner = RecordOwner(); // (before the seat has its bag: the one in the game may be the joining player's)
    bag.has = true;
    bag.profile = NamedFor(player);
    Empty(bag);
    saved::PutSeat(player, {});
    Give(owner, false, "a player joins", player);
}

void NameProfiles(const std::array<ProfileChoice, kMaxPlayers> &choices) {
    const ProfileName owner = RecordOwner();
    g_profiles = choices;
    for (PlayerNo player : AllPlayers()) {
        const ProfileChoice &named = g_profiles[static_cast<std::size_t>(player.row())];
        if (!named.name.empty()) {
            Say("players: player %d plays profile %s%s", player.number(), named.name.c_str(), named.fresh ? " (new)" : "");
        }
    }
    Give(owner, false, "the lobby names the seats");
}

void ForgetProfiles() {
    bool any = false;
    for (const ProfileChoice &named : g_profiles) {
        any = any || !named.name.empty();
    }
    g_profiles = {};
    if (any) {
        Say("players: the lobby's profile names forgotten (its session ended)");
    }
}

std::string ShownName(PlayerNo player) {
    const std::string &name = g_profiles[static_cast<std::size_t>(player.row())].name;
    return name.empty() || SwitchOn(TestSwitch::kNamesByNumber) ? "Player " + std::to_string(player.number()) : name;
}

namespace {
bool HasBag(PlayerNo player) {
    return GetUserDataMan() != nullptr && (BagInGame() == player || SessionRow(player).user.has);
}

struct Visit {
    std::optional<PlayerNo> player;
};
// SHARED, lifetime: tick (set and cleared around one act of WithBagInGame; sum: none). Whose bag the board holds for that act.
Visit g_visit;

// The act on the bag in the game's record. (The twin bag-upgrade-own: the upgrade is not the bag's, the save's flag off for a bag
// acted on here, whoever's.)
void ActOnBag(void (*act)(void *), void *arg) {
    if (!SwitchOn(TestSwitch::kBagUpgradeOwn)) {
        act(arg);
        return;
    }
    const int upgraded = GetSaveData()->GetBitFlag(SAVE_FLAG_ITEM_BOARD_EXPANDED);
    GetSaveData()->SetBitFlag(SAVE_FLAG_ITEM_BOARD_EXPANDED, 0);
    act(arg);
    GetSaveData()->SetBitFlag(SAVE_FLAG_ITEM_BOARD_EXPANDED, upgraded);
}
} // namespace

namespace {
// The act with these places in the game's record: what the record holds is put aside, and both are where they were after.
void WithBoardInGame(unsigned char *board, void (*act)(void *), void *arg) {
    CUserDataManager *user = GetUserDataMan();
    std::array<unsigned char, sizeof user->used_data> aside{};
    std::memcpy(aside.data(), static_cast<const void *>(user->used_data), aside.size());
    std::memcpy(static_cast<void *>(user->used_data), board, aside.size());
    ActOnBag(act, arg);
    std::memcpy(board, static_cast<const void *>(user->used_data), aside.size());
    std::memcpy(static_cast<void *>(user->used_data), aside.data(), aside.size());
}

std::uint32_t KeyOf(const ProfileName &profile) { // (FNV-1a)
    std::uint32_t key = 0x811C9DC5u;
    for (const char c : profile) {
        key = (key ^ static_cast<unsigned char>(c)) * 0x01000193u;
    }
    return key != 0 ? key : 1;
}
// The profile's name as the page shows it: a number is a seat nobody named, and "?" goes before a bag that is kept apart (Apart).
std::string AwayName(const ProfileName &profile) {
    std::string name = TextOf(profile);
    name.erase(0, name.find_first_not_of('?') == std::string::npos ? 0 : name.find_first_not_of('?'));
    return !name.empty() && name.find_first_not_of("0123456789") == std::string::npos ? "Player " + name : name;
}
// Every bag that is away: whose, its places and its hero.
struct Away {
    ProfileName    profile{};
    unsigned char *board = nullptr;
    std::int8_t    hero = kNoHero;
};
std::vector<Away> AllAway() {
    std::vector<Away> all;
    if (GetUserDataMan() == nullptr) {
        return all;
    }
    for (PlayerNo player : AllPlayers()) { // (a player who left: its seat has its bag until another takes the seat)
        PlayerUserData &row = SessionRow(player).user;
        if (row.has && !roster::In(player) && Named(row.profile)) {
            all.push_back(Away{row.profile, row.board.data(), PlayedBy(player)});
        }
    }
    for (SavedBag &bag : g_store.kept) {
        all.push_back(Away{bag.profile, bag.board.data(), bag.hero});
    }
    std::erase_if(all, [](const Away &away) { return PlayerOfProfile(KeyOf(away.profile)).has_value(); });
    return all;
}
// The profile of that key, away or in the session; no such one: nobody's.
ProfileName ProfileOf(std::uint32_t key) {
    for (const Away &away : AllAway()) {
        if (KeyOf(away.profile) == key) {
            return away.profile;
        }
    }
    const std::optional<PlayerNo> player = PlayerOfProfile(key);
    return player ? SessionRow(*player).user.profile : ProfileName{};
}
} // namespace

std::vector<AwayBag> AwayBags() {
    std::vector<AwayBag> bags;
    for (const Away &away : AllAway()) {
        bags.push_back(AwayBag{KeyOf(away.profile), AwayName(away.profile), Character::FromNumber(away.hero), away.board});
    }
    return bags;
}

std::optional<PlayerNo> PlayerOfProfile(std::uint32_t key) {
    for (PlayerNo player : AllPlayers()) {
        if (const PlayerUserData &row = SessionRow(player).user; roster::In(player) && row.has && KeyOf(row.profile) == key) {
            return player;
        }
    }
    return std::nullopt;
}

bool WithAwayBagInGame(std::uint32_t key, void (*act)(void *), void *arg) {
    for (const Away &away : AllAway()) {
        if (KeyOf(away.profile) == key) {
            WithBoardInGame(away.board, act, arg);
            return true;
        }
    }
    return false;
}

void MenuGoes(PlayerNo player) {
    if (SessionRow(player).user.has && !SwitchOn(TestSwitch::kMenuHandParted) && !SwitchOn(TestSwitch::kSeatHandLeft) && MenuNoRoom(player)) {
        MenuItemsHome(player);
        KeepLeft(player);
    }
}

void WithBagInGame(PlayerNo player, void (*act)(void *), void *arg) {
    if (!HasBag(player)) {
        return;
    }
    CUserDataManager    *user = GetUserDataMan();
    unsigned char *const board = PlaceOfBag(*user, player).board;
    if (board == reinterpret_cast<unsigned char *>(user->used_data)) {
        ActOnBag(act, arg);
        return;
    }
    const Visit before = std::exchange(g_visit, Visit{player});
    WithBoardInGame(board, act, arg);
    g_visit = before;
}

void ResetBagVisit(PlayerNo player) {
    if (g_visit.player == player) {
        g_visit = {};
    }
}

void AddBagItems(PlayerNo player, const std::function<void(int)> &add) {
    CUserDataManager *user = GetUserDataMan();
    if (!HasBag(player)) {
        return;
    }
    const unsigned char *const board = PlaceOfBag(*user, player).board;
    for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
        CGameDataUsed place;
        std::memcpy(static_cast<void *>(&place), board + i * PlayerUserData::kPlaceBytes, sizeof place);
        add(place.item_no);
    }
}

bool CopyOwnAquarium(PlayerNo player, CFishAquarium &into) {
    CUserDataManager     *user = GetUserDataMan();
    const PlayerUserData &row = SessionRow(player).user;
    if (user == nullptr || (BagInGame() != player && !row.has)) {
        return false;
    }
    PutAquarium(into, BytesOfAquarium(*PlaceOfBag(*user, player).aquarium));
    return true;
}

std::optional<PlayerBag> BagOf(PlayerNo player, int item_no) {
    CUserDataManager *user = GetUserDataMan();
    if (!roster::In(player) || user == nullptr) {
        return std::nullopt;
    }
    const BagPlace now = PlaceOfBag(*user, player);
    PlayerBag      bag;
    bag.gilda = *now.gilda;
    bag.profile = TextOf(SessionRow(player).user.profile);
    for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
        CGameDataUsed place;
        std::memcpy(static_cast<void *>(&place), now.board + i * PlayerUserData::kPlaceBytes, sizeof place);
        if (place.item_no > 0) {
            ++bag.places;
            bag.count += place.item_no == item_no ? place.GetNum() : 0;
        }
    }
    return bag;
}

std::optional<LiveBag> LiveBagOf(PlayerNo player) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || !SessionRow(player).user.has) {
        return std::nullopt;
    }
    const BagPlace now = PlaceOfBag(*user, player);
    return LiveBag{now.board, now.gilda};
}

} // namespace coop

using namespace coop;

// One commit of a save and its bags. The game builds a save's image at one moment and may write it later (a floor's entry
// is written at the floor's first controllable frame), to a name it may have to try again (the free-slot loop), and its
// write may fail. So the bags are taken when the image is (CoopSeamSaveImage), kept by their document, and go in
// with the game's own file or not at all (CoopSeamSaveStage, CoopSeamSaveWritten), through the game's own writer
// (FilesWrite: a new file beside, renamed into place): a bags file is never cut in place, and a failed or refused write
// of any of the save's files leaves the older save there as it was.
namespace {

// The bags taken with one image the game built: the file's bytes, whole but for the save's counter (the game may set it
// at the write).
struct TakenBags {
    const SaveDocument        *of = nullptr; // the document whose image they were taken with (an id only: never read through)
    unsigned long long         taken = 0;    // the order they were taken in
    bool                       any = false;  // a player was joined or a bag kept (else the save is the plain game's: no bags file)
    std::uint32_t              count = 0;
    ProfileName                profile{};    // whose bag the image itself holds
    std::vector<unsigned char> bytes;
    saved::ModsKept                mods;         // what other mods keep, for their own file
};
constexpr std::size_t kCounterAt = sizeof kMagic; // the counter's place in the bytes

// CONST. (The game's own bound for a save's text, save_json.hpp kSaveJsonMaxBytes, is not over it.)
constexpr std::uintmax_t kGameFileMost = 1u << 26;

// The write of a save the game is in the middle of: ours beside it, and the game's own file as it was, to put back.
struct SaveUnderWay {
    explicit SaveUnderWay(const std::filesystem::path &path) : save(path), files(path) {}
    std::filesystem::path      save;
    kept::Together             files;
    kept::Patience             patience = kept::Patience::OfSave(); // (one for the save's files: the bags first, as at the load)
    std::vector<unsigned char> game;
    bool                       there = false, staged = false;
};

// LOCAL, lifetime: process. This copy's saves under way (its own files; read only to write them, never by play): the bags
// of the documents the game holds: two at most (a floor's entry and the save it is building); the count they were taken
// by; and the write the game announced (CoopSeamSaveWrite) and has not made yet: its document and name.
struct SavesUnderWay {
    TakenBags             taken[2];
    unsigned long long    taken_count = 0;
    const SaveDocument   *announced = nullptr;
    std::filesystem::path announced_path;
    std::optional<SaveUnderWay> now;  // from CoopSeamSaveStage to CoopSeamSaveWritten
    bool                  undone = false; // (to CoopSeamSaveUndone, the next line)
} g_saves;

// The file's bytes for the bags as they are now: the header (the counter left zero), whose bag the game's record holds, and
// every other profile's bag the world keeps: every seat's with a bag, in or away, and every bag kept for a profile no seat
// holds (DC1 ProfileBagsWrite, coop_inventory_profilebags.ipp:850-879: the owners and every kept bag); with `parcels` (a save's; an anchor carries
// them as its own part, link RowsBytes) every item on its way between two players, which is in no bag. any: a bag to keep
// (nobody joined and nothing kept: the plain game's save, no file).
void TakeBags(TakenBags &taken, bool parcels) {
    CUserDataManager *const       user = GetUserDataMan();
    const std::optional<PlayerNo> in_game = BagInGame();
    const bool                    by_seat = SwitchOn(TestSwitch::kBagsSeat); // (the twin bags-seat: the seats in now alone)
    std::vector<const SavedBag *> kept;
    std::vector<SavedBag>         seats;
    std::vector<saved::OfProfile> &mods = taken.mods.each; // each profile's values, that one's too whose bag the image holds
    taken.profile = RecordOwner();
    for (PlayerNo player : AllPlayers()) {
        const PlayerUserData &row = SessionRow(player).user;
        if (row.has && player != in_game && row.profile != taken.profile && (!by_seat || roster::In(player))) {
            seats.push_back(user != nullptr ? BagNow(*user, player, row.profile) : RowBag(player));
        }
    }
    for (const SavedBag &bag : g_store.kept) {
        if (!by_seat) {
            kept.push_back(&bag);
        }
    }
    taken.count = static_cast<std::uint32_t>(seats.size() + kept.size());
    mods.clear();
    taken.mods.record = taken.profile;
    taken.mods.world = saved::Both(saved::World(), g_store.left_world);
    mods.push_back({taken.profile, saved::Both(saved::Record(), LeftOf(taken.profile))});
    for (const SavedBag &bag : seats) {
        mods.push_back({bag.profile, saved::Both(bag.mods, LeftOf(bag.profile))});
    }
    for (const SavedBag *bag : kept) {
        mods.push_back({bag->profile, saved::Both(bag->mods, LeftOf(bag->profile))});
    }
    for (const saved::OfProfile &of : g_store.left) { // (of a profile with no bag anywhere)
        if (std::ranges::find(mods, of.profile, &saved::OfProfile::profile) == mods.end()) {
            mods.push_back(of);
        }
    }
    // (an aquarium the image does not hold with a fish in it, or the shared one beside the image's own, is kept too: decision 161)
    taken.any = in_game.has_value() || taken.count > 0 || (!by_seat && Named(taken.profile)) || g_aqua.own || AnyFish(g_aqua.beside);
    taken.bytes.assign(std::begin(kMagic), std::end(kMagic));
    Put(taken.bytes, std::uint64_t{0});
    Put(taken.bytes, taken.profile);
    Put(taken.bytes, taken.count);
    Put(taken.bytes, static_cast<std::uint32_t>(PlayerUserData::kPlaces));
    Put(taken.bytes, static_cast<std::uint32_t>(PlayerUserData::kPlaceBytes));
    Put(taken.bytes, static_cast<std::uint32_t>(PlayerUserData::kAquariumBytes));
    Put(taken.bytes, static_cast<std::uint8_t>(g_aqua.own ? 1 : 0));
    // (while the record's is the shared one, the one beside it is the own one of whose bag the image holds: inside a pass, the passing player's)
    const AquariumBytes aside = user != nullptr && in_game && !g_aqua.own ? BytesOfAquarium(*PlaceOfBag(*user, *in_game).aquarium) : BytesOfAquarium(g_aqua.beside);
    taken.bytes.insert(taken.bytes.end(), aside.begin(), aside.end());
    Put(taken.bytes, RecordHero(taken.profile));
    const auto put = [&](const SavedBag &bag) {
        Put(taken.bytes, bag.profile);
        Put(taken.bytes, bag.gilda);
        taken.bytes.insert(taken.bytes.end(), bag.board.begin(), bag.board.end());
        const AquariumBytes &own = SwitchOn(TestSwitch::kAquariumOwnUnsaved) ? BytesOfAquarium(kNoAquarium) : bag.aquarium; // (the twin)
        taken.bytes.insert(taken.bytes.end(), own.begin(), own.end());
        Put(taken.bytes, bag.hero);
    };
    for (const SavedBag &bag : seats) {
        put(bag);
    }
    for (const SavedBag *bag : kept) {
        put(*bag);
    }
    const std::vector<std::int16_t> held = loan::KeysForSave();
    Put(taken.bytes, static_cast<std::uint32_t>(held.size()));
    for (const std::int16_t item_no : held) {
        Put(taken.bytes, item_no);
    }
    const std::vector<unsigned char> paid = keys::PaidForSave();
    Put(taken.bytes, static_cast<std::uint32_t>(paid.size()));
    taken.bytes.insert(taken.bytes.end(), paid.begin(), paid.end());
    std::vector<SavedParcel> on_their_way = g_store.parcels;
    if (parcels && !SwitchOn(TestSwitch::kItemsWayUnsaved)) {
        for (const between::OnItsWay &one : between::OnTheirWay()) {
            SavedParcel parcel{SessionRow(one.to).user.profile, one.away != 0 ? ProfileOf(one.away) : SessionRow(one.from).user.profile, {}};
            std::memcpy(parcel.item.data(), one.item, parcel.item.size());
            on_their_way.push_back(parcel);
        }
    }
    if (!on_their_way.empty()) {
        taken.any = true;
        Put(taken.bytes, static_cast<std::uint32_t>(on_their_way.size()));
        for (const SavedParcel &parcel : on_their_way) {
            Put(taken.bytes, parcel.to);
            Put(taken.bytes, parcel.from);
            Put(taken.bytes, parcel.item);
        }
        if (parcels) {
            Say("players: bags: %zu items on their way go into the save", on_their_way.size());
        }
    }
}

// The save's items that were on their way, as its load finds them (the record and the store are the save's, no seat has its bag yet): each into
// its receiver's bag; no room there, its giver's; else the places past either bag's own, and last whoever's bag the record holds.
// foreign: the bags file is another save's, so the record's bag is from later than its items on their way (CoopSeamSaveLoaded; the key items' list
// has the same guard): one to that bag's profile had landed there by then, as far as the file can tell, and is not laid in again.
void LandSaved(const std::vector<SavedParcel> &parcels, bool foreign) {
    CUserDataManager *user = GetUserDataMan();
    const auto        put = [&](const ProfileName &profile, CGameDataUsed &item, bool overflow) {
        return profile == g_store.record ? between::PutInGame(item, overflow) : PutKept(*user, profile, item, overflow);
    };
    for (const SavedParcel &parcel : parcels) {
        CGameDataUsed item;
        std::memcpy(static_cast<void *>(&item), parcel.item.data(), parcel.item.size());
        if (item.item_no <= 0 || item.item_no >= ITEM_NO_MAX || GetItemDataType(item.item_no) == ITEM_DATA_NONE) {
            continue; // (no item of this game's: a file from elsewhere)
        }
        const int item_no = item.item_no;
        if (foreign && parcel.to == g_store.record && !SwitchOn(TestSwitch::kItemsWayForeign)) {
            Say("players: bags: item %d was on its way to %s in another save's file: that bag is from later, not laid in", item_no, TextOf(parcel.to).c_str());
            continue;
        }
        const bool to = put(parcel.to, item, false);
        const bool in = to || put(parcel.from, item, true) || put(parcel.to, item, true); // (no third's bag: it is one of these two's)
        if (!in) {
            g_store.parcels.push_back(parcel);
        }
        Say("players: bags: item %d was on its way from %s to %s as the save was made: %s", item_no, TextOf(parcel.from).c_str(), TextOf(parcel.to).c_str(),
            to ? "it is there" : in ? "no room there, it went back" : "neither bag has room, it waits");
    }
}

void StampCounter(TakenBags &taken, unsigned long long counter) {
    const std::uint64_t stamp = counter;
    std::memcpy(taken.bytes.data() + kCounterAt, &stamp, sizeof stamp);
}

// The bags taken with the document. make: a new image's place, its own document's, else the older one's, emptied.
TakenBags *TakenWith(const SaveDocument *document, bool make) {
    TakenBags *found = nullptr;
    for (TakenBags &taken : g_saves.taken) {
        found = taken.of == document ? &taken : found;
    }
    if (make) {
        found = found != nullptr ? found : g_saves.taken[0].taken <= g_saves.taken[1].taken ? &g_saves.taken[0] : &g_saves.taken[1];
        *found = {};
        found->of = document;
        found->taken = ++g_saves.taken_count;
    }
    return found;
}

// Whether the game announced this write; the announcement is used up.
bool TakeAnnounced(const CoopPathChar *path, const SaveDocument *document) {
    const bool announced = path != nullptr && g_saves.announced != nullptr && g_saves.announced == document &&
                           g_saves.announced_path == std::filesystem::path(path);
    if (announced) {
        g_saves.announced = nullptr;
        g_saves.announced_path.clear();
    }
    return announced;
}

// (the twin bags-early: the writer as it was: at the game's call, before its save, the bags as they are then, into the
// file in place)
void WriteEarly(const CoopPathChar *path, unsigned long long counter) {
    TakenBags now;
    TakeBags(now, true);
    if (!now.any) {
        return;
    }
    StampCounter(now, counter);
    std::ofstream out(BagsPath(path), std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(now.bytes.data()), static_cast<std::streamsize>(now.bytes.size()));
    out.flush();
    Say("players: bags %s early: %u beside the save's own (profile %s), counter %llu", out ? "saved" : "NOT saved", now.count,
        TextOf(now.profile).c_str(), counter);
}

} // namespace

// The game built a save's image: every profile's bag is taken at the same moment, for that document.
void CoopSeamSaveImage(const SaveDocument *document) {
    if (document == nullptr) {
        return;
    }
    TakeBags(*TakenWith(document, true), true);
    beside::Image(document);
    FloorEntryTaken(document);
}

// The game is about to write a document it built to path.
void CoopSeamSaveWrite(const CoopPathChar *path, const SaveDocument *document) {
    g_saves.announced = nullptr;
    g_saves.announced_path = std::filesystem::path();
    if (path == nullptr || document == nullptr || SwitchOn(TestSwitch::kBagsUnsaved)) { // (the twin bags-unsaved: no bag is saved)
        return;
    }
    if (SwitchOn(TestSwitch::kBagsEarly)) {
        WriteEarly(path, document->image.unique_counter);
        return;
    }
    g_saves.announced = document;
    g_saves.announced_path = path;
}

namespace {
// Every file of ours for the save, staged (kept_file.hpp Together). False: one cannot be, and the save is not made.
bool StageOurs(SaveUnderWay &now, const std::filesystem::path &save, const SaveDocument *document) {
    const auto       counter = static_cast<unsigned long long>(document->image.unique_counter);
    TakenBags *const taken = TakenWith(document, false);
    now.staged = true;
    if (taken == nullptr) {
        Say("players: bags NOT saved: none were taken with this save's image (counter %llu)", counter);
        return beside::Stage(now.files, save, document, counter, now.patience);
    }
    const std::filesystem::path   bags = BagsPath(save.c_str());
    std::vector<unsigned char>    bytes;
    kept::Together::Said          said{"players: no bags file beside the save any more: no bag is kept with it (counter " + std::to_string(counter) + ")", ""};
    // (nobody was joined and no bag was kept when the image was built, the plain game's save: DC1 ProfileBagsWrite, coop_inventory_profilebags.ipp:850-857:
    // no bag to keep, so the slot holds no bags file: one there is no bag of this save's, and a load reads whatever bags file is beside its save)
    if (taken->any) {
        StampCounter(*taken, counter);
        bytes = taken->bytes;
        said = {"players: bags ", ": " + std::to_string(taken->count) + " beside the save's own (profile " + TextOf(taken->profile) + "), counter " + std::to_string(counter)};
    }
    return now.files.Stage(bags, kFileMost, IsBagsFile, bytes, std::move(said), now.patience) && beside::Stage(now.files, save, document, counter, now.patience) &&
           saved::StageBeside(now.files, save, taken->mods, {counter, document->image.save_data.play_time}, now.patience);
}

// The save under way, if this write is the one the game announced.
SaveUnderWay *UnderWay(const CoopPathChar *path) {
    return g_saves.now && path != nullptr && g_saves.now->save == std::filesystem::path(path) ? &*g_saves.now : nullptr;
}
} // namespace

// A save and every file of ours beside it are one: all in, or the older save as it was, and the game says that saving failed (s8-save-whole; DC1
// slot_stage.cpp SwapIn, DCO-4195 and DCO-4196). The game's own writer stages its file itself (platform files.cpp FilesWrite), so ours are staged before it,
// and moved in after it: the game's first, the largest, then the bags', the towns' and the mods'. In a slot with no save the game's goes last:
// nothing is offered before it is whole. A crash between two moves leaves the later files as the save before had them, and the load says so by their
// counters. 1: ours cannot be staged; nothing was touched, and the game's file is not written.
int CoopSeamSaveStage(const CoopPathChar *path, const SaveDocument *document, int replace) {
    g_saves.now.reset();
    if (!TakeAnnounced(path, document)) {
        return 0; // a write nobody announced (a legacy save's conversion) has no bags of this session
    }
    SaveUnderWay &now = g_saves.now.emplace(std::filesystem::path(path));
    if (SwitchOn(TestSwitch::kSaveSlotDirect)) { // (the twin: each straight into the slot once the game's is there, as before)
        return 0;
    }
    const kept::Found found = kept::Look(now.save, kGameFileMost, now.game, now.patience);
    now.there = found != kept::Found::kNone;
    if (now.there && replace == 0) {
        return 0; // (the name is taken: the game's writer says so, and tries the next)
    }
    if (found == kept::Found::kUnread) {
        Say("players: the save there cannot be read now, so it could not be put back: not saved");
    }
    if (found != kept::Found::kUnread && now.files.Lock(now.patience) && StageOurs(now, now.save, document) && (now.there || now.files.Swap(now.patience))) {
        return 0;
    }
    kept::Patience back = kept::Patience::OfPutBack();
    now.files.PutBack(back);
    g_saves.now.reset();
    Say("players: the save is not made (counter %llu): what was there is as it was", static_cast<unsigned long long>(document->image.unique_counter));
    return 1;
}

// The game's write of it returned.
void CoopSeamSaveWritten(const CoopPathChar *path, const SaveDocument *document, int written) {
    SaveUnderWay *const now = UnderWay(path);
    if (now == nullptr) {
        return;
    }
    const auto     counter = static_cast<unsigned long long>(document->image.unique_counter);
    kept::Patience back = kept::Patience::OfPutBack();
    if (written == 0) {
        now->files.PutBack(back);
        Say("players: bags not saved: the save was not written (counter %llu); the bags file there is as it was", counter);
    } else if ((now->staged || StageOurs(*now, now->save, document)) && (!now->there || now->files.Swap(now->patience))) { // (not staged: the twin; or a name that was free again)
        now->files.Keep();
    } else {
        now->files.PutBack(back);
        const bool whole = kept::PutBackBytes(now->save, now->there, now->game, back);
        Say("players: the save is not made (counter %llu): %s", counter, whole ? "what was there is put back" : "what was there could NOT be put back");
        g_saves.undone = true;
    }
    g_saves.now.reset();
}

// 1: the write that has just returned was undone, so it failed.
int CoopSeamSaveUndone() {
    return std::exchange(g_saves.undone, false) ? 1 : 0;
}

// The game loaded a save into its record: the store is the save's (whose bag the record holds, every other profile's bag),
// and every seat with a bag takes the bag saved under its profile, or an empty one; the bag the record holds goes to the
// seat whose profile it is (DC1 ProfileBagsAfterLoad, coop_inventory_profilebags.ipp:881-890).
// The bags file beside the save is read whole whatever save it was stamped with (DC1 ProfileBagsRead,
// coop_inventory_profilebags.ipp:1028-1061: the slot's bags file as it is; only one that does not parse is not read): one
// of an earlier save (a crash between the save's rename and its bags file's, a bags write that failed, or the plain port
// saving over ours) holds every profile's bag as that save kept it, which a refusal lost whole. Said with both counters. One that does not
// parse is put aside before the next save goes there (kept_file.hpp; DC1 writes over it).
void CoopSeamSaveLoaded(const CoopPathChar *path, unsigned long long counter) {
    loan::SaveLoaded(); // (its records are the story's: loan.hpp)
    if (!SwitchOn(TestSwitch::kItemsWayUnsaved)) {
        between::Forget(); // (what was on its way was the world's before: this save has its own)
    }
    if (path == nullptr) {
        return;
    }
    swap::ModDoorShut(); // (what mods keep with it goes into their variables now: none registers from here)
    const std::filesystem::path save(path);
    ProfileName           image_profile{};
    std::vector<SavedBag> bags;
    SavedKeys             saved_keys;
    SavedAquarium         saved_aquarium;
    std::vector<SavedParcel> parcels;
    std::vector<unsigned char> saved_paid;
    std::uint64_t         saved_counter = 0;
    kept::Patience        patience = kept::Patience::OfLoad(); // (one for the save's files)
    const bool            whole = ReadBags(BagsPath(path), saved_counter, image_profile, bags, saved_keys, saved_aquarium, saved_paid, parcels, patience);
    const bool            foreign = whole && saved_counter != counter;
    const bool            read = whole && !(foreign && SwitchOn(TestSwitch::kBagsStaleRefused)); // (the twin: another save's refused whole, as before)
    g_store = {};
    g_aqua.own = read && saved_aquarium.image_own; // (the image's aquarium is in the record now: whose the file says)
    PutAquarium(g_aqua.beside, read ? saved_aquarium.beside : BytesOfAquarium(kNoAquarium));
    beside::Loaded(save, counter, patience); // (after: what waited beside the save goes into the shared aquarium, wherever it is)
    if (foreign) {
        kept::Another(BagsPath(path)); // (kept beside before the next save goes there; its head has no play time to refuse it by)
    }
    kept::Patience      mods_patience = kept::Patience::OfLoad(); // (its own: a bags file in use must not leave this one a single try)
    saved::ModsKept     mods = saved::ReadBeside(save, {counter, GetSaveData()->play_time}, mods_patience);
    // Whose the save's own bag is: the bags file says; with none read, the mods' file, where it is of this very save. Else nobody knows, and each
    // profile's values wait for it by name.
    const ProfileName   record = read ? image_profile : mods.this_save ? mods.record : ProfileName{};
    g_store.left_world = saved::PutWorld(mods.world);
    const saved::Values record_mods = DealMods(std::move(mods.each), record, bags);
    saved::PutRecord(record_mods);
    PutLeft(record, record_mods);
    g_store.record = record;
    if (read) {
        g_store.hero = saved_aquarium.hero;
        for (const SavedBag &bag : bags) {
            Keep(bag);
        }
        LandSaved(parcels, foreign);
    }
    const std::string file = !whole  ? std::string("no whole bags file")
                             : !foreign ? std::string("this save's file")
                                      : "another save's file, counter " + std::to_string(saved_counter) + (read ? ", read as the slot's" : ", refused");
    Say("players: bags loaded: %zu saved bags, the game's %s (%s), counter %llu", g_store.kept.size(),
        Named(g_store.record) ? TextOf(g_store.record).c_str() : "nobody's known", file.c_str(), counter);
    // The world's key items: this save's own list, or, where the plain port saved since, its board's. A file from before the list
    // has each bag's own: all of them go in once (DC1 RingAdoptAll).
    std::vector<const unsigned char *> own;
    for (const SavedBag &bag : g_store.kept) {
        if (!saved_keys) {
            own.push_back(bag.board.data());
        }
    }
    keys::Loaded(saved_keys && !foreign ? &*saved_keys : nullptr, own, saved_paid);
    before::Forget();
    swap::Rests(std::nullopt); // (the save says whose its bag is by the profile's name: the give lays it from there)
    Give(g_store.record, true, "the save's load");
    PickAquarium(); // (the setting in force picks: the image's may be the one beside it)
}

// The game's world starts anew (InitSaveData: a new game, the title, an extra): no profile's bag is known, and every seat's bag
// is empty (DC1 CoopInventoryNewGame: the new world's bags are the players' from here).
void CoopSeamSaveDataNew() {
    beside::New();
    between::Forget();
    g_store = {};
    static_cast<void>(saved::PutWorld({}));
    saved::PutRecord({});
    g_aqua.own = false; // (the new world's aquarium is the record's, the shared one; every own one is empty)
    PutAquarium(g_aqua.beside, BytesOfAquarium(kNoAquarium));
    keys::New();
    before::Forget();
    for (PlayerNo player : AllPlayers()) {
        PlayerUserData &row = SessionRow(player).user;
        if (row.has) {
            Empty(row);
            MenuForget(player);
            saved::PutSeat(player, {});
        }
    }
    swap::Rests(std::nullopt);
    LaidFor(swap::Resting()); // (every bag is empty: the new world's is one player's from here, whoever joins)
    PickAquarium();
}

namespace coop {

// The anchor's bags (players.hpp): each seat's bag state, the number of the player whose bag the game's record holds (0: no seat's), the world's key items as every copy has them (their bytes' count first),
// then the bags as a save's file holds them (no counter).
std::vector<unsigned char> BagsCarried() {
    std::vector<unsigned char> bytes;
    for (PlayerNo player : AllPlayers()) {
        const PlayerUserData &row = SessionRow(player).user;
        bytes.push_back(row.has ? 1 : 0);
        bytes.insert(bytes.end(), row.profile.begin(), row.profile.end());
    }
    const std::optional<PlayerNo> in_game = BagInGame();
    bytes.push_back(in_game && SessionRow(*in_game).user.has ? static_cast<unsigned char>(in_game->number()) : 0);
    const std::vector<unsigned char> held = keys::Bytes();
    Put(bytes, static_cast<std::uint32_t>(held.size()));
    bytes.insert(bytes.end(), held.begin(), held.end());
    TakenBags now;
    TakeBags(now, false);
    Put(bytes, static_cast<std::uint32_t>(now.bytes.size()));
    bytes.insert(bytes.end(), now.bytes.begin(), now.bytes.end());
    now.mods.world = g_store.left_world; // (the registered ones go with the session's: swap ModValuesCarried)
    saved::Write(bytes, now.mods);
    return bytes;
}

namespace {

constexpr std::size_t kSeatBytes = 1 + PlayerUserData::kProfileBytes;
constexpr std::size_t kWhoseAt = static_cast<std::size_t>(kMaxPlayers) * kSeatBytes; // (BagsCarried: whose bag the record holds)

// Whose bag the record holds, as the giver said (whose): the seat of that number, which has a bag of the record's profile; nobody's, where no
// seat has that profile's. false: it names neither, and nothing is taken (guessed, the bag was the lowest player's: s10-join-bag-seats).
bool WhoseSaid(const unsigned char *data, const ProfileName &record, std::optional<PlayerNo> &whose) {
    const auto has = [&](PlayerNo player) {
        const unsigned char *seat = data + static_cast<std::size_t>(player.row()) * kSeatBytes;
        return *seat != 0 && std::equal(record.begin(), record.end(), seat + 1);
    };
    whose = PlayerNo::FromNumber(data[kWhoseAt]);
    if (data[kWhoseAt] != 0) {
        return whose && has(*whose);
    }
    const auto players = AllPlayers();
    return std::none_of(players.begin(), players.end(), has);
}

bool ItemsInReach(const std::vector<SavedBag> &bags, const std::vector<SavedParcel> &parcels) {
    for (const SavedBag &bag : bags) {
        for (std::size_t at = 0; at < bag.board.size(); at += PlayerUserData::kPlaceBytes) {
            if (!ItemInReach(&bag.board[at])) {
                return false;
            }
        }
    }
    return std::ranges::all_of(parcels, [](const SavedParcel &parcel) { return ItemInReach(parcel.item.data()); });
}

bool ParseCarried(const unsigned char *data, std::size_t size, ProfileName &record, std::vector<SavedBag> &bags, bool take_keys, SavedAquarium &aquarium,
                  std::vector<SavedParcel> &parcels, saved::ModsKept &mods, std::optional<PlayerNo> &whose) {
    constexpr std::size_t kSeats = kWhoseAt + 1;
    std::uint32_t         held = 0;
    if (data == nullptr || size < kSeats + sizeof held) {
        return false;
    }
    for (std::size_t at = 0; at < kWhoseAt; at += kSeatBytes) {
        if (data[at] > 1) {
            return false;
        }
    }
    std::memcpy(&held, data + kSeats, sizeof held);
    const std::span<const unsigned char> rest(data + kSeats + sizeof held, size - kSeats - sizeof held);
    if (held > rest.size()) {
        return false;
    }
    std::uint64_t counter = 0;
    SavedKeys     saved;
    std::vector<unsigned char> paid; // (the notes come with the list: keys::Take)
    std::uint32_t bags_size = 0;
    const auto    after = rest.subspan(held);
    if (after.size() < sizeof bags_size) {
        return false;
    }
    std::memcpy(&bags_size, after.data(), sizeof bags_size);
    const auto left = after.subspan(sizeof bags_size);
    if (bags_size > left.size()) {
        return false;
    }
    std::optional<saved::ModsKept> held_mods = saved::ModsKept{};
    if (left.size() > bags_size) {
        held_mods = saved::Read(left.subspan(bags_size));
    }
    if (!held_mods) {
        return false;
    }
    mods = std::move(*held_mods);
    return ParseBags(std::vector<unsigned char>(left.begin(), left.begin() + bags_size), counter, record, bags, saved, aquarium, paid, parcels) && counter == 0 && // (an anchor's: no save's)
           ItemsInReach(bags, parcels) &&
           WhoseSaid(data, record, whose) &&
           keys::Take(rest.first(held), take_keys);
}

} // namespace

bool ItemInReach(const unsigned char *bytes) {
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), bytes, sizeof item);
    return item.item_no < ITEM_NO_MAX;
}

bool CarriedBagsFit(const unsigned char *data, std::size_t size) {
    ProfileName           record{};
    std::vector<SavedBag> bags;
    SavedAquarium         aquarium;
    std::vector<SavedParcel> parcels;
    saved::ModsKept           mods;
    std::optional<PlayerNo>   whose;
    return ParseCarried(data, size, record, bags, false, aquarium, parcels, mods, whose);
}

void TakeCarriedBags(const unsigned char *data, std::size_t size) {
    ProfileName           record{};
    std::vector<SavedBag> bags;
    SavedAquarium         aquarium;
    std::vector<SavedParcel> parcels;
    saved::ModsKept           mods;
    std::optional<PlayerNo>   whose;
    if (!ParseCarried(data, size, record, bags, true, aquarium, parcels, mods, whose)) {
        return;
    }
    g_aqua.own = aquarium.image_own; // (the giver's, as its record and the anchor's document were)
    PutAquarium(g_aqua.beside, aquarium.beside);
    swap::Rests(whose); // (read whole above; until a body holds the globals)
    if (!whose) { // (no way there is known; said loudly, as whose bag the record holds is a guess then: Resting's lowest player in)
        LogLine("players: BAGS: FAULT: the giver says that the game's record holds nobody's bag: it goes to the lowest player in, who may not be its owner\n");
    }
    const std::optional<PlayerNo> in_game = BagInGame();
    g_store = {};
    g_store.left_world = std::move(mods.world);
    const saved::Values record_mods = DealMods(std::move(mods.each), record, bags);
    saved::PutRecord(record_mods);
    PutLeft(record, record_mods);
    for (PlayerNo player : AllPlayers()) {
        const unsigned char *seat = data + static_cast<std::size_t>(player.row()) * kSeatBytes;
        PlayerUserData      &row = SessionRow(player).user;
        row.has = *seat != 0; // (the seat's first byte: whether it has a bag)
        std::copy(seat + 1, seat + kSeatBytes, row.profile.begin());
        Empty(row);
        saved::PutSeat(player, row.has && row.profile == record ? record_mods : saved::Values{});
        if (!row.has || player == in_game || row.profile == record) {
            continue; // (the bag the game's record holds is the anchor's document's)
        }
        const auto found = std::find_if(bags.begin(), bags.end(), [&](const SavedBag &bag) { return bag.profile == row.profile; });
        if (found != bags.end()) {
            PutRow(player, *found);
            bags.erase(found);
        }
    }
    g_store.record = record;
    g_store.hero = aquarium.hero;
    g_store.parcels = parcels;
    for (const SavedBag &bag : bags) {
        Keep(bag);
    }
    Say("players: bags taken from the anchor: %zu kept, the game's %s; the record's aquarium %s", g_store.kept.size(),
        Named(record) ? TextOf(record).c_str() : "nobody's known", g_aqua.own ? "its own" : "the shared one");
    PickAquarium();
}

} // namespace coop

// What a hero wears is its player's own: with another player's bag in, neither counted nor spent (a hero nobody holds: as the game). A
// player who dropped keeps its hero for its return, and what it wears (twin worn-dropped-free: only a player who is in, as before).
int CoopSeamAnothersHero(int person) {
    // (a bag visited by WithBagInGame, else whose bag the game's record holds now: in a pass or an own menu, that player's)
    const std::optional<PlayerNo> owner = g_visit.player ? g_visit.player : BagInGame();
    const std::optional<HeroId>   hero = HeroId::FromChrNo(person);
    if (!owner || !hero || SwitchOn(TestSwitch::kWornEveryones)) {
        return 0;
    }
    const Character               worn_by = Character::Hero(*hero);
    const std::optional<PlayerNo> wearer = SwitchOn(TestSwitch::kWornDroppedFree) ? roster::PlayerOf(worn_by) : roster::HolderOf(worn_by);
    return wearer && wearer != owner ? 1 : 0;
}
