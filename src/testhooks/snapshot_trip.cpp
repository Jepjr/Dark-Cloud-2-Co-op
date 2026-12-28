// snapshot_trip.cpp: the state's round trip in one copy, a test (DC1's DC_SNAPSHOT_ROUNDTRIP, snapshot_state.cpp SnapshotTripTick).
// Jep, 2026-12-15. DC2_SNAPSHOT_TRIP=T,K: told each frame's end with the row's tick: at T the set is taken; to T + K each region's
// hash and the checksum's parts are kept; there the set is put back, the same ticks play again and each is compared, each region
// that parts named at the tick it first does. DC2_SNAPSHOT_HEAPPTR=1: at T, each word of the set that leads into a live
// block of this process's heap and is no own word is said (a small block lies in a larger one Windows keeps them in, and that one is
// named: "5648 into a block of 24192 bytes" was a pointer to a script's name, DCO2-NEW-coop-s8-joiner-body-script-name). DC2_SNAPSHOT_CARRY=T,K: two linked copies: at T copy 1 takes the set
// and leaves it as bytes in the row's folder (state.bin); from T to T + K the second's players stand by another monster
// and its world draws random numbers of its own, so it goes another way; at T + K copy 1 puts its set back and the second puts copy 1's bytes, and both play on from T, linked. Taken and
// put back at one point of the frame, so the code after it runs alike.
// DC2_SNAPSHOT_REFUSED=T: at T each copy is given its own set three times, each with something in it that must refuse it, and
// what changed here by the refusal is said (RefusedFrame).
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "coop/players/player_table.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/image.hpp"
#include "coop/state/own_words.hpp"
#include "coop/state/own_textures.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/state/snapshot.hpp"
#include "coop/state/state_heap.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/view/view.hpp"

namespace {

std::uint64_t Hash(const unsigned char *data, std::size_t size) {
    // Four lanes of multiply-xor over 8-byte words: about a memcpy's speed, enough to tell two states apart.
    std::uint64_t lane[4] = {0x9e3779b97f4a7c15ull, 0xbf58476d1ce4e5b9ull, 0x94d049bb133111ebull, 0x2545f4914f6cdd1dull};
    std::size_t   at = 0;
    for (; at + 32 <= size; at += 32) {
        for (int i = 0; i < 4; i++) {
            std::uint64_t word = 0;
            std::memcpy(&word, data + at + i * 8, 8);
            lane[i] = (lane[i] ^ word) * 0x100000001b3ull;
        }
    }
    std::uint64_t h = lane[0] ^ (lane[1] << 1) ^ (lane[2] << 2) ^ (lane[3] << 3) ^ size;
    for (; at < size; at++) {
        h = (h ^ data[at]) * 0x100000001b3ull;
    }
    return h ^ (h >> 29);
}

// LOCAL, lifetime: process. The round trip's own (a test).
struct Trip {
    bool                                    parsed = false;
    long long                               from = -1, ticks = 0;
    int                                     phase = 0; // 0 waiting, 1 the first time, 2 again, 3 done
    std::vector<coop::state::Region>                     regions;
    std::vector<unsigned char>                           taken;
    std::vector<std::vector<unsigned char>>              first; // the first tick's bytes, the first time: which words part
    std::vector<std::vector<std::uint64_t>> hashes, sums; // the first time's, a vector a tick
    std::vector<bool>                       parted;       // a region's first parting is said once
    std::vector<coop::PlayerOwnFloorRow>    views; // each player's camera at the take
    int                                     heap_words = 0;
    int                                     said = 0, matched = 0, sums_matched = 0;
};
Trip g_trip;
void (*g_trip_say)(const char *) = nullptr; // LOCAL, lifetime: process. Where the round trip's lines go (the row's log).

template <typename... T>
void TripSay(const char *format, T... values) {
    char line[1200];
    std::snprintf(line, sizeof line, format, values...);
    g_trip_say(line);
}

void HashAll(std::vector<std::uint64_t> &out) {
    out.clear();
    for (const coop::state::Region &region : g_trip.regions) {
        out.push_back(Hash(region.start, region.size));
    }
}

double Ms(std::chrono::steady_clock::time_point since) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
}

