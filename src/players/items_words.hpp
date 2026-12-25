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
#include "coop/core/switches.hpp"
#include "coop/players/items_between.hpp"

namespace coop::between {

// A player's words, in the order they are told: each parcel's item, then whose it is to be and its id (last: with the id here the rest is);
// its receipts; its ask, the id last; its take, the id last; its answer to each asker. After them what every copy of the group works out alike, never told.
inline constexpr int kTo = kCells, kFrom = kCells + 1, kId = kCells + 2; // in a parcel: the receiver's number, and the place on its board plus one from 0x100 up;
                                                                           // the profile it came from, away (0: its giver gave it)
inline constexpr int kReceiptsAt = kParcels * kParcelWords;
inline constexpr int kAskAt = kReceiptsAt + kReceipts;
inline constexpr int kAskOf = kAskAt, kAskItem = kAskAt + 1, kAskSum = kAskAt + 2, kAskId = kAskAt + 4; // (of: as kTo; item: its number, the count above)
inline constexpr int kTakeAt = kAskAt + kAskWords;
inline constexpr int kTakeFrom = kTakeAt, kTakeItem = kTakeAt + 1, kTakeSum = kTakeAt + 2; // (its number, its place above)
inline constexpr int kTakeBy = kTakeAt + 4, kTakeId = kTakeAt + 5;                         // the number of the one player who decides it
inline constexpr int kAnswersAt = kTakeAt + kTakeWords, kTakenAt = kAnswersAt + kMaxPlayers; // (what it decided of each taker's take)
inline constexpr int kNext = kWords, kGave = kWords + 1, kLandedId = kWords + 2, kLandedFrom = kWords + 3;
inline constexpr int kRowWords = kWords + 4;
static_assert(kTakeId + 1 == kAnswersAt && kTakenAt + kMaxPlayers == kWords);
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

// A word of the player's heard. True: a parcel's id changed (the caller sees to an away bag's copy here).
inline bool PutIn(Rows &rows, PlayerNo player, int index, std::uint32_t word) {
    const std::uint32_t was = std::exchange(WordAt(rows, player, index), word);
    if (index >= kReceiptsAt || was == word) {
        return false;
    }
    const int in = index % kParcelWords;
    if (in == kId) {
        return true;
    }
    // A new item over one that landed: the old one's id is not its name, and its own comes last. Not for the receiver alone: a seat that changed its
    // profile has the same item, under the same id, go to another, so that id is never told again.
    if (in != kTo || SwitchOn(TestSwitch::kItemsReseatDrops)) {
        WordAt(rows, player, index - in + kId) = 0;
    }
    return false;
}

// The seat is another profile's from now on: the parcels on their way to it go to `now`, its profile's new seat; with none their items are left to the
// caller, and the parcels are over.
inline std::vector<std::array<std::uint32_t, kCells>> ReseatIn(Rows &rows, PlayerNo seat, std::optional<PlayerNo> now) {
    std::vector<std::array<std::uint32_t, kCells>> left;
    for (PlayerNo giver : AllPlayers()) {
        for (int slot = 0; slot < kParcels; ++slot) {
            const std::optional<Parcel> parcel = ParcelAt(rows, giver, slot);
            if (!parcel || parcel->to != seat || parcel->receipt == End::kFull) {
                continue;
            }
            if (parcel->receipt == End::kNone && now) {
                WordAt(rows, giver, slot * kParcelWords + kTo) = static_cast<std::uint32_t>(now->number()); // (no place of its own on that board)
                continue;
            }
            if (parcel->receipt == End::kNone) {
                std::copy_n(&WordAt(rows, giver, slot * kParcelWords), kCells, left.emplace_back().begin());
            } else if (!SwitchOn(TestSwitch::kItemsReseatBack)) { // (it landed: it is of no away bag any more, told before the id, so no group takes the id's end for its way back)
                WordAt(rows, giver, slot * kParcelWords + kFrom) = 0;
            }
            WordAt(rows, giver, slot * kParcelWords + kId) = 0;
        }
    }
    return left;
}

// What a word heard, now in the rows, does to this group's copy of the away bag its parcel is from: nothing, the item leaves it, or it is back in it (its
// parcel is over and it had not landed).
enum class AwayMove : std::uint8_t { kNone, kOut, kBack };
inline AwayMove AwayMoveOf(Rows &rows, PlayerNo giver, int slot) {
    return WordAt(rows, giver, slot * kParcelWords + kFrom) == 0 ? AwayMove::kNone : WordAt(rows, giver, slot * kParcelWords + kId) != 0 ? AwayMove::kOut : AwayMove::kBack;
}

// One weapon of an away bag given twice: two groups decided takes of it before either heard of the decision of the other (a lower player came in, or a decider quit, as
// words were on their way). Asked where this parcel's item is in the away bag no more. The parcel of the two that does not stand, alike in every group: the higher giver's.
inline std::optional<Parcel> GivenTwice(Rows &rows, PlayerNo giver, int slot) {
    const std::optional<Parcel> one = ParcelAt(rows, giver, slot);
    const std::uint32_t *const  words = &WordAt(rows, giver, slot * kParcelWords);
    for (PlayerNo also : AllPlayers()) {
        for (int i = 0; one && words[kFrom] != 0 && also != giver && i < kParcels && !SwitchOn(TestSwitch::kItemsTwiceGiven); ++i) {
            const std::uint32_t *const theirs = &WordAt(rows, also, i * kParcelWords);
            if (const std::optional<Parcel> two = ParcelAt(rows, also, i); two && theirs[kFrom] == words[kFrom] && std::equal(words, words + kCells, theirs)) {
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

// Who decides the player's take: the one it named as it was asked, whoever is the lowest by now (lowest: in the session, as this group knows it). In the
// few frames its words are on their way a lower player may come in, whose group has not heard what was decided. Nobody: no take, or none named.
inline std::optional<PlayerNo> DeciderOf(Rows &rows, PlayerNo taker, std::optional<PlayerNo> lowest) {
    if (WordAt(rows, taker, kTakeId) == 0) {
        return std::nullopt;
    }
    return SwitchOn(TestSwitch::kItemsTakeByLowest) ? lowest : PlayerIn(WordAt(rows, taker, kTakeBy));
}
// The player quit: its own take is over, and so is each that was its to decide, answered or not (asked anew it names another; what it gave is a parcel by now).
inline void TakesOver(Rows &rows, PlayerNo quit) {
    for (PlayerNo taker : AllPlayers()) {
        if (taker == quit || PlayerIn(WordAt(rows, taker, kTakeBy)) == quit) {
            WordAt(rows, taker, kTakeId) = 0;
        }
    }
}

} // namespace coop::between
