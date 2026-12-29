// pool_turns.hpp: which slot of the game's texture pool each texture of a body takes as that body is loaded again for a giver's state: the rule
// alone, no game in it (own_textures.cpp does as it says; players-selftest-turns.ipp plays it). Jep, 2026-12-29.
#pragma once

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace coop::state {

// The free slots `now` in the order asked for. A turn whose slot is held (another body lies there still) takes one that is nobody's on the giver's
// copy (`givers`: its slots): a free one the order has not, else the order's last. Were it one of the giver's, two bodies that hold each other's slots
// would only change places, load after load. One of those only where no other is left.
template <typename Slot>
std::vector<Slot> FreeInOrder(const std::vector<Slot> &now, const std::vector<Slot> &order, std::vector<Slot> givers) {
    std::vector<Slot> free = now, named = order, spare;
    std::sort(free.begin(), free.end());
    std::sort(named.begin(), named.end());
    std::sort(givers.begin(), givers.end());
    const auto in = [](const std::vector<Slot> &sorted, Slot slot) { return std::binary_search(sorted.begin(), sorted.end(), slot); };
    std::copy_if(now.begin(), now.end(), std::back_inserter(spare), [&](Slot slot) { return !in(named, slot); });
    const auto theirs = std::stable_partition(spare.begin(), spare.end(), [&](Slot slot) { return !in(givers, slot); });

    std::vector<std::optional<Slot>> turns; // (none: held)
    for (Slot slot : order) {
        turns.push_back(in(free, slot) ? std::optional<Slot>(slot) : std::nullopt);
    }
    auto        next = spare.begin();
    std::size_t last = turns.size(); // (the turns from here on are looked through)
    for (std::size_t turn = 0; turn < turns.size(); ++turn) {
        if (turns[turn]) {
            continue;
        }
        if (next != theirs) {
            turns[turn] = *next++;
            continue;
        }
        while (last > turn + 1 && (!turns[last - 1] || in(givers, *turns[last - 1]))) {
            --last;
        }
        if (last > turn + 1) {
            turns[turn] = std::exchange(turns[--last], std::nullopt);
        }
    }
    std::vector<Slot> out;
    for (const std::optional<Slot> &slot : turns) {
        if (slot) {
            out.push_back(*slot);
        } else if (next != spare.end()) {
            out.push_back(*next++);
        }
    }
    out.insert(out.end(), next, spare.end());
    return out;
}

// The order that gives each texture its slot: `placed` says, for each, the slot it took of `order` and the one it is to have.
template <typename Slot>
std::vector<Slot> OrderFor(const std::vector<Slot> &order, const std::vector<std::pair<Slot, Slot>> &placed) {
    std::vector<Slot> out = order;
    for (const auto &[took, wanted] : placed) {
        const auto turn = std::find(order.begin(), order.end(), took); // (entered as the pool's n-th)
        if (turn == order.end()) {
            continue;
        }
        if (const auto slot = std::find(out.begin(), out.end(), wanted); slot != out.end()) {
            std::iter_swap(out.begin() + (turn - order.begin()), slot);
        } else { // (another body's still: free once that one lies in its own slots)
            out[static_cast<std::size_t>(turn - order.begin())] = wanted;
        }
    }
    return out;
}

} // namespace coop::state
