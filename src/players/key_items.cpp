// key_items.cpp: the world's key items, one list laid onto every player's board (key_items.hpp). Jep, 2026-12-16.
#include "coop/players/key_items.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <optional>
#include <type_traits>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/before_fight.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop::keys {
namespace {

constexpr int kItems = ITEM_NO_MAX;
constexpr int kGoneKept = 128; // the last ids spent: far more than are on their way between two groups
constexpr int kHeroes = static_cast<int>(std::extent_v<decltype(CUserDataManager::chara_data)>);
// Where a key item can be: a player's board, hand and items on their way (its row); a hero's active places (the Camera is used from one,
// whoever plays that hero); and the game's record while nobody is in.
constexpr int kHeroSeat = kMaxPlayers;
constexpr int kRecordSeat = kHeroSeat + kHeroes;
constexpr int kSeats = kRecordSeat + 1;

using ProfileName = decltype(PlayerUserData::profile);
constexpr std::uint32_t kOwed = 1u << 16; // (in a slot's first cell)
constexpr std::uint32_t kAmountMost = 999;
constexpr std::uint32_t kPaidKept = 32; // profiles with such a note at one time: far more than play a world
struct Paid {
    ProfileName profile{};
    PaidCells   cell{};
};

using Counts = std::array<std::int16_t, static_cast<std::size_t>(kItems)>;

// SHARED, lifetime: process (the world's, as the bags: set at each load of a save, begun anew with a new game; carried by the anchor
// with the bags, BagsCarried, and summed: the part "key items"; sum: carried).
struct KeyList {
    bool          known = false;  // false: the next settling takes what the boards hold (a new game)
    bool          shared = false; // laid for players since it began: each board has its own of an item a hero wears
    std::uint32_t ids[kItems] = {}; // an item there is one of: its id while the world has it, else 0
    Counts        many{};           // an item spent in numbers (InNumbers): how many the world has
    std::uint32_t made = 0;   // ids made so far
    std::uint32_t looked = 0; // the seats laid at the last settling, as bits: the next one counts what they gained and lost
    Counts        laid[kSeats] = {};
    std::uint32_t gone_count = 0;
    std::uint32_t gone[kGoneKept] = {};
    std::uint32_t paid_count = 0;
    Paid          paid[kPaidKept]; // what was paid for each thing there is one of, by profile (key_items.hpp Made): the first paid_count
};
KeyList g_keys;

bool Off() {
    return SwitchOn(TestSwitch::kKeyItemsOwn);
}

// How many of it a world can have. The Medal Holder's numbers in the game's data (20, 2000) are its medals' (gamedata.hpp: its count is
// the number of medals), and there is one of it: a save from before this list has one in every bag.
int MostOf(int item_no) {
    if (item_no == ITEM_ID_MEDAL_HOLDER) {
        return 1;
    }
    const CDataCommon *common = GetCommonItemData(item_no);
    return common != nullptr ? std::max(1, static_cast<int>(common->max_num)) : 0;
}

// The items a world has many of (the Treasure Chest Keys, the Crunchy Bread): a number is all there is to say of them.
bool InNumbers(int item_no) {
    return MostOf(item_no) > 1;
}

bool IsGone(std::uint32_t id) {
    const auto kept = std::min<std::uint32_t>(g_keys.gone_count, kGoneKept);
    return std::find(g_keys.gone, g_keys.gone + kept, id) != g_keys.gone + kept;
}
void MarkGone(std::uint32_t id) {
    g_keys.gone[g_keys.gone_count++ % kGoneKept] = id;
    if (g_keys.gone_count >= 2u * kGoneKept) { // (so the count stays a place and "full")
        g_keys.gone_count -= kGoneKept;
    }
}

// The players of this copy's group, as bits: those in, but those in another place.
std::uint32_t Here() {
    std::uint32_t here = 0;
    for (PlayerNo player : AllPlayers()) {
        here |= roster::In(player) && !SessionRow(player).away.away ? 1u << player.row() : 0u;
    }
    return here;
}

// An id of this group's own: two groups apart by a door never make the same one. Two sides of a lost link may: each still has the other's
// players standing there, so `who` names them alike (a thing both find in it is one; one a player makes has its maker's number: Made).
std::uint32_t NextId(int item_no, std::uint32_t who) {
    for (;;) {
        std::uint32_t h = 2166136261u;
        for (const std::uint32_t word : {who, ++g_keys.made, static_cast<std::uint32_t>(item_no)}) {
            h = (h ^ word) * 16777619u;
            h ^= h >> 15;
        }
        const bool taken = std::find(std::begin(g_keys.ids), std::end(g_keys.ids), h) != std::end(g_keys.ids);
        if (h != 0 && !taken && !IsGone(h)) {
            return h;
        }
    }
}

// Each thing paid for: its slot's cells (the item, its id, the materials).
std::span<Paid> PaidNow() {
    return std::span(g_keys.paid).first(g_keys.paid_count);
}
template <class Fn> void EachPaid(Fn &&fn) {
    for (Paid &one : PaidNow()) {
        for (int at = 0; at < kPaidCells; at += kPaidSlotCells) {
            if (one.cell[static_cast<std::size_t>(at)] != 0) {
                fn(one, std::span(one.cell).subspan(static_cast<std::size_t>(at), kPaidSlotCells));
            }
        }
    }
}
void DropEmptyPaid() {
    const auto over = std::ranges::remove_if(PaidNow(), [](const Paid &one) { return one.cell == PaidCells{}; });
    std::ranges::fill(over, Paid{});
    g_keys.paid_count -= static_cast<std::uint32_t>(over.size());
}
Paid *PaidBy(const ProfileName &profile) {
    for (Paid &one : PaidNow()) {
        if (one.profile == profile) {
            return &one;
        }
    }
    return nullptr;
}
// ... begun where the profile has none; nullptr: no room.
Paid *PaidOrNew(const ProfileName &profile) {
    Paid *one = PaidBy(profile);
    if (one == nullptr && g_keys.paid_count < kPaidKept) {
        one = &g_keys.paid[g_keys.paid_count++];
        *one = Paid{profile, {}};
    }
    return one;
}

// So many more of an item, or below 0 fewer, by this group: never past the game's most of it. Each item has its own place in the
// list, so there is none the list has no room for.
void Change(int item_no, int by) {
    const std::size_t i = static_cast<std::size_t>(item_no);
    if (InNumbers(item_no)) {
        g_keys.many[i] = static_cast<std::int16_t>(std::clamp(g_keys.many[i] + by, 0, MostOf(item_no)));
    } else if (by > 0 && g_keys.ids[i] == 0) {
        g_keys.ids[i] = NextId(item_no, Here());
    } else if (by < 0 && g_keys.ids[i] != 0) {
        EachPaid([&](Paid &, std::span<std::uint32_t> slot) { // (it was of use: nothing of it is owed)
            if (slot[1] == g_keys.ids[i]) {
                std::ranges::fill(slot, 0u);
            }
        });
        DropEmptyPaid();
        MarkGone(g_keys.ids[i]);
        g_keys.ids[i] = 0;
    }
}

void CountPlace(Counts &counts, const void *place) {
    std::int16_t item_no = 0;
    std::memcpy(&item_no, static_cast<const unsigned char *>(place) + offsetof(CGameDataUsed, item_no), sizeof item_no);
    if (item_no <= 0 || !Shared(item_no)) {
        return;
    }
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), place, sizeof item);
    std::int16_t &count = counts[static_cast<std::size_t>(item_no)];
    count = static_cast<std::int16_t>(std::min(count + item.GetNum(), 0x7FFF)); // (an older save's bags are added up)
}
void CountBoard(Counts &counts, const void *board) {
    for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
        CountPlace(counts, static_cast<const unsigned char *>(board) + i * PlayerUserData::kPlaceBytes);
    }
}
// What a player's menu has off the board: its hand and its items on their way.
void CountHeld(Counts &counts, PlayerNo player) {
    const PlayerUserData &row = SessionRow(player).user;
    CountPlace(counts, row.hand.data());
    for (const PlayerUserData::Flight &flight : row.flights) {
        if (flight.active != 0) {
            CountPlace(counts, flight.item.data());
        }
    }
}

