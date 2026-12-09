// script_state.cpp: what the game's scripts hold from one step to the next (s8-script-state, stage 8). Jep, 2026-12-15.
// A count for a measurement, read only: nothing here writes the game or the VM but pushes and pops on the VM's own stack; no allocation in
// it, no collection. DC1 has no VM to count (its scripts' state was in the memory its raw copy took).
// Every frame's end, from the copy's first: each coroutine the Luau VM holds suspended (luau_runtime.cpp's Instance::thread_ref) is found by
// walking the VM's registry, where the runtime keeps one ref for each (luau_runtime.cpp:1712-1730), so its age is known from its first frame.
// DC2_SCRIPT_STATE=<file> (in the copy's folder) asks for it, DC2_SCRIPT_STATE_VM=<rva> says where the exe keeps `state` (the measure reads it
// from the exe's symbols), DC2_SCRIPT_STATE_AT=<frame> the first frame written (the link's when linked, a moment's row tick, else the
// game's), DC2_SCRIPT_STATE_FRAMES=<n> how many (600). Lines, read by debug\test\measure\script_state.py:
//   f <frame> quiet=<0|1> loop=<l> map=<m> monsters=<live> bytes=<VM bytes, its own count> n=<suspended> [<ref>:<age> ..]
//   c <frame> <ref> <module> <program> age=<frames> depth=<calls> c=<C frames> slots=<stack slots> num= bool= nil= str= vec= lua= cfn=
//     tab= other= at=<module>:<line>      a coroutine's stack, the first time it is written and every 60 frames
//   a <frame> <module> <first program's key>   a script's table alive (Instance::script_ref), at the first frame and the last
// The stack's values are read through the two structs below, Luau 0.740's own layout (VM/src/lstate.h:57-72, 284-306, lobject.h TValue), each
// coroutine's depth and top checked against the VM's public answers first: "row: script state FAILED" if they differ.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>

#include "coop/link/link.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

extern "C" const char __ImageBase; // the linker's: the exe's first byte (windows.h and the game both name a RECT)

