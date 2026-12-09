// kept_blocks.cpp: a kept block bound smaller than before with its old binding never let go (s10-kept-blocks). Jep, 2026-12-24. Test hook
// only: without a row's log (DC2_ROW_LOG) nothing is kept or said.
// ArenaBlock gives a memory the block it already has for any size up to the largest asked, with no new generation. A memory bound
// large, then small, then large again on that block aborts ("arena rebind extent N exceeds current root") unless it was let go
// before the last bind (stSetBuffer(nullptr, 0), Init). It was met twice as a crash: recipes 1108 and 1891. This says the second step,
// before anything crashes, whether or not the third ever comes:
//   "row: kept block bound smaller memory=<address> block=<address> size=<n> was=<the largest there> how=<stack|heap> at=<rva>/<rva>/..."
// (sizes in 16-byte units; at: the callers relative to the exe's base, innermost first, as DC2_ROW_RAND's: probes\rand_callers.py names
// such addresses). Once for each memory, size and largest size. It is no fault yet: a caller that lets go only as it grows is safe.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "coop/seam/coop_seam.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <tuple>

namespace {

constexpr int kCallers = 10;

struct Kept {
    const void *block = nullptr;
    int         most = 0; // the largest size bound there since the memory was last let go
};

// LOCAL, lifetime: process. The row's own bookkeeping; nothing of the step reads it. Under its lock: a load binds on its own thread.
struct KeptBlocks {
    std::mutex                                       lock;
    bool                                             configured = false;
    std::FILE                                       *log = nullptr;
    std::map<const void *, Kept>                     kept;
    std::set<std::tuple<const void *, int, int>>     said;
};
KeptBlocks &Blocks() {
    static KeptBlocks *const blocks = new KeptBlocks; // (never destroyed: the game's static memories end after ours)
    return *blocks;
}

std::string Callers() {
    void                *at[kCallers] = {};
    const unsigned       count = RtlCaptureStackBackTrace(2, kCallers, at, nullptr); // (2: this function and the seam left out)
    const auto          *base = reinterpret_cast<const unsigned char *>(GetModuleHandleW(nullptr));
    const auto          *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    const auto          *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    const std::uintptr_t from = reinterpret_cast<std::uintptr_t>(base);
    std::string          text;
    for (unsigned c = 0; c < count; ++c) {
        const auto address = reinterpret_cast<std::uintptr_t>(at[c]);
        char       one[24] = "-";
        if (address >= from && address < from + nt->OptionalHeader.SizeOfImage) {
            std::snprintf(one, sizeof one, "%llx", static_cast<unsigned long long>(address - from));
        }
        text += (c ? "/" : "") + std::string(one);
    }
    return text;
}

} // namespace

void CoopSeamMemoryBinds(const void *memory, bool bound, const void *block, int size, bool child, bool heap) {
    KeptBlocks           &row = Blocks();
    const std::lock_guard hold(row.lock);
    if (!row.configured) {
        row.configured = true;
        const char *log = std::getenv("DC2_ROW_LOG");
        row.log = log != nullptr && *log != '\0' ? std::fopen(log, "a") : nullptr;
    }
    if (row.log == nullptr || child) { // (a piece of another memory: proved by that one's own allocation, not by a kept block)
        return;
    }
    Kept &kept = row.kept[memory];
    if (!bound || kept.block != block) { // (let go since, or another block)
        kept = {block, size};
        return;
    }
    if (size >= kept.most) {
        kept.most = size;
        return;
    }
    if (row.said.emplace(memory, size, kept.most).second) {
        std::fprintf(row.log, "row: kept block bound smaller memory=%p block=%p size=%d was=%d how=%s at=%s\n", memory, block, size, kept.most,
                     heap ? "heap" : "stack", Callers().c_str());
        std::fflush(row.log);
    }
}