// What the seat holds now, or false: it has nothing here.
bool HoldsNow(int seat, Counts &counts) {
    const CUserDataManager *user = GetUserDataMan();
    counts = {};
    if (seat == kRecordSeat) {
        CountBoard(counts, user->used_data);
        return true;
    }
    if (seat >= kHeroSeat) {
        for (const CGameDataUsed &item : user->chara_data[seat - kHeroSeat].active_item) {
            CountPlace(counts, &item);
        }
        return true;
    }
    const PlayerNo               player = *PlayerNo::FromRow(seat);
    const std::optional<LiveBag> bag = LiveBagOf(player);
    if (!bag) {
        return false;
    }
    CountBoard(counts, bag->board);
    CountHeld(counts, player);
    return true;
}

// The seats this copy's group has the say of: its players', the heroes nobody apart plays, and the game's record with nobody in.
std::uint32_t SeatsNow() {
    std::uint32_t seats = Here();
    if (!roster::LowestIn()) {
        seats |= 1u << kRecordSeat;
    }
    for (int hero = 0; hero < kHeroes; ++hero) {
        const std::optional<HeroId>   person = HeroId::FromChrNo(hero);
        const std::optional<PlayerNo> player = person ? roster::PlayerOf(Character::Hero(*person)) : std::nullopt;
        seats |= !player || !SessionRow(*player).away.away ? 1u << (kHeroSeat + hero) : 0u;
    }
    return seats;
}

