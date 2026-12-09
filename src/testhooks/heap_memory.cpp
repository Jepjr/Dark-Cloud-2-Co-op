// heap_memory.cpp: heap_count.cpp's reading of the memory (the lines it writes are named there). Windows alone. Jep, 2026-12-15.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "coop/testhooks/heap_count.hpp"

namespace {

using Address = std::uintptr_t;
constexpr std::size_t kPage = 4096;
constexpr std::size_t kKeepBytes = 768ull << 20;     // the first count's blocks kept to compare, at most
constexpr int         kVtables = 6;
constexpr std::size_t kVtableReach = 1 << 20;        // how far back of a word a vtable is still its object's, or its neighbour's
constexpr std::size_t kChangedShown = 48;
constexpr std::size_t kRootBlocks = 1000;            // followed from one word, at most

struct HeapBlock {
    Address     start = 0;
    std::size_t bytes = 0;
};

// A part of the state: a writable section of the exe, or an arena's writable extent.
struct Part {
    std::string          name;
    const unsigned char *start = nullptr;
    std::size_t          bytes = 0;
};

struct Mapping {
    Address     start = 0;
    std::size_t bytes = 0;
};

// What the first count saw of a heap block, kept for the second.
struct Kept {
    std::size_t bytes = 0;
    std::size_t at = 0;     // its copy in FirstCount::kept, or kNone when over kKeepBytes
    int         id = 0;
};
constexpr std::size_t kNone = ~static_cast<std::size_t>(0);

// LOCAL, lifetime: process. What the first count saw, for the second.
struct FirstCount {
    std::unordered_map<Address, Kept> seen;
    std::vector<unsigned char>        kept;
    int                               ids = 0;
};
FirstCount g_first_count;

Address ImageBase() { return reinterpret_cast<Address>(GetModuleHandleW(nullptr)); }

// The process heap's busy blocks (the C runtime's: ucrt allocates from it, libc++'s operator new from ucrt), ordered by address.
// The walk allocates nothing from the heap it walks: its list is a mapping of its own.
std::vector<HeapBlock> HeapBlocks() {
    constexpr std::size_t kReserve = 1ull << 30;
    constexpr std::size_t kStep = 1ull << 20;
    auto *list = static_cast<HeapBlock *>(VirtualAlloc(nullptr, kReserve, MEM_RESERVE, PAGE_READWRITE));
    std::size_t count = 0;
    std::size_t committed = 0;
    if (list != nullptr && HeapLock(GetProcessHeap())) {
        PROCESS_HEAP_ENTRY entry{};
        while (HeapWalk(GetProcessHeap(), &entry)) {
            if ((entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) == 0 || entry.cbData == 0) {
                continue;
            }
            if ((count + 1) * sizeof(HeapBlock) > committed) {
                if (committed + kStep > kReserve || VirtualAlloc(reinterpret_cast<unsigned char *>(list) + committed, kStep, MEM_COMMIT, PAGE_READWRITE) == nullptr) {
                    break;
                }
                committed += kStep;
            }
            list[count++] = {reinterpret_cast<Address>(entry.lpData), entry.cbData};
        }
        HeapUnlock(GetProcessHeap());
    }
    std::vector<HeapBlock> blocks(list, list + count);
    if (list != nullptr) {
        VirtualFree(list, 0, MEM_RELEASE);
    }
    std::sort(blocks.begin(), blocks.end(), [](const HeapBlock &a, const HeapBlock &b) { return a.start < b.start; });
    return blocks;
}

// The private mappings (arenas apart), and each live arena's writable extent, found from the arenas' own question of an address
// (heap_count.cpp ArenaIn).
void Mappings(std::vector<Mapping> &unowned, std::vector<Part> &arenas, std::vector<Mapping> &retired) {
    MEMORY_BASIC_INFORMATION info{};
    Address                  at = 0;
    Mapping                  open{};
    const auto close = [&] {
        if (open.bytes == 0) {
            return;
        }
        const coop::testhooks::ArenaExtent extent = coop::testhooks::ArenaIn(open.start, open.bytes);
        if (!extent.arena) {
            unowned.push_back(open);
        } else if (extent.start != nullptr) {
            arenas.push_back({"a" + std::to_string(arenas.size()), extent.start, extent.bytes});
        } else {
            retired.push_back(open);
        }
    };
    while (VirtualQuery(reinterpret_cast<const void *>(at), &info, sizeof info) != 0) {
        const auto base = reinterpret_cast<Address>(info.BaseAddress);
        const auto allocation = reinterpret_cast<Address>(info.AllocationBase);
        if (info.State == MEM_COMMIT && info.Type == MEM_PRIVATE) {
            if (open.bytes != 0 && allocation == open.start) {
                open.bytes = base + info.RegionSize - open.start;
            } else {
                close();
                open = {allocation, base + info.RegionSize - allocation};
            }
        }
        if (base + info.RegionSize <= at) {
            break;
        }
        at = base + info.RegionSize;
    }
    close();
}

template <class Range>
int Find(const std::vector<Range> &ranges, Address value) { // ranges ordered by start, apart
    auto after = std::upper_bound(ranges.begin(), ranges.end(), value, [](Address v, const Range &r) { return v < r.start; });
    if (after == ranges.begin()) {
        return -1;
    }
    const Range &range = *(after - 1);
    return value - range.start < range.bytes ? static_cast<int>(after - 1 - ranges.begin()) : -1;
}

struct Image {
    Address           base = 0;
    Address           end = 0;
    Mapping           text;
    Mapping           rdata;
    std::vector<Part> writable;
};

Image ReadImage() {
    Image       image;
    image.base = ImageBase();
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(image.base);
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(image.base + dos->e_lfanew);
    image.end = image.base + nt->OptionalHeader.SizeOfImage;
    const IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        char name[9]{};
        std::memcpy(name, section->Name, 8);
        const Address     start = image.base + section->VirtualAddress;
        const std::size_t bytes = section->Misc.VirtualSize;
        if (std::strcmp(name, ".text") == 0) {
            image.text = {start, bytes};
        } else if (std::strcmp(name, ".rdata") == 0) {
            image.rdata = {start, bytes};
        } else if (std::strcmp(name, ".data") == 0 || std::strcmp(name, ".bss") == 0) {
            image.writable.push_back({"i", reinterpret_cast<const unsigned char *>(image.base), 0});
            image.writable.back().start = reinterpret_cast<const unsigned char *>(start);
            image.writable.back().bytes = bytes;
        }
    }
    return image;
}