// The last words before one that lead into the program (its object's table of functions among them), for a name.
std::string Near(const coop::state::Region &region, std::size_t at) {
    std::string said;
    int         seen = 0;
    for (std::size_t back = at & ~std::size_t{7}; back >= 8 && seen < 4 && at - back < 0x40000; back -= 8) {
        std::uint64_t word = 0;
        std::memcpy(&word, region.start + back - 8, 8);
        if (word % 8 == 0 && word > coop::state::ImageBase() && word < coop::state::ImageBase() + coop::state::ImageBytes()) {
            char one[60];
            std::snprintf(one, sizeof one, " image+0x%llx@-0x%zx", static_cast<unsigned long long>(word - coop::state::ImageBase()), at - back + 8);
            said += one;
            seen++;
        }
    }
    return said;
}

void SayHeapWord(const coop::state::Region &region, std::size_t offset, std::uint64_t value, std::uint64_t block, std::size_t size) {
    const auto *const at = region.start + offset, *const pool = reinterpret_cast<const unsigned char *>(mgTexManager.texture_buf);
    if (pool != nullptr && at >= pool && at < pool + sizeof(mgCTexture) * static_cast<std::size_t>(mgTexManager.texture_max)) {
        const std::size_t slot = static_cast<std::size_t>(at - pool) / sizeof(mgCTexture);
        const mgCTexture &texture = mgTexManager.texture_buf[slot];
        TripSay("snapshot: in the texture pool: slot %zu +0x%zx block %d name '%.32s' own %d", slot, static_cast<std::size_t>(at - pool) % sizeof(mgCTexture), static_cast<int>(texture.block), texture.name,
                coop::state::OwnTexture(&texture) ? 1 : 0);
    }
    if (g_trip.heap_words++ < 1000) { // (the block's first word: a table's address names its type)
        std::uint64_t first = 0;
        std::memcpy(&first, reinterpret_cast<const void *>(block), size < 8 ? size : 8);
        TripSay("snapshot: heap word: %s +0x%zx = 0x%llx, %llu into a block of %zu bytes beginning %llx%s", region.name.c_str(), offset, static_cast<unsigned long long>(value),
                static_cast<unsigned long long>(value - block), size, static_cast<unsigned long long>(first), Near(region, offset).c_str());
    }
}

void SayHeapWords(const std::vector<coop::state::Region> &regions) {
    if (std::getenv("DC2_SNAPSHOT_HEAPPTR") != nullptr) {
        g_trip.heap_words = 0;
        coop::state::SnapshotHeapWords(regions, SayHeapWord);
        TripSay("snapshot: heap words of no known kind: %d", g_trip.heap_words);
    }
}

// The own words with the keys kept since they were first made, and with each made anew: the same bytes (s9-giver-words-ahead). Said at the take, and
// again before the state goes back: sets loaded or let go in the ticks between would show a stale key there.
void SayOwnWords(long long tick) {
    std::vector<unsigned char>   kept, anew;
    coop::state::SideWriter      kept_out{kept}, anew_out{anew};
    const coop::state::SetRanges ranges(g_trip.regions);
    const auto                   from_kept = coop::state::OwnWordsTake(ranges, kept_out);
    const auto                   from_anew = coop::state::OwnWordsTake(ranges, anew_out, true);
    TripSay("snapshot: own words tick %lld: %zu motion keys, %zu made for the kept bytes, %zu for the new, %zu bytes, alike=%d", tick, from_kept.keys, from_kept.made,
            from_anew.made, kept.size(), kept == anew ? 1 : 0);
}