// What the seats gained and lost since they were laid, all together: an item moved from a board to a hero's active place is neither.
// One gone from a hero's place alone is not spent (no shared item is used up from there): the game put it on a board that had one
// (LeaveMonicaItemCheck: AddNum, never past the game's most), and the next laying sets that right.
bool Gained(Counts &gained) {
    bool   any = false;
    Counts heroes{};
    gained = {};
    // (one who went to another place since, or was put out: its own group counts it)
    const std::uint32_t seats = g_keys.looked & (SeatsNow() | 1u << kRecordSeat);
    for (int seat = 0; seat < kSeats; ++seat) {
        Counts now;
        if ((seats >> seat & 1u) == 0 || !HoldsNow(seat, now) || now == g_keys.laid[seat]) {
            continue;
        }
        Counts &into = seat >= kHeroSeat && seat < kRecordSeat ? heroes : gained;
        for (std::size_t i = 0; i < now.size(); ++i) {
            into[i] = static_cast<std::int16_t>(into[i] + now[i] - g_keys.laid[seat][i]);
        }
    }
    for (std::size_t i = 0; i < gained.size(); ++i) {
        const int all = gained[i] + heroes[i];
        gained[i] = static_cast<std::int16_t>(heroes[i] < 0 ? std::max(all, std::min<int>(gained[i], 0)) : all);
        any = any || gained[i] != 0;
    }
    return any;
}

void Look() {
    Counts gained;
    if (!g_keys.known || !Gained(gained)) {
        return;
    }
    for (int item_no = 1; item_no < kItems; ++item_no) {
        const int by = gained[static_cast<std::size_t>(item_no)];
        if (by != 0) {
            Change(item_no, by);
            coop::LogLine("players: key items: item %d %s by this group: %d in the world\n", item_no, by > 0 ? "found" : "spent", CountOf(item_no));
            if (by < 0 && !InNumbers(item_no) && GetItemDataType(item_no) == ITEM_DATA_KEY_ITEM) {
                before::Spent(item_no);
            }
        }
    }
}

// A world begun: named alike wherever it is loaded. (The twin key-items-edges: 256 in all, as before.)
void Begin(const Counts &counts) {
    g_keys = KeyList{};
    g_keys.known = true;
    int left = SwitchOn(TestSwitch::kKeyItemsEdges) ? 256 : 0x7FFFFFFF;
    for (int item_no = 1; item_no < kItems; ++item_no) {
        const int count = std::min<int>({counts[static_cast<std::size_t>(item_no)], MostOf(item_no), left});
        left -= count;
        Change(item_no, count);
    }
}
// ... with a world of a board alone: what the game's record holds.
Counts RecordHolds() {
    Counts all{}, one{};
    for (int seat = kHeroSeat; seat < kSeats; ++seat) {
        HoldsNow(seat, one);
        std::transform(all.begin(), all.end(), one.begin(), all.begin(), [](std::int16_t a, std::int16_t b) { return static_cast<std::int16_t>(a + b); });
    }
    return all;
}

// Overflow places the key items leave for what a script gives a player whose board is full: the game's GetOverItem drops an item
// without a word when none of the twelve is free, and it makes nobody clear a shared one away (recipe 1660).
constexpr int kForGifts = 4;

// An item that only opens a page or a menu: it has no other use, so on a full bag it gives way before a story item.
bool OpensAPage(int item_no) {
    switch (item_no) {
        case ITEM_ID_CAMERA:
        case ITEM_ID_PHOTO_ALBUM:
        case ITEM_ID_HELP_RECEIVER:
        case ITEM_ID_COOKING_STOVE:
        case ITEM_ID_MEDAL_HOLDER: return true;
        default: break;
    }
    const int kind = GetItemDataType(item_no);
    return kind == ITEM_DATA_BADGE_BOX || kind == ITEM_DATA_AQUARIUM;
}
// The order a board is laid in; a later one gives way to an earlier one: a floor's own keys (of use here alone), the story's items,
// what opens a page.
enum Rank { kFloorKey, kStoryItem, kPage, kRanks };
int RankOf(int item_no) {
    return GetItemDataType(item_no) == ITEM_DATA_DUNGEON_KEY ? kFloorKey : OpensAPage(item_no) ? kPage : kStoryItem;
}

// Whether a place of the player's board is in use, so that nothing is laid into it and nothing taken from it but what is spent:
//   - its own menu is open, or acts of it wait for this step: it lists every place, has its hand's and its set-aside's place to go
//     back to, and picked a free one for an item frames before the act of it runs here (view acts_view.cpp);
//   - an item its menu set on its way lands there (FlightLandsAt, asked for an item between players too: a menu its player left may leave one on its way for long: acts.cpp kTake).
// What is not laid for that is laid on the first step it can be; the list has it meanwhile.
bool PlaceInUse(PlayerNo player, const CGameDataUsed &place, int no) {
    const bool holds = place.item_no > 0;
    if (!holds && SwitchOn(TestSwitch::kKeyItemsEdges)) { // (the twin: any empty place, as before)
        return false;
    }
    return TickRow(player).held.any() || ActsWait(player) || FlightLandsAt(player, no);
}

