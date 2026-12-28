// snapshot.cpp: see snapshot.hpp. Ported from DC1's snapshot.cpp and snapshot_state.cpp. Jep, 2026-12-15.
#include "coop/state/snapshot.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/arena_pin.hpp"
#include "coop/state/image.hpp"
#include "coop/state/mod_values.hpp"
#include "coop/state/own_words.hpp"
#include "coop/state/state_heap.hpp"

using coop::state::ImageBase;
using coop::state::Region;
using coop::state::kArena;
using coop::state::kGlobal;

namespace {

// Each range must lie in a writable section of this image, or the file is refused (a stale file of another build).
// owners: the owners left out themselves whose arenas are state all the same.
bool ReadGlobals(std::vector<Region> &out, std::vector<std::uint64_t> &owners) {
    const std::string file = coop::state::ExeSidePath(".snapregions");
    std::FILE *in = std::fopen(file.c_str(), "r");
    if (in == nullptr) {
        coop::LogLine("snapshot: no state set: could not read %s", file.c_str());
        if (coop::state::ExePathLost()) {
            coop::LogLine("snapshot: this folder's name has letters Windows' language setting lacks, and this Windows is older than 10 version 1903: a friend who drops "
                          "cannot come back and a desync is not repaired. Move the game to a folder named in plain English letters");
        }
        return false;
    }
    char                    line[1024];
    int                     bad = 0;
    while (std::fgets(line, sizeof line, in) != nullptr) {
        char               kind[8] = {}, name[900] = {};
        unsigned long long offset = 0, size = 0;
        if (line[0] == '#' || std::sscanf(line, "%7s %llx %llx %899s", kind, &offset, &size, name) < 3) {
            continue;
        }
        if (std::string(kind).starts_with("menu") || std::string(kind) == "mod") {
            continue; // (the menu's own: players menu_aside.ipp; the mods': ReadFound)
        }
        if (size == 0 || !coop::state::ImageWritable(offset, size)) {
            bad++;
            continue;
        }
        if (std::string(kind) == "arena") {
            owners.push_back(offset);
            continue;
        }
        out.push_back({kGlobal, offset, reinterpret_cast<unsigned char *>(ImageBase() + offset), static_cast<std::size_t>(size), name});
    }
    std::fclose(in);
    if (bad > 0) {
        coop::LogLine("snapshot: no state set: %d ranges in %s lie outside this image's writable sections", bad, file.c_str());
        return false;
    }
    return true;
}

void ReadArenas(std::vector<Region> &out) {
    ArenaForEach(
        [](const void *owner, unsigned char *start, std::size_t lead, std::size_t size, void *context) {
            const std::uint64_t id = reinterpret_cast<std::uintptr_t>(owner) - ImageBase();
            char                name[40];
            std::snprintf(name, sizeof name, "arena+0x%llx", static_cast<unsigned long long>(id));
            static_cast<std::vector<Region> *>(context)->push_back({kArena, id, start, size, name, lead});
        },
        &out);
}

// The arenas of the set: the two named, and each whose owner lies in what is taken already (an arena's head may lie in another arena).
// `left`: of the arenas asked of, those not in it.
void Belong(std::vector<Region> &set, std::vector<Region> &left, const std::vector<std::uint64_t> &owners) {
    for (bool more = true; more;) {
        more = false;
        const coop::state::SetRanges taken(set);
        for (auto it = left.begin(); it != left.end();) {
            if (taken.Holds(ImageBase() + it->id) || std::find(owners.begin(), owners.end(), it->id) != owners.end() || coop::state::StateHeapHolds(it->start + it->lead)) {
                set.push_back(*it);
                it = left.erase(it);
                more = true;
            } else {
                ++it;
            }
        }
    }
}

// The mods' variables the build found (debug\build\modvars.py): "mod <offset> <size> <numbers> <mod>:<name>", numbers as 4x3,2x1.
void ReadFound() {
    std::FILE *in = std::fopen(coop::state::ExeSidePath(".snapregions").c_str(), "r");
    char       line[1024];
    while (in != nullptr && std::fgets(line, sizeof line, in) != nullptr) {
        unsigned long long offset = 0, size = 0;
        char               runs[600] = {}, name[200] = {};
        if (std::sscanf(line, "mod %llx %llx %599s %199s", &offset, &size, runs, name) != 4) {
            continue;
        }
        std::vector<unsigned char> numbers;
        std::size_t                bytes = 0;
        for (const char *at = runs; at != nullptr; at = std::strchr(at, ',') != nullptr ? std::strchr(at, ',') + 1 : nullptr) {
            unsigned one = 0, times = 0;
            if (std::sscanf(at, "%ux%u", &one, &times) != 2 || one == 0 || one > 16 || times > size) {
                bytes = 0;
                break;
            }
            numbers.insert(numbers.end(), times, static_cast<unsigned char>(one));
            bytes += static_cast<std::size_t>(one) * times;
        }
        if (bytes != size || !coop::state::ImageWritable(offset, size)) {
            coop::LogLine("mods: %s: its line in the build's list cannot be read: each PC keeps its own\n", name);
            continue;
        }
        coop::mods::AddFound(name, reinterpret_cast<void *>(ImageBase() + offset), std::move(numbers));
    }
    if (in != nullptr) {
        std::fclose(in);
    }
}

// CONST, lifetime: process. The mod door asks here whether a variable a mod names is the game's (mod_values.hpp GameHoldsBy): once, as the door shuts.
[[maybe_unused]] const bool g_mods_ask = [] {
    coop::mods::FoundBy(ReadFound);
    coop::mods::GameHoldsBy([](const void *at, std::size_t bytes) {
        static const std::vector<Region> globals = [] {
            std::vector<Region>        read;
            std::vector<std::uint64_t> owners;
            ReadGlobals(read, owners);
            return read;
        }();
        const auto *const from = static_cast<const unsigned char *>(at);
        return std::ranges::any_of(globals, [&](const Region &region) { return from < region.start + region.size && region.start < from + bytes; });
    });
    return true;
}();

} // namespace

std::vector<Region> coop::state::SnapshotBlocks() {
    std::vector<Region> all;
    ReadArenas(all);
    return all;
}

bool coop::state::SnapshotTakesIn(std::vector<Region> &set, std::vector<Region> &more) {
    std::vector<Region>        globals;
    std::vector<std::uint64_t> owners;
    if (!more.empty() && ReadGlobals(globals, owners)) {
        Belong(set, more, owners);
    }
    return more.empty();
}

bool coop::state::SnapshotRegions(std::vector<Region> &out) {
    out.clear();
    std::vector<std::uint64_t> owners;
    if (!ReadGlobals(out, owners)) {
        return false;
    }
    std::vector<Region> left = SnapshotBlocks();
    Belong(out, left, owners);
    mods::AddRegions(out); // (other mods' own variables, where no rule of the list took them)
    return true;
}

bool coop::state::SnapshotPinned(const std::vector<Region> &regions) {
    return std::all_of(regions.begin(), regions.end(), [](const Region &region) { return region.kind != kArena || InPinPlaces(region.start); });
}

std::string coop::state::SnapshotLeftOut() {
    std::vector<Region>        set;
    std::vector<std::uint64_t> owners;
    std::string                out;
    if (ReadGlobals(set, owners)) {
        std::vector<Region> left = SnapshotBlocks();
        Belong(set, left, owners);
        for (const Region &region : left) {
            out += (out.empty() ? "" : " ") + region.name + ":" + std::to_string(region.size);
        }
    }
    return out;
}