namespace {

struct VmValue { // TValue
    union {
        double      number;
        const void *pointer;
    };
    int extra;
    int type;
};
static_assert(sizeof(VmValue) == 16);

struct VmCall { // CallInfo
    const VmValue *base;
    const VmValue *func;
    const VmValue *top;
    const void    *proto;
    const void    *savedpc;
    int            nresults;
    unsigned       flags;
};
static_assert(sizeof(VmCall) == 48);

struct VmThread { // lua_State, to base_ci
    unsigned char  header[8];
    const VmValue *top;
    const VmValue *base;
    const void    *global;
    const VmCall  *call;
    const VmValue *stack_last;
    const VmValue *stack;
    const VmCall  *end_call;
    const VmCall  *base_call;
};
static_assert(offsetof(VmThread, base_call) == 64);

// LOCAL, lifetime: process. The counter's own bookkeeping.
struct ScriptState {
    bool                                         configured = false;
    bool                                         done = false;
    std::FILE                                   *out = nullptr;
    std::uintptr_t                               vm_rva = 0;
    long long                                    at = 300;
    long long                                    frames = 600;
    long long                                    tick = 0;    // this counter's own clock, one a call
    long long                                    first = -1;  // the tick of the first frame written
    const void                                  *vm = nullptr;
    std::map<std::pair<int, const void *>, long long> since;  // a coroutine (its ref and itself) to the tick it was first seen
    std::map<std::pair<int, const void *>, long long> shown;  // ... to the tick its stack was last written
};
ScriptState g_script_state;

void Say(const std::string &line) { // the row log (moment.cpp), opened and closed each line
    const char *path = std::getenv("DC2_ROW_LOG");
    std::FILE  *log = path != nullptr ? std::fopen(path, "a") : nullptr;
    std::fprintf(log != nullptr ? log : stderr, "%s\n", line.c_str());
    if (log != nullptr) {
        std::fclose(log);
    }
}

// A chunk's name from its path under scripts\, without its extension ("=[C]" for a C function).
std::string Module(const char *source) {
    std::string name = source != nullptr ? source : "?";
    for (char &c : name) {
        c = c == '\\' ? '/' : c == ' ' ? '_' : c;
    }
    if (const auto at = name.rfind("scripts/"); at != std::string::npos) {
        name = name.substr(at + 8);
    }
    if (name.ends_with(".luau")) {
        name.resize(name.size() - 5);
    }
    return name;
}

int LiveMonsters() {
    int live = 0;
    for (int i = 0; PortLoopNo == LOOP_DUNGEON && ActiveMonster != nullptr && i < MONSTER_ACTIVE_MAX; ++i) {
        const CActiveMonster *monster = ActiveMonster->GetActiveMonster(i);
        live += monster != nullptr && monster->life > 0 ? 1 : 0;
    }
    return live;
}

// One coroutine's stack to the file; false when the layout read is not the VM's.
bool WriteStack(std::FILE *out, long long frame, int ref, lua_State *co, long long age) {
    const auto *thread = reinterpret_cast<const VmThread *>(co);
    const int   depth = lua_stackdepth(co);
    if (thread->call - thread->base_call != depth || thread->top - thread->base != lua_gettop(co) || thread->top < thread->stack ||
        thread->top > thread->stack_last) {
        return false;
    }
    int         count[LUA_T_COUNT + 1] = {};
    int         lua_functions = 0;
    for (const VmValue *value = thread->stack; value < thread->top; ++value) {
        ++count[value->type >= 0 && value->type < LUA_T_COUNT ? value->type : LUA_T_COUNT];
        // (a Closure's isC: its fourth byte, after the header's three; a TString's length is asked of nothing: its kind is enough)
        if (value->type == LUA_TFUNCTION && static_cast<const unsigned char *>(value->pointer)[3] == 0) {
            ++lua_functions;
        }
    }
    int         c_frames = 0;
    std::string where = "?";
    lua_Debug   call{};
    for (int level = 0; level < depth && lua_getinfo(co, level, "sl", &call) != 0; ++level) {
        if (call.what != nullptr && call.what[0] == 'C') {
            ++c_frames;
        } else if (const std::string module = Module(call.source); where == "?" && module != "lib/vm") {
            where = module + ":" + std::to_string(call.currentline);
        }
    }
    lua_Debug bottom{};
    lua_getinfo(co, depth - 1, "sn", &bottom);
    const int known = count[LUA_TNUMBER] + count[LUA_TBOOLEAN] + count[LUA_TNIL] + count[LUA_TSTRING] + count[LUA_TVECTOR] + count[LUA_TFUNCTION] +
                      count[LUA_TTABLE];
    const int slots = static_cast<int>(thread->top - thread->stack);
    std::fprintf(out, "c %lld %d %s %s age=%lld depth=%d c=%d slots=%d num=%d bool=%d nil=%d str=%d vec=%d lua=%d cfn=%d tab=%d other=%d at=%s\n", frame, ref,
                 Module(bottom.source).c_str(), bottom.name != nullptr ? bottom.name : "?", age, depth, c_frames, slots, count[LUA_TNUMBER],
                 count[LUA_TBOOLEAN], count[LUA_TNIL], count[LUA_TSTRING], count[LUA_TVECTOR], lua_functions, count[LUA_TFUNCTION] - lua_functions,
                 count[LUA_TTABLE], slots - known, where.c_str());
    return true;
}

} // namespace