// A board made to hold what it should, in the game's record as its own routines want it (WithBagInGame).
struct Laying {
    PlayerNo player;
    Counts   want{}; // what the board itself should hold
};
struct Board {
    PlayerNo       player;
    CGameDataUsed *at;
    int            main, all; // its own places, and with the overflow places after them

    bool Free(int i) const {
        return at[i].item_no <= 0 && !PlaceInUse(player, at[i], i);
    }
    // A free place: the first of the board's own, else of the overflow's, while more than the gifts' are empty there.
    CGameDataUsed *Space(bool over) const {
        for (int i = 0; i < main; ++i) {
            if (Free(i)) {
                return &at[i];
            }
        }
        const int kept = SwitchOn(TestSwitch::kKeyItemsEdges) ? 0 : kForGifts;
        for (int i = main; over && Empty() > kept && i < all; ++i) {
            if (Free(i)) {
                return &at[i];
            }
        }
        return nullptr;
    }
    int Empty() const {
        return static_cast<int>(std::count_if(at + main, at + all, [](const CGameDataUsed &place) { return place.item_no <= 0; }));
    }
    CGameDataUsed *Stack(int item_no) const {
        for (int i = 0; i < all; ++i) {
            if (at[i].item_no == item_no && at[i].CheckStackRemain() > 0 && !PlaceInUse(player, at[i], i)) {
                return &at[i];
            }
        }
        return nullptr;
    }
    // A shared item in the overflow that ranks after `before` goes off this board (the list has it): the one ranking last, of those
    // the one in the last place. A floor's key stays.
    bool GiveWay(int before = kFloorKey) const {
        for (int rank = kRanks - 1; rank > before; --rank) {
            for (int i = all - 1; i >= main; --i) {
                if (Shared(at[i].item_no) && RankOf(at[i].item_no) == rank && !PlaceInUse(player, at[i], i)) {
                    at[i].Init();
                    return true;
                }
            }
        }
        return false;
    }
};
void LayBoard(void *arg) {
    const Laying     &laying = *static_cast<const Laying *>(arg);
    CUserDataManager *user = GetUserDataMan();
    const Board       board{laying.player, user->used_data, user->GetItemBoardMaxNum(ITEM_BOARD_MAIN), user->GetItemBoardMaxNum(ITEM_BOARD_ALL)};
    Counts            has{};
    CountBoard(has, user->used_data);
    for (int item_no = 1; item_no < kItems; ++item_no) {
        int over = has[static_cast<std::size_t>(item_no)] - laying.want[static_cast<std::size_t>(item_no)];
        for (int i = board.all - 1; i >= 0 && over > 0; --i) { // (from the last place, as the game's DeleteItem)
            if (board.at[i].item_no == item_no) {
                over -= board.at[i].DeleteNum(over);
            }
        }
    }
    for (int i = board.main; i < board.all; ++i) { // what stands in the overflow goes to the board's own places first
        CGameDataUsed &from = board.at[i];
        if (CGameDataUsed *place = Shared(from.item_no) && !PlaceInUse(laying.player, from, i) ? board.Space(false) : nullptr) {
            place->CopyGameData(&from); // the game's own (as LeaveMonicaItemCheck moves an item to the board)
            from.Init();
        }
    }
    for (int rank = 0; rank < kRanks; ++rank) {
        for (int item_no = 1; item_no < kItems; ++item_no) {
            int lacks = laying.want[static_cast<std::size_t>(item_no)] - has[static_cast<std::size_t>(item_no)];
            if (lacks <= 0 || RankOf(item_no) != rank) {
                continue;
            }
            for (; lacks > 0; --lacks) {
                CGameDataUsed *place = board.Stack(item_no);
                place = place != nullptr ? place : board.Space(true);
                while (place == nullptr && board.GiveWay(rank)) {
                    place = board.Space(true);
                }
                if (place == nullptr || user->CopyGameData(place, item_no) == 0) { // the game's own, as its GetItem fills a place
                    break;
                }
            }
        }
    }
    while (!SwitchOn(TestSwitch::kKeyItemsEdges) && board.Empty() < kForGifts && board.GiveWay()) { // (a gift took one)
    }
}

bool OverflowHolds(const unsigned char *board) {
    for (int i = GetNowBagMax(ITEM_BOARD_MAIN); i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
        std::int16_t item_no = 0;
        std::memcpy(&item_no, board + i * PlayerUserData::kPlaceBytes + offsetof(CGameDataUsed, item_no), sizeof item_no);
        if (item_no > 0 && Shared(item_no)) {
            return true;
        }
    }
    return false;
}

