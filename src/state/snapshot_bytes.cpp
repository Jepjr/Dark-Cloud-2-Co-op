// snapshot_bytes.cpp: the state set as bytes between two copies (snapshot.hpp). Ported from DC1's snapshot_state.cpp
// (SnapshotTakeBytes, SnapshotApplyBytes) and snapshot.cpp (SnapshotPack, SnapshotUnpack). Jep, 2026-12-15. A put reads
// every page; a take those its preparation does not know (snapshot_prep.hpp).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/state/arena_pin.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/image.hpp"
#include "coop/state/own_textures.hpp"
#include "coop/state/own_words.hpp"
#include "coop/state/snapshot.hpp"
#include "coop/state/snapshot_prep.hpp"
#include "coop/state/state_heap.hpp"

using coop::state::Region;
using coop::state::SetRanges;
using coop::state::SideReader;
using coop::state::SideWriter;
using coop::state::KeptWord;
using coop::state::kArena;
using coop::state::ArenasTold;
using coop::state::ThingNumber;

namespace {

constexpr std::size_t   kPage = 4096;
constexpr std::size_t   kRunPages = 256; // 1 MB a piece of work
constexpr int           kHelpers = 3;    // threads beside the caller's
constexpr unsigned char kBytesMagic[8] = {'D', 'C', '2', 'S', 'E', 'T', '0', '3'};
constexpr unsigned char kPackMagic[4] = {'L', 'Z', 'C', '1'};
constexpr std::size_t   kPackWindow = (1u << 24) - 1;
// A peer's bytes bounded before anything is made of them: one block no larger than a pinned place (arena_pin.cpp), the blocks in
// all, and the set unpacked (zero pages are not in it).
constexpr std::uint64_t kMostBlock = std::uint64_t{1} << 28;
constexpr std::uint64_t kMostBlocks = std::uint64_t{1} << 31;
constexpr std::size_t   kMostSet = std::size_t{1} << 29;

// fn on the helper threads and on the caller's, until each has run out of work.
template <typename Fn>
void OnHelpers(Fn fn) {
    std::vector<std::thread> threads;
    for (int i = 0; i < kHelpers; ++i) {
        threads.emplace_back(fn);
    }
    fn();
    for (std::thread &thread : threads) {
        thread.join();
    }
}

bool ZeroPage(const unsigned char *at, std::size_t size) {
    static constexpr unsigned char kZero[kPage] = {};
    return std::memcmp(at, kZero, size) == 0;
}

std::size_t Pages(std::size_t size) {
    return (size + kPage - 1) / kPage;
}

template <typename T>
void Put(std::vector<unsigned char> &out, std::size_t &at, T value) {
    std::memcpy(out.data() + at, &value, sizeof value);
    at += sizeof value;
}

template <typename T>
bool Get(const std::vector<unsigned char> &data, std::size_t &at, T &value) {
    if (data.size() - at < sizeof value) {
        return false;
    }
    std::memcpy(&value, data.data() + at, sizeof value);
    at += sizeof value;
    return true;
}

// What the bytes say of one region, and where in them its page list lies (its pages after it).
struct Part {
    std::uint32_t kind = 0, pages = 0;
    std::uint64_t id = 0, size = 0, start = 0, lead = 0;
    std::size_t   at = 0;
    Region        here{};
};

bool ReadPart(const std::vector<unsigned char> &data, std::size_t &at, Part &part) {
    if (!Get(data, at, part.kind) || !Get(data, at, part.id) || !Get(data, at, part.size) || !Get(data, at, part.start) || !Get(data, at, part.lead) ||
        !Get(data, at, part.pages) || part.size > kMostBlock || part.lead > part.size || part.pages > Pages(part.size) || (data.size() - at) / 4 < part.pages) {
        return false;
    }
    part.at = at;
    std::size_t   bytes = 0;
    std::uint64_t next = 0;
    for (std::uint32_t i = 0; i < part.pages; ++i) {
        std::uint32_t page = 0;
        Get(data, at, page);
        if (page < next || page >= Pages(part.size)) {
            return false;
        }
        next = std::uint64_t{page} + 1;
        bytes += std::min<std::size_t>(kPage, part.size - std::size_t{page} * kPage);
    }
    if (data.size() - at < bytes) {
        return false;
    }
    at += bytes;
    return true;
}

// The giver's bytes at an address, as they lie in its state; zeros where a page was none; false: outside it.
bool ReadAt(const std::vector<unsigned char> &data, const std::vector<Part> &parts, std::uint64_t address, unsigned char *to, std::size_t size) {
    const auto part = std::find_if(parts.begin(), parts.end(), [&](const Part &each) { return address >= each.start && address - each.start < each.size; });
    if (part == parts.end() || size > part->size - (address - part->start)) {
        return false;
    }
    const unsigned char *const list = data.data() + part->at;
    const auto                 listed = [&](std::uint32_t i) {
        std::uint32_t page = 0;
        std::memcpy(&page, list + std::size_t{i} * 4, sizeof page);
        return page;
    };
    for (std::size_t done = 0; done < size;) {
        const std::uint64_t in = address + done - part->start;
        const auto          page = static_cast<std::uint32_t>(in / kPage);
        const std::size_t   from = in % kPage, run = std::min(size - done, kPage - from);
        std::uint32_t       next = 0, end = part->pages;
        while (next < end) { // (the list is in page order; only a block's last page is short)
            const std::uint32_t mid = (next + end) / 2;
            if (listed(mid) < page) {
                next = mid + 1;
            } else {
                end = mid;
            }
        }
        if (next < part->pages && listed(next) == page) {
            std::memcpy(to + done, list + (std::size_t{part->pages} * 4) + (std::size_t{next} * kPage) + from, run);
        } else {
            std::memset(to + done, 0, run);
        }
        done += run;
    }
    return true;
}

} // namespace

