// math_row.cpp: the math row (debug\test\tests\test_math.py; s7-fixed-math, src\fixmath\README.md). Jep, 2026-12-09.
// Test hook only: without DC2_ROW_MATH nothing here runs.
//   DC2_ROW_MATH=<c>  at the row's first tick every copy probes each math function the exe links (the table below: the 53 the
//                     game imported from ucrtbase.dll before src\fixmath, and log10f), as the game's code reaches it: through
//                     its address in this exe. Each on 8192 inputs over its domain (made from bits: no math makes them), once
//                     with ucrtbase's FMA3 switch on and once off; and the same inputs through ucrtbase's own function of that
//                     name, on and off (the case: the runtime's last bits turn on the switch, on this PC). Then copy c turns
//                     the switch off for the rest of the row: it plays as a PC without FMA3 does, beside one with it.
// Lines (DC2_ROW_LOG): "row: math fn=<name> differs=<d> runtime_differs=<r>" for each function where either is not 0, then
// "row: math probe copy=<c> functions=<k> inputs=<n> differs=<d> runtime_differs=<r> digest=<hex16> fma3=<0|1>" (digest: SHA-256
// of every result with the switch on, in table order: the library's bits, to compare with another PC's), then on copy c
// "row: math plain copy=<c> fma3=<0|1>".
// Twin math-runtime (src\core\switches.hpp): before the probe, each function of the table jumps to ucrtbase's of its name,
// so the exe's math is the runtime's again from the row's first tick, as it was before src\fixmath. The jump is 14 bytes at
// the function's start (jmp [rip+0] and the address), written while every other thread of the copy is suspended and none
// stands in those bytes (else the next frame tries again); a function shorter than that, or with no unwind entry to say its
// length, is left as it is and named ("row: math twin jumped=<n> left=<names>").
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "coop/core/sha256.hpp"
#include "coop/core/switches.hpp"
#include "coop/testhooks/players_row.hpp"

extern "C" double _hypot(double, double); // (Microsoft's name for hypot: Rust's standard library calls it; src\fixmath\ms_names.c)

