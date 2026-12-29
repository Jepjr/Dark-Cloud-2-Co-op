// items_between.cpp: an item given to a player, or asked of one (items_between.hpp). Jep, 2026-12-21.
#include "coop/players/items_between.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/acts.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/item_rule.hpp"
#include "coop/players/items_words.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/menu_user_lent.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/state/checksum.hpp"

namespace coop::between {
namespace {

static_assert(sizeof(CGameDataUsed) == kCells * sizeof(std::uint32_t), "a parcel holds one of the game's items");

// CONST. The row's fields as the checksum names them (ItemsPart): every word is in one, or the build stops.
struct RowField {
    const char *name;
    int         at;
    int         end;
};
constexpr RowField kRowFields[] = {{"on their way", 0, kReceiptsAt},        {"receipts", kReceiptsAt, kAskAt},    {"ask", kAskAt, kTakeAt},
                                   {"take", kTakeAt, kAnswersAt},          {"answers", kAnswersAt, kTakenAt},   {"takes decided", kTakenAt, kMovedAt},   {"takes moved", kMovedAt, kWords},
                                   {"what every copy works out", kWords, kRowWords}};
constexpr bool EveryWordSummed() {
    int at = 0;
    for (const RowField &field : kRowFields) {
        if (field.at != at || field.end <= at) {
            return false;
        }
        at = field.end;
    }
    return at == kRowWords;
}
static_assert(EveryWordSummed(), "a word of a player's row is in no field of the checksum");

// SHARED, lifetime: session. Each player's items on their way, receipts, ask, take and answers (above;
// sum: carried in the anchor (link RowsBytes), as the part "items"), told to the other groups as the player's own words. Written by the acts, Step, a word heard, the leave, and Forget.
Rows g_between;
// CONST: the code's own, set once at the copy's start (the link's).
bool (*g_words_wait)(PlayerNo player) = nullptr;

std::uint32_t &At(PlayerNo player, int index) {
    return WordAt(g_between, player, index);
}
std::uint32_t WhereTo(PlayerNo player, int place) {
    return static_cast<std::uint32_t>(player.number()) | static_cast<std::uint32_t>(std::clamp(place, -1, PlayerUserData::kPlaces - 1) + 1) << 8;
}
int PlaceIn(std::uint32_t where) {
    return static_cast<int>((where & ~kToRevive) >> 8) - 1;
}

// Whether the player said it quit: it hears and says nothing more, so what the others have of it is all there is. One who is gone without that
// word may be playing on by itself (a link that dropped) and come back with what it did since (DC1 DCO-788, DCO-908: an item sent is told once, by
// its id, and is never the sender's again because a link closed).
bool Quit(PlayerNo player) {
    const roster::Entry entry = roster::Of(player);
    return entry.state == roster::Member::kGone && entry.said_quit;
}

std::uint64_t SumOf(const void *item) { // (an item by what it is: a copy of its place in another group holds the same bytes)
    state::Sum sum;
    sum.Bytes(item, sizeof(CGameDataUsed));
    return sum.value();
}
CGameDataUsed ItemAt(const unsigned char *board, int place) {
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), board + static_cast<std::size_t>(place) * sizeof item, sizeof item);
    return item;
}

// What a note says: an id, a player, an item's number and its sum.
struct Note {
    std::uint32_t id = 0;
    std::int32_t  player = 0;
    std::uint64_t sum = 0;
    std::int32_t  item_no = 0;
    std::uint32_t profile = 0;
};
static_assert(sizeof(Note) <= PlayerAct::kNoteBytes);
PlayerAct ActOf(ActKind kind, const Note &note, int place = 0, int quantity = 0) {
    PlayerAct act;
    act.kind = kind;
    act.a = ActPlace{ActPlaceKind::kHand, 0, 0};
    act.b = ActPlace{ActPlaceKind::kBoard, std::clamp(place, 0, PlayerUserData::kPlaces - 1), 0};
    act.quantity = std::clamp(quantity, 0, 255);
    std::memcpy(act.note.data(), &note.id, sizeof note.id); // (field by field: no padding goes over the wire)
    std::memcpy(act.note.data() + 4, &note.player, sizeof note.player);
    std::memcpy(act.note.data() + 8, &note.sum, sizeof note.sum);
    std::memcpy(act.note.data() + 16, &note.item_no, sizeof note.item_no);
    std::memcpy(act.note.data() + 20, &note.profile, sizeof note.profile);
    return act;
}
Note NoteOf(const PlayerAct &act) {
    Note note;
    std::memcpy(&note.id, act.note.data(), sizeof note.id);
    std::memcpy(&note.player, act.note.data() + 4, sizeof note.player);
    std::memcpy(&note.sum, act.note.data() + 8, sizeof note.sum);
    std::memcpy(&note.item_no, act.note.data() + 16, sizeof note.item_no);
    std::memcpy(&note.profile, act.note.data() + 20, sizeof note.profile);
    return note;
}