// CONST once read.
struct coop::state::SetRead {
    const std::vector<unsigned char>             *data = nullptr;
    std::string                                   why; // malformed: how
    std::vector<Part>                             parts;
    SideReader                                    sides[3]{}; // own words, leases, town layouts
    std::shared_ptr<const coop::state::GiverRows> rows;
    std::optional<coop::state::StateWords>        words;
    std::vector<coop::state::Stretch>             gone; // memory given back (state_heap.hpp)
};

namespace {

using coop::state::SetRead;

const std::vector<coop::state::Stretch> kNoneGone; // CONST: none given back

// The words of the set that can lead to a loaded thing, and the memory given back. None: more of them than a state has.
bool WordsOf(const std::vector<unsigned char> &data, const std::vector<Part> &parts, const coop::state::GiverRows &rows, std::optional<coop::state::StateWords> &words,
             std::vector<coop::state::Stretch> &gone) {
    std::vector<std::uint64_t>        heads;
    std::vector<coop::state::Stretch> memory;
    coop::state::GiverArenaPlaces(rows, heads, memory);
    words.emplace(std::move(heads), std::move(memory));
    for (const Part &part : parts) {
        const unsigned char *const list = data.data() + part.at;
        const unsigned char       *from = list + std::size_t{part.pages} * 4;
        for (std::uint32_t i = 0; i < part.pages;) { // (the pages that lie side by side as one run)
            std::uint32_t first = 0, next = 0;
            std::memcpy(&first, list + std::size_t{i} * 4, 4);
            std::size_t size = 0;
            for (std::uint32_t k = i; k < part.pages && (std::memcpy(&next, list + std::size_t{k} * 4, 4), next - first == k - i); i = ++k) {
                size += std::min<std::size_t>(kPage, part.size - std::size_t{next} * kPage);
            }
            if (!words->Bytes(part.start + std::uint64_t{first} * kPage, from, size)) {
                return false;
            }
            from += size;
        }
    }
    gone = coop::state::StateHeapFree([&](std::uint64_t address, void *to, std::size_t size) { return ReadAt(data, parts, address, static_cast<unsigned char *>(to), size); });
    return true;
}

// Of the handles wanted (an arena, a number: two words side by side), those the set's pages hold, inside the arenas told only where
// something in use leads (reached.hpp).
std::set<ThingNumber> NamedIn(const SetRead &read, const std::set<ThingNumber> &wanted, ArenasTold &told) {
    if (wanted.empty()) {
        return {};
    }
    const auto           began = std::chrono::steady_clock::now();
    coop::state::Reached reached(wanted, told, told.arenas.empty() ? kNoneGone : read.gone, *read.words);
    std::set<ThingNumber> named = reached.End();
    told.idle = reached.Idle();
    coop::LogLine("state: the search for %zu loaded things of the giver's took %.1f ms on this thread", wanted.size(),
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
    if (!told.arenas.empty()) {
        std::string leads;
        for (std::size_t i = 0; i < reached.leads().size() && i < 4; ++i) {
            char line[64];
            std::snprintf(line, sizeof line, "%s0x%llx at 0x%llx", i == 0 ? ": " : ", ", static_cast<unsigned long long>(reached.leads()[i].value),
                          static_cast<unsigned long long>(reached.leads()[i].at));
            leads += line;
        }
        coop::LogLine("state: of %zu loaded things of the giver's not here, %zu are in use; %zu areas hold things this copy has none of, the first 0x%llx (0x%llx of its 0x%llx bytes allocated), %zu words lead into them%s",
                      wanted.size(), named.size(), told.arenas.size(), static_cast<unsigned long long>(told.arenas.front().owner),
                      static_cast<unsigned long long>(told.arenas.front().bytes), static_cast<unsigned long long>(told.arenas.front().whole), reached.leads().size(), leads.c_str());
    }
    return named;
}

const Region *Find(const std::vector<Region> &regions, const Part &part) {
    for (const Region &region : regions) {
        if (region.kind == part.kind && region.id == part.id) {
            return &region;
        }
    }
    return nullptr;
}

// The giver's blocks this copy has not, or holds smaller.
struct ToMake {
    const Part *part;
    Region      block;  // as it will lie here
    std::size_t before; // its bytes here now
};

// Which those are, worked out and none made yet: `regions` becomes the set as it is once they are. False (why): one of them has no pinned
// place, or its owner is nothing of the state's.
bool PlanBlocks(const std::vector<Part> &parts, std::vector<Region> &regions, std::vector<ToMake> &to_make, std::string &why) {
    std::vector<Region>         all, fresh; // (every block here, read at the first asked for: one may be here with its owner past its arena's end)
    std::vector<std::uintptr_t> taken;
    const auto                  fits = [](const Region *region, const Part &part) { return region != nullptr && region->size >= part.size && region->lead >= part.lead; };
    for (const Part &part : parts) {
        const Region *const in_set = Find(regions, part);
        if (part.kind != kArena || fits(in_set, part)) {
            continue;
        }
        if (all.empty()) {
            all = coop::state::SnapshotBlocks();
        }
        const Region *const held = Find(all, part);
        char                name[40];
        std::snprintf(name, sizeof name, "arena+0x%llx", static_cast<unsigned long long>(part.id));
        Region block = held != nullptr ? *held : Region{kArena, part.id, nullptr, 0, name};
        if (!fits(held, part)) {
            coop::state::PinBlock place;
            if (!coop::state::PinPlaceFor(coop::state::ImageBase() + part.id, part.size - part.lead, part.lead, reinterpret_cast<std::uintptr_t>(block.start), taken, place)) {
                why = std::string(name) + " of the giver's has no place here";
                return false;
            }
            taken.push_back(place.start);
            const std::size_t before = block.size;
            block.start = reinterpret_cast<unsigned char *>(place.start);
            block.size = place.size;
            block.lead = place.lead;
            to_make.push_back({&part, block, before});
        }
        if (in_set != nullptr) {
            regions[static_cast<std::size_t>(in_set - regions.data())] = block;
        } else {
            fresh.push_back(block);
        }
    }
    if (!coop::state::SnapshotTakesIn(regions, fresh)) {
        why = fresh.front().name + " of the giver's has no owner in the state";
        return false;
    }
    return true;
}

// ... and they are made, carved as the game's own carve of each would be (an outgrown block keeps its place, its bytes go).
bool MakeBlocks(const std::vector<ToMake> &to_make, std::string &why) {
    for (const ToMake &one : to_make) {
        const Part                &part = *one.part;
        const unsigned char *const base = ArenaBlock(reinterpret_cast<const void *>(coop::state::ImageBase() + part.id), part.size - part.lead, part.lead);
        coop::LogLine("snapshot: carved %s: %llu bytes (here %zu before)", one.block.name.c_str(), static_cast<unsigned long long>(part.size), one.before);
        if (base - one.block.lead != one.block.start) {
            why = one.block.name + " was made at another place than reckoned";
            coop::LogLine("FAULT: snapshot: %s: it lies at %p, not at %p; a part of this copy's state is gone", why.c_str(), static_cast<const void *>(base - one.block.lead),
                          static_cast<const void *>(one.block.start));
            return false;
        }
    }
    return true;
}

// The giver's pages [first, end) of one region put here, zeros where it had none, and past its bytes in a block larger here. test: 0 for each page of the
// region's that is known to be zero here.
void PutRun(const std::vector<unsigned char> &data, const Part &part, std::size_t first, std::size_t end, const unsigned char *test) {
    const unsigned char *list = data.data() + part.at;
    const auto           listed = [&](std::size_t k) {
        std::uint32_t page = 0;
        std::memcpy(&page, list + k * 4, 4);
        return static_cast<std::size_t>(page);
    };
    std::size_t next = 0, hi = part.pages;
    while (next < hi) { // (the first listed page at or past first: the list is in page order)
        const std::size_t mid = (next + hi) / 2;
        if (listed(mid) < first) {
            next = mid + 1;
        } else {
            hi = mid;
        }
    }
    const unsigned char *from = list + std::size_t{part.pages} * 4 + next * kPage; // (only a region's last page is short)
    for (std::size_t page = first; page < end; ++page) {
        unsigned char    *to = part.here.start + page * kPage;
        const std::size_t whole = std::min<std::size_t>(kPage, part.here.size - page * kPage);
        std::size_t       put = 0;
        if (next < part.pages && listed(next) == page) {
            put = std::min<std::size_t>(kPage, part.size - page * kPage);
            std::memcpy(to, from, put);
            from += put;
            next++;
        }
        if (put < whole && test[page] != 0 && !ZeroPage(to + put, whole - put)) {
            std::memset(to + put, 0, whole - put);
        }
    }
}

void PutVar(std::vector<unsigned char> &out, std::size_t value) {
    while (value >= 0x80) {
        out.push_back(static_cast<unsigned char>(value | 0x80));
        value >>= 7;
    }
    out.push_back(static_cast<unsigned char>(value));
}

bool GetVar(const unsigned char *&at, const unsigned char *end, std::size_t &value) {
    value = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (at >= end) {
            return false;
        }
        const unsigned char byte = *at++;
        value |= static_cast<std::size_t>(byte & 0x7F) << shift;
        if ((byte & 0x80) == 0) {
            return true;
        }
    }
    return false;
}

std::uint32_t Read32(const unsigned char *at) {
    std::uint32_t value = 0;
    std::memcpy(&value, at, 4);
    return value;
}

} // namespace

