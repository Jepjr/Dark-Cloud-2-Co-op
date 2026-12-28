// state_heap.cpp: see state_heap.hpp. Jep, 2026-12-15.
#include "coop/state/state_heap.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/game_api.hpp"

namespace {

constexpr std::size_t kBlockBytes = 64u << 20;
constexpr std::size_t kHead = 64;          // before each piece: its class; 64, so every piece starts on a cache line
constexpr int         kClasses = 160;      // ... twice: the pieces at the start, then the objects at the end

// The game's own objects, by what each is for (coop_seam.hpp CoopStateKind): every kind has places of its own at the block's end, one after
// another in this order, so where one lies does not hang on what else a copy made before it. A map's first kMapSlots places are its scene slots'.
struct Kind {
    int         kind;
    std::size_t bytes;  // of one place
    int         places; // one map, one floor of monsters, a map's 400 parts (the most any load asks) and room besides; with none left the copy ends, said in its log
    const char *name;
};
constexpr std::size_t Lines(std::size_t bytes) {
    return (bytes + 63) / 64 * 64;
}
constexpr int  kMapSlots = 4;
constexpr Kind kKinds[] = {
    {kCoopStateModelHeap, Lines(sizeof(mgCMemory)), 8192, "model heaps"},
    {kCoopStateEffectHeap, Lines(sizeof(mgCMemory)), 2, "heaps of a scene's effects"},
    {kCoopStateMonsters, Lines(sizeof(CMonsterMan)), 2, "monsters' managers"},
    {kCoopStateMap, Lines(sizeof(CEditMap)), 2 * kMapSlots, "maps"},
};
constexpr int KindPlaces() {
    int places = 0;
    for (const Kind &each : kKinds) {
        places += each.places;
    }
    return places;
}
constexpr std::size_t KindBytes() {
    std::size_t bytes = 0;
    for (const Kind &each : kKinds) {
        bytes += each.bytes * static_cast<std::size_t>(each.places);
    }
    return bytes;
}
constexpr std::size_t kScriptsEnd = kBlockBytes - KindBytes(); // what the scripts' memory may grow to
static_assert(KindBytes() < kBlockBytes / 8);

// At the block's start: CONST in shape, its values are the world's and go with the block.
struct Heap {
    std::size_t    used;    // from the start
    std::size_t    ordered; // twin objects-by-order: from kScriptsEnd down
    unsigned char *free[2 * kClasses];
    std::uint64_t  taken[(KindPlaces() + 63) / 64]; // a bit for each place of kKinds
};

// CONST: its address is the arena's owner (it picks the pinned place); nothing is kept in it.
const int g_owner = 1;
std::mutex     g_lock;            // LOCAL, lifetime: process. One thread in the block at a time.
// SHARED, lifetime: tick (set and put back around a call of the game's, on its thread: StateHeapMapSlot). The slot the next map made for slot 1 is of.
int            g_map_slot = 1;
unsigned char *g_block = nullptr; // LOCAL, lifetime: process. The block's address, the same on every copy.

// Four classes an octave from 64 bytes on: at most a quarter of a piece unused.
int ClassOf(std::size_t bytes, std::size_t *size) {
    if (bytes <= 64) {
        *size = 64;
        return 0;
    }
    const int         octave = std::bit_width(bytes - 1) - 1; // 2^octave < bytes <= 2^(octave + 1), or bytes a power's next
    const std::size_t step = std::size_t{1} << (octave - 2);
    const std::size_t quarter = (bytes - (std::size_t{1} << octave) + step - 1) / step; // 1..4
    *size = (std::size_t{1} << octave) + quarter * step;
    return (octave - 6) * 4 + static_cast<int>(quarter);
}

// A piece's bytes by its class, as StateHeapTake made it.
std::size_t BytesOf(int which) {
    const int         small = which % kClasses, quarter = (small - 1) % 4 + 1, octave = (small - 1) / 4 + 6;
    const std::size_t size = small == 0 ? 64 : (std::size_t{1} << octave) + static_cast<std::size_t>(quarter) * (std::size_t{1} << (octave - 2));
    return which < kClasses ? size : (size + kHead + 63) / 64 * 64 - kHead;
}

Heap &TheHeap() {
    if (g_block == nullptr) {
        g_block = ArenaBlock(&g_owner, kBlockBytes);
        if (reinterpret_cast<Heap *>(g_block)->used == 0) {
            reinterpret_cast<Heap *>(g_block)->used = (sizeof(Heap) + 63) & ~std::size_t{63};
        }
    }
    return *reinterpret_cast<Heap *>(g_block);
}

bool Taken(const Heap &heap, int place) {
    return (heap.taken[place / 64] >> (place % 64) & 1) != 0;
}

// Calls each(kind, the number of its first place, where that lies in the block) for every kind.
template <typename Each>
void ForKinds(Each each) {
    int         place = 0;
    std::size_t at = kScriptsEnd;
    for (const Kind &kind : kKinds) {
        each(kind, place, at);
        place += kind.places;
        at += kind.bytes * static_cast<std::size_t>(kind.places);
    }
}

// A map's kind carries its scene slot (coop_seam.hpp), any other kind is its own number.
const Kind *KindOf(int object) {
    for (const Kind &each : kKinds) {
        if (object == each.kind || (each.kind == kCoopStateMap && object > kCoopStateMap)) {
            return &each;
        }
    }
    return nullptr;
}

// Twin objects-by-order: the first place ever made of that class which is free now (they go down from the end, so the highest), out of its list.
unsigned char *FirstFree(Heap &heap, int which) {
    unsigned char **first = nullptr;
    for (unsigned char **at = &heap.free[which]; *at != nullptr; at = reinterpret_cast<unsigned char **>(*at)) {
        first = first == nullptr || *at > *first ? at : first;
    }
    unsigned char *piece = first != nullptr ? *first : nullptr;
    if (piece != nullptr) {
        std::memcpy(first, piece, sizeof piece);
    }
    return piece;
}

// An object's place: a map's is its scene slot's, or (that one taken) the first free of the spare ones; any other's the first free of its kind.
unsigned char *TakePlace(Heap &heap, std::size_t bytes, int object) {
    const Kind *const wanted = KindOf(object);
    unsigned char    *found = nullptr;
    ForKinds([&](const Kind &kind, int first, std::size_t at) {
        if (&kind != wanted || bytes > kind.bytes) {
            return;
        }
        const bool map = kind.kind == kCoopStateMap;
        int        i = map ? object - kCoopStateMap : 0;
        if (map && (i >= kMapSlots || Taken(heap, first + i))) {
            i = kMapSlots;
        }
        while (i < kind.places && Taken(heap, first + i)) {
            ++i;
        }
        if (i < kind.places) {
            heap.taken[(first + i) / 64] |= std::uint64_t{1} << ((first + i) % 64);
            found = reinterpret_cast<unsigned char *>(&heap) + at + static_cast<std::size_t>(i) * kind.bytes;
        }
    });
    return found;
}

// How many of a kind's places are taken now, for the line that says it has none left (no lock: the copy ends with that line).
int PlacesTaken(int object) {
    const Heap &heap = TheHeap();
    int         taken = 0;
    ForKinds([&](const Kind &kind, int first, std::size_t) {
        for (int i = 0; &kind == KindOf(object) && i < kind.places; ++i) {
            taken += Taken(heap, first + i) ? 1 : 0;
        }
    });
    return taken;
}

} // namespace