void TripTake(long long tick) {
    if (!coop::state::SnapshotRegions(g_trip.regions)) {
        g_trip.phase = 3;
        return;
    }
    std::size_t globals = 0;
    for (const coop::state::Region &region : g_trip.regions) {
        globals += region.kind == coop::state::kGlobal ? 1 : 0;
    }
    g_trip.parted.resize(g_trip.regions.size());
    const auto  began = std::chrono::steady_clock::now();
    coop::state::SnapshotTakeBytes(g_trip.regions, g_trip.taken);
    const double ms = Ms(began);
    TripSay("snapshot: trip took tick %lld: %zu globals, %zu arenas (%s), %zu bytes in %.1f ms; the state block %zu bytes; left out %s", tick, globals,
            g_trip.regions.size() - globals, coop::state::SnapshotPinned(g_trip.regions) ? "all pinned" : "NOT all pinned", g_trip.taken.size(), ms, coop::state::StateHeapUsed(),
            coop::state::SnapshotLeftOut().c_str());
    SayOwnWords(tick);
    g_trip.views.clear();
    for (const coop::PlayerNo player : coop::AllPlayers()) {
        g_trip.views.push_back(coop::OwnFloorRow(player));
    }
    SayHeapWords(g_trip.regions);
    g_trip.phase = 1;
}

void TripPut(long long tick) {
    SayOwnWords(tick);
    const auto  began = std::chrono::steady_clock::now();
    std::string why;
    if (!coop::state::SnapshotApplyBytes(g_trip.taken, why)) {
        TripSay("snapshot: trip refused at tick %lld: %s", tick, why.c_str());
        g_trip.phase = 3;
        return;
    }
    TripSay("snapshot: trip put tick %lld back at tick %lld in %.1f ms", g_trip.from, tick, Ms(began));
    // The cameras are each copy's own and no state; the stick's angle comes from them, so they are put back as the pads are.
    for (const coop::PlayerNo player : coop::AllPlayers()) {
        coop::OwnFloorRow(player) = g_trip.views[player.row()];
    }
    g_trip.phase = 2;
}

// The first words of a region that differ from the first time's, at most eight, each with its offset and both values.
void SayWords(const coop::state::Region &region, const std::vector<unsigned char> &was) {
    int differ = 0;
    for (std::size_t at = 0; at + 4 <= region.size; at += 4) {
        std::uint32_t before = 0, now = 0;
        std::memcpy(&before, was.data() + at, 4);
        std::memcpy(&now, region.start + at, 4);
        if (before != now && ++differ <= 40) {
            const std::string near = Near(region, at);
            TripSay("snapshot: trip:   +0x%zx: %08x, again %08x%s", at, before, now, near.c_str());
        }
    }
    TripSay("snapshot: trip:   %d words of %zu differ", differ, region.size / 4);
}

void TripCompare(long long tick) {
    const std::size_t                i = static_cast<std::size_t>(tick - g_trip.from - 1);
    std::vector<std::uint64_t>       now;
    const std::vector<std::uint64_t> sums = coop::state::PartSums();
    HashAll(now);
    for (std::size_t r = 0; r < now.size(); r++) {
        if (now[r] != g_trip.hashes[i][r] && !g_trip.parted[r]) {
            g_trip.parted[r] = true;
            if (g_trip.said++ < 60) {
                TripSay("snapshot: trip: %s first parts at tick %lld", g_trip.regions[r].name.c_str(), tick);
                if (i == 0) {
                    SayWords(g_trip.regions[r], g_trip.first[r]);
                }
            }
        }
    }
    g_trip.matched += now == g_trip.hashes[i] ? 1 : 0;
    if (sums == g_trip.sums[i]) {
        g_trip.sums_matched++;
    } else if (g_trip.sums_matched == static_cast<int>(i)) {
        const std::vector<std::string> names = coop::state::PartNames();
        for (std::size_t p = 0; p < sums.size(); p++) {
            if (sums[p] != g_trip.sums[i][p]) {
                TripSay("snapshot: trip: the checksum first parts at tick %lld in %s", tick, names[p].c_str());
            }
        }
    }
    if (tick == g_trip.from + g_trip.ticks) {
        TripSay("snapshot: trip done: %d of %lld ticks with every sum alike, %d with every region alike, %d regions parted", g_trip.sums_matched,
                     g_trip.ticks, g_trip.matched, g_trip.said);
        g_trip = {};
        g_trip.parsed = true;
        g_trip.phase = 3;
    }
}

