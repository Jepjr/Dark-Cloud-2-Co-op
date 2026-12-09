// heap_count.cpp: which words of the game's state point into the heap (s8-heap-count, stage 8's first measurement). Jep, 2026-12-15.
// DC1's counter ported (DC1 snapshot_state.cpp:1716-1760, DC_SNAPSHOT_HEAPPTR: each aligned word of an image global that points
// into committed private memory outside the image and the arenas), the counter alone: nothing is taken, put or moved, and
// nothing here writes the game. DC2 differs: DC1 asked image globals only, since its arenas held none; here scene slots and
// characters hold shared_ptr and vectors (scene.hpp, character.hpp), and many live in arenas, so every arena is read too, and
// the heap blocks those words lead to are followed, so what the step writes there can be told from what a load set.
// The quiet frame is DC1's quiet tick (netplay_stateset.cpp SnapshotQuietTick: on a floor under control with no script, or
// walking in a town): the port's own two questions hold its terms (PortDungeonFieldControl, PortTownFieldControl).
// DC2_HEAP_COUNT=<file> (in the copy's folder): at the first quiet frame from the link's frame DC2_HEAP_COUNT_AT (300; unlinked,
// the game's frame) the lines below go to <file>, and once more at the first quiet frame DC2_HEAP_COUNT_APART (600) on. The measure
// (debug\test\measure\heap_count.py) runs it and debug\test\probes\heap_kinds.py names the words from the build's own symbols.
// DC2_SCRIPT_HEAP=<from>,<to> (s9-return-body): at each of those frames of the link "row: script heap frame=<f> used=<bytes> sum=<sum>", every word
// of the state block's end the script machine lives in (state_heap.hpp), which no total of the link covers; at <to> its bytes go to
// script-heap.bin in the copy's folder, so a measure can name the pieces two copies do not have alike.
// The lines hold addresses' places, sizes and counts, never a word's content (no game data):
//   at <n> link=<f> game=<f> loop=<l> map=<m> floor=<f> took_ms=<ms>
//   image <rva> <bytes>                a writable section of the exe
//   arena <i> <bytes> <full pages>     an arena's writable extent; retired <n> <bytes>: those an owner outgrew
//   root <i> <rva>                     an image word that holds arena i's start (its owner's buffer pointer)
//   pages <region> <first> <count>     a run of 4 KB pages that are not all zero (region: i, or a<i>)
//   w <region> <offset> <block> <in>   a word that points into heap block <block>, <in> bytes past its start
//   v <region> <offset> <at>:<rva> ..  the vtables nearest before that word, nearest first
//   p <region> <offset> <mapping>      a word into other private memory (a stack, a mapping that is no heap block); m <mapping> <bytes>
//   b <block> <bytes> <vtable rva> <depth> <state> [<changed words>: <offset> ..]   state (second time): same, changed or new
//   e <from> <offset> <to> <in> <n>    block <from> holds n words into block <to>, the first at <offset>
//   cut <block>                        a word whose blocks were followed to the limit only; luau <bytes>: the VM's own count
//   packed <what> <pages' bytes> <packed bytes>   as DC1 carries a state: the pages that are not zero, packed (snapshot.cpp)
// Two files: this one asks the game (the quiet frame, the place, the arenas); heap_memory.cpp reads the memory and includes no game
// header (windows.h and the game both name a RECT).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "coop/link/link.hpp"
#include "coop/state/state_heap.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/heap_count.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

// LOCAL, lifetime: process. The counter's own bookkeeping.
struct HeapCount {
    bool        configured = false;
    std::string file;
    long long   next = 0; // the link frame the next count may run at
    long long   apart = 600; // frames between the two counts
    int         counts = 0;
    long long   scripts_from = 0, scripts_to = 0; // DC2_SCRIPT_HEAP
    long long   scripts_said = -1;                // the last frame said
};
HeapCount g_heap_count;

void Say(const std::string &line) { // the row log (moment.cpp), each line opened and closed: nothing held
    const char *path = std::getenv("DC2_ROW_LOG");
    std::FILE  *log = path != nullptr ? std::fopen(path, "a") : nullptr;
    std::fprintf(log != nullptr ? log : stderr, "%s\n", line.c_str());
    if (log != nullptr) {
        std::fclose(log);
    }
}

long long Number(const char *name, long long unset) {
    const char *value = std::getenv(name);
    return value != nullptr ? std::atoll(value) : unset;
}