// The bag in the game takes the item, by the game's own routines (a pile onto one that has room, else a free place of the board; `place`
// first, if it can take it): all of it, or the bag is as it was. false: it had no room.
bool PutInBag(CGameDataUsed &item, int place, bool overflow) {
    CUserDataManager *user = GetUserDataMan();
    const MenuUserLent lent; // (the game's swap reads the menu's user data)
    std::vector<unsigned char> was(sizeof user->used_data);
    std::memcpy(was.data(), static_cast<const void *>(user->used_data), was.size());
    const CGameDataUsed before = item;
    if (place >= 0 && place < GetNowBagMax(ITEM_BOARD_MAIN)) {
        CGameDataUsed &there = user->used_data[place];
        if (there.item_no <= 0 || (there.item_no == item.item_no && there.CheckStackRemain() > 0)) {
            CoopGameMenuDataSwap(&there, &item, item.GetNum());
        }
    }
    for (int i = 0; item.item_no > 0 && i < PlayerUserData::kPlaces; ++i) {
        CGameDataUsed *space = item.CheckTypeEnableStack() ? user->SearchSpaceUsedDataPtr(item.item_no) : user->SearchSpaceUsedDataPtr();
        for (int at = GetNowBagMax(ITEM_BOARD_MAIN); space == nullptr && overflow && at < GetNowBagMax(ITEM_BOARD_ALL); ++at) {
            space = user->used_data[at].item_no <= 0 ? &user->used_data[at] : nullptr;
        }
        if (space == nullptr) {
            break;
        }
        CoopGameMenuDataSwap(space, &item, item.GetNum());
    }
    if (item.item_no <= 0) {
        return true;
    }
    std::memcpy(static_cast<void *>(user->used_data), was.data(), was.size());
    item = before;
    return false;
}
// The places of the player's bag, in the game, where an item of its own menu's is about to land, taken for the game's own search of a free place (or
// of a pile with room) while this stands: the landing writes over what lies there. A menu that is only open holds nothing back: what its player
// asked for lands under it.
class LandingsKept {
public:
    explicit LandingsKept(PlayerNo player) {
        CUserDataManager *user = GetUserDataMan();
        for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
            if (FlightLandsAt(player, i)) {
                was_.emplace_back(i, user->used_data[i]);
                user->used_data[i].Init();
                user->used_data[i].item_no = ITEM_ID_PHOTO_ALBUM; // (no item between players is one: MayGo)
            }
        }
    }
    ~LandingsKept() {
        for (const auto &[place, item] : was_) {
            std::memcpy(static_cast<void *>(&GetUserDataMan()->used_data[place]), static_cast<const void *>(&item), sizeof item);
        }
    }
    LandingsKept(const LandingsKept &) = delete;
    LandingsKept &operator=(const LandingsKept &) = delete;

private:
    std::vector<std::pair<int, CGameDataUsed>> was_;
};
struct Putting {
    PlayerNo       player;
    CGameDataUsed *item = nullptr;
    int            place = -1;
    bool           overflow = false;
    bool           only_look = false;
    bool           fits = false;
};
void PutRun(void *arg) {
    Putting                   &put = *static_cast<Putting *>(arg);
    CUserDataManager          *user = GetUserDataMan();
    const LandingsKept         kept(put.player);
    std::vector<unsigned char> was(sizeof user->used_data);
    std::memcpy(was.data(), static_cast<const void *>(user->used_data), was.size());
    CGameDataUsed item = *put.item;
    put.fits = PutInBag(item, put.place, put.overflow);
    if (put.only_look) {
        std::memcpy(static_cast<void *>(user->used_data), was.data(), was.size());
    } else {
        *put.item = item;
    }
}
bool Put(PlayerNo player, CGameDataUsed &item, int place, bool overflow = false) {
    Putting put{player, &item, place, overflow, false, false};
    WithBagInGame(player, PutRun, &put);
    return put.fits;
}
bool HasRoom(PlayerNo player, const CGameDataUsed &item, int place) {
    CGameDataUsed look = item;
    Putting       put{player, &look, place, false, true, false};
    WithBagInGame(player, PutRun, &put);
    return put.fits;
}

std::optional<Parcel> ParcelAt(PlayerNo giver, int slot) {
    return ParcelAt(g_between, giver, slot);
}
std::optional<Parcel> ParcelOf(std::uint32_t id, std::optional<PlayerNo> giver = std::nullopt) {
    return ParcelOfId(g_between, id, giver);
}
CGameDataUsed ItemOf(const Parcel &parcel) {
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), &At(parcel.giver, parcel.slot * kParcelWords), sizeof item);
    return item;
}
std::optional<int> FreeSlot(PlayerNo giver) {
    return FreeSlotOf(g_between, giver);
}
void Open(PlayerNo giver, int slot, PlayerNo to, int place, std::uint32_t id, const CGameDataUsed &item, std::uint32_t from = 0) {
    std::memcpy(&At(giver, slot * kParcelWords), static_cast<const void *>(&item), sizeof item);
    At(giver, slot * kParcelWords + kTo) = WhereTo(to, place);
    At(giver, slot * kParcelWords + kFrom) = from;
    At(giver, slot * kParcelWords + kId) = id;
}
void Receipt(PlayerNo receiver, std::uint32_t id, End end) {
    ReceiptIn(g_between, receiver, id, end);
}