// LOCAL, lifetime: process. The carry between two copies (a test).
struct Carry {
    bool                             parsed = false;
    long long                        from = -1, ticks = 0;
    bool                             taken = false, done = false;
    std::vector<unsigned char> own; // copy 1's set
    std::thread                packer;
    double                     pack_ms = 0;
    std::size_t                packed = 0;
    bool                       wrote = false;
    int                        since_put = -1; // frames, from the put
    std::chrono::steady_clock::time_point last{};         // the last frame's end
    double                     worst_ms = 0;              // the longest from one frame's end to the next, from the take to the put
};
Carry g_carry;

constexpr const char *kCarryFile = "../state.bin";

void CarryTake(long long tick) {
    std::vector<coop::state::Region> regions;
    if (!coop::state::SnapshotRegions(regions)) {
        g_carry.done = true;
        return;
    }
    auto began = std::chrono::steady_clock::now();
    coop::state::SnapshotTakeBytes(regions, g_carry.own);
    const double take_ms = Ms(began);
    SayHeapWords(regions);
    TripSay("snapshot: carry gave tick %lld: %zu bytes, take %.1f ms, %s", tick, g_carry.own.size(), take_ms, coop::state::SnapshotPinned(regions) ? "all pinned" : "NOT all pinned");
    // Packed and written on a thread of its own, as a sender would: the game goes on.
    g_carry.packer = std::thread([] {
        const auto                 from = std::chrono::steady_clock::now();
        std::vector<unsigned char> packed;
        coop::state::SnapshotPack(g_carry.own, packed);
        g_carry.pack_ms = Ms(from);
        g_carry.packed = packed.size();
        if (std::FILE *out = std::fopen("../state.tmp", "wb"); out != nullptr) {
            const bool wrote = std::fwrite(packed.data(), 1, packed.size(), out) == packed.size();
            g_carry.wrote = std::fclose(out) == 0 && wrote && std::rename("../state.tmp", kCarryFile) == 0;
        }
    });
}

std::string CarryPut() {
    std::string why;
    if (coop::testhooks::ThisCopy() == 1) {
        g_carry.packer.join();
        TripSay("snapshot: carry packed %zu bytes in %.1f ms, written=%d", g_carry.packed, g_carry.pack_ms, g_carry.wrote ? 1 : 0);
        coop::state::SnapshotApplyBytes(g_carry.own, why);
        return why;
    }
    std::vector<unsigned char> packed, bytes;
    std::FILE                 *in = std::fopen(kCarryFile, "rb");
    if (in == nullptr) {
        return "no state.bin";
    }
    unsigned char piece[65536];
    for (std::size_t got = 0; (got = std::fread(piece, 1, sizeof piece, in)) > 0;) {
        packed.insert(packed.end(), piece, piece + got);
    }
    std::fclose(in);
    if (!coop::state::SnapshotUnpack(packed, bytes)) {
        return "state.bin does not unpack";
    }
    const auto began = std::chrono::steady_clock::now();
    if (coop::state::SnapshotApplyBytes(bytes, why)) {
        TripSay("snapshot: carry took %zu bytes in %.1f ms", bytes.size(), Ms(began));
    }
    return why;
}