void coop::state::SnapshotTakeBytes(const std::vector<Region> &set, std::vector<unsigned char> &out, SnapshotPrep *prep) {
    std::vector<Region> regions = set;
    std::vector<std::size_t>                         first(regions.size() + 1, 0); // each region's first page in kept
    std::vector<std::pair<std::size_t, std::size_t>> runs;                         // (region, its first page)
    for (std::size_t r = 0; r < regions.size(); ++r) {
        first[r + 1] = first[r] + Pages(regions[r].size);
        for (std::size_t i = 0; i < Pages(regions[r].size); i += kRunPages) {
            runs.emplace_back(r, i);
        }
    }
    // The take's phases for the log, DC1's take stats (snapshot_state.cpp:1362 jointake): which pages the preparation did not know.
    using Clock = std::chrono::steady_clock;
    const auto ms = [](Clock::time_point since) { return std::chrono::duration<double, std::milli>(Clock::now() - since).count(); };
    const auto began = Clock::now();
    std::vector<unsigned char> kept(first.back(), 0), test(first.back(), 1);
    const char *known = prep != nullptr ? SnapshotPrepKnown(*prep, regions, first, test) : "none";
    const double known_ms = ms(began);
    const auto   scan_began = Clock::now();
    std::atomic<std::size_t> next_run{0};
    OnHelpers([&] {
        for (std::size_t n = next_run++; n < runs.size(); n = next_run++) {
            const auto [r, from] = runs[n];
            for (std::size_t i = from; i < std::min(Pages(regions[r].size), from + kRunPages); ++i) {
                kept[first[r] + i] = test[first[r] + i] == 0 || ZeroPage(regions[r].start + i * kPage, std::min(kPage, regions[r].size - i * kPage)) ? 0 : 1;
            }
        }
    });
    const double scan_ms = ms(scan_began);
    const auto   layout_began = Clock::now();
    struct Copy {
        std::size_t          to;
        const unsigned char *from;
        std::size_t          size;
    };
    std::vector<Copy>          copies;
    std::vector<std::uint32_t> count(regions.size(), 0);
    std::size_t                total = sizeof kBytesMagic + 4;
    for (std::size_t r = 0; r < regions.size(); ++r) {
        for (std::size_t i = first[r]; i < first[r + 1]; ++i) {
            count[r] += kept[i];
        }
        total += 4 + 4 * 8 + 4 + 4 * std::size_t{count[r]};
        for (std::size_t i = 0; i < first[r + 1] - first[r]; ++i) {
            if (kept[first[r] + i] != 0) {
                copies.push_back({total, regions[r].start + i * kPage, std::min(kPage, regions[r].size - i * kPage)});
                total += copies.back().size;
            }
        }
    }
    const SetRanges            ranges(regions);
    std::vector<unsigned char> own, leases, towns; // beside the pages (own_words.hpp), each with its size before it
    SideWriter                 own_out{own}, leases_out{leases}, towns_out{towns};
    const unsigned    faults_before = PageFaults();
    const auto        words_began = Clock::now();
    const WordsTook   words = OwnWordsTake(ranges, own_out);
    const double      words_ms = ms(words_began);
    const auto        records_began = Clock::now();
    const std::size_t records = ArenaLeasesTake(ranges, leases_out);
    const double      records_ms = ms(records_began);
    TownLayoutsTake(towns_out);
    const unsigned faults = PageFaults() - faults_before; // (the process's: other threads' in that time too)
    const std::size_t pages_end = total;
    total += 8 + own.size() + 8 + leases.size() + 8 + towns.size();
    const double side_ms = ms(layout_began);
    if (prep != nullptr) {
        out = SnapshotPrepRoom(*prep);
    }
    const std::size_t room = out.size();
    SnapshotRoomSeen(total);
    if (room < total) { // (a fresh set's room made and the room copied into it, on the giver's frame: a row reads this line)
        coop::LogLine("state: take outgrew its room on this frame: room %zu, set %zu%s\n", room, total, prep == nullptr ? " (no preparation)" : "");
    }
    out.resize(total);
    std::size_t side = pages_end;
    for (const std::vector<unsigned char> *part : {&own, &leases, &towns}) {
        Put(out, side, static_cast<std::uint64_t>(part->size()));
        std::copy(part->begin(), part->end(), out.begin() + static_cast<std::ptrdiff_t>(side));
        side += part->size();
    }
    std::memcpy(out.data(), kBytesMagic, sizeof kBytesMagic);
    std::size_t at = sizeof kBytesMagic, copied = 0;
    Put(out, at, static_cast<std::uint32_t>(regions.size()));
    for (std::size_t r = 0; r < regions.size(); ++r) {
        Put(out, at, static_cast<std::uint32_t>(regions[r].kind));
        Put(out, at, regions[r].id);
        Put(out, at, static_cast<std::uint64_t>(regions[r].size));
        Put(out, at, static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(regions[r].start)));
        Put(out, at, static_cast<std::uint64_t>(regions[r].lead));
        Put(out, at, count[r]);
        for (std::size_t i = 0; i < first[r + 1] - first[r]; ++i) {
            if (kept[first[r] + i] != 0) {
                Put(out, at, static_cast<std::uint32_t>(i));
            }
        }
        for (std::uint32_t k = 0; k < count[r]; ++k) {
            at += copies[copied++].size;
        }
    }
    const double             layout_ms = ms(layout_began);
    const auto               copy_began = Clock::now();
    std::atomic<std::size_t> next_copy{0};
    OnHelpers([&] {
        for (std::size_t c = next_copy.fetch_add(64); c < copies.size(); c = next_copy.fetch_add(64)) {
            for (std::size_t k = c; k < std::min(copies.size(), c + 64); ++k) {
                std::memcpy(out.data() + copies[k].to, copies[k].from, copies[k].size);
            }
        }
    });
    for (const Cover &cover : PoolWithoutOwn()) { // (an own menu's textures are in no state)
        for (const Copy &copy : copies) {
            const unsigned char *const from = std::max(copy.from, cover.at), *const end = std::min(copy.from + copy.size, cover.at + cover.bytes.size());
            if (from < end) {
                std::memcpy(out.data() + copy.to + (from - copy.from), cover.bytes.data() + (from - cover.at), static_cast<std::size_t>(end - from));
            }
        }
    }
    // (tested: pages read by the zero test here, the preparation's unknown ones; each region's share, the largest four)
    std::vector<std::pair<std::size_t, std::size_t>> tested; // (pages, region)
    std::size_t                                      tested_all = 0, kept_all = 0;
    for (std::size_t r = 0; r < regions.size(); ++r) {
        std::size_t n = 0;
        for (std::size_t i = first[r]; i < first[r + 1]; ++i) {
            n += test[i];
            kept_all += kept[i];
        }
        tested_all += n;
        tested.emplace_back(n, r);
    }
    std::partial_sort(tested.begin(), tested.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(4, tested.size())), tested.end(), std::greater<>());
    std::string most;
    for (std::size_t k = 0; k < std::min<std::size_t>(4, tested.size()) && tested[k].first > 0; ++k) {
        const Region &region = regions[tested[k].second];
        most += std::string(most.empty() ? "" : ", ") + (region.name.empty() ? "?" : region.name) + " " + std::to_string(tested[k].first) + " of " +
                std::to_string(Pages(region.size));
    }
    coop::LogLine("state: take %.1f ms: preparation %s (%.1f ms), zero test %.1f ms of %zu pages (%s), %zu kept, own words and lists %.1f ms "
                  "(words %.1f ms, motion keys %zu, made here %zu; records %.1f ms, %zu; page faults %u), layout %.1f ms "
                  "(room %zu of %zu), copy %.1f ms\n",
                  ms(began), known, known_ms, scan_ms, tested_all, most.c_str(), kept_all, side_ms, words_ms, words.keys, words.made, records_ms, records, faults, layout_ms, room, total, ms(copy_began));
}

