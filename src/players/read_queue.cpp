// read_queue.cpp: the game's one queue of background reads (read_queue.hpp). Jep, 2026-12-29.
#include "coop/players/read_queue.hpp"

#include <algorithm>
#include <cstddef>

#include "coop/players/game_api.hpp"

namespace coop::reads {
namespace {

// CONST once handed in (HandedIn): the slots of the game's one queue of background reads.
struct ReadSlots {
    std::shared_ptr<dc2::io::FileReadState> *at = nullptr;
    int                                      count = 0;
};
ReadSlots g_read_slots;

} // namespace

void HandedIn(std::shared_ptr<dc2::io::FileReadState> *slots, int count) {
    g_read_slots = ReadSlots{count > 0 ? slots : nullptr, std::max(count, 0)};
}

void Exchange(Queue &its) {
    if (g_read_slots.at != nullptr) {
        its.resize(static_cast<std::size_t>(g_read_slots.count));
        std::swap_ranges(its.begin(), its.end(), g_read_slots.at);
    }
}

void EndAndBack(Queue &its) {
    if (g_read_slots.at != nullptr) {
        InitReadBG();
        Exchange(its);
    }
}

} // namespace coop::reads