namespace {

constexpr int kInputs = 8192;
constexpr std::size_t kJump = 14; // FF 25 00000000: jmp [rip+0], then the 8-byte address

enum class Kind { kD1, kF1, kD2, kF2, kD3, kDInt, kFrexp, kModf, kLround, kLlround, kLroundf };

// One argument's domain: 'u' uniform in [lo, hi]; 'e' a positive number with an exponent in [lo, hi] and any mantissa; 'i' an
// integer in [lo, hi].
struct Domain {
    char   form;
    double lo;
    double hi;
};

struct Fn {
    const char *name;
    Kind        kind;
    void       *at;     // the function as this exe links it
    Domain      arg[3];
};

template <typename T> void *At(T fn) {
    return reinterpret_cast<void *>(fn);
}

constexpr Domain U(double lo, double hi) {
    return {'u', lo, hi};
}
constexpr Domain E(double lo, double hi) {
    return {'e', lo, hi};
}
constexpr Domain I(double lo, double hi) {
    return {'i', lo, hi};
}

using D1 = double (*)(double);
using F1 = float (*)(float);
using D2 = double (*)(double, double);
using F2 = float (*)(float, float);

std::vector<Fn> Table() {
    const Domain trig = U(-100, 100), unit = U(-1, 1), wide = U(-1e6, 1e6);
    return {
        {"sin", Kind::kD1, At(static_cast<D1>(&::sin)), {trig}},
        {"cos", Kind::kD1, At(static_cast<D1>(&::cos)), {trig}},
        {"tan", Kind::kD1, At(static_cast<D1>(&::tan)), {trig}},
        {"asin", Kind::kD1, At(static_cast<D1>(&::asin)), {unit}},
        {"acos", Kind::kD1, At(static_cast<D1>(&::acos)), {unit}},
        {"atan", Kind::kD1, At(static_cast<D1>(&::atan)), {trig}},
        {"exp", Kind::kD1, At(static_cast<D1>(&::exp)), {U(-700, 700)}},
        {"exp2", Kind::kD1, At(static_cast<D1>(&::exp2)), {U(-1000, 1000)}},
        {"log", Kind::kD1, At(static_cast<D1>(&::log)), {E(-40, 40)}},
        {"log2", Kind::kD1, At(static_cast<D1>(&::log2)), {E(-40, 40)}},
        {"log10", Kind::kD1, At(static_cast<D1>(&::log10)), {E(-40, 40)}},
        {"sinh", Kind::kD1, At(static_cast<D1>(&::sinh)), {U(-20, 20)}},
        {"cosh", Kind::kD1, At(static_cast<D1>(&::cosh)), {U(-20, 20)}},
        {"tanh", Kind::kD1, At(static_cast<D1>(&::tanh)), {U(-20, 20)}},
        {"cbrt", Kind::kD1, At(static_cast<D1>(&::cbrt)), {wide}},
        {"ceil", Kind::kD1, At(static_cast<D1>(&::ceil)), {wide}},
        {"floor", Kind::kD1, At(static_cast<D1>(&::floor)), {wide}},
        {"round", Kind::kD1, At(static_cast<D1>(&::round)), {wide}},
        {"trunc", Kind::kD1, At(static_cast<D1>(&::trunc)), {wide}},
        {"sqrt", Kind::kD1, At(static_cast<D1>(&::sqrt)), {U(-10, 1e6)}},
        {"sinf", Kind::kF1, At(&::sinf), {trig}},
        {"cosf", Kind::kF1, At(&::cosf), {trig}},
        {"tanf", Kind::kF1, At(&::tanf), {trig}},
        {"acosf", Kind::kF1, At(&::acosf), {unit}},
        {"atanf", Kind::kF1, At(&::atanf), {trig}},
        {"expf", Kind::kF1, At(&::expf), {U(-80, 80)}},
        {"exp2f", Kind::kF1, At(&::exp2f), {U(-120, 120)}},
        {"logf", Kind::kF1, At(&::logf), {E(-40, 40)}},
        {"log10f", Kind::kF1, At(&::log10f), {E(-40, 40)}},
        {"tanhf", Kind::kF1, At(&::tanhf), {U(-20, 20)}},
        {"cbrtf", Kind::kF1, At(&::cbrtf), {wide}},
        {"ceilf", Kind::kF1, At(&::ceilf), {wide}},
        {"floorf", Kind::kF1, At(&::floorf), {wide}},
        {"roundf", Kind::kF1, At(&::roundf), {wide}},
        {"truncf", Kind::kF1, At(&::truncf), {wide}},
        {"sqrtf", Kind::kF1, At(&::sqrtf), {U(-10, 1e6)}},
        {"atan2", Kind::kD2, At(static_cast<D2>(&::atan2)), {trig, trig}},
        {"pow", Kind::kD2, At(static_cast<D2>(&::pow)), {E(-10, 10), U(-20, 20)}},
        {"hypot", Kind::kD2, At(static_cast<D2>(&::hypot)), {trig, trig}},
        {"_hypot", Kind::kD2, At(&::_hypot), {trig, trig}},
        {"fmod", Kind::kD2, At(static_cast<D2>(&::fmod)), {U(-1000, 1000), U(0.1, 100)}},
        {"nextafter", Kind::kD2, At(static_cast<D2>(&::nextafter)), {trig, trig}},
        {"atan2f", Kind::kF2, At(&::atan2f), {trig, trig}},
        {"powf", Kind::kF2, At(&::powf), {E(-10, 10), U(-20, 20)}},
        {"fmodf", Kind::kF2, At(&::fmodf), {U(-1000, 1000), U(0.1, 100)}},
        {"remainderf", Kind::kF2, At(&::remainderf), {U(-1000, 1000), U(0.1, 100)}},
        {"nextafterf", Kind::kF2, At(&::nextafterf), {trig, trig}},
        {"fma", Kind::kD3, At(static_cast<double (*)(double, double, double)>(&::fma)), {trig, trig, trig}},
        {"ldexp", Kind::kDInt, At(static_cast<double (*)(double, int)>(&::ldexp)), {trig, I(-30, 30)}},
        {"frexp", Kind::kFrexp, At(static_cast<double (*)(double, int *)>(&::frexp)), {wide}},
        {"modf", Kind::kModf, At(static_cast<double (*)(double, double *)>(&::modf)), {wide}},
        {"lround", Kind::kLround, At(static_cast<long (*)(double)>(&::lround)), {wide}},
        {"llround", Kind::kLlround, At(static_cast<long long (*)(double)>(&::llround)), {U(-1e12, 1e12)}},
        {"lroundf", Kind::kLroundf, At(&::lroundf), {wide}},
    };
}

// LOCAL, lifetime: process. The row's own bookkeeping: what it read of its environment and how far it is.
struct MathRow {
    bool        configured = false;
    int         plain_copy = -1; // DC2_ROW_MATH: the copy that plays on the runtime's plain path (0: none); -1: no row
    bool        probed = false;
    bool        jumped = false;
    std::FILE  *log = stderr;
    int (*set_fma3)(int) = nullptr;
    int (*get_fma3)() = nullptr;
    HMODULE     runtime = nullptr;
};
MathRow g_math_row;

void Say(const std::string &line) {
    std::fprintf(g_math_row.log, "%s\n", line.c_str());
    std::fflush(g_math_row.log);
}

void Configure() {
    if (g_math_row.configured) {
        return;
    }
    g_math_row.configured = true;
    if (const char *row = std::getenv("DC2_ROW_MATH"); row != nullptr && *row) {
        g_math_row.plain_copy = std::atoi(row);
    }
    if (const char *log = std::getenv("DC2_ROW_LOG"); log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_math_row.log = file;
        }
    }
    g_math_row.runtime = GetModuleHandleA("ucrtbase.dll");
    if (g_math_row.runtime != nullptr) {
        g_math_row.set_fma3 = reinterpret_cast<int (*)(int)>(reinterpret_cast<void *>(GetProcAddress(g_math_row.runtime, "_set_FMA3_enable")));
        g_math_row.get_fma3 = reinterpret_cast<int (*)()>(reinterpret_cast<void *>(GetProcAddress(g_math_row.runtime, "_get_FMA3_enable")));
    }
}