void LayOn(PlayerNo player) {
    const std::optional<LiveBag> bag = LiveBagOf(player);
    if (!bag) {
        return;
    }
    Laying laying{player};
    Counts off{}; // (what is the player's, but not on the board)
    CountHeld(off, player);
    if (const std::optional<HeroId> hero = roster::PersonOf(player)) { // (a badge has no active places)
        for (const CGameDataUsed &item : GetUserDataMan()->chara_data[hero->chr_no()].active_item) {
            CountPlace(off, &item);
        }
    }
    for (int i = 1; i < kItems; ++i) {
        laying.want[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(std::max(0, CountOf(i) - off[static_cast<std::size_t>(i)]));
    }
    Counts has{};
    CountBoard(has, bag->board);
    if (has != laying.want || OverflowHolds(bag->board)) {
        WithBagInGame(player, LayBoard, &laying);
    }
}

// The materials of a slot into the bag in the game's record, one by one while the game's own GetItem finds each a place.
void GiveBack(void *arg) {
    const std::span<std::uint32_t> slot = *static_cast<std::span<std::uint32_t> *>(arg);
    CUserDataManager              *user = GetUserDataMan();
    for (std::uint32_t &cell : slot.subspan(2)) {
        const int item_no = static_cast<int>(cell >> 16);
        int       left = static_cast<int>(cell & 0xFFFF);
        if (Shared(item_no)) { // (the world's: every board has it laid)
            Change(item_no, left);
            left = 0;
        }
        for (; left > 0; --left) {
            const int before = user->GetNumSameItem(item_no);
            user->GetItem(item_no, 1);
            if (user->GetNumSameItem(item_no) <= before) {
                break; // (no place, the overflow's neither: it stays owed)
            }
        }
        cell = left > 0 ? cell >> 16 << 16 | static_cast<std::uint32_t>(left) : 0;
    }
}

void KeysPart(state::Fields &fields) {
    const std::vector<unsigned char> bytes = Bytes();
    fields.Field("key items", bytes.data(), bytes.size());
}

template <class T> void Put(std::vector<unsigned char> &into, T value) {
    const auto *at = reinterpret_cast<const unsigned char *>(&value);
    into.insert(into.end(), at, at + sizeof value);
}
template <class T> bool Read(std::span<const unsigned char> &from, T &value) {
    if (from.size() < sizeof value) {
        return false;
    }
    std::memcpy(&value, from.data(), sizeof value);
    from = from.subspan(sizeof value);
    return true;
}

void PutPaidBytes(std::vector<unsigned char> &into) {
    Put(into, static_cast<std::uint16_t>(g_keys.paid_count));
    for (const Paid &one : PaidNow()) {
        Put(into, one.profile);
        Put(into, one.cell);
    }
}
bool ReadPaid(std::span<const unsigned char> &from, KeyList &into) {
    std::uint16_t count = 0;
    if (!Read(from, count) || count > kPaidKept) {
        return false;
    }
    into.paid_count = count;
    for (Paid &one : std::span(into.paid).first(count)) {
        if (!Read(from, one.profile) || !Read(from, one.cell)) {
            return false;
        }
        for (int cell = 0; cell < kPaidCells; ++cell) {
            if (!PaidFits(cell, one.cell[static_cast<std::size_t>(cell)])) {
                return false;
            }
        }
    }
    return true;
}

// An array by item number, its zeros left out: each number and its value, ended by 0.
template <class T> void PutSparse(std::vector<unsigned char> &into, const T *from) {
    for (int i = 1; i < kItems; ++i) {
        if (from[i] != 0) {
            Put(into, static_cast<std::int16_t>(i));
            Put(into, from[i]);
        }
    }
    Put(into, std::int16_t{0});
}
template <class T> bool ReadSparse(std::span<const unsigned char> &from, T *into) {
    for (std::int16_t item_no = 0; Read(from, item_no) && item_no >= 0 && item_no < kItems;) {
        if (item_no == 0) {
            return true;
        }
        if (!Shared(item_no) || !Read(from, into[item_no])) {
            return false;
        }
    }
    return false;
}

} // namespace

bool Shared(int item_no) {
    if (item_no <= 0 || item_no >= kItems) {
        return false;
    }
    const int kind = GetItemDataType(item_no);
    return kind == ITEM_DATA_DUNGEON_KEY || kind == ITEM_DATA_KEY_ITEM || OpensAPage(item_no);
}

bool OneForAll(int item_no) {
    return roster::LowestIn() && !Off() && Shared(item_no);
}