std::shared_ptr<const coop::state::SetRead> coop::state::SetReadOf(const std::vector<unsigned char> &data) {
    auto          read = std::make_shared<SetRead>();
    std::size_t   at = sizeof kBytesMagic;
    std::uint32_t count = 0;
    read->data = &data;
    if (data.size() < sizeof kBytesMagic + 4 || std::memcmp(data.data(), kBytesMagic, sizeof kBytesMagic) != 0 || !Get(data, at, count)) {
        read->why = "not a state set";
        return read;
    }
    std::set<std::pair<std::uint32_t, std::uint64_t>> told; // (each region once)
    std::uint64_t                                     sizes_sum = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        Part part;
        if (!ReadPart(data, at, part) || (sizes_sum += part.size) > kMostBlocks || !told.emplace(part.kind, part.id).second) {
            read->why = "cut short or malformed in region " + std::to_string(i);
            return read;
        }
        read->parts.push_back(part);
    }
    for (SideReader &side : read->sides) {
        std::uint64_t size = 0;
        if (!Get(data, at, size) || size > data.size() - at) {
            read->why = "cut short or malformed beside the pages";
            return read;
        }
        side = SideReader{data.data() + at, size};
        at += size;
    }
    read->rows = GiverRowsOf(read->sides[1]);
    if (!read->rows || !WordsOf(data, read->parts, *read->rows, read->words, read->gone)) {
        read->why = "malformed beside the pages";
    }
    return read;
}

