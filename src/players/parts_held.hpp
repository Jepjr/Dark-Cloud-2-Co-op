// parts_held.hpp: whose the parts in the builders' hands are (georama_own.cpp). Jep, 2026-12-29.
// The game counts a part as used when it goes down, so with one editor the stock is the hand's. With a builder each, a part in hand is that
// builder's: the others count it as gone (DC1's Reserve and ReserveBuildersHeld, coop_georama_own.cpp:536-588). Plain numbers, so the fast test runs these lines.
#pragma once

#include <algorithm>
#include <array>
#include <type_traits>

#include "coop/core/player_types.hpp"

namespace coop {

// What a builder has in hand: the part's number and 1 (0: none), and since when: its place among the hands, the first to take one the lowest
// (0 with a part: it was away, so it comes after everyone). Each part put down is a new taking of the next.
struct PartInHand {
    int part = 0;
    int order = 0;
};
static_assert(std::is_trivially_copyable_v<PartInHand>);
using Hands = std::array<PartInHand, kMaxPlayers>; // (by row; of a player who builds nothing here: none)

// How many of the part the player may put down, of the free ones (those in stock the town still takes): all but what the others hold. The one in
// its own hand is its own, and no other hand takes it; only when fewer are free than hands hold do the last to take one go without.
inline int MayPut(const Hands &hands, PlayerNo player, int part, int free) {
    const PartInHand &own = hands[static_cast<std::size_t>(player.row())];
    const bool        holds = own.part == part + 1;
    int               beside = 0, before = 0;
    for (PlayerNo each : AllPlayers()) {
        const PartInHand &hand = hands[static_cast<std::size_t>(each.row())];
        if (each == player || hand.part != part + 1) {
            continue;
        }
        ++beside;
        const bool first = hand.order == own.order ? each.row() < player.row() : own.order == 0 || (hand.order != 0 && hand.order < own.order);
        before += first ? 1 : 0;
    }
    return std::max(free - beside, holds && before < free ? 1 : 0);
}

// The player's hand after a step of its editor, which left it with the part (-1: none) of which so many are free now; put: the step put one
// down, so what is in hand is the next one. None free for it: its hand is empty, as the game's is when the stock is out.
inline PartInHand HandAfter(Hands hands, PlayerNo player, int part, bool put, int free) {
    PartInHand &own = hands[static_cast<std::size_t>(player.row())];
    if (part < 0) {
        return PartInHand{};
    }
    if (own.part != part + 1 || own.order == 0 || put) {
        int last = 0;
        for (PlayerNo each : AllPlayers()) {
            const PartInHand &hand = hands[static_cast<std::size_t>(each.row())];
            last = each != player && hand.part != 0 ? std::max(last, hand.order) : last;
        }
        own = PartInHand{part + 1, last + 1};
    }
    return MayPut(hands, player, part, free) > 0 ? own : PartInHand{};
}

} // namespace coop