void Give(PlayerNo giver, const PlayerAct &act, CGameDataUsed &hand) {
    const Note                    note = NoteOf(act);
    const std::optional<PlayerNo> to = PlayerNo::FromRow(note.player - 1);
    const bool                    revives = act.kind == ActKind::kItemRevive;
    if (!to || *to == giver || note.id == 0 || note.id > kIdMost || hand.item_no <= 0 || (revives && hand.item_no != ITEM_ID_RESURRECTION_POWDER)) {
        return;
    }
    if (!roster::In(*to)) { // (its player left in the frames the act was on its way)
        At(giver, kGave) = Mark(note.id, End::kKept);
        coop::LogLine("items: give player=%d to=%d stays: that player is gone", giver.number(), to->number());
        return;
    }
    if (revives && !RevivedFromAnywhere(*to)) { // (it got up, or was given up, in those frames)
        At(giver, kGave) = Mark(note.id, End::kUp);
        coop::LogLine("items: revive player=%d of=%d stays: it lies down no more", giver.number(), to->number());
        return;
    }
    CGameDataUsed part = hand;
    const int     count = act.quantity == 0 ? hand.GetNum() : std::min(act.quantity, hand.GetNum());
    if (count < hand.GetNum()) {
        part.AddNum(count - hand.GetNum(), 1);
    }
    CUserDataManager *user = GetUserDataMan();
    CGameDataUsed    *spare = user->SearchSpaceUsedDataPtr();
    bool              may = MayGo(&hand);
    if (may && spare != nullptr) { // (in a bag, as the game's own rule of the last weapon counts it)
        const CGameDataUsed empty = *spare;
        *spare = hand;
        may = MayGo(spare);
        *spare = empty;
    }
    const std::optional<int> slot = FreeSlot(giver);
    if (!may || !slot) {
        At(giver, kGave) = Mark(note.id, may ? End::kBusy : End::kKept);
        coop::LogLine("items: give player=%d to=%d stays: %s", giver.number(), to->number(), may ? "four are on their way" : "it never goes");
        return;
    }
    if (!revives && !HasRoom(*to, part, act.b.no)) {
        At(giver, kGave) = Mark(note.id, End::kFull);
        coop::LogLine("items: give player=%d to=%d no room", giver.number(), to->number());
        return;
    }
    Open(giver, *slot, *to, act.b.no, note.id, part);
    At(giver, *slot * kParcelWords + kTo) |= revives ? kToRevive : 0u;
    if (count < hand.GetNum()) {
        hand.AddNum(-count, 1);
    } else {
        hand.Init();
    }
    At(giver, kGave) = Mark(note.id, End::kGiven);
    coop::LogLine("items: %s player=%d to=%d item=%d count=%d", revives ? "revive" : "give", giver.number(), to->number(), part.item_no, count);
}

void AskFor(PlayerNo asker, const PlayerAct &act) {
    const Note                    note = NoteOf(act);
    const std::optional<PlayerNo> of = PlayerNo::FromRow(note.player - 1);
    if (!of || *of == asker || !roster::In(*of) || note.id == 0 || note.id > kIdMost || act.quantity < 1 || note.item_no <= 0 || note.item_no > 0xFFFF) {
        return;
    }
    At(asker, kAskOf) = WhereTo(*of, act.b.no);
    At(asker, kAskItem) = static_cast<std::uint32_t>(note.item_no) | static_cast<std::uint32_t>(act.quantity) << 16;
    At(asker, kAskSum) = static_cast<std::uint32_t>(note.sum);
    At(asker, kAskSum + 1) = static_cast<std::uint32_t>(note.sum >> 32);
    At(asker, kAskId) = note.id;
    coop::LogLine("items: ask player=%d of=%d item=%d count=%d", asker.number(), of->number(), note.item_no, act.quantity);
}

void Answer(PlayerNo owner, PlayerNo asker, End end) {
    At(owner, kAnswersAt + asker.row()) = Mark(At(asker, kAskId), end);
    static constexpr const char *kNames[] = {"none", "yes", "no", "gone", "full", "busy"};
    coop::LogLine("items: answer player=%d to=%d %s", owner.number(), asker.number(), kNames[static_cast<int>(end)]);
}

// The player's ask that has no answer, whoever is gone meanwhile.
std::optional<Ask> AskWithout(PlayerNo asker) {
    const std::uint32_t           id = At(asker, kAskId);
    const std::optional<PlayerNo> of = PlayerIn(At(asker, kAskOf));
    if (id == 0 || !of || Read(At(*of, kAnswersAt + asker.row())).id == id) {
        return std::nullopt;
    }
    return Ask{asker, *of, id, static_cast<int>(At(asker, kAskItem) & 0xFFFF), static_cast<int>(At(asker, kAskItem) >> 16)};
}

// The owner's YES or NO, its bag in the game.
void Answered(PlayerNo owner, const PlayerAct &act) {
    const Note                    note = NoteOf(act);
    const std::optional<PlayerNo> asker = PlayerNo::FromRow(note.player - 1);
    const std::optional<Ask>      ask = asker && roster::In(*asker) ? AskWithout(*asker) : std::nullopt;
    if (!ask || ask->of != owner || ask->id != note.id) {
        return; // (taken back, or over, in the frames the word was on its way)
    }
    if (act.quantity == 0) {
        Answer(owner, *asker, End::kKept);
        return;
    }
    const std::optional<Found> found = Find(*ask);
    CGameDataUsed             *place = found ? &GetUserDataMan()->used_data[found->place] : nullptr;
    if (place == nullptr || !MayGo(place)) {
        Answer(owner, *asker, End::kGone);
        return;
    }
    const std::optional<int> slot = FreeSlot(owner);
    if (!slot) {
        return; // (four of its items are on their way: the question stands, and is answered again)
    }
    CGameDataUsed part = *place;
    if (found->count < part.GetNum()) {
        part.AddNum(found->count - part.GetNum(), 1);
    }
    if (!HasRoom(*asker, part, -1)) {
        Answer(owner, *asker, End::kFull);
        return;
    }
    Open(owner, *slot, *asker, -1, ask->id, part);
    if (found->count < place->GetNum()) {
        place->AddNum(-found->count, 1);
    } else {
        place->Init();
    }
    Answer(owner, *asker, End::kGiven);
}