bool coop::state::SnapshotApplyBytes(const std::vector<unsigned char> &data, std::string &why, const BuiltAlike &alike, const SetRead *read, PartsMs *times,
                                     const SnapshotPrep *zeros, const PicturesAhead *ahead) {
    const std::shared_ptr<const SetRead> read_here = read == nullptr ? SetReadOf(data) : nullptr;
    const SetRead                       &set = read == nullptr ? *read_here : *read;
    PartsMs                                untold;
    PartsMs                               &ms = times != nullptr ? *times : untold;
    if (!set.why.empty()) {
        why = set.why;
        return false;
    }
    std::vector<Region> regions;
    if (!SnapshotRegions(regions)) {
        why = "no state set on this copy";
        return false;
    }
    std::vector<Part> parts = set.parts;
    for (const Part &part : parts) {
        const Region *here = Find(regions, part);
        if (part.kind != kArena && (here == nullptr || here->size != part.size)) {
            why = "a global at +" + std::to_string(part.id) + " is not on this copy at that size";
            return false;
        }
    }
    // Everything is checked against the set as it will be, and only then is a block made or a byte written: a set refused leaves this copy as it was.
    std::vector<ToMake> to_make;
    if (!PlanBlocks(parts, regions, to_make, why)) {
        return false;
    }
    for (Part &part : parts) {
        const Region *here = Find(regions, part);
        if (here == nullptr || here->size < part.size || reinterpret_cast<std::uintptr_t>(here->start) != part.start) {
            char line[200];
            std::snprintf(line, sizeof line, "%s+0x%llx lies at %p here (%zu bytes) and at 0x%llx on the giver (%llu bytes)", part.kind == kArena ? "arena" : "global",
                          static_cast<unsigned long long>(part.id), here != nullptr ? static_cast<const void *>(here->start) : nullptr, here != nullptr ? here->size : std::size_t{0},
                          static_cast<unsigned long long>(part.start), static_cast<unsigned long long>(part.size));
            why = line;
            return false;
        }
        part.here = *here;
    }
    ms.Done("regions");
    const SetRanges          ranges(regions);
    std::vector<KeptWord>    kept;
    std::vector<std::string> refused;
    SideReader               own = set.sides[0], towns = set.sides[2];
    std::set<ThingNumber>          asked, named; // (the check's walk, for the commit: the same bytes)
    const coop::state::HandleNames names = [&](const auto &wanted, ArenasTold &told) {
        if (wanted != asked) {
            named = NamedIn(set, wanted, told);
            asked = wanted;
        }
        return named;
    };
    LeftOut left_out;
    const std::shared_ptr<LeasesPlan> plan = ArenaLeasesCheck(ranges, *set.rows, alike, names, refused, left_out);
    ms.Done("leases checked");
    PicturesMade pictures;
    OwnWordsCheck(ranges, own, left_out, kept, refused, pictures, ahead);
    TownLayoutsPut(towns, false);
    ms.Done("own words checked");
    if (!own.ok || !towns.ok || !refused.empty()) {
        for (std::size_t i = 0; i < refused.size() && i < 400; ++i) {
            coop::LogLine("snapshot: refused: %s", refused[i].c_str());
        }
        // (all made in play: a set taken later may have none of them, so the arriver asks on, link_state.ipp StateRefused; any else: "own")
        why = refused.empty()                    ? "malformed beside the pages"
              : left_out.made_in_play == refused.size() ? std::to_string(refused.size()) + " things made in play not here, the first " + refused[0]
                                               : std::to_string(refused.size()) + " own things not here, the first " + refused[0];
        return false;
    }
    if (alike.place) {
        ArenaTurnsTake(ranges, *plan); // (nothing of the giver's is written before it, and no block made: an arena in one outgrown is bound to it still)
    }
    ms.Done("numbers");
    if (!MakeBlocks(to_make, why)) {
        return false;
    }
    ms.Done("blocks");
    OwnWordsMade(pictures, kept);
    ms.Done("pictures");
    std::vector<std::pair<std::size_t, std::size_t>> runs; // (part, its first page)
    std::vector<Region>                              heres;
    std::vector<std::size_t>                         first(parts.size() + 1, 0); // each part's first page in test
    for (std::size_t p = 0; p < parts.size(); ++p) {
        for (std::size_t i = 0; i < Pages(parts[p].here.size); i += kRunPages) {
            runs.emplace_back(p, i);
        }
        heres.push_back(parts[p].here);
        first[p + 1] = first[p] + Pages(parts[p].here.size);
    }
    // (asked here, past all that writes before the pages do: a page written since it was looked at is looked at again)
    std::vector<unsigned char> test(first.back(), 1);
    const char *const          known = zeros != nullptr ? SnapshotPrepKnown(*zeros, heres, first, test) : "none";
    const auto                 looked = std::count(test.begin(), test.end(), 1);
    std::atomic<std::size_t> next_run{0};
    OnHelpers([&] {
        for (std::size_t n = next_run++; n < runs.size(); n = next_run++) {
            const Part &part = parts[runs[n].first];
            PutRun(data, part, runs[n].second, std::min(Pages(part.here.size), runs[n].second + kRunPages), test.data() + first[runs[n].first]);
        }
    });
    ms.Done("pages");
    SideReader own_again = set.sides[0], towns_again = set.sides[2];
    const int  changed = OwnWordsBack(kept, own_again);
    ms.Done("own words back");
    ArenaLeasesPut(ranges, *plan);
    TownLayoutsPut(towns_again, true);
    ms.Done("leases put");
    coop::LogLine("snapshot: %zu own words kept, %d of them not the giver's value; the pages looked through before: %s, %lld of %zu looked at in the put", kept.size(), changed,
                  known, static_cast<long long>(looked), test.size());
    return true;
}

