// arena_pin.cpp: where each arena lies (s8-raw-copy; DC1's K006 ArenaPinLayout and K008 ArenaMemoryMapAt, ours here: no state goes
// in an upstream file). Jep, 2026-12-15. An owner's block is mapped at a 256 MiB place between 16 and 80 TiB picked by a hash of the
// owner's offset in the exe, so two copies of one build hold every arena at one address whatever order they carved them in. An
// owner inside a pinned block (an arena's head held by another arena) is as fixed as one in the exe. A taken place: the next of
// eight; a copy whose block then lies elsewhere than the taken set's is refused at the put.
#include <cstddef>
#include <cstdint>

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

} // namespace

bool coop::state::InPinPlaces(const void *at) {
    return reinterpret_cast<std::uintptr_t>(at) - kPinBase < kPinPlaces * kPinPlace;
}

int CoopSeamArenaMap(const void *owner, std::size_t bytes, std::size_t lead, ArenaMemory *memory) {
    const std::uintptr_t offset = reinterpret_cast<std::uintptr_t>(owner) - coop::state::ImageBase();
    if (offset < coop::state::ImageBytes() || coop::state::InPinPlaces(owner)) {
        // The usable bytes begin at the place's start, the slack before the guard page: the base is one address however large the block.
        const std::size_t page = ArenaMemoryPageSize();
        const std::size_t capacity = Up(bytes == 0 ? 64 : bytes, 64);
        const std::size_t before = Up(lead, 64);
        const std::size_t usable = Up(before + capacity, page);
        for (int tried = 0; tried < kPinTries && usable < kPinPlace; ++tried) {
            const std::uintptr_t at = PlaceOf(offset, tried);
            if (coop::state::MapAt(at, usable, page)) {
                auto *map = reinterpret_cast<unsigned char *>(at);
                *memory = {map, usable + page, map + before, capacity, before};
                return 1;
            }
        }
    }
    coop::LogLine("snapshot: an arena block of %zu bytes has no pinned place: its owner %p is in no arena and not in the exe", bytes, owner);
    return 0;
}

int CoopSeamArenaOutgrown(const void *map) {
    return coop::state::InPinPlaces(map) ? 1 : 0;
}