// An object's first word: the address past a vtable's head, whose first slot is code.
bool IsVtable(const Image &image, Address value) {
    // (by subtraction: a block's first word may be -8, and -8 + 8 is 0)
    if (value < image.rdata.start || value - image.rdata.start > image.rdata.bytes - 8 || (value & 7) != 0) {
        return false;
    }
    Address slot = 0;
    std::memcpy(&slot, reinterpret_cast<const void *>(value), 8);
    return slot >= image.text.start && slot < image.text.start + image.text.bytes;
}

// DC1's packing (snapshot.cpp SnapshotPack, LZC1), its size alone.
std::size_t PackedSize(const std::vector<unsigned char> &in) {
    constexpr std::size_t kWindow = (1u << 24) - 1;
    const std::size_t          n = in.size();
    const unsigned char       *src = in.data();
    std::vector<std::uint32_t> table(1u << 16, 0xFFFFFFFFu);
    const auto var = [](std::size_t value) {
        std::size_t bytes = 1;
        for (; value >= 0x80; value >>= 7) {
            ++bytes;
        }
        return bytes;
    };
    const auto read = [&](std::size_t i) {
        std::uint32_t word = 0;
        std::memcpy(&word, src + i, 4);
        return word;
    };
    std::size_t out = 4 + var(n), anchor = 0, i = 0, misses = 0;
    while (n >= 4 && i + 4 <= n) {
        const std::uint32_t word = read(i);
        const std::uint32_t slot = (word * 2654435761u) >> 16;
        const std::uint32_t from = table[slot];
        table[slot] = static_cast<std::uint32_t>(i);
        if (from != 0xFFFFFFFFu && i - from <= kWindow && read(from) == word) {
            std::size_t length = 4;
            while (i + length < n && src[from + length] == src[i + length]) {
                ++length;
            }
            out += var(i - anchor) + (i - anchor) + var(length) + 3;
            i += length;
            anchor = i;
            misses = 0;
        } else {
            i += 1 + (misses++ >> 6);
        }
    }
    return out + var(n - anchor) + (n - anchor) + var(0);
}