void coop::state::SnapshotHeapWords(const std::vector<Region> &regions, void (*told)(const Region &region, std::size_t offset, std::uint64_t value, std::uint64_t block, std::size_t size)) {
    const SetRanges                  set(regions);
    const std::vector<std::uint64_t> own = OwnWordAddresses(set);
    const auto                       blocks = LiveHeapBlocks();
    for (const Region &region : regions) {
        const std::uint64_t start = reinterpret_cast<std::uintptr_t>(region.start);
        for (std::size_t at = (8 - start % 8) % 8; at + 8 <= region.size; at += 8) {
            std::uint64_t value = 0;
            std::memcpy(&value, region.start + at, 8);
            if (value < 0x10000 || value % 8 != 0) {
                continue;
            }
            const auto next = std::upper_bound(blocks.begin(), blocks.end(), std::pair<std::uintptr_t, std::uintptr_t>(value, UINTPTR_MAX));
            if (next == blocks.begin() || value >= std::prev(next)->second || std::binary_search(own.begin(), own.end(), start + at)) {
                continue;
            }
            told(region, at, value, std::prev(next)->first, std::prev(next)->second - std::prev(next)->first);
        }
    }
}

void coop::state::SnapshotPack(const std::vector<unsigned char> &in, std::vector<unsigned char> &out) {
    const std::size_t          n = in.size();
    const unsigned char       *src = in.data();
    std::vector<std::uint32_t> table(1u << 16, 0xFFFFFFFFu);
    out.clear();
    out.reserve(n / 2 + 64);
    out.insert(out.end(), kPackMagic, kPackMagic + 4);
    PutVar(out, n);
    std::size_t anchor = 0, i = 0, misses = 0;
    const auto  emit = [&](std::size_t literal_end, std::size_t length, std::size_t distance) {
        PutVar(out, literal_end - anchor);
        out.insert(out.end(), src + anchor, src + literal_end);
        PutVar(out, length);
        if (length != 0) {
            out.push_back(static_cast<unsigned char>(distance));
            out.push_back(static_cast<unsigned char>(distance >> 8));
            out.push_back(static_cast<unsigned char>(distance >> 16));
        }
    };
    while (i + 4 <= n) {
        const std::uint32_t word = Read32(src + i);
        const std::uint32_t slot = (word * 2654435761u) >> 16;
        const std::uint32_t seen = table[slot];
        table[slot] = static_cast<std::uint32_t>(i);
        if (seen != 0xFFFFFFFFu && i - seen <= kPackWindow && Read32(src + seen) == word) {
            std::size_t length = 4;
            while (i + length < n && src[seen + length] == src[i + length]) {
                length++;
            }
            emit(i, length, i - seen);
            i += length;
            anchor = i;
            misses = 0;
        } else {
            i += 1 + (misses++ >> 6);
        }
    }
    emit(n, 0, 0);
}