void Settle() {
    if (Off() || GetUserDataMan() == nullptr || GetSaveData() == nullptr) {
        return;
    }
    if (!g_keys.known) {
        Begin(RecordHolds());
    }
    Look();
    if (roster::LowestIn()) {
        g_keys.shared = true;
    } else if (g_keys.shared) { // (the last player went out: the plain game from here)
        AsOneRecord();
        g_keys.shared = false;
    }
    const std::uint32_t seats = SeatsNow();
    for (PlayerNo player : AllPlayers()) {
        if ((seats >> player.row() & 1u) != 0) {
            LayOn(player);
        }
    }
    g_keys.looked = 0;
    for (int seat = 0; seat < kSeats; ++seat) {
        g_keys.laid[seat] = {};
        if ((seats >> seat & 1u) != 0 && HoldsNow(seat, g_keys.laid[seat])) {
            g_keys.looked |= 1u << seat;
        }
    }
}

void Count() {
    if (Off() || GetUserDataMan() == nullptr) {
        return;
    }
    Look();
    for (int seat = 0; seat < kSeats; ++seat) {
        if ((g_keys.looked >> seat & 1u) != 0 && !HoldsNow(seat, g_keys.laid[seat])) {
            g_keys.looked &= ~(1u << seat); // (it has nothing here any more)
        }
    }
}

void Moved() {
    if (!Off() && GetUserDataMan() != nullptr) {
        Look();
        g_keys.looked = 0;
        std::ranges::fill(g_keys.laid, Counts{});
    }
}

int CountOf(int item_no) {
    const std::size_t i = static_cast<std::size_t>(item_no);
    return InNumbers(item_no) ? g_keys.many[i] : g_keys.ids[i] != 0 ? 1 : 0;
}

std::span<const std::uint32_t> Ids() {
    return g_keys.ids;
}
std::span<const std::int16_t> Numbers() {
    return g_keys.many;
}

bool WordFits(int item_no, std::uint32_t value) {
    return Shared(item_no) && value != 0 && (!InNumbers(item_no) || value <= static_cast<std::uint32_t>(MostOf(item_no)));
}

bool Counted(int item_no) {
    return Shared(item_no) && InNumbers(item_no);
}

// An item there is one of, found by two groups: the lower id stands, in every group alike.
void PutFound(int item_no, std::uint32_t value) {
    if (Off() || !WordFits(item_no, value)) {
        return;
    }
    if (InNumbers(item_no)) {
        Change(item_no, static_cast<int>(value));
        return;
    }
    std::uint32_t &id = g_keys.ids[item_no];
    if (IsGone(value) || id == value) {
        return;
    }
    if (id != 0) {
        const std::uint32_t lost = std::max(id, value);
        MarkGone(lost);
        EachPaid([&](Paid &, std::span<std::uint32_t> slot) { slot[0] |= slot[1] == lost ? kOwed : 0u; });
    }
    id = id != 0 ? std::min(id, value) : value;
}

void ComesBack(int item_no) {
    if (!Off() && Shared(item_no) && CountOf(item_no) == 0) {
        Change(item_no, 1);
        coop::LogLine("players: key items: item %d is back: %d in the world\n", item_no, CountOf(item_no));
    }
}

void Made(PlayerNo player, const MakeNote &make) {
    if (!OneForAll(make.item) || InNumbers(make.item)) {
        return;
    }
    Count(); // (the list has it from here)
    const PlayerUserData &row = SessionRow(player).user;
    std::uint32_t        &id = g_keys.ids[make.item];
    if (id == 0 || !row.has) {
        return;
    }
    id = NextId(make.item, 0x10000u + static_cast<std::uint32_t>(player.number())); // (its maker's, before any look says the other)
    Paid *const one = PaidOrNew(row.profile);
    for (std::size_t at = 0; one != nullptr && at < one->cell.size(); at += kPaidSlotCells) {
        if (one->cell[at] != 0) {
            continue;
        }
        one->cell[at] = static_cast<std::uint32_t>(make.item);
        one->cell[at + 1] = id;
        for (std::size_t i = 0; i < make.material.size(); ++i) {
            const MakeNote::Material &of = make.material[i];
            one->cell[at + 2 + i] = of.item > 0 && of.amount > 0 ? static_cast<std::uint32_t>(of.item) << 16 | static_cast<std::uint32_t>(of.amount) : 0u;
        }
        return;
    }
    coop::LogLine("players: key items: player %d's item %d: no room to note what it was made of\n", player.number(), make.item);
}