bool ZeroPage(const unsigned char *at, std::size_t bytes) {
    static constexpr std::array<unsigned char, kPage> kZero{};
    return std::memcmp(at, kZero.data(), bytes) == 0;
}

std::string Count(std::FILE *out, int nth, const coop::testhooks::HeapPlace &place_now) {
    const auto   began = std::chrono::steady_clock::now();
    FirstCount  &mine = g_first_count;
    const bool   second = nth > 1;
    const Image  image = ReadImage();
    std::vector<Mapping>         mappings, retired;
    std::vector<Part>            arenas;
    const std::vector<HeapBlock> blocks = HeapBlocks(); // (first: what the count allocates after is in no list)
    Mappings(mappings, arenas, retired);

    std::vector<Part> parts = image.writable;
    parts.insert(parts.end(), arenas.begin(), arenas.end());
    std::unordered_map<Address, int> arena_at;
    for (std::size_t i = 0; i < arenas.size(); ++i) {
        arena_at.emplace(reinterpret_cast<Address>(arenas[i].start), static_cast<int>(i));
    }
    std::fprintf(out, "at %d link=%lld game=%lld loop=%d map=%d stage=%d blocks=%zu\n", nth, place_now.link_frame, place_now.frame, place_now.loop, place_now.map,
                 place_now.stage, blocks.size());

    std::vector<int> ids(blocks.size(), -1);
    const auto name_of = [&](std::size_t block) { // its id: the first count's for a block still there at its size, else a new one
        if (ids[block] < 0) {
            const auto was = mine.seen.find(blocks[block].start);
            ids[block] = second && was != mine.seen.end() && was->second.bytes == blocks[block].bytes ? was->second.id : mine.ids++;
        }
        return ids[block];
    };
    std::vector<std::size_t> roots; // the blocks the state's own words point into, each once
    std::vector<bool>        rooted(blocks.size());
    const auto since = [](std::chrono::steady_clock::time_point from) {
        return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count());
    };
    const long long walked_ms = since(began);

    std::unordered_map<int, int> mapping_words;
    std::size_t words = 0, elsewhere = 0;
    std::array<std::vector<unsigned char>, 2> carried; // the pages not all zero: the exe's, the arenas' (the second count packs them)
    for (const Part &part : parts) {
        const bool  in_image = part.name == "i";
        const auto  base = reinterpret_cast<Address>(part.start);
        std::size_t run = 0, full = 0;
        const auto place = [&](Address at) { // an image word's rva, an arena word's offset
            return static_cast<unsigned long long>(in_image ? at - image.base : at - base);
        };
        std::array<std::pair<Address, Address>, kVtables> vtables{};
        std::size_t vtable_count = 0;
        const Address end = base + part.bytes;
        for (Address page = base & ~static_cast<Address>(kPage - 1); page < end; page += kPage) {
            const Address first = std::max(page, base);
            const Address last = std::min(page + kPage, end);
            const auto   *bytes = reinterpret_cast<const unsigned char *>(first);
            if (ZeroPage(bytes, last - first)) {
                if (run != 0) {
                    std::fprintf(out, "pages %s %llx %zu\n", part.name.c_str(), place(std::max(page - run * kPage, base)), run);
                    run = 0;
                }
                continue;
            }
            ++run;
            ++full;
            if (second) {
                carried[in_image ? 0 : 1].insert(carried[in_image ? 0 : 1].end(), bytes, bytes + (last - first));
            }
            for (Address at = (first + 7) & ~static_cast<Address>(7); at + 8 <= last; at += 8) {
                Address value = 0;
                std::memcpy(&value, reinterpret_cast<const void *>(at), 8);
                if (value < 0x10000 || value > 0x7FFFFFFFFFFFull || (value & 7) != 0) {
                    continue; // (DC1's private_here: an aligned address of this process)
                }
                if (value >= image.base && value < image.end) {
                    if (IsVtable(image, value)) {
                        vtables[vtable_count++ % kVtables] = {at, value};
                    }
                    continue;
                }
                if (const auto arena = arena_at.find(value); arena != arena_at.end() && in_image) {
                    std::fprintf(out, "root %d %llx\n", arena->second, place(at));
                }
                const int found = Find(blocks, value);
                if (found < 0) {
                    const int mapping = Find(mappings, value);
                    if (mapping >= 0) {
                        ++elsewhere;
                        ++mapping_words[mapping];
                        std::fprintf(out, "p %s %llx %d\n", part.name.c_str(), place(at), mapping);
                    }
                    continue;
                }
                const auto block = static_cast<std::size_t>(found);
                ++words;
                if (!rooted[block]) {
                    rooted[block] = true;
                    roots.push_back(block);
                }
                std::fprintf(out, "w %s %llx %d %llx\n", part.name.c_str(), place(at), name_of(block),
                             static_cast<unsigned long long>(value - blocks[block].start));
                std::fprintf(out, "v %s %llx", part.name.c_str(), place(at));
                for (std::size_t back = 1; back <= std::min<std::size_t>(vtable_count, kVtables); ++back) {
                    const auto &[vat, vtable] = vtables[(vtable_count - back) % kVtables];
                    if (at - vat <= kVtableReach) {
                        std::fprintf(out, " %llx:%llx", static_cast<unsigned long long>(at - vat), static_cast<unsigned long long>(vtable - image.base));
                    }
                }
                std::fprintf(out, "\n");
            }
        }
        if (run != 0) {
            std::fprintf(out, "pages %s %llx %zu\n", part.name.c_str(), place(std::max(((end - 1) & ~static_cast<Address>(kPage - 1)) - (run - 1) * kPage, base)), run);
        }
        if (in_image) {
            std::fprintf(out, "image %llx %zu %zu\n", place(base), part.bytes, full);
        } else {
            std::fprintf(out, "arena %s %zu %zu\n", part.name.c_str(), part.bytes, full);
        }
    }
    std::size_t retired_bytes = 0;
    for (const Mapping &was : retired) {
        retired_bytes += was.bytes;
    }
    std::fprintf(out, "retired %zu %zu\n", retired.size(), retired_bytes);
    for (const auto &[mapping, n] : mapping_words) {
        std::fprintf(out, "m %d %zu %d\n", mapping, mappings[mapping].bytes, n);
    }

    // The blocks those words lead to, and theirs: each root's nearest kRootBlocks (the port's parsed documents alone are a million
    // blocks, and a linked copy's frame waits here). Each is read by a call that answers for a block another thread let go since.
    const long long scanned_ms = since(began);
    std::vector<unsigned char> bytes;
    std::unordered_map<std::size_t, std::array<std::size_t, 3>> edges; // to: {first offset, in, n}
    std::unordered_map<std::size_t, std::vector<std::size_t>>   leads; // each block read: the blocks it points into
    std::size_t total = 0;
    const auto read_block = [&](std::size_t index, int depth) {
        const HeapBlock block = blocks[index];
        SIZE_T          got = 0;
        leads[index] = {};
        bytes.resize(block.bytes);
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void *>(block.start), bytes.data(), block.bytes, &got) || got != block.bytes) {
            std::fprintf(out, "b %d %zu - %d gone\n", name_of(index), block.bytes, depth);
            return;
        }
        total += block.bytes;
        Address head = 0;
        std::memcpy(&head, bytes.data(), std::min<std::size_t>(8, block.bytes));
        char vtable[24] = "-";
        if (IsVtable(image, head)) {
            std::snprintf(vtable, sizeof(vtable), "%llx", static_cast<unsigned long long>(head - image.base));
        }
        std::fprintf(out, "b %d %zu %s %d", name_of(index), block.bytes, vtable, depth);
        if (second) {
            const auto was = mine.seen.find(block.start);
            if (was == mine.seen.end() || was->second.bytes != block.bytes) {
                std::fprintf(out, " new\n");
            } else if (was->second.at == kNone) {
                std::fprintf(out, " unkept\n");
            } else {
                std::size_t changed = 0;
                std::string at;
                for (std::size_t i = 0; i < block.bytes; i += 8) {
                    const std::size_t n = std::min<std::size_t>(8, block.bytes - i);
                    if (std::memcmp(bytes.data() + i, mine.kept.data() + was->second.at + i, n) != 0 && changed++ < kChangedShown) {
                        char text[24];
                        std::snprintf(text, sizeof(text), " %zx", i);
                        at += text;
                    }
                }
                std::fprintf(out, changed == 0 ? " same\n" : " changed %zu:%s\n", changed, at.c_str());
            }
        } else {
            std::fprintf(out, " -\n");
            Kept kept{block.bytes, kNone, name_of(index)};
            if (mine.kept.size() + block.bytes <= kKeepBytes) {
                kept.at = mine.kept.size();
                mine.kept.insert(mine.kept.end(), bytes.begin(), bytes.end());
            }
            mine.seen[block.start] = kept;
        }
        edges.clear();
        for (std::size_t i = 0; i + 8 <= block.bytes; i += 8) {
            Address value = 0;
            std::memcpy(&value, bytes.data() + i, 8);
            if (value < 0x10000 || value > 0x7FFFFFFFFFFFull || (value & 7) != 0 || (value >= image.base && value < image.end)) {
                continue;
            }
            if (const int found = Find(blocks, value); found >= 0 && static_cast<std::size_t>(found) != index) {
                const auto to = static_cast<std::size_t>(found);
                auto &edge = edges.try_emplace(to, std::array<std::size_t, 3>{i, value - blocks[to].start, 0}).first->second;
                ++edge[2];
            }
        }
        for (const auto &[to, edge] : edges) {
            std::fprintf(out, "e %d %zx %d %zx %zu\n", name_of(index), edge[0], name_of(to), edge[1], edge[2]);
            leads[index].push_back(to);
        }
    };
    for (const std::size_t root : roots) {
        std::vector<std::pair<std::size_t, int>> queue{{root, 1}};
        std::unordered_map<std::size_t, bool>    met{{root, true}};
        for (std::size_t q = 0; q < queue.size(); ++q) {
            const auto [index, depth] = queue[q];
            if (!leads.contains(index)) {
                read_block(index, depth);
            }
            for (const std::size_t to : leads[index]) {
                if (met.size() < kRootBlocks && met.try_emplace(to, true).second) {
                    queue.emplace_back(to, depth + 1);
                }
            }
        }
        if (met.size() >= kRootBlocks) {
            std::fprintf(out, "cut %d\n", name_of(root));
        }
    }
    const long long followed_ms = since(began);
    if (second) {
        std::fprintf(out, "packed image %zu %zu\n", carried[0].size(), PackedSize(carried[0]));
        std::fprintf(out, "packed arenas %zu %zu\n", carried[1].size(), PackedSize(carried[1]));
    }
    const long long ms = since(began);
    std::fprintf(out, "end %d words=%zu other=%zu reached=%zu reached_bytes=%zu ms=%lld heap=%lld scanned=%lld followed=%lld\n", nth, words, elsewhere, leads.size(), total, ms,
                 walked_ms, scanned_ms, followed_ms);
    char line[240];
    std::snprintf(line, sizeof(line), "row: heap count %d link=%lld game=%lld words=%zu elsewhere=%zu reached=%zu bytes=%zu arenas=%zu ms=%lld", nth, place_now.link_frame,
                  place_now.frame, words, elsewhere, leads.size(), total, arenas.size(), ms);
    return line;
}

} // namespace

std::string coop::testhooks::HeapCountWrite(std::FILE *out, int nth, const HeapPlace &place) { return Count(out, nth, place); }

const void *coop::testhooks::ImageWord(std::uintptr_t rva) {
    const void *value = nullptr;
    std::memcpy(&value, reinterpret_cast<const void *>(ImageBase() + rva), sizeof value);
    return value;
}