// The lease register on each copy, right after the put and, each arena's own line too, 600 frames on.
void CarryLeases() {
    std::vector<coop::state::Region> regions;
    if (const int after = g_carry.since_put++; (after != 0 && after != 600) || !coop::state::SnapshotRegions(regions)) {
        return;
    } else {
        std::size_t   allocations = 0, records = 0;
        std::uint64_t sum = 0;
        const auto    rows = coop::state::SnapshotLeases(regions);
        for (const coop::state::LeaseSum &row : rows) {
            allocations += row.allocations;
            records += row.records;
            sum = (sum ^ row.sum) * 1099511628211u;
            if (after != 0) {
                const auto in = std::find_if(regions.begin(), regions.end(), [&](const coop::state::Region &r) { return row.owner >= r.start && row.owner < r.start + r.size; });
                TripSay("snapshot: lease row %d: %s+0x%zx = %zu allocations %zu records sum %016llx", after, in != regions.end() ? in->name.c_str() : "?",
                        in != regions.end() ? static_cast<std::size_t>(static_cast<const unsigned char *>(row.owner) - in->start) : std::size_t{0}, row.allocations, row.records,
                        static_cast<unsigned long long>(row.sum));
            }
        }
        TripSay("snapshot: carry leases %d frames after the put: %zu arenas, %zu allocations, %zu records, sum %016llx", after, rows.size(), allocations, records,
                static_cast<unsigned long long>(sum));
    }
}

void CarryFrame(long long row_tick) {
    if (!g_carry.parsed) {
        g_carry.parsed = true;
        const char *spec = std::getenv("DC2_SNAPSHOT_CARRY");
        g_carry.done = spec == nullptr || std::sscanf(spec, "%lld,%lld", &g_carry.from, &g_carry.ticks) != 2 || g_carry.from < 1 || g_carry.ticks < 1;
    }
    if (g_carry.done || row_tick < g_carry.from) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (g_carry.taken) {
        g_carry.worst_ms = std::max(g_carry.worst_ms, std::chrono::duration<double, std::milli>(now - g_carry.last).count());
    }
    g_carry.last = now; // (before the take: the gap after it holds the take)
    if (!g_carry.taken) {
        g_carry.taken = true;
        if (coop::testhooks::ThisCopy() == 1) {
            CarryTake(row_tick);
        }
    } else if (row_tick < g_carry.from + g_carry.ticks) {
        if (coop::testhooks::ThisCopy() != 1) { // (another fight and other random numbers until the put: what the set lacks then shows)
            coop::RandSetWorldState(static_cast<std::uint32_t>(row_tick * 7919));
            if ((row_tick - g_carry.from) % 30 == 5) {
                coop::testhooks::PlacePlayersApart(row_tick);
            }
        }
    } else {
        g_carry.done = true;
        coop::KeepOwnView(); // (each copy's camera and view statics are its own, whoever's bytes go in)
        TripSay("snapshot: carry worst frame gap %.1f ms from the take to the put", g_carry.worst_ms);
        const std::string why = CarryPut();
        g_carry.since_put = why.empty() ? 0 : -1;
        coop::OwnViewBack();
        TripSay("snapshot: carry put tick %lld at tick %lld: %s", g_carry.from, row_tick, why.empty() ? "done" : why.c_str());
    }
}

// DC2_SNAPSHOT_COST=T,K: the game thread's processor time a frame, the mean of the K from T (the scripts' native code on against off).
struct Cost {
    double    from_ms = 0;
    long long from = -1, ticks = 0;
};
Cost g_cost; // LOCAL, lifetime: process. The measurement's.

void CostFrame(long long row_tick) {
    auto &[from_ms, from, ticks] = g_cost;
    if (from < 0) {
        const char *spec = std::getenv("DC2_SNAPSHOT_COST");
        if (spec == nullptr || std::sscanf(spec, "%lld,%lld", &from, &ticks) != 2) {
            from = 0;
        }
    }
    if (ticks > 0 && row_tick == from) {
        from_ms = coop::state::ThreadMs();
    } else if (ticks > 0 && row_tick == from + ticks) {
        TripSay("snapshot: cost %.3f ms a frame over %lld frames, native=%d", (coop::state::ThreadMs() - from_ms) / static_cast<double>(ticks), ticks, std::getenv("DC2_LUA_NATIVE") != nullptr ? 1 : 0);
    }
}