void SetFma3(int on) {
    if (g_math_row.set_fma3 != nullptr) {
        g_math_row.set_fma3(on);
    }
}

// xorshift64*: the inputs from integers alone, the same on every PC.
struct Bits {
    std::uint64_t state;
    std::uint64_t Next() {
        state ^= state >> 12;
        state ^= state << 25;
        state ^= state >> 27;
        return state * 0x2545F4914F6CDD1DULL;
    }
};

double Take(Bits &bits, const Domain &d) {
    const std::uint64_t r = bits.Next();
    if (d.form == 'e') {
        const auto span = static_cast<std::uint64_t>(d.hi - d.lo + 1);
        const auto exponent = static_cast<std::int64_t>(d.lo) + static_cast<std::int64_t>((r >> 52) % span);
        const std::uint64_t word = (static_cast<std::uint64_t>(1023 + exponent) << 52) | (r & 0xFFFFFFFFFFFFFULL);
        double out;
        std::memcpy(&out, &word, sizeof out);
        return out;
    }
    if (d.form == 'i') {
        return d.lo + static_cast<double>(r % static_cast<std::uint64_t>(d.hi - d.lo + 1));
    }
    return d.lo + (d.hi - d.lo) * (static_cast<double>(r >> 11) * 0x1p-53);
}

template <typename T> std::uint64_t Word(T value) {
    if constexpr (sizeof(T) == 8) {
        std::uint64_t out;
        std::memcpy(&out, &value, sizeof out);
        return out;
    } else {
        std::uint32_t out;
        std::memcpy(&out, &value, sizeof out);
        return out;
    }
}