void coop::testhooks::ScriptStateFrame(long long frame, long long row_tick) {
    ScriptState &mine = g_script_state;
    if (!mine.configured) {
        mine.configured = true;
        const char *file = std::getenv("DC2_SCRIPT_STATE");
        const char *rva = std::getenv("DC2_SCRIPT_STATE_VM");
        const char *at = std::getenv("DC2_SCRIPT_STATE_AT");
        const char *frames = std::getenv("DC2_SCRIPT_STATE_FRAMES");
        mine.vm_rva = rva != nullptr ? std::strtoull(rva, nullptr, 16) : 0;
        mine.at = at != nullptr ? std::atoll(at) : mine.at;
        mine.frames = frames != nullptr ? std::atoll(frames) : mine.frames;
        mine.out = file != nullptr && mine.vm_rva != 0 ? std::fopen(file, "w") : nullptr;
        mine.done = mine.out == nullptr;
        if (file != nullptr && mine.done) {
            Say("row: script state FAILED: no file or no VM address");
        }
    }
    if (mine.done) {
        return;
    }
    ++mine.tick;
    lua_State *vm = nullptr;
    std::memcpy(&vm, &__ImageBase + mine.vm_rva, sizeof vm);
    if (vm != mine.vm) { // (made at the first script, closed at the game's end)
        mine.vm = vm;
        mine.since.clear();
        mine.shown.clear();
    }
    if (vm == nullptr || lua_checkstack(vm, 8) == 0) {
        return;
    }
    const coop::link::Now now = coop::link::Status();
    const bool            lobby = std::getenv("DC2_LOBBY_ROW") != nullptr;
    const long long       clock = now.linked ? static_cast<long long>(now.next) : std::getenv("DC2_MOMENT_LOAD") != nullptr ? row_tick : frame;
    const bool            write = clock >= mine.at && (!lobby || now.linked);
    if (write && mine.first < 0) {
        mine.first = mine.tick;
    }
    const bool last = write && mine.tick >= mine.first + mine.frames - 1;
    const bool list = write && (mine.tick == mine.first || last);

    std::map<std::pair<int, const void *>, long long> seen;
    std::string                                       refs;
    bool                                              good = true;
    lua_pushnil(vm);
    while (good && lua_next(vm, LUA_REGISTRYINDEX) != 0) {
        const int ref = lua_type(vm, -2) == LUA_TNUMBER ? lua_tointegerx(vm, -2, nullptr) : -1;
        if (lua_type(vm, -1) == LUA_TTHREAD && lua_status(lua_tothread(vm, -1)) == LUA_YIELD) {
            lua_State *co = lua_tothread(vm, -1);
            const auto key = std::pair<int, const void *>(ref, co);
            const auto found = mine.since.find(key);
            const long long since = found != mine.since.end() ? found->second : mine.tick;
            seen.emplace(key, since);
            if (write) {
                refs += " " + std::to_string(ref) + ":" + std::to_string(mine.tick - since);
                const auto shown = mine.shown.find(key);
                if (shown == mine.shown.end() || mine.tick - shown->second >= 60) {
                    mine.shown[key] = mine.tick;
                    good = WriteStack(mine.out, clock, ref, co, mine.tick - since);
                }
            }
        } else if (list && lua_type(vm, -1) == LUA_TTABLE) {
            // A script's own table: string or number keys to its programs (the module caches' keys are paths, left to the reader).
            lua_pushnil(vm);
            while (lua_next(vm, -2) != 0) {
                lua_Debug program{};
                if (lua_type(vm, -1) == LUA_TFUNCTION && lua_getinfo(vm, -1, "s", &program) != 0) {
                    const std::string key = lua_type(vm, -2) == LUA_TSTRING ? Module(lua_tostring(vm, -2)) : "#" + std::to_string(lua_tointegerx(vm, -2, nullptr));
                    std::fprintf(mine.out, "a %lld %s %s\n", clock, Module(program.source).c_str(), key.c_str());
                    lua_pop(vm, 2);
                    break;
                }
                lua_pop(vm, 1);
            }
        }
        lua_pop(vm, 1);
    }
    if (!good) {
        lua_pop(vm, 1); // (the key lua_next would have taken)
        mine.done = true;
        std::fclose(mine.out);
        Say("row: script state FAILED: the VM's stack is not laid out as read");
        return;
    }
    std::erase_if(mine.shown, [&seen](const auto &entry) { return !seen.contains(entry.first); });
    const auto suspended = seen.size();
    mine.since = std::move(seen);
    if (!write) {
        return;
    }
    const bool quiet = PortLoopNo == LOOP_DUNGEON ? PortDungeonFieldControl() : PortLoopNo == LOOP_EDIT && PortTownFieldControl();
    const long long bytes = static_cast<long long>(lua_gc(vm, LUA_GCCOUNT, 0)) * 1024 + lua_gc(vm, LUA_GCCOUNTB, 0);
    std::fprintf(mine.out, "f %lld quiet=%d loop=%d map=%d monsters=%d bytes=%lld n=%zu%s\n", clock, quiet ? 1 : 0, PortLoopNo, InitArg.map_no,
                 LiveMonsters(), bytes, suspended, refs.c_str());
    if (last) {
        mine.done = true;
        std::fclose(mine.out);
        Say("row: script state done frame=" + std::to_string(clock));
    }
}