void Refund(std::uint32_t players) {
    if (Off() || GetUserDataMan() == nullptr || SwitchOn(TestSwitch::kMakerUnrefunded)) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        const PlayerUserData &row = SessionRow(player).user;
        const bool lands = std::ranges::any_of(row.flights, [](const PlayerUserData::Flight &flight) { return flight.active != 0; }); // (it has a place waiting)
        if ((players >> player.row() & 1u) == 0 || !row.has || lands) {
            continue;
        }
        EachPaid([&](Paid &one, std::span<std::uint32_t> slot) {
            if (one.profile != row.profile || (slot[0] & kOwed) == 0) {
                return;
            }
            const auto owed = [&] {
                int sum = 0;
                for (const std::uint32_t cell : slot.subspan(2)) {
                    sum += static_cast<int>(cell & 0xFFFF);
                }
                return sum;
            };
            const int before = owed();
            WithBagInGame(player, GiveBack, &slot);
            const int left = owed();
            if (left != before) {
                coop::LogLine("players: key items: player %d's item %d gave way to another group's: %d of its materials back, %d to come\n", player.number(),
                              static_cast<int>(slot[0] & 0xFFFF), before - left, left);
            }
            if (left == 0) {
                std::ranges::fill(slot, 0u);
            }
        });
    }
    DropEmptyPaid();
}

PaidCells PaidOf(PlayerNo player) {
    const PlayerUserData &row = SessionRow(player).user;
    const Paid *const     one = row.has ? PaidBy(row.profile) : nullptr;
    return one != nullptr ? one->cell : PaidCells{};
}

bool PaidFits(int cell, std::uint32_t value) {
    if (cell < 0 || cell >= kPaidCells) {
        return false;
    }
    const int part = cell % kPaidSlotCells;
    if (value == 0 || part == 1) {
        return true;
    }
    if (part == 0) {
        const int item_no = static_cast<int>(value & ~kOwed);
        return value <= (kOwed | 0xFFFF) && Shared(item_no) && !InNumbers(item_no);
    }
    const int item_no = static_cast<int>(value >> 16);
    return item_no > 0 && item_no < kItems && GetItemDataType(item_no) != ITEM_DATA_NONE && (value & 0xFFFF) != 0 && (value & 0xFFFF) <= kAmountMost;
}

void PutPaid(PlayerNo player, int cell, std::uint32_t value) {
    const PlayerUserData &row = SessionRow(player).user;
    if (Off() || !row.has || !PaidFits(cell, value)) {
        return;
    }
    Paid *const one = PaidOrNew(row.profile);
    if (one == nullptr) {
        coop::LogLine("players: key items: player %d's word of what it paid: no room to note it\n", player.number());
        return;
    }
    one->cell[static_cast<std::size_t>(cell)] = value;
    const auto slot = std::span(one->cell).subspan(static_cast<std::size_t>(cell - cell % kPaidSlotCells), kPaidSlotCells);
    if (slot[0] == 0) {
        std::ranges::fill(slot, 0u);
    } else if (slot[1] != 0 && IsGone(slot[1])) { // (its thing gave way here before this word came)
        slot[0] |= kOwed;
    }
    DropEmptyPaid();
}

void PutSpent(int item_no, std::uint32_t value) {
    if (Off() || !WordFits(item_no, value)) {
        return;
    }
    if (InNumbers(item_no)) {
        if (g_keys.many[static_cast<std::size_t>(item_no)] < static_cast<int>(value)) {
            coop::LogLine("players: key items: groups apart spent more of item %d than there were: each had its use of it\n", item_no);
        }
        Change(item_no, -static_cast<int>(value));
        return;
    }
    if (g_keys.ids[item_no] == value) {
        Change(item_no, -1);
    } else if (IsGone(value)) {
        coop::LogLine("players: key items: item %d was spent by two groups apart: one is gone, each had its use of it\n", item_no);
    } else {
        MarkGone(value); // (its finding is still on its way)
    }
}

// What a board has and a hero wears are one thing in the game's one record, which counts both heroes' places and the board
// together (CheckItemLimmitOver, which holds the item page open): what is past the game's most goes off the board, else off a hero.
void AsOneRecord() {
    if (Off() || !g_keys.shared || SwitchOn(TestSwitch::kKeyItemsEdges)) {
        return;
    }
    CUserDataManager *user = GetUserDataMan();
    const Counts      all = RecordHolds();
    for (int item_no = 1; item_no < kItems; ++item_no) {
        int        over = Shared(item_no) ? all[static_cast<std::size_t>(item_no)] - MostOf(item_no) : 0;
        const auto off = [&](CGameDataUsed &place) {
            if (over > 0 && place.item_no == item_no) {
                over -= place.DeleteNum(over);
            }
        };
        for (int i = PlayerUserData::kPlaces - 1; i >= 0; --i) {
            off(user->used_data[i]);
        }
        for (int hero = kHeroes - 1; hero >= 0; --hero) {
            for (CGameDataUsed &place : user->chara_data[hero].active_item) {
                off(place);
            }
        }
    }
}