void ScriptHeap(HeapCount &mine, long long at) {
    if (at < mine.scripts_from || at > mine.scripts_to || at == mine.scripts_said) {
        return;
    }
    mine.scripts_said = at;
    std::size_t          bytes = 0;
    const unsigned char *start = coop::state::StateHeapScripts(&bytes);
    std::uint64_t        sum = 0xcbf29ce484222325ULL; // FNV-1a, by words
    for (std::size_t i = 0; i + sizeof sum <= bytes; i += sizeof sum) {
        std::uint64_t word = 0;
        std::memcpy(&word, start + i, sizeof word);
        sum = (sum ^ word) * 0x100000001b3ULL;
    }
    char line[128];
    std::snprintf(line, sizeof line, "row: script heap frame=%lld used=%zu sum=%016llx", at, bytes, static_cast<unsigned long long>(sum));
    Say(line);
    if (at != mine.scripts_to) {
        return;
    }
    if (std::FILE *out = std::fopen("script-heap.bin", "wb"); out != nullptr) {
        std::fwrite(start, 1, bytes, out);
        std::fclose(out);
    }
}

} // namespace

// The extent begins within the first page after its lead, so the arenas' own question of an address finds it (nothing lists them).
coop::testhooks::ArenaExtent coop::testhooks::ArenaIn(std::uintptr_t mapping, std::size_t bytes) {
    ArenaExtent extent;
    extent.arena = ArenaContains(reinterpret_cast<const void *>(mapping));
    for (std::uintptr_t probe = mapping; extent.arena && probe < mapping + bytes; probe += 64) {
        if (const auto region = kz::arena::RegionFor(reinterpret_cast<const void *>(probe))) {
            extent.start = region->writable.data();
            extent.bytes = region->writable.size();
            break;
        }
    }
    return extent;
}

void coop::testhooks::HeapCountFrame(long long frame) {
    HeapCount &mine = g_heap_count;
    if (!mine.configured) {
        mine.configured = true;
        const char *file = std::getenv("DC2_HEAP_COUNT");
        mine.file = file != nullptr ? file : "";
        mine.next = Number("DC2_HEAP_COUNT_AT", 300);
        mine.apart = Number("DC2_HEAP_COUNT_APART", mine.apart);
        if (const char *scripts = std::getenv("DC2_SCRIPT_HEAP"); scripts != nullptr) {
            std::sscanf(scripts, "%lld,%lld", &mine.scripts_from, &mine.scripts_to);
        }
    }
    if (mine.scripts_to == 0 && (mine.file.empty() || mine.counts >= 2)) {
        return;
    }
    const coop::link::Now now = coop::link::Status();
    if (mine.scripts_to != 0 && now.linked) {
        ScriptHeap(mine, static_cast<long long>(now.next));
    }
    if (mine.file.empty() || mine.counts >= 2) {
        return;
    }
    if (std::getenv("DC2_LOBBY_ROW") != nullptr && !now.linked) {
        return; // (a lobby's copy: the place its link runs, not the title's)
    }
    const long long at = now.linked ? static_cast<long long>(now.next) : frame;
    const bool quiet = PortLoopNo == LOOP_DUNGEON ? PortDungeonFieldControl() : PortLoopNo == LOOP_EDIT && PortTownFieldControl();
    if (at < mine.next || !quiet || now.loading || now.behind) {
        return;
    }
    if (std::FILE *out = std::fopen(mine.file.c_str(), mine.counts == 0 ? "w" : "a"); out != nullptr) {
        const CSaveData *save = GetSaveData();
        const std::string line = HeapCountWrite(out, ++mine.counts, {at, frame, PortLoopNo, InitArg.map_no, save != nullptr ? save->save_dungeon.stage_id : -1});
        // Luau's heap apart, by its own count: the runtime's one state is a static of luau_runtime.cpp, its rva the measure's
        const char *luau = std::getenv("DC2_HEAP_COUNT_LUAU");
        const void *state = luau != nullptr ? ImageWord(std::strtoull(luau, nullptr, 16)) : nullptr;
        if (state != nullptr) {
            auto *vm = static_cast<lua_State *>(const_cast<void *>(state));
            std::fprintf(out, "luau %lld\n", static_cast<long long>(lua_gc(vm, LUA_GCCOUNT, 0)) * 1024 + lua_gc(vm, LUA_GCCOUNTB, 0));
        }
        std::fclose(out);
        Say(line);
    } else {
        Say("row: heap count FAILED: " + mine.file + " cannot be written");
        mine.counts = 2;
    }
    mine.next = at + mine.apart;
}
