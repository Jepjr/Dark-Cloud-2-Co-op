// items_words.hpp: the rows of what goes between players' bags, and what a word heard, a seat's new owner and a quit do to them (s10-items-edges).
// Jep, 2026-12-23. The items themselves and the bags are items_between.cpp's. DC1's answer: DCO-788, an item sent has an id that names it whole, whoever
// it goes to. Who decides a take is DC2's alone (DC1 has no bag of a player who is away); one copy decides, as DC1's rule is (design-principles B4).
// Game-free and header-only: players-selftest.cpp puts two groups' rows and the words between them through it.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/items_between.hpp"

namespace coop::between {

// A player's words, in the order they are told: each parcel's item, then whose it is to be and its id (last: with the id here the rest is);
// its receipts; its ask, the id last; its take, the id last; its answer to each asker; its takes that went on
// to another decider. After them what every copy of the group works out alike, never told.
inline constexpr int kTo = kCells, kFrom = kCells + 1, kId = kCells + 2; // in a parcel: the receiver's number, and the place on its board plus one from 0x100 up;
                                                                           // the profile it came from, away (0: its giver gave it)
inline constexpr std::uint32_t kToRevive = 1u << 16; // ... and in kTo: a Resurrection Powder used on that player where it lies, never laid into its bag
inline constexpr int kReceiptsAt = kParcels * kParcelWords;
inline constexpr int kAskAt = kReceiptsAt + kReceipts;
inline constexpr int kAskOf = kAskAt, kAskItem = kAskAt + 1, kAskSum = kAskAt + 2, kAskId = kAskAt + 4; // (of: as kTo; item: its number, the count above)
inline constexpr int kTakeAt = kAskAt + kAskWords;
inline constexpr int kTakeFrom = kTakeAt, kTakeItem = kTakeAt + 1, kTakeSum = kTakeAt + 2; // (its number, its place above)
inline constexpr int kTakeBy = kTakeAt + 4, kTakeId = kTakeAt + 5;                         // the number of the one player who decides it
inline constexpr int kAnswersAt = kTakeAt + kTakeWords, kTakenAt = kAnswersAt + kMaxPlayers; // (what it decided of each taker's take)
inline constexpr int kMovedAt = kTakenAt + kMaxPlayers; // by decider: the id of the player's take that is that one's to decide no more (TakeMoves)
inline constexpr int kNext = kWords, kGave = kWords + 1, kLandedId = kWords + 2, kLandedFrom = kWords + 3;
inline constexpr int kRowWords = kWords + 4;
static_assert(kTakeId + 1 == kAnswersAt && kMovedAt + kMaxPlayers == kWords);
inline constexpr int kEndBits = 3;
static_assert(static_cast<int>(End::kCount) <= 1 << kEndBits && kIdMost <= 0xFFFF'FFFFu >> kEndBits);

struct Row {
    std::array<std::uint32_t, kRowWords> words{};
};
using Rows = std::array<Row, static_cast<std::size_t>(kMaxPlayers)>;

inline std::uint32_t &WordAt(Rows &rows, PlayerNo player, int index) {
    return rows[static_cast<std::size_t>(player.row())].words[static_cast<std::size_t>(index)];
}
inline std::uint32_t Mark(std::uint32_t id, End end) {
    return id << kEndBits | static_cast<std::uint32_t>(end);
}
inline Ended Read(std::uint32_t mark) {
    return Ended{mark >> kEndBits, static_cast<End>(mark & ((1u << kEndBits) - 1))};
}
inline std::optional<PlayerNo> PlayerIn(std::uint32_t where) {
    return PlayerNo::FromRow(static_cast<int>(where & 0xFF) - 1);
}

// A receipt of the receiver's for the parcel, or none yet.
inline End ReceiptOf(Rows &rows, PlayerNo receiver, std::uint32_t id) {
    for (int i = 0; i < kReceipts; ++i) {
        if (const Ended one = Read(WordAt(rows, receiver, kReceiptsAt + i)); one.id == id && one.end != End::kNone) {
            return one.end;
        }
    }
    return End::kNone;
}
// A receipt that sends the parcel back: no room there, or the player it was to get up lies down no more.
inline bool NotTaken(End receipt) {
    return receipt == End::kFull || receipt == End::kUp;
}
struct Parcel {
    PlayerNo      giver;
    int           slot = 0;
    PlayerNo      to;
    std::uint32_t id = 0;
    End           receipt = End::kNone;
};
inline std::optional<Parcel> ParcelAt(Rows &rows, PlayerNo giver, int slot) {
    const std::uint32_t           id = WordAt(rows, giver, slot * kParcelWords + kId);
    const std::optional<PlayerNo> to = PlayerIn(WordAt(rows, giver, slot * kParcelWords + kTo));
    return id != 0 && to ? std::optional<Parcel>(Parcel{giver, slot, *to, id, ReceiptOf(rows, *to, id)}) : std::nullopt;
}

inline std::optional<Parcel> ParcelOfId(Rows &rows, std::uint32_t id, std::optional<PlayerNo> giver = std::nullopt) {
    for (PlayerNo player : AllPlayers()) {
        for (int slot = 0; id != 0 && (!giver || *giver == player) && slot < kParcels; ++slot) {
            if (const std::optional<Parcel> parcel = ParcelAt(rows, player, slot); parcel && parcel->id == id) {
                return parcel;
            }
        }
    }
    return std::nullopt;
}
// A place for one more parcel of the giver's: one never used, else one that landed; nothing: all are on their way.
inline std::optional<int> FreeSlotOf(Rows &rows, PlayerNo giver) {
    std::optional<int> landed;
    for (int slot = 0; slot < kParcels; ++slot) {
        const std::optional<Parcel> parcel = ParcelAt(rows, giver, slot);
        if (!parcel) {
            return slot;
        }
        landed = !landed && parcel->receipt == End::kGiven ? slot : landed;
    }
    return landed;
}
inline void ReceiptIn(Rows &rows, PlayerNo receiver, std::uint32_t id, End end) {
    for (int tries = 0; tries < kReceipts; ++tries) { // (the oldest whose parcel is there no more)
        std::uint32_t &next = WordAt(rows, receiver, kNext);
        std::uint32_t &one = WordAt(rows, receiver, kReceiptsAt + static_cast<int>(next % kReceipts));
        next = (next + 1) % kReceipts;
        const std::optional<Parcel> parcel = ParcelOfId(rows, Read(one).id);
        if (!parcel || parcel->to != receiver) {
            one = Mark(id, end);
            return;
        }
    }
}

// A word of the player's heard. A parcel's id changed: the one it had (the caller sees to an away bag's copy here).
inline std::optional<std::uint32_t> PutIn(Rows &rows, PlayerNo player, int index, std::uint32_t word) {
    const std::uint32_t was = std::exchange(WordAt(rows, player, index), word);
    if (index >= kReceiptsAt || was == word) {
        return std::nullopt;
    }
    const int in = index % kParcelWords;
    if (in == kId) {
        return was;
    }
    // A new item over one that landed: the old one's id is not its name, and its own comes last. Not for the receiver alone: a seat that changed its
    // profile has the same item, under the same id, go to another, so that id is never told again.
    if (in != kTo) {
        WordAt(rows, player, index - in + kId) = 0;
    }
    return std::nullopt;
}

// The seat is another profile's from now on: the parcels on their way to it go to `now`, its profile's new seat; with none their items are left to the
// caller, and the parcels are over.
inline std::vector<std::array<std::uint32_t, kCells>> ReseatIn(Rows &rows, PlayerNo seat, std::optional<PlayerNo> now) {
    std::vector<std::array<std::uint32_t, kCells>> left;
    for (PlayerNo giver : AllPlayers()) {
        for (int slot = 0; slot < kParcels; ++slot) {
            const std::optional<Parcel> parcel = ParcelAt(rows, giver, slot);
            if (parcel && parcel->receipt == End::kFull && parcel->giver == seat && parcel->to == seat) { // (its own thing, owed till there is room: its profile's)
                std::copy_n(&WordAt(rows, giver, slot * kParcelWords), kCells, left.emplace_back().begin());
                WordAt(rows, giver, slot * kParcelWords + kId) = 0;
                continue;
            }
            if (!parcel || parcel->to != seat || NotTaken(parcel->receipt)) {
                continue;
            }
            if (parcel->receipt == End::kNone && now) {
                WordAt(rows, giver, slot * kParcelWords + kTo) = static_cast<std::uint32_t>(now->number()) | (WordAt(rows, giver, slot * kParcelWords + kTo) & kToRevive); // (no place of its own on that board)
                continue;
            }
            if (parcel->receipt == End::kNone) {
                std::copy_n(&WordAt(rows, giver, slot * kParcelWords), kCells, left.emplace_back().begin());
            } else { // (it landed: it is of no away bag any more, told before the id, so no group takes the id's end for its way back)
                WordAt(rows, giver, slot * kParcelWords + kFrom) = 0;
            }
            WordAt(rows, giver, slot * kParcelWords + kId) = 0;
        }
    }
    return left;
}

// A thing that waits for a profile whose bag had no place for it, as the profile gets a seat: the player's own from then on, a parcel to itself that found no
// room, so its own copy asks for its landing till a place is free (items_between.cpp Back). THE RULE: every group makes it so in the same step that gives that
// seat its profile's bag; the group the player stands in lands it, and the others hear so in the player's words, as they hear its bag. True: it is the
// player's (or was already); false: four are on their way, it goes on waiting.
inline bool WaitsInBag(Rows &rows, PlayerNo player, const std::array<std::uint32_t, kCells> &item, std::uint32_t id) {
    if (ParcelOfId(rows, id, player)) {
        return true;
    }
    const std::optional<int> slot = FreeSlotOf(rows, player);
    if (!slot) {
        return false;
    }
    const int at = *slot * kParcelWords;
    std::copy(item.begin(), item.end(), &WordAt(rows, player, at));
    WordAt(rows, player, at + kTo) = static_cast<std::uint32_t>(player.number()); // (no place of its own on the board)
    WordAt(rows, player, at + kFrom) = 0;
    WordAt(rows, player, at + kId) = id;
    ReceiptIn(rows, player, id, End::kFull);
    return true;
}

// As WaitsInBag, and one that finds four on their way is handed to keep (bags.cpp: with the save's waiting items): never dropped.
template <class Keep>
void WaitsElse(Rows &rows, PlayerNo player, const std::array<std::uint32_t, kCells> &item, std::uint32_t id, const Keep &keep) {
    if (!WaitsInBag(rows, player, item, id)) {
        keep(item);
    }
}

// Whether the take of this id is that player's to decide no more: its taker's group had it gone, and named another (TakeMoves). What it decided all the same,
// where it played on by itself, counts nowhere.
inline bool MovedFrom(Rows &rows, PlayerNo decider, std::uint32_t id) {
    for (PlayerNo taker : AllPlayers()) {
        if (id != 0 && WordAt(rows, taker, kMovedAt + decider.row()) == id) {
            return true;
        }
    }
    return false;
}
// Whether another player than this one gave the weapon of the take of this id: it is out of the away bag by that one's word.
inline bool GivenByAnother(Rows &rows, PlayerNo giver, std::uint32_t id) {
    for (PlayerNo also : AllPlayers()) {
        if (id == 0 || also == giver || MovedFrom(rows, also, id)) {
            continue;
        }
        for (PlayerNo taker : AllPlayers()) {
            if (const Ended one = Read(WordAt(rows, also, kTakenAt + taker.row())); one.id == id && one.end == End::kGiven) {
                return true;
            }
        }
        for (int i = 0; i < kParcels; ++i) {
            if (WordAt(rows, also, i * kParcelWords + kId) == id && WordAt(rows, also, i * kParcelWords + kFrom) != 0) {
                return true;
            }
        }
    }
    return false;
}

// What a word heard, now in the rows, does to this group's copy of the away bag its parcel is from: nothing, the item leaves it, or it is back in it (its
// parcel is over and it had not landed). A parcel by one whose take it is no more is over here, the bag as it was. ended: the id the parcel had (PutIn).
enum class AwayMove : std::uint8_t { kNone, kOut, kBack };
inline AwayMove AwayMoveOf(Rows &rows, PlayerNo giver, int slot, std::uint32_t ended) {
    std::uint32_t &id = WordAt(rows, giver, slot * kParcelWords + kId);
    if (WordAt(rows, giver, slot * kParcelWords + kFrom) == 0) {
        return AwayMove::kNone;
    }
    if (MovedFrom(rows, giver, id)) {
        id = 0;
        return AwayMove::kNone;
    }
    if (GivenByAnother(rows, giver, id != 0 ? id : ended)) {
        return AwayMove::kNone;
    }
    return id != 0 ? AwayMove::kOut : AwayMove::kBack;
}
// The word heard that the take of this id is the decider's no more: a parcel of its for that take, heard before this, is over. Its place, if its weapon is to go
// back into the away bag here (nobody else gave it).
inline std::optional<int> MovedOff(Rows &rows, PlayerNo decider, std::uint32_t id) {
    for (int slot = 0; id != 0 && slot < kParcels; ++slot) {
        std::uint32_t &had = WordAt(rows, decider, slot * kParcelWords + kId);
        if (had == id && WordAt(rows, decider, slot * kParcelWords + kFrom) != 0 && MovedFrom(rows, decider, id)) {
            had = 0;
            return GivenByAnother(rows, decider, id) ? std::nullopt : std::optional<int>(slot);
        }
    }
    return std::nullopt;
}

// One weapon of an away bag given twice: two groups decided takes of it before either heard of the decision of the other (a lower player came in, or a decider quit, as
// words were on their way). Asked where this parcel's item is in the away bag no more. The parcel of the two that does not stand, alike in every group: the higher giver's.
inline std::optional<Parcel> GivenTwice(Rows &rows, PlayerNo giver, int slot) {
    const std::optional<Parcel> one = ParcelAt(rows, giver, slot);
    const std::uint32_t *const  words = &WordAt(rows, giver, slot * kParcelWords);
    for (PlayerNo also : AllPlayers()) {
        for (int i = 0; one && words[kFrom] != 0 && also != giver && i < kParcels; ++i) {
            const std::uint32_t *const theirs = &WordAt(rows, also, i * kParcelWords);
            if (const std::optional<Parcel> two = ParcelAt(rows, also, i); two && two->id != one->id && theirs[kFrom] == words[kFrom] && std::equal(words, words + kCells, theirs)) {
                return also.number() > giver.number() ? two : one;
            }
        }
    }
    return std::nullopt;
}
// That parcel is over, with nothing back to the away bag.
inline void ParcelVoid(Rows &rows, const Parcel &parcel) {
    WordAt(rows, parcel.giver, parcel.slot * kParcelWords + kFrom) = 0;
    WordAt(rows, parcel.giver, parcel.slot * kParcelWords + kId) = 0;
}

// How the player's take ended, by who may still decide it; nothing: it has no answer yet.
inline Ended TakeEndedIn(Rows &rows, PlayerNo taker) {
    const std::uint32_t id = WordAt(rows, taker, kTakeId);
    for (PlayerNo player : AllPlayers()) {
        if (const Ended ended = Read(WordAt(rows, player, kTakenAt + taker.row())); id != 0 && ended.id == id && !MovedFrom(rows, player, id)) {
            return ended;
        }
    }
    return Ended{};
}
// Who decides the player's take: the one it named, whoever is the lowest by now. In the
// few frames its words are on their way a lower player may come in, whose group has not heard what was decided. Nobody: no take, or none named.
inline std::optional<PlayerNo> DeciderOf(Rows &rows, PlayerNo taker) {
    if (WordAt(rows, taker, kTakeId) == 0) {
        return std::nullopt;
    }
    return PlayerIn(WordAt(rows, taker, kTakeBy));
}
// Whom the player's take names: the lowest in (in: as the taker's group knows it) who was never gone with a take of this player's. So the word at kMovedAt is written
// once for a taker and a decider, and an old decision is void however late it is heard. There is always one: the taker is in its own group.
template <class In>
std::optional<PlayerNo> DeciderFor(Rows &rows, PlayerNo taker, const In &in) {
    for (PlayerNo player : AllPlayers()) {
        if (in(player) && WordAt(rows, taker, kMovedAt + player.row()) == 0) {
            return player;
        }
    }
    return std::nullopt;
}
// In the taker's own group, once a tick: the one it named is gone without a word that it quit, and no answer of its is here. The take, under the same id, is
// another's (DeciderFor). The one gone may have decided it, where nobody heard it, and may come back with
// that: the word at kMovedAt, told with the new name, says in every group that it counts no more. Who decides now; nothing: the take stands as it was.
template <class In>
std::optional<PlayerNo> TakeMoves(Rows &rows, PlayerNo taker, const In &in) {
    const std::uint32_t           id = WordAt(rows, taker, kTakeId);
    const std::optional<PlayerNo> by = PlayerIn(WordAt(rows, taker, kTakeBy));
    if (id == 0 || !by || in(*by) || TakeEndedIn(rows, taker).id != 0) {
        return std::nullopt;
    }
    const std::optional<PlayerNo> now = DeciderFor(rows, taker, in);
    if (now) {
        WordAt(rows, taker, kMovedAt + by->row()) = id;
        WordAt(rows, taker, kTakeBy) = static_cast<std::uint32_t>(now->number());
    }
    return now;
}
// The player quit: its own take is over, and so is each that was its to decide, answered or not (asked anew it names another; what it gave is a parcel by now).
// Those only in the group their taker is in (here), whose word it is: another group may not have heard yet that the take went on to another.
template <class Here>
void TakesOver(Rows &rows, PlayerNo quit, const Here &here) {
    for (PlayerNo taker : AllPlayers()) {
        if (taker == quit || (here(taker) && PlayerIn(WordAt(rows, taker, kTakeBy)) == quit)) {
            WordAt(rows, taker, kTakeId) = 0;
        }
    }
}

} // namespace coop::between