void coop::state::StateHeapMapSlot(int slot) {
    g_map_slot = slot;
}

void *coop::state::StateHeapTake(std::size_t bytes, int object) {
    const std::lock_guard<std::mutex> lock(g_lock);
    Heap                             &heap = TheHeap();
    const bool                        ordered = object != 0 && coop::SwitchOn(coop::TestSwitch::kObjectsByOrder);
    if (object != 0 && !ordered && !coop::SwitchOn(coop::TestSwitch::kMapsAmongScripts)) {
        return TakePlace(heap, bytes, object == kCoopStateMap + 1 ? kCoopStateMap + g_map_slot : object);
    }
    std::size_t size = 0;
    int         which = ClassOf(bytes, &size);
    if (which >= kClasses) {
        return nullptr;
    }
    which += ordered ? kClasses : 0;
    if (unsigned char *piece = ordered ? FirstFree(heap, which) : nullptr) {
        return piece;
    }
    if (unsigned char *piece = heap.free[which]) {
        std::memcpy(&heap.free[which], piece, sizeof piece);
        return piece;
    }
    size = ordered ? Lines(size + kHead) : size + kHead;
    if (size > kScriptsEnd - heap.used - heap.ordered) {
        return nullptr; // (Full says it: a log line here would come back for memory under the lock)
    }
    (ordered ? heap.ordered : heap.used) += size;
    unsigned char *at = g_block + (ordered ? kScriptsEnd - heap.ordered : heap.used - size);
    std::memcpy(at, &which, sizeof which);
    return at + kHead;
}