// The place an item in the hand of an open menu came from is that item's: with it back there, a parcel laid in it would be in the hand instead, and in
// no bag once the menu closes. Only the menu knows the place, so the parcel waits till the hand is empty (asked again: ActToAsk).
// hand: as the acts that run now have it (nullptr: the record's).
bool HoldsLanding(PlayerNo player, const CGameDataUsed *hand = nullptr) {
    return hand != nullptr ? TickRow(player).held.any() && hand->item_no > 0 : MenuHolds(player);
}

void Land(PlayerNo receiver, std::uint32_t id) {
    const std::optional<Parcel> parcel = ParcelOf(id);
    if (!parcel || parcel->to != receiver || parcel->receipt != End::kNone) {
        return;
    }
    CGameDataUsed item = ItemOf(*parcel);
    const int     item_no = item.item_no;
    if ((At(parcel->giver, parcel->slot * kParcelWords + kTo) & kToRevive) != 0) { // (in the receiver's pass, as every act)
        const std::optional<int> hero = PowderReaches(receiver);
        if (hero) {
            UseOnHero(item, *hero, receiver);
        }
        Receipt(receiver, id, hero ? End::kGiven : End::kUp);
        coop::LogLine("items: powder player=%d from=%d %s", receiver.number(), parcel->giver.number(), hero ? "used" : "goes back: it lies down no more");
        return;
    }
    if (!Put(receiver, item, PlaceIn(At(parcel->giver, parcel->slot * kParcelWords + kTo)))) {
        if (!Quit(parcel->giver)) {
            Receipt(receiver, id, End::kFull);
        } // (its giver quit: it waits here for a free place)
        coop::LogLine("items: no room player=%d item=%d", receiver.number(), item_no);
        return;
    }
    Receipt(receiver, id, End::kGiven);
    At(receiver, kLandedId) = id;
    At(receiver, kLandedFrom) = At(parcel->giver, parcel->slot * kParcelWords + kFrom) != 0 ? 0 : static_cast<std::uint32_t>(parcel->giver.number());
    coop::LogLine("items: landed player=%d from=%d item=%d", receiver.number(), parcel->giver.number(), item_no);
}

// ---- a weapon of a bag that is away

struct AwayLook {
    int           item_no = 0;
    std::uint64_t sum = 0;
    int           place = -1; // where it was seen: that one first of two alike
    CGameDataUsed item{};     // the one found, taken out of the bag
    bool          found = false;
};
void OutRun(void *arg) { // (the bag in the game)
    AwayLook         &look = *static_cast<AwayLook *>(arg);
    CUserDataManager *user = GetUserDataMan();
    for (int i = -1; i < PlayerUserData::kPlaces && !look.found; ++i) {
        const int place = i < 0 ? look.place : i;
        if (place < 0 || place >= PlayerUserData::kPlaces) {
            continue;
        }
        CGameDataUsed &there = user->used_data[place];
        if (there.item_no == look.item_no && SumOf(&there) == look.sum && MayTake(&there)) {
            look.item = there;
            look.found = true;
            there.Init();
        }
    }
}
void InRun(void *arg) {
    PutInBag(*static_cast<CGameDataUsed *>(arg), -1, true);
}
// Into the profile's bag again, or its player's, who came meanwhile (in its own group: the others have that player's bag by its words).
void IntoAway(std::uint32_t profile, CGameDataUsed item) {
    if (WithAwayBagInGame(profile, InRun, &item)) {
        return;
    }
    if (const std::optional<PlayerNo> player = PlayerOfProfile(profile); player && InPlace(*player)) {
        Put(*player, item, -1, true);
    }
}
// Another group's word that this item left the bag: the same one goes from this group's.
bool OutOfAway(std::uint32_t profile, const CGameDataUsed &item) {
    AwayLook look{item.item_no, SumOf(&item), -1, {}, false};
    if (!WithAwayBagInGame(profile, OutRun, &look)) {
        if (const std::optional<PlayerNo> player = PlayerOfProfile(profile); player && InPlace(*player)) { // (it came here before the word did)
            WithBagInGame(*player, OutRun, &look);
        }
    }
    coop::LogLine("items: taken elsewhere away=%08x item=%d found=%d", profile, item.item_no, look.found ? 1 : 0);
    return look.found;
}
// The weapon was given twice (GivenTwice): one stands, the other's parcel is over, and if it landed the weapon leaves that taker's bag, in the group the taker
// is in (the others have that bag by its words).
void OnlyOne(PlayerNo giver, int slot) {
    const std::optional<Parcel> twice = GivenTwice(g_between, giver, slot);
    if (!twice) {
        return;
    }
    const CGameDataUsed item = ItemOf(*twice);
    AwayLook            look{item.item_no, SumOf(&item), -1, {}, false};
    if (twice->receipt == End::kGiven && InPlace(twice->to)) {
        WithBagInGame(twice->to, OutRun, &look);
    }
    ParcelVoid(g_between, *twice);
    coop::LogLine("items: given twice player=%d by=%d item=%d: the other's stands (out of the bag: %d)", twice->to.number(), twice->giver.number(), item.item_no, look.found ? 1 : 0);
}