// ---- a set that must be refused (DC2_SNAPSHOT_REFUSED) ----
// A region as a set's bytes tell it (snapshot_bytes.cpp SnapshotTakeBytes): kind, id, size, start, lead, how many pages, their list, the pages.
struct ToldRegion {
    std::size_t   head = 0; // where in the bytes it begins
    std::uint32_t kind = 0, pages = 0;
    std::uint64_t id = 0, size = 0;
    bool          grows = true; // told larger, its pages are still read as they lie: no page of it listed is a short one
};
constexpr std::size_t kIdAt = 4, kSizeAt = 12;

template <typename T>
T ReadOut(const std::vector<unsigned char> &set, std::size_t at) {
    T value{};
    std::memcpy(&value, set.data() + at, sizeof value);
    return value;
}

// The regions of this copy's own set, just taken; `beside`: where what lies after them begins.
std::vector<ToldRegion> RegionsTold(const std::vector<unsigned char> &set, std::size_t &beside) {
    std::vector<ToldRegion> told(ReadOut<std::uint32_t>(set, 8));
    std::size_t             at = 12;
    for (ToldRegion &one : told) {
        one = {at, ReadOut<std::uint32_t>(set, at), ReadOut<std::uint32_t>(set, at + 36), ReadOut<std::uint64_t>(set, at + kIdAt), ReadOut<std::uint64_t>(set, at + kSizeAt)};
        at += 40;
        std::size_t bytes = 0;
        for (std::uint32_t i = 0; i < one.pages; ++i) {
            const std::size_t page = std::min<std::size_t>(4096, one.size - std::size_t{ReadOut<std::uint32_t>(set, at + std::size_t{i} * 4)} * 4096);
            one.grows = one.grows && page == 4096;
            bytes += page;
        }
        at += std::size_t{one.pages} * 4 + bytes;
    }
    beside = at;
    return told;
}

// The first texture the giver's own words hold (own_words.cpp OwnWordsTake: a count, then kind, place, which words, a text) gets a name no copy has.
bool NameNoCopyHas(std::vector<unsigned char> &set, std::size_t beside) {
    std::size_t at = beside + 16;
    for (std::uint64_t left = ReadOut<std::uint64_t>(set, beside + 8); left > 0; --left) {
        const auto kind = ReadOut<std::uint64_t>(set, at), own = ReadOut<std::uint64_t>(set, at + 16), size = ReadOut<std::uint64_t>(set, at + 24);
        if (kind == 1 && own != 0 && size > 0) {
            set[at + 32] = '~';
            return true;
        }
        at += 32 + size;
    }
    return false;
}

struct Stands { // this copy's state, and every block of it, in the set or not
    std::vector<coop::state::Region> regions;
    std::vector<std::uint64_t>       hashes;
    std::size_t                      blocks = 0;
    Stands() : blocks(coop::state::SnapshotBlocks().size()) {
        coop::state::SnapshotRegions(regions);
        for (const coop::state::Region &region : regions) {
            hashes.push_back(Hash(region.start, region.size));
        }
    }
    std::string Unlike(const Stands &was) const {
        std::string first;
        std::size_t changed = 0;
        for (std::size_t i = 0; i < was.regions.size(); ++i) {
            const coop::state::Region &a = was.regions[i];
            const auto b = std::find_if(regions.begin(), regions.end(), [&](const coop::state::Region &r) { return r.kind == a.kind && r.id == a.id; });
            if (b == regions.end() || b->start != a.start || b->size != a.size || b->lead != a.lead || hashes[static_cast<std::size_t>(b - regions.begin())] != was.hashes[i]) {
                first = changed++ == 0 ? a.name : first;
            }
        }
        return "changed=" + std::to_string(changed) + " made=" + std::to_string(blocks - was.blocks) + (first.empty() ? "" : " first=" + first);
    }
};

