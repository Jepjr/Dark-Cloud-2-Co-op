// gear_settle.hpp: what a yes heard late does to the asker's bag (s9-trade-gear; players trade_gear.cpp does it). Jep, 2026-12-26.
// The hero given goes as it was at the ask: what the asker moved between its bag and the hero after that is in the bag and not on the hero.
// (Only where the asker was free to: trade_gear.hpp.) From three looks (the places worn as the asker left them, the same as at the ask: told,
// and the bag now against the bag at the ask) comes what the bag gives and takes, so that each piece is once in the world:
// - a piece the told hero wears and the asker had taken off goes out of the bag: the very one, else one of its kind come into the bag since the
//   ask. None there (given away, sold, used): the bag is left alone.
// - a piece the asker had put on and the told hero does not wear goes back into the bag.
// - a piece that only changed its place, or only wore or gained, is no move.
// Game-free: players-selftest.
#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

#include "coop/players/player_table.hpp"

namespace coop::gear {

struct Piece {
    int           no = 0;  // the item's number (0: nothing there)
    std::uint64_t sum = 0; // of its bytes
};
struct Moves {
    std::vector<int> out;  // places of the bag to empty
    std::vector<int> back; // places as the asker left them whose piece goes into the bag
};

inline Moves MovesOf(std::span<const Piece> left, std::span<const Piece> told, std::span<const Piece> bag, std::span<const std::uint64_t> bag_was) {
    Moves             moves;
    std::vector<bool> left_done(left.size()), told_done(told.size()), bag_taken(bag.size());
    for (std::size_t i = 0; i < left.size(); ++i) {
        left_done[i] = left[i].no <= 0;
    }
    for (std::size_t i = 0; i < told.size(); ++i) {
        told_done[i] = told[i].no <= 0;
    }
    const auto pair = [&](auto same) {
        for (std::size_t i = 0; i < told.size(); ++i) {
            for (std::size_t j = 0; j < left.size() && !told_done[i]; ++j) {
                if (!left_done[j] && same(i, j)) {
                    told_done[i] = left_done[j] = true;
                }
            }
        }
    };
    pair([&](std::size_t i, std::size_t j) { return i == j && told[i].no == left[j].no && told[i].sum == left[j].sum; });
    pair([&](std::size_t i, std::size_t j) { return told[i].no == left[j].no && told[i].sum == left[j].sum; });
    // Come into the bag since the ask: more of these very bytes there than then.
    const auto come = [&](std::size_t at) {
        return bag[at].no > 0 && !bag_taken[at] &&
               std::count_if(bag.begin(), bag.end(), [&](const Piece &one) { return one.no > 0 && one.sum == bag[at].sum; }) > std::ranges::count(bag_was, bag[at].sum);
    };
    const auto taken_off = [&](auto same) {
        for (std::size_t i = 0; i < told.size(); ++i) {
            for (std::size_t at = 0; at < bag.size() && !told_done[i]; ++at) {
                if (same(i, bag[at]) && come(at)) {
                    told_done[i] = bag_taken[at] = true;
                    moves.out.push_back(static_cast<int>(at));
                }
            }
        }
    };
    taken_off([&](std::size_t i, const Piece &one) { return one.no == told[i].no && one.sum == told[i].sum; });
    pair([&](std::size_t i, std::size_t j) { return i == j && told[i].no == left[j].no; }); // (the same piece: it wore, or gained)
    pair([&](std::size_t i, std::size_t j) { return told[i].no == left[j].no; });
    taken_off([&](std::size_t i, const Piece &one) { return one.no == told[i].no; });
    for (std::size_t j = 0; j < left.size(); ++j) {
        if (!left_done[j]) {
            moves.back.push_back(static_cast<int>(j));
        }
    }
    return moves;
}

// Whether an act names a place a hero wears something in: gear moved, spent, sold or built up there (trade.hpp GearStays). A landing names none: it
// finds the bag instead (acts.cpp Land).
inline bool OnHero(const ActPlace &place) {
    return place.kind == ActPlaceKind::kEquip || place.kind == ActPlaceKind::kActiveItem || place.kind == ActPlaceKind::kRoboPart;
}
inline bool MovesGear(const PlayerAct &act) {
    return OnHero(act.a) || OnHero(act.b) || OnHero(act.c);
}

} // namespace coop::gear