void TakeOf(PlayerNo taker, const PlayerAct &act) {
    const Note note = NoteOf(act);
    const std::optional<PlayerNo> by = DeciderFor(g_between, taker, roster::In); // (alike on every copy of the taker's group, the only one that runs this act)
    if (!by || note.id == 0 || note.id > kIdMost || note.profile == 0 || !IsGameItem(note.item_no) || Takes(taker)) {
        return;
    }
    At(taker, kTakeFrom) = note.profile;
    At(taker, kTakeItem) = static_cast<std::uint32_t>(note.item_no) | static_cast<std::uint32_t>(act.b.no) << 16;
    At(taker, kTakeSum) = static_cast<std::uint32_t>(note.sum);
    At(taker, kTakeSum + 1) = static_cast<std::uint32_t>(note.sum >> 32);
    At(taker, kTakeBy) = static_cast<std::uint32_t>(by->number());
    At(taker, kTakeId) = note.id;
    coop::LogLine("items: take player=%d away=%08x item=%d by=%d", taker.number(), note.profile, note.item_no, by->number());
}
// Once a tick, in the group the deciding player stands in: each take that has no answer, the lowest taker's first. One whose decider is
// gone without a word goes on to another, in the group its taker stands in (TakeMoves).
void Decide() {
    for (PlayerNo taker : AllPlayers()) {
        const std::uint32_t id = At(taker, kTakeId);
        if (!roster::In(taker) || !Takes(taker)) {
            continue;
        }
        if (const std::optional<PlayerNo> named = PlayerIn(At(taker, kTakeBy)); InPlace(taker) && named && !Quit(*named)) { // (a quit ends it: QuitStep)
            if (const std::optional<PlayerNo> now = TakeMoves(g_between, taker, roster::In)) {
                coop::LogLine("items: take moved player=%d by=%d now=%d", taker.number(), named->number(), now->number());
            }
        }
        const std::optional<PlayerNo> by = DeciderOf(g_between, taker);
        if (!by || !InPlace(*by) || !SessionRow(*by).user.has) {
            continue;
        }
        const std::uint32_t profile = At(taker, kTakeFrom), named = At(taker, kTakeItem);
        const std::uint64_t sum = At(taker, kTakeSum) | static_cast<std::uint64_t>(At(taker, kTakeSum + 1)) << 32;
        AwayLook            look{static_cast<int>(named & 0xFFFF), sum, static_cast<int>(named >> 16), {}, false};
        const std::optional<int> slot = FreeSlot(*by);
        if (!slot) {
            continue; // (four are on their way: the next tick)
        }
        End end = End::kGone; // (taken, or its player plays again and is asked)
        WithAwayBagInGame(profile, OutRun, &look);
        if (look.found && !HasRoom(taker, look.item, -1)) {
            IntoAway(profile, look.item);
            end = End::kFull;
        } else if (look.found) {
            Open(*by, *slot, taker, -1, id, look.item, profile);
            end = End::kGiven;
        }
        At(*by, kTakenAt + taker.row()) = Mark(id, end);
        coop::LogLine("items: take decided by=%d player=%d away=%08x item=%d %s", by->number(), taker.number(), profile, look.item_no,
                      end == End::kGiven ? "given" : end == End::kFull ? "full" : "gone");
    }
}

// Back to its giver: the receiver has no room, or said it quit. One who is only gone may have it already, where its own copy plays on, and brings it
// along: its parcel waits, is saved with the game as every other, and lands in its bag at that save's load.
bool GoesBack(const Parcel &parcel) {
    return NotTaken(parcel.receipt) || (parcel.receipt == End::kNone && Quit(parcel.to));
}
void Back(PlayerNo giver, std::uint32_t id) {
    const std::optional<Parcel> parcel = ParcelOf(id, giver);
    if (!parcel || !GoesBack(*parcel)) {
        return;
    }
    CGameDataUsed item = ItemOf(*parcel);
    if (const std::uint32_t from = At(giver, parcel->slot * kParcelWords + kFrom); from != 0) {
        IntoAway(from, item);
        At(giver, kTakenAt + parcel->to.row()) = Mark(id, End::kFull);
        At(giver, parcel->slot * kParcelWords + kId) = 0;
        coop::LogLine("items: back away=%08x item=%d", from, item.item_no);
        return;
    }
    if (Put(giver, item, -1, true)) { // (else it waits for a free place)
        At(giver, kGave) = Mark(id, parcel->receipt == End::kUp ? End::kUp : End::kFull);
        At(giver, parcel->slot * kParcelWords + kId) = 0;
        if (At(parcel->to, kAskId) == id) { // (it was asked for: the asker is told why it did not come)
            Answer(giver, parcel->to, End::kFull);
        }
        coop::LogLine("items: back player=%d to=%d", giver.number(), parcel->to.number());
    }
}

void ItemsPart(PlayerNo player, state::Fields &fields) {
    const std::array<std::uint32_t, kRowWords> &words = g_between[static_cast<std::size_t>(player.row())].words;
    for (const RowField &field : kRowFields) {
        fields.Field(field.name, &words[static_cast<std::size_t>(field.at)], static_cast<std::size_t>(field.end - field.at) * sizeof words[0]);
    }
}

} // namespace

bool MayTake(CGameDataUsed *item) {
    return item != nullptr && item->item_no > 0 && item->used_type == USED_ITEM_TYPE_WEAPON && !keys::Shared(item->item_no) && item->IsTrush() != 0;
}