bool coop::state::SnapshotUnpack(const std::vector<unsigned char> &in, std::vector<unsigned char> &out) {
    if (in.size() < 4 || std::memcmp(in.data(), kPackMagic, 4) != 0) {
        return false;
    }
    const unsigned char *at = in.data() + 4;
    const unsigned char *end = in.data() + in.size();
    std::size_t          size = 0, pos = 0;
    if (!GetVar(at, end, size) || size > kMostSet) {
        return false;
    }
    out.assign(size, 0);
    for (;;) {
        std::size_t literals = 0, length = 0;
        if (!GetVar(at, end, literals) || literals > static_cast<std::size_t>(end - at) || literals > size - pos) {
            return false;
        }
        std::memcpy(out.data() + pos, at, literals);
        at += literals;
        pos += literals;
        if (!GetVar(at, end, length)) {
            return false;
        }
        if (length == 0) {
            return pos == size && at == end;
        }
        if (end - at < 3) {
            return false;
        }
        const std::size_t distance = std::size_t{at[0]} | std::size_t{at[1]} << 8 | std::size_t{at[2]} << 16;
        at += 3;
        if (distance == 0 || distance > pos || length > size - pos) {
            return false;
        }
        for (std::size_t k = 0; k < length; ++k, ++pos) { // (a distance under the length repeats what it copies)
            out[pos] = out[pos - distance];
        }
    }
}

std::shared_ptr<coop::state::PicturesAhead> coop::state::PicturesAheadOf(const SetRead &read) {
    return PicturesAheadOf(read.why.empty() ? TexturesOf(read.sides[0]) : std::vector<GiverTexture>{});
}

std::unique_ptr<coop::state::GiverArenas> coop::state::GiverArenasOf(std::shared_ptr<const SetRead> read, const BuiltAlike &alike) {
    if (!read || !read->why.empty()) {
        return nullptr;
    }
    return std::make_unique<GiverArenas>(read->sides[0], read->rows, [read](const auto &wanted, ArenasTold &told) { return NamedIn(*read, wanted, told); }, alike);
}