// One call of fn at `at` (this exe's, or the runtime's of its name): its result's bits, a second result folded in.
std::uint64_t Call(Kind kind, void *at, const double *in) {
    const auto f = [](double v) { return static_cast<float>(v); };
    switch (kind) {
        case Kind::kD1: return Word(reinterpret_cast<D1>(at)(in[0]));
        case Kind::kF1: return Word(reinterpret_cast<F1>(at)(f(in[0])));
        case Kind::kD2: return Word(reinterpret_cast<D2>(at)(in[0], in[1]));
        case Kind::kF2: return Word(reinterpret_cast<F2>(at)(f(in[0]), f(in[1])));
        case Kind::kD3: return Word(reinterpret_cast<double (*)(double, double, double)>(at)(in[0], in[1], in[2]));
        case Kind::kDInt: return Word(reinterpret_cast<double (*)(double, int)>(at)(in[0], static_cast<int>(in[1])));
        case Kind::kFrexp: {
            int e = 0;
            const double m = reinterpret_cast<double (*)(double, int *)>(at)(in[0], &e);
            return Word(m) ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(e)) * 0x9E3779B97F4A7C15ULL);
        }
        case Kind::kModf: {
            double whole = 0;
            const double part = reinterpret_cast<double (*)(double, double *)>(at)(in[0], &whole);
            return Word(part) ^ (Word(whole) * 0x9E3779B97F4A7C15ULL);
        }
        case Kind::kLround: return static_cast<std::uint64_t>(reinterpret_cast<long (*)(double)>(at)(in[0]));
        case Kind::kLlround: return static_cast<std::uint64_t>(reinterpret_cast<long long (*)(double)>(at)(in[0]));
        case Kind::kLroundf: return static_cast<std::uint64_t>(reinterpret_cast<long (*)(float)>(at)(f(in[0])));
    }
    return 0;
}

int Arity(Kind kind) {
    return kind == Kind::kD2 || kind == Kind::kF2 || kind == Kind::kDInt ? 2 : kind == Kind::kD3 ? 3 : 1;
}

// The twin: each function of the table jumps to the runtime's of its name. Every other thread is suspended while the bytes
// change; when one stands in a function's first bytes nothing is written and the next frame tries again (false).
bool JumpToRuntime(const std::vector<Fn> &table) {
    struct Patch {
        unsigned char *at;
        void          *to;
    };
    std::vector<Patch> patches;
    std::string        left;
    for (const Fn &fn : table) {
        void         *to = g_math_row.runtime != nullptr ? reinterpret_cast<void *>(GetProcAddress(g_math_row.runtime, fn.name)) : nullptr;
        DWORD64       image = 0;
        const auto   *entry = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(fn.at), &image, nullptr);
        const DWORD64 start = entry != nullptr ? image + entry->BeginAddress : 0;
        if (to == nullptr || entry == nullptr || start != reinterpret_cast<DWORD64>(fn.at) || entry->EndAddress - entry->BeginAddress < kJump) {
            left += std::string(left.empty() ? "" : ",") + fn.name;
            continue;
        }
        patches.push_back({static_cast<unsigned char *>(fn.at), to});
    }
    std::vector<HANDLE> held;
    const auto          release = [&held]() {
        for (HANDLE thread : held) {
            ResumeThread(thread);
            CloseHandle(thread);
        }
    };
    if (HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); snap != INVALID_HANDLE_VALUE) {
        THREADENTRY32 te{};
        te.dwSize = sizeof te;
        for (BOOL more = Thread32First(snap, &te); more; more = Thread32Next(snap, &te)) {
            if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId()) {
                continue;
            }
            if (HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID); thread != nullptr) {
                if (SuspendThread(thread) == static_cast<DWORD>(-1)) {
                    CloseHandle(thread);
                    continue;
                }
                held.push_back(thread);
                CONTEXT context{};
                context.ContextFlags = CONTEXT_CONTROL;
                if (GetThreadContext(thread, &context)) {
                    for (const Patch &patch : patches) {
                        if (context.Rip >= reinterpret_cast<DWORD64>(patch.at) && context.Rip < reinterpret_cast<DWORD64>(patch.at) + kJump) {
                            CloseHandle(snap);
                            release();
                            return false;
                        }
                    }
                }
            }
        }
        CloseHandle(snap);
    }
    for (const Patch &patch : patches) {
        unsigned char code[kJump] = {0xFF, 0x25, 0, 0, 0, 0};
        std::memcpy(code + 6, &patch.to, sizeof patch.to);
        DWORD was = 0;
        VirtualProtect(patch.at, kJump, PAGE_EXECUTE_READWRITE, &was);
        std::memcpy(patch.at, code, kJump);
        VirtualProtect(patch.at, kJump, was, &was);
    }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    release();
    Say("row: math twin jumped=" + std::to_string(patches.size()) + " left=" + (left.empty() ? "-" : left));
    return true;
}