void RefusedFrame(long long row_tick) {
    static const long long at_tick = [] { // CONST, lifetime: process.
        const char *spec = std::getenv("DC2_SNAPSHOT_REFUSED");
        return spec != nullptr ? std::atoll(spec) : -1;
    }();
    if (at_tick < 1 || row_tick != at_tick) {
        return;
    }
    std::vector<coop::state::Region> regions;
    std::vector<unsigned char>       set;
    if (!coop::state::SnapshotRegions(regions)) {
        return;
    }
    coop::state::SnapshotTakeBytes(regions, set);
    std::size_t                   beside = 0;
    const std::vector<ToldRegion> told = RegionsTold(set, beside);
    const ToldRegion             *block = nullptr, *global = nullptr; // (the smallest block with something in it that can be told larger; the largest global)
    for (const ToldRegion &one : told) {
        if (one.kind == coop::state::kArena && one.pages > 0 && one.grows && (block == nullptr || one.size < block->size)) {
            block = &one;
        } else if (one.kind == coop::state::kGlobal && (global == nullptr || one.size > global->size)) {
            global = &one;
        }
    }
    bool       harmed = false;
    const auto give = [&](const char *what, bool ready, const std::vector<unsigned char> &given) {
        const Stands was;
        std::string  why;
        const bool   put = ready && coop::state::SnapshotApplyBytes(given, why);
        const std::string unlike = Stands().Unlike(was);
        harmed = harmed || put || !unlike.starts_with("changed=0 ");
        TripSay("snapshot: refused %s: %s %s: %s", what, !ready ? "NOT READY" : put ? "PUT" : "refused", unlike.c_str(), why.c_str());
    };
    const auto with = [&](const ToldRegion *one, std::size_t field, std::uint64_t value) {
        std::vector<unsigned char> given = set;
        if (one != nullptr) {
            std::memcpy(given.data() + one->head + field, &value, sizeof value);
        }
        return given;
    };
    // The giver holds one block larger than this copy, and one thing this copy has not.
    std::vector<unsigned char> larger = with(block, kSizeAt, block != nullptr ? block->size + 65536 : 0);
    const bool                 named = NameNoCopyHas(larger, beside);
    give("larger-and-own-word", block != nullptr && named, larger);
    // One block's owner is a place in the program's code, then one in the state's own data that owns nothing: its block lay where no block of that owner does.
    give("owner-in-code", block != nullptr, with(block, kIdAt, 0x1000));
    give("owner-of-nothing", block != nullptr && global != nullptr, with(block, kIdAt, global != nullptr ? global->id + 1 : 0));
    TripSay("snapshot: refused all given at tick %lld", row_tick);
    if (harmed) { // (the twin: what the row asks is said; the copy gets its own state back, so it lives to be judged by it)
        std::string why;
        const bool  back = coop::state::SnapshotApplyBytes(set, why);
        TripSay("snapshot: refused: this copy's own state put back: %s", back ? "done" : why.c_str());
    }
}

} // namespace

void coop::testhooks::SnapshotTripFrame(long long row_tick, void (*say)(const char *)) {
    g_trip_say = say;
    RefusedFrame(row_tick);
    CostFrame(row_tick);
    CarryFrame(row_tick);
    if (g_carry.since_put >= 0) {
        CarryLeases();
    }
    if (!g_trip.parsed) {
        g_trip.parsed = true;
        const char *spec = std::getenv("DC2_SNAPSHOT_TRIP");
        if (spec == nullptr || std::sscanf(spec, "%lld,%lld", &g_trip.from, &g_trip.ticks) != 2 || g_trip.from < 1 || g_trip.ticks < 1) {
            g_trip.phase = 3;
        }
    }
    if (g_trip.phase == 3 || row_tick < g_trip.from) {
        return;
    }
    if (g_trip.phase == 0) {
        TripTake(row_tick);
    } else if (g_trip.phase == 1) {
        g_trip.hashes.emplace_back();
        HashAll(g_trip.hashes.back());
        g_trip.sums.push_back(coop::state::PartSums());
        if (g_trip.first.empty()) {
            for (const coop::state::Region &region : g_trip.regions) {
                g_trip.first.emplace_back(region.start, region.start + region.size);
            }
        }
        if (row_tick >= g_trip.from + g_trip.ticks) {
            TripPut(row_tick);
        }
    } else {
        TripCompare(row_tick);
    }
}