bool MayGo(CGameDataUsed *item) {
    return item != nullptr && item->item_no > 0 && !keys::Shared(item->item_no) && item->IsTrush() != 0 && IsDispTrushCommand(item) != 0;
}

PlayerAct GiveAct(PlayerNo to, int place, int count, std::uint32_t id) {
    return ActOf(ActKind::kItemGive, Note{id, to.number()}, place, count);
}
PlayerAct ReviveAct(PlayerNo fallen, std::uint32_t id) {
    return ActOf(ActKind::kItemRevive, Note{id, fallen.number()}, 0, 1);
}
PlayerAct AskAct(PlayerNo of, int place, const CGameDataUsed &item, int count, std::uint32_t id) {
    return ActOf(ActKind::kItemAsk, Note{id, of.number(), SumOf(&item), item.item_no}, place, count);
}
PlayerAct TakeAct(std::uint32_t profile, int place, const CGameDataUsed &item, std::uint32_t id) {
    return ActOf(ActKind::kItemTake, Note{id, 0, SumOf(&item), item.item_no, profile}, place);
}
PlayerAct TakeBackAct(std::uint32_t id) {
    return ActOf(ActKind::kItemAskBack, Note{id});
}
PlayerAct AnswerAct(PlayerNo asker, std::uint32_t id, bool yes) {
    return ActOf(ActKind::kItemAnswer, Note{id, asker.number()}, 0, yes ? 1 : 0);
}

std::uint32_t IdOf(const PlayerAct &act) {
    return NoteOf(act).id;
}

void Run(PlayerNo player, const PlayerAct &act, CGameDataUsed *hand) {
    const std::uint32_t id = NoteOf(act).id;
    switch (act.kind) {
        case ActKind::kItemGive:
        case ActKind::kItemRevive:
            if (hand != nullptr) {
                Give(player, act, *hand);
            }
            break;
        case ActKind::kItemAsk: AskFor(player, act); break;
        case ActKind::kItemAskBack:
            if (At(player, kAskId) == id) {
                At(player, kAskId) = 0;
            }
            break;
        case ActKind::kItemAnswer: Answered(player, act); break;
        case ActKind::kItemLand:
            if (!HoldsLanding(player, hand)) {
                Land(player, id);
            }
            break;
        case ActKind::kItemBack:
            if (!HoldsLanding(player, hand)) {
                Back(player, id);
            }
            break;
        case ActKind::kItemTake: TakeOf(player, act); break;
        default: break;
    }
}

std::optional<Ask> AskOf(PlayerNo asker) {
    const std::optional<Ask> ask = AskWithout(asker);
    return ask && roster::In(asker) && roster::In(ask->of) ? ask : std::nullopt; // (one of the two is gone: it stands again as they are back)
}

std::optional<Ask> AskTo(PlayerNo owner) {
    for (PlayerNo asker : AllPlayers()) {
        if (const std::optional<Ask> ask = AskOf(asker); ask && ask->of == owner) {
            return ask;
        }
    }
    return std::nullopt;
}

std::optional<Found> Find(const Ask &ask) {
    const std::optional<LiveBag> bag = LiveBagOf(ask.of);
    if (!bag) {
        return std::nullopt;
    }
    const std::uint64_t sum = At(ask.asker, kAskSum) | static_cast<std::uint64_t>(At(ask.asker, kAskSum + 1)) << 32;
    const int           asked = PlaceIn(At(ask.asker, kAskOf));
    int                 best = -1, best_rank = 0;
    for (int place = 0; place < PlayerUserData::kPlaces; ++place) {
        CGameDataUsed item = ItemAt(bag->board, place);
        if (item.item_no != ask.item_no) {
            continue;
        }
        // The item itself where it was, or wherever its owner put it; else what is left of its pile, or that place's own of the same number
        // (used or mended since); of a pile any other pile of it will do.
        const bool same = SumOf(&item) == sum, there = place == asked;
        const int  rank = same && there ? 4 : same ? 3 : there ? 2 : item.CheckTypeEnableStack() != 0 ? 1 : 0;
        if (rank > best_rank) {
            best = place;
            best_rank = rank;
        }
    }
    if (best < 0) {
        return std::nullopt;
    }
    CGameDataUsed item = ItemAt(bag->board, best);
    return Found{best, std::min(ask.count, item.GetNum())};
}

Ended AskEnded(PlayerNo asker) {
    const std::uint32_t           id = At(asker, kAskId);
    const std::optional<PlayerNo> of = PlayerIn(At(asker, kAskOf));
    const Ended                   ended = of ? Read(At(*of, kAnswersAt + asker.row())) : Ended{};
    return id != 0 && ended.id == id ? ended : Ended{};
}

bool Takes(PlayerNo taker) {
    return At(taker, kTakeId) != 0 && TakeEnded(taker).id == 0;
}
Ended TakeEnded(PlayerNo taker) {
    return TakeEndedIn(g_between, taker);
}

Ended GiveEnded(PlayerNo giver) {
    return Read(At(giver, kGave));
}

Landed LastLanded(PlayerNo player) {
    const std::uint32_t           id = At(player, kLandedId);
    const std::optional<PlayerNo> from = PlayerNo::FromRow(static_cast<int>(At(player, kLandedFrom)) - 1);
    const std::optional<Parcel>   parcel = from ? ParcelOf(id, from) : std::nullopt;
    return Landed{id, from, parcel ? std::span<const std::uint32_t>(&At(parcel->giver, parcel->slot * kParcelWords), kCells) : std::span<const std::uint32_t>()};
}

