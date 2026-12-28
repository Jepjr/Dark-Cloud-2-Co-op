// arena_pin.cpp: where each arena lies (s8-raw-copy; DC1's K006 ArenaPinLayout and K008 ArenaMemoryMapAt, ours here: no state goes
// in an upstream file). Jep, 2026-12-15. An owner's block is mapped at a 256 MiB place between 16 and 80 TiB picked by a hash of the
// owner's offset in the exe, so two copies of one build hold every arena at one address whatever order they carved them in. An
// owner inside a pinned block (an arena's head held by another arena) is as fixed as one in the exe. A taken place: the next of
// eight; a copy whose block then lies elsewhere than the taken set's is refused at the put.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/arena_pin.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/image.hpp"

namespace {

constexpr std::uintptr_t kPinBase = std::uintptr_t{1} << 44;
constexpr std::uintptr_t kPinPlace = std::uintptr_t{1} << 28;
constexpr std::uint64_t  kPinPlaces = (std::uint64_t{64} << 40) / kPinPlace;
constexpr int            kPinTries = 8;

std::uintptr_t PlaceOf(std::uintptr_t offset, int tried) {
    std::uint64_t x = (offset ^ (static_cast<std::uint64_t>(tried) << 52)) + 0x9e3779b97f4a7c15ull; // splitmix64
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    x ^= x >> 31;
    return kPinBase + static_cast<std::uintptr_t>(x % kPinPlaces) * kPinPlace;
}

std::size_t Up(std::size_t value, std::size_t to) {
    return (value + to - 1) / to * to;
}

// The usable bytes begin at the place's start, the slack before the guard page: the base is one address however large the block.
struct Extent {
    std::size_t capacity, before, usable;
    Extent(std::size_t bytes, std::size_t lead, std::size_t page) : capacity(Up(bytes == 0 ? 64 : bytes, 64)), before(Up(lead, 64)), usable(Up(before + capacity, page)) {}
};

// The first of the owner's places that takes the block; 0: none, or its owner is in no arena and not in the exe.
template <typename Takes>
std::uintptr_t FirstPlace(std::uintptr_t owner, const Extent &extent, Takes takes) {
    const std::uintptr_t offset = owner - coop::state::ImageBase();
    if (offset < coop::state::ImageBytes() || coop::state::InPinPlaces(reinterpret_cast<const void *>(owner))) {
        for (int tried = 0; tried < kPinTries && extent.usable < kPinPlace; ++tried) {
            if (const std::uintptr_t at = PlaceOf(offset, tried); takes(at)) {
                return at;
            }
        }
    }
    return 0;
}

} // namespace

bool coop::state::InPinPlaces(const void *at) {
    return reinterpret_cast<std::uintptr_t>(at) - kPinBase < kPinPlaces * kPinPlace;
}

bool coop::state::PinPlaceFor(std::uintptr_t owner, std::size_t bytes, std::size_t lead, std::uintptr_t held, const std::vector<std::uintptr_t> &taken, PinBlock &out) {
    const std::size_t    page = ArenaMemoryPageSize();
    const Extent         extent(bytes, lead, page);
    const std::uintptr_t at = FirstPlace(owner, extent, [&](std::uintptr_t place) {
        return std::find(taken.begin(), taken.end(), place) == taken.end() && FreeAt(place, extent.usable, page, held);
    });
    out = {at, extent.before + extent.capacity, extent.before};
    return at != 0;
}

int CoopSeamArenaMap(const void *owner, std::size_t bytes, std::size_t lead, ArenaMemory *memory) {
    const std::size_t    page = ArenaMemoryPageSize();
    const Extent         extent(bytes, lead, page);
    const std::uintptr_t at = FirstPlace(reinterpret_cast<std::uintptr_t>(owner), extent, [&](std::uintptr_t place) { return coop::state::MapAt(place, extent.usable, page); });
    if (at != 0) {
        auto *map = reinterpret_cast<unsigned char *>(at);
        *memory = {map, extent.usable + page, map + extent.before, extent.capacity, extent.before};
        return 1;
    }
    coop::LogLine("snapshot: an arena block of %zu bytes has no pinned place: its owner %p is in no arena and not in the exe", bytes, owner);
    return 0;
}

int CoopSeamArenaOutgrown(const void *map) {
    return coop::state::InPinPlaces(map) ? 1 : 0;
}

namespace {
// CONST once the first mode began, before any session: whether its memory is set, and meanwhile the game's word that an extra plays.
struct FirstMode {
    bool set = false;
    int  extra = 0;
};
FirstMode g_first_mode;
} // namespace

// The game begins its main memory past the sub games' record (kSubGameQuads, 80,000 bytes) once the title or an extra ran, and at its very start
// before that. A copy that never saw the title (a second player's game on this PC goes straight to its lobby) had each thing of a place that much
// lower than the copy it joins, and no state of the one went into the other. The game's own lines set it, at every copy's first mode.
void CoopSeamMainMemory(int *extra, int after) {
    if (g_first_mode.set) {
        return;
    }
    if (after == 0) {
        g_first_mode.extra = std::exchange(*extra, 1);
    } else {
        *extra = g_first_mode.extra;
        g_first_mode.set = true;
    }
}