void coop::state::StateHeapGive(void *block) {
    const std::lock_guard<std::mutex> lock(g_lock);
    Heap                             &heap = TheHeap();
    auto                             *piece = static_cast<unsigned char *>(block);
    const auto                        in = static_cast<std::size_t>(piece - reinterpret_cast<unsigned char *>(&heap));
    if (in >= kScriptsEnd) {
        ForKinds([&](const Kind &kind, int first, std::size_t at) {
            const std::size_t i = in < at ? static_cast<std::size_t>(kind.places) : (in - at) / kind.bytes;
            if (i < static_cast<std::size_t>(kind.places)) {
                const int place = first + static_cast<int>(i);
                heap.taken[place / 64] &= ~(std::uint64_t{1} << (place % 64));
            }
        });
        return;
    }
    int which = 0;
    std::memcpy(&which, piece - kHead, sizeof which);
    std::memcpy(piece, &heap.free[which], sizeof piece);
    heap.free[which] = piece;
}

bool coop::state::StateHeapHolds(const void *object) {
    return reinterpret_cast<std::uintptr_t>(object) - reinterpret_cast<std::uintptr_t>(&TheHeap()) < kBlockBytes;
}

std::size_t coop::state::StateHeapUsed() {
    const std::lock_guard<std::mutex> lock(g_lock);
    const Heap                       &heap = TheHeap();
    std::size_t                       bytes = heap.used + heap.ordered;
    ForKinds([&](const Kind &kind, int first, std::size_t) {
        for (int i = 0; i < kind.places; ++i) {
            bytes += Taken(heap, first + i) ? kind.bytes : 0;
        }
    });
    return bytes;
}

std::vector<std::pair<std::uint64_t, std::uint64_t>> coop::state::StateHeapFree(const StateRead &read) {
    std::vector<std::pair<std::uint64_t, std::uint64_t>> out;
    const auto                                           block = [] { // (asked on the unpack's thread too: the block is made under the lock)
        const std::lock_guard<std::mutex> lock(g_lock);
        return reinterpret_cast<std::uint64_t>(&TheHeap());
    }();
    Heap                                                 heap{};
    if (!read(block, &heap, sizeof heap)) {
        return out;
    }
    std::size_t left = kBlockBytes / kHead; // (a giver's bytes: a list that never ends is cut)
    for (int which = 0; which < 2 * kClasses; ++which) {
        for (auto at = reinterpret_cast<std::uint64_t>(heap.free[which]); at != 0 && left > 0; --left) {
            const std::size_t bytes = which % kClasses <= 80 ? BytesOf(which) : kBlockBytes;
            if (at < block + kHead || at - block > kBlockBytes || bytes > kBlockBytes - (at - block)) {
                return {};
            }
            out.emplace_back(at, bytes);
            if (!read(at, &at, sizeof at)) {
                return {};
            }
        }
    }
    ForKinds([&](const Kind &kind, int first, std::size_t at) { // (the free places side by side as one)
        for (int i = 0, end = 0; i < kind.places; i = end + 1) {
            for (end = i; end < kind.places && !Taken(heap, first + end); ++end) {
            }
            if (end > i) {
                out.emplace_back(block + at + static_cast<std::size_t>(i) * kind.bytes, static_cast<std::size_t>(end - i) * kind.bytes);
            }
        }
    });
    std::sort(out.begin(), out.end());
    return out;
}