// What a player who quit left open: its asks and those asked of it are over, the takes that were its to decide too, and an item of its own that goes back
// is in its bag again, for it or for whoever takes from it. On every copy, in every group.
static void QuitStep(PlayerNo player) {
    TakesOver(g_between, player, InPlace);
    for (PlayerNo asker : AllPlayers()) {
        if (asker == player || PlayerIn(At(asker, kAskOf)) == player) {
            At(asker, kAskId) = 0;
        }
        At(player, kAnswersAt + asker.row()) = 0;
        At(player, kTakenAt + asker.row()) = 0;
    }
    for (int slot = 0; slot < kParcels; ++slot) {
        if (const std::optional<Parcel> parcel = ParcelAt(player, slot); parcel && GoesBack(*parcel)) {
            Back(player, parcel->id);
        }
    }
}

void Step() {
    Decide();
    for (PlayerNo player : AllPlayers()) {
        if (Quit(player)) {
            QuitStep(player);
        }
    }
    for (PlayerNo asker : AllPlayers()) {
        const std::optional<Ask> ask = AskOf(asker);
        if (!ask) {
            continue;
        }
        if (!InPlace(ask->of)) {
            continue; // (its own group's to say)
        }
        std::int16_t carried = 0; // (in its owner's hand it is not gone: the question waits for the menu's end)
        std::memcpy(&carried, SessionRow(ask->of).user.hand.data() + offsetof(CGameDataUsed, item_no), sizeof carried);
        if (carried != ask->item_no && !Find(*ask)) {
            Answer(ask->of, asker, End::kGone);
        }
    }
}

std::optional<PlayerAct> ActToAsk(PlayerNo player) {
    const auto waits = [](PlayerNo whose) { return g_words_wait != nullptr && g_words_wait(whose); };
    if (!roster::In(player) || waits(player) || HoldsLanding(player)) {
        return std::nullopt;
    }
    for (int slot = 0; slot < kParcels; ++slot) {
        // (one who quit in another place may have had it land there: its last words, which say so, come apart from its quit)
        if (const std::optional<Parcel> parcel = ParcelAt(player, slot); parcel && GoesBack(*parcel) && (parcel->receipt != End::kNone || !waits(parcel->to))) {
            return ActOf(ActKind::kItemBack, Note{parcel->id});
        }
    }
    for (PlayerNo giver : AllPlayers()) {
        for (int slot = 0; slot < kParcels; ++slot) {
            if (const std::optional<Parcel> parcel = ParcelAt(giver, slot); parcel && parcel->to == player && parcel->receipt == End::kNone) {
                return ActOf(ActKind::kItemLand, Note{parcel->id});
            }
        }
    }
    return std::nullopt;
}

void SetWordsWait(bool (*waits)(PlayerNo player)) {
    g_words_wait = waits;
}

std::uint32_t WordOf(PlayerNo player, int index) {
    return index >= 0 && index < kWords ? At(player, index) : 0;
}

bool WordFits(int index, std::uint32_t word) {
    if (index < 0 || index >= kWords) {
        return false;
    }
    const auto to = [&](bool parcel) { return word == 0 || ((parcel || (word & kToRevive) == 0) && PlayerIn(word) && PlaceIn(word) < PlayerUserData::kPlaces); };
    const auto mark = [&] { return static_cast<int>(Read(word).end) < static_cast<int>(End::kCount); };
    if (index < kReceiptsAt) {
        const int in = index % kParcelWords;
        const int item_no = static_cast<std::int16_t>(word >> 16); // (an item's first four bytes: its family, then its number)
        return in == 0 ? item_no == 0 || IsGameItem(item_no) : in == kTo ? to(true) : in == kId ? word <= kIdMost : true;
    }
    if (index >= kMovedAt) {
        return word <= kIdMost;
    }
    if (index < kAskAt || index >= kAnswersAt) {
        return mark();
    }
    if (index >= kTakeAt) {
        return index == kTakeItem ? word == 0 || (IsGameItem(static_cast<int>(word & 0xFFFF)) && (word >> 16) < PlayerUserData::kPlaces)
                                  : index == kTakeBy ? word == 0 || (word <= 0xFF && PlayerIn(word)) : index != kTakeId || word <= kIdMost;
    }
    const int item_no = static_cast<int>(word & 0xFFFF);
    return index == kAskOf ? to(false) : index == kAskItem ? word == 0 || (IsGameItem(item_no) && (word >> 16) <= 0xFF) : index == kAskId ? word <= kIdMost : true;
}

void PutWord(PlayerNo player, int index, std::uint32_t word) {
    if (!WordFits(index, word)) {
        return;
    }
    const std::optional<std::uint32_t> ended = PutIn(g_between, player, index, word);
    if (index >= kMovedAt) { // (what that decider gave for this take, heard before: over, and the weapon back in this group's copy of its bag)
        const std::optional<PlayerNo> decider = PlayerNo::FromRow(index - kMovedAt);
        if (const std::optional<int> slot = decider ? MovedOff(g_between, *decider, word) : std::nullopt) {
            CGameDataUsed item;
            std::memcpy(static_cast<void *>(&item), &At(*decider, *slot * kParcelWords), sizeof item);
            IntoAway(At(*decider, *slot * kParcelWords + kFrom), item);
        }
        return;
    }
    if (!ended) {
        return;
    }
    // A parcel from a bag that is away: this group's copy of that bag follows (its id is the last word of it told).
    const std::uint32_t from = At(player, index - kId + kFrom);
    const int           slot = index / kParcelWords;
    CGameDataUsed       item;
    std::memcpy(static_cast<void *>(&item), &At(player, index - kId), sizeof item);
    switch (AwayMoveOf(g_between, player, slot, *ended)) {
        case AwayMove::kNone: break;
        case AwayMove::kOut:
            if (!OutOfAway(from, item) && !PlayerOfProfile(from)) { // (its player is back: the weapon may be anywhere, and nothing says it was given twice)
                OnlyOne(player, slot);
            }
            break;
        case AwayMove::kBack: IntoAway(from, item); break;
    }
}

