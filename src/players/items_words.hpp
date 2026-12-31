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
// its receipts; its ask, the id last; its take, the id last; its answer to each asker, and to each taker; whose quit it has heard out (kQuitsAt). After them what every copy of the group works out alike, never told.
inline constexpr int kTo = kCells, kFrom = kCells + 1, kId = kCells + 2; // in a parcel: the receiver's number, and the place on its board plus one from 0x100 up;
                                                                           // the profile it came from, away (0: its giver gave it)
inline constexpr std::uint32_t kToRevive = 1u << 16; // ... and in kTo: a Resurrection Powder used on that player where it lies, never laid into its bag
inline constexpr int kReceiptsAt = kParcels * kParcelWords;
inline constexpr int kAskAt = kReceiptsAt + kReceipts;
inline constexpr int kAskOf = kAskAt, kAskItem = kAskAt + 1, kAskSum = kAskAt + 2, kAskId = kAskAt + 4; // (of: as kTo; item: its number, the count above)
inline constexpr int kTakeAt = kAskAt + kAskWords;
inline constexpr int kTakeFrom = kTakeAt, kTakeItem = kTakeAt + 1, kTakeSum = kTakeAt + 2; // (its number, its place above)
inline constexpr int kTakeId = kTakeAt + 4;
inline constexpr int kAnswersAt = kTakeAt + kTakeWords, kTakenAt = kAnswersAt + kMaxPlayers; // (what it decided of each taker's take)
inline constexpr int kQuitsAt = kTakenAt + kMaxPlayers; // (as bits: who quit, with all this player's copy was told of them in its group's record: GoesBackIn)
inline constexpr int kNext = kWords, kGave = kWords + 1, kLandedId = kWords + 2, kLandedFrom = kWords + 3;
inline constexpr int kRowWords = kWords + 4;
static_assert(kTakeId + 1 == kAnswersAt && kQuitsAt + 1 == kWords);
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
// Whether the parcel goes back to its giver: the receiver has no room, or it said it quit. A quit is heard from the quitter's own copy, and what it did last
// may still be told by a player it stood with: an item it landed would be its giver's again, and there twice as those words come. So it goes back once every
// player in the session (`in`; one gone tells nothing more) but the giver has said it lacks no word of who quit (ActToAsk). The giver's copy asks its own
// list as it asks for the item, so with two players nothing is waited for. Read from the rows alone, so alike on every copy of a group.
// DC1's answer: none to follow, its host keeps every bag (DCO-788 names an item by its id, and is followed).
template <class Quit, class In>
bool GoesBackIn(Rows &rows, const Parcel &parcel, const Quit &quit, const In &in) {
    if (NotTaken(parcel.receipt)) {
        return true;
    }
    if (parcel.receipt != End::kNone || !quit(parcel.to)) {
        return false;
    }
    for (PlayerNo player : AllPlayers()) {
        if (player != parcel.giver && player != parcel.to && in(player) && (WordAt(rows, player, kQuitsAt) >> parcel.to.row() & 1u) == 0) {
            return false;
        }
    }
    return true;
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

// What a word heard, now in the rows, does to this group's copy of the away bag its parcel is from: nothing, the item leaves it, or it is back in it (its
// parcel is over and it had not landed).
enum class AwayMove : std::uint8_t { kNone, kOut, kBack };
inline AwayMove AwayMoveOf(Rows &rows, PlayerNo giver, int slot) {
    if (WordAt(rows, giver, slot * kParcelWords + kFrom) == 0) {
        return AwayMove::kNone;
    }
    return WordAt(rows, giver, slot * kParcelWords + kId) != 0 ? AwayMove::kOut : AwayMove::kBack;
}

// Who decides every take of every bag that is away: the session's first player, the host, whose save the bags are in. One for all of them, so two who take
// one weapon in the same moment, wherever they stand, are answered in one order, and the second hears that it is gone. There as long as the session is (a host
// who quits or crashes ends it), so no group needs another; one whose link is cut is waited for, till it is back or the session is over.
// plays: whether the player is in the session, also one gone without a word that it quit.
template <class Plays>
std::optional<PlayerNo> AwayDecider(const Plays &plays) {
    for (PlayerNo player : AllPlayers()) {
        if (plays(player)) {
            return player;
        }
    }
    return std::nullopt;
}
// How the player's take ended, by who decides it; nothing: it has no answer yet.
inline Ended TakeEndedIn(Rows &rows, PlayerNo taker) {
    const std::uint32_t id = WordAt(rows, taker, kTakeId);
    for (PlayerNo player : AllPlayers()) {
        if (const Ended ended = Read(WordAt(rows, player, kTakenAt + taker.row())); id != 0 && ended.id == id) {
            return ended;
        }
    }
    return Ended{};
}

} // namespace coop::between