void Probe(const std::vector<Fn> &table, int copy) {
    coop::Sha256 digest;
    long long    differs = 0;
    long long    runtime_differs = 0;
    for (const Fn &fn : table) {
        void         *theirs = g_math_row.runtime != nullptr ? reinterpret_cast<void *>(GetProcAddress(g_math_row.runtime, fn.name)) : nullptr;
        std::uint64_t seed = 1469598103934665603ULL;
        for (const char *c = fn.name; *c != 0; ++c) {
            seed = (seed ^ static_cast<unsigned char>(*c)) * 1099511628211ULL;
        }
        Bits bits{seed | 1};
        int  mine = 0;
        int  runtime = 0;
        for (int i = 0; i < kInputs; ++i) {
            double in[3] = {};
            for (int a = 0; a < Arity(fn.kind); ++a) {
                in[a] = Take(bits, fn.arg[a]);
            }
            SetFma3(1);
            const std::uint64_t on = Call(fn.kind, fn.at, in);
            const std::uint64_t runtime_on = theirs != nullptr ? Call(fn.kind, theirs, in) : 0;
            SetFma3(0);
            const std::uint64_t off = Call(fn.kind, fn.at, in);
            const std::uint64_t runtime_off = theirs != nullptr ? Call(fn.kind, theirs, in) : 0;
            SetFma3(1);
            mine += on != off ? 1 : 0;
            runtime += runtime_on != runtime_off ? 1 : 0;
            digest.Add(&on, sizeof on);
        }
        if (mine != 0 || runtime != 0) {
            Say(std::string("row: math fn=") + fn.name + " differs=" + std::to_string(mine) + " runtime_differs=" + std::to_string(runtime));
        }
        differs += mine;
        runtime_differs += runtime;
    }
    Say("row: math probe copy=" + std::to_string(copy) + " functions=" + std::to_string(table.size()) + " inputs=" + std::to_string(kInputs) +
        " differs=" + std::to_string(differs) + " runtime_differs=" + std::to_string(runtime_differs) + " digest=" +
        coop::HexOf(digest.Done()).substr(0, 16) + " fma3=" + std::to_string(g_math_row.get_fma3 != nullptr ? g_math_row.get_fma3() : -1));
}

} // namespace

void coop::testhooks::MathRowFrame(long long row_tick) {
    Configure();
    if (g_math_row.plain_copy < 0 || g_math_row.probed || row_tick < 1) {
        return;
    }
    const std::vector<Fn> table = Table();
    if (coop::SwitchOn(coop::TestSwitch::kMathRuntime) && !g_math_row.jumped) {
        g_math_row.jumped = JumpToRuntime(table);
        if (!g_math_row.jumped) {
            return;
        }
    }
    g_math_row.probed = true;
    const int copy = ThisCopy();
    Probe(table, copy);
    if (copy == g_math_row.plain_copy) {
        SetFma3(0);
        Say("row: math plain copy=" + std::to_string(copy) + " fma3=" + std::to_string(g_math_row.get_fma3 != nullptr ? g_math_row.get_fma3() : -1));
    }
}