std::vector<unsigned char> Bytes() {
    std::vector<unsigned char> bytes;
    for (const Row &row : g_between) {
        for (const std::uint32_t word : row.words) {
            for (int shift = 0; shift < 32; shift += 8) {
                bytes.push_back(static_cast<unsigned char>(word >> shift));
            }
        }
    }
    return bytes;
}

bool Take(const unsigned char *bytes, std::size_t size, bool put) {
    if (size != static_cast<std::size_t>(kMaxPlayers) * kRowWords * 4) {
        return false;
    }
    Rows rows;
    bool fits = true;
    for (Row &row : rows) {
        for (int i = 0; i < kRowWords; ++i) {
            std::uint32_t word = 0;
            for (int shift = 0; shift < 32; shift += 8) {
                word |= static_cast<std::uint32_t>(*bytes++) << shift;
            }
            row.words[static_cast<std::size_t>(i)] = word;
            fits = fits && (i < kWords ? WordFits(i, word)
                            : i == kNext ? word < kReceipts
                            : i == kGave ? static_cast<int>(Read(word).end) < static_cast<int>(End::kCount)
                            : i == kLandedId ? word <= kIdMost
                                             : word <= static_cast<std::uint32_t>(kMaxPlayers));
        }
    }
    if (fits && put) {
        g_between = rows;
    }
    return fits;
}

std::vector<OnItsWay> OnTheirWay() {
    std::vector<OnItsWay> parcels;
    for (PlayerNo giver : AllPlayers()) {
        for (int slot = 0; slot < kParcels; ++slot) {
            if (const std::optional<Parcel> parcel = ParcelAt(giver, slot); parcel && parcel->receipt != End::kGiven) {
                const bool revives = (At(giver, slot * kParcelWords + kTo) & kToRevive) != 0; // (used on nobody yet: its giver's, in a save)
                parcels.push_back(OnItsWay{giver, revives ? giver : parcel->to, At(giver, slot * kParcelWords + kFrom), &At(giver, slot * kParcelWords)});
            }
        }
    }
    return parcels;
}

bool PutInGame(CGameDataUsed &item, bool overflow) {
    return PutInBag(item, -1, overflow);
}

namespace {
// What waits as its row's words, and the id every group names it by: of its bytes, its profile and its number among those alike.
struct Waiting {
    std::array<std::uint32_t, kCells> cells{};
    std::uint32_t                     id = 0;
};
Waiting WaitingOf(PlayerNo player, std::span<const unsigned char> item, std::optional<int> alike) {
    Waiting waiting;
    std::memcpy(waiting.cells.data(), item.data(), std::min(item.size(), sizeof waiting.cells));
    const auto &profile = SessionRow(player).user.profile;
    const auto  id = [&](int number) {
        state::Sum sum;
        sum.Bytes(profile.data(), profile.size());
        sum.Bytes(waiting.cells.data(), sizeof waiting.cells);
        sum.Bytes(&number, sizeof number);
        return static_cast<std::uint32_t>(sum.value() % kIdMost) + 1;
    };
    int number = alike.value_or(0);
    while (!alike && ParcelOf(id(number), player)) {
        ++number;
    }
    waiting.id = id(number);
    return waiting;
}
} // namespace

bool Waits(PlayerNo player, std::span<const unsigned char> item, std::optional<int> alike) {
    const Waiting waiting = WaitingOf(player, item, alike);
    return WaitsInBag(g_between, player, waiting.cells, waiting.id);
}

void WaitsElse(PlayerNo player, std::span<const unsigned char> item, const std::function<void()> &keep) {
    const Waiting waiting = WaitingOf(player, item, std::nullopt);
    WaitsElse(g_between, player, waiting.cells, waiting.id, [&](const auto &) { keep(); });
}

Returned GiveBack(PlayerNo player, CGameDataUsed &item, std::uint32_t id) {
    if (!HoldsLanding(player) && Put(player, item, -1, true)) {
        return Returned::kIn;
    }
    const std::optional<int> slot = FreeSlot(player);
    if (!slot) {
        return Returned::kNo;
    }
    Open(player, *slot, player, 0, id, item);
    Receipt(player, id, End::kFull);
    return Returned::kOwed;
}

std::vector<std::array<std::uint32_t, kCells>> Reseat(PlayerNo seat, std::optional<PlayerNo> now) {
    return ReseatIn(g_between, seat, now);
}

void Forget() {
    for (Row &row : g_between) {
        row = Row{};
    }
}

void Start() {
    state::AddPlayerPart("items", ItemsPart);
}

void ResetPlayer(PlayerNo player) {
    g_between[static_cast<std::size_t>(player.row())] = Row{};
}

} // namespace coop::between