const unsigned char *coop::state::StateHeapScripts(std::size_t *bytes) {
    const Heap &heap = TheHeap(); // (no lock: asked at a frame's end by the game's thread, the scripts' own)
    *bytes = heap.used;
    return reinterpret_cast<const unsigned char *>(&heap);
}

void *CoopSeamStateTake(std::size_t bytes, int object) {
    void *block = coop::state::StateHeapTake(bytes, object);
    if (block == nullptr) {
        const Kind *const kind = KindOf(object);
        if (kind != nullptr) {
            coop::LogLine("snapshot: the state block is full: %zu bytes asked for one more of its %s, %d of %d places of %zu bytes taken", bytes, kind->name, PlacesTaken(object),
                          kind->places, kind->bytes);
        } else {
            coop::LogLine("snapshot: the state block is full: %zu bytes asked (kind %d)", bytes, object);
        }
        std::exit(EXIT_FAILURE);
    }
    return block;
}

void CoopSeamStateGive(void *block) {
    if (block != nullptr) {
        coop::state::StateHeapGive(block);
    }
}

namespace {
// What a held object's shared_ptr does at its end, and where its count lies: both in the state block.
struct HoldEnd {
    void (*destroy)(void *);
    void operator()(void *object) const {
        destroy(object);
        CoopSeamStateGive(object);
    }
};
} // namespace

std::shared_ptr<void> CoopSeamStateHold(std::size_t bytes, void (*destroy)(void *), void **block) {
    *block = CoopSeamStateTake(bytes);
    return std::shared_ptr<void>(*block, HoldEnd{destroy}, coop::state::StateMemory<char>());
}

// The old text given back, the new one's place (an empty one has none). Twin script-name-heap: on the process's heap, as a std::string.
char *CoopSeamStateText(char *old, const char *text, std::size_t size) {
    const bool heap = coop::SwitchOn(coop::TestSwitch::kScriptNameHeap);
    char      *fresh = nullptr;
    if (size != 0) {
        fresh = static_cast<char *>(heap ? std::malloc(size) : CoopSeamStateTake(size));
        std::memcpy(fresh, text, size);
    }
    if (heap) {
        std::free(old);
    } else {
        CoopSeamStateGive(old);
    }
    return fresh;
}

int CoopSeamStateHolds(const void *object) {
    return coop::state::StateHeapHolds(object) ? 1 : 0;
}

void *CoopSeamLuaMemory(void *, void *block, std::size_t was, std::size_t bytes) {
    if (bytes == 0) {
        if (block != nullptr) {
            coop::state::StateHeapGive(block);
        }
        return nullptr;
    }
    void *fresh = coop::state::StateHeapTake(bytes);
    if (fresh == nullptr) { // (the VM makes it a script error of its own)
        coop::LogLine("snapshot: the state block is full: %zu bytes asked by the scripts", bytes);
    }
    if (fresh != nullptr && block != nullptr) {
        std::memcpy(fresh, block, was < bytes ? was : bytes);
        coop::state::StateHeapGive(block);
    }
    return fresh;
}

bool coop::state::LuaNativeAsked() {
    const char *const native = std::getenv("DC2_LUA_NATIVE");
    return native != nullptr && native[0] == '1';
}

int CoopSeamLuaNative(int supported) {
    return coop::state::LuaNativeAsked() ? supported : 0;
}