void Loaded(const std::vector<std::int16_t> *from_file, std::span<const unsigned char *const> boards, std::span<const unsigned char> paid) {
    if (Off()) {
        return;
    }
    Counts counts{};
    if (from_file != nullptr) {
        for (const std::int16_t item_no : *from_file) {
            counts[Shared(item_no) ? static_cast<std::size_t>(item_no) : 0] += 1;
        }
    } else {
        counts = RecordHolds();
    }
    for (const unsigned char *board : boards) {
        CountBoard(counts, board);
    }
    Begin(counts);
    if (KeyList read; !paid.empty() && !ReadPaid(paid, read)) {
        coop::LogLine("players: key items: the save's notes of what was paid do not read: none taken\n");
    } else if (!paid.empty()) {
        g_keys.paid_count = read.paid_count;
        std::ranges::copy(read.paid, g_keys.paid);
        EachPaid([](Paid &, std::span<std::uint32_t> slot) { // (the list's ids are new: a thing the world has takes its own, one owed has none)
            slot[1] = (slot[0] & kOwed) != 0 ? 0 : g_keys.ids[slot[0]];
            if (slot[1] == 0 && (slot[0] & kOwed) == 0) {
                std::ranges::fill(slot, 0u);
            }
        });
        DropEmptyPaid();
    }
    int kinds = 0;
    for (int item_no = 1; item_no < kItems; ++item_no) {
        kinds += CountOf(item_no) > 0 ? 1 : 0;
    }
    coop::LogLine("players: key items: %d kinds in the world's list (%s)\n", kinds, from_file != nullptr ? "the save's" : boards.empty() ? "its board's" : "every bag's");
}

void New() {
    g_keys = KeyList{};
}

std::vector<std::int16_t> ForSave() {
    std::vector<std::int16_t> items;
    Counts                    gained{};
    if (Off() || !g_keys.known) {
        return items;
    }
    Gained(gained);
    for (int item_no = 1; item_no < kItems; ++item_no) {
        const int count = std::clamp(CountOf(item_no) + gained[static_cast<std::size_t>(item_no)], 0, MostOf(item_no));
        items.insert(items.end(), static_cast<std::size_t>(count), static_cast<std::int16_t>(item_no));
    }
    return items;
}

std::vector<unsigned char> PaidForSave() {
    std::vector<unsigned char> bytes;
    PutPaidBytes(bytes);
    return bytes;
}

std::vector<unsigned char> Bytes() {
    std::vector<unsigned char> bytes;
    Put(bytes, static_cast<std::uint8_t>((g_keys.known ? 1 : 0) | (g_keys.shared ? 2 : 0)));
    Put(bytes, g_keys.made);
    Put(bytes, g_keys.looked);
    PutSparse(bytes, g_keys.ids);
    PutSparse(bytes, g_keys.many.data());
    Put(bytes, g_keys.gone_count);
    for (std::uint32_t i = 0; i < std::min<std::uint32_t>(g_keys.gone_count, kGoneKept); ++i) {
        Put(bytes, g_keys.gone[i]);
    }
    for (const Counts &laid : g_keys.laid) {
        PutSparse(bytes, laid.data());
    }
    PutPaidBytes(bytes);
    return bytes;
}

bool Take(std::span<const unsigned char> bytes, bool put) {
    KeyList      taken;
    std::uint8_t marks = 0;
    if (!Read(bytes, marks) || marks > 3 || !Read(bytes, taken.made) || !Read(bytes, taken.looked) || taken.looked >> kSeats != 0 ||
        !ReadSparse(bytes, taken.ids) || !ReadSparse(bytes, taken.many.data())) {
        return false;
    }
    taken.known = (marks & 1) != 0;
    taken.shared = (marks & 2) != 0;
    for (int i = 1; i < kItems; ++i) {
        const int many = taken.many[static_cast<std::size_t>(i)];
        if ((taken.ids[i] != 0 && InNumbers(i)) || many < 0 || (many > 0 && (!InNumbers(i) || many > MostOf(i)))) {
            return false;
        }
    }
    if (!Read(bytes, taken.gone_count) || taken.gone_count >= 2u * kGoneKept) {
        return false;
    }
    for (std::uint32_t i = 0; i < std::min<std::uint32_t>(taken.gone_count, kGoneKept); ++i) {
        if (!Read(bytes, taken.gone[i])) {
            return false;
        }
    }
    for (Counts &laid : taken.laid) {
        if (!ReadSparse(bytes, laid.data())) {
            return false;
        }
    }
    if (!ReadPaid(bytes, taken) || !bytes.empty()) {
        return false;
    }
    if (put) {
        g_keys = taken;
    }
    return true;
}

void Start() {
    state::AddWorldPart("key items", KeysPart);
}

} // namespace coop::keys

// The game's counts of what stands past the board (CheckItemOver, which opens the menu by itself and holds it open;
// GetNumStackOverBoard) and of what is past its most (CheckItemLimmitOver, which adds up both heroes' places: one hero's Camera and the
// copy on another player's board): none of them is of a shared item, which a player can neither throw away nor keep from coming.
int CoopSeamSharedKeyItem(int item_no) {
    return coop::keys::OneForAll(item_no) ? 1 : 0;
}
