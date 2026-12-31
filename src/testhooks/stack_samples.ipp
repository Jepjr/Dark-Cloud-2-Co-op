// stack_samples.ipp: see stack_samples.hpp. A part of sleep_probe.cpp. Jep, 2026-12-31. Test hook only: nothing here runs unless a row asks for it.

namespace {

constexpr int     kDeep = 40, kMost = 200;
constexpr LONGLONG kFromMs = 10; // (a usual step is over by then, and is never held)

struct Look {
    int                             count = 0;
    std::array<std::uint32_t, kDeep> at{}; // from the exe's start; 0: outside it
};

// LOCAL, lifetime: process. The row's own look at its copy's thread; `inside` says whose the looks are: the thread's beside while it is true.
struct Stacks {
    bool                     asked = false, on = false;
    HANDLE                   thread = nullptr;
    std::uintptr_t           base = 0, size = 0;
    ULONG_PTR                low = 0, high = 0; // the stack the step began on (the game's threads take turns, each on its own)
    LONGLONG                 per_ms = 1;
    std::atomic<LONGLONG>    from{0}; // the step's begin; 0: none goes on
    std::atomic<bool>        inside{false};
    std::array<Look, kMost>  looks, ended_looks; // (the next step may begin before the ended one's are said)
    int                      taken = 0, ended = 0;
    DWORD                    looker = 0;        // the thread beside
    CONTEXT                  back{};            // ... and where it goes on from a walk that read past a stack
    volatile bool            walks = false, lost = false;
};
Stacks g_stacks;

LONGLONG CounterNow() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

bool Asked() {
    if (!g_stacks.asked) {
        g_stacks.asked = true;
        const char *say = std::getenv("DC2_ROW_STACKS");
        if (say != nullptr && std::strcmp(say, "1") == 0) {
            LARGE_INTEGER rate;
            QueryPerformanceFrequency(&rate);
            g_stacks.per_ms = rate.QuadPart / 1000;
            const auto *exe = reinterpret_cast<const unsigned char *>(GetModuleHandleW(nullptr));
            const auto *head = reinterpret_cast<const IMAGE_NT_HEADERS *>(exe + reinterpret_cast<const IMAGE_DOS_HEADER *>(exe)->e_lfanew);
            g_stacks.base = reinterpret_cast<std::uintptr_t>(exe);
            g_stacks.size = head->OptionalHeader.SizeOfImage;
            g_stacks.on = DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_stacks.thread, 0, FALSE, DUPLICATE_SAME_ACCESS) != 0;
        }
    }
    return g_stacks.on;
}

// The held thread's calls. Nothing here takes a lock of the heap's or writes to a file: the thread may hold it.
void Walk(CONTEXT &context, Look &look) {
    look.count = 0;
    while (look.count < kDeep && context.Rip != 0 && context.Rsp >= g_stacks.low && context.Rsp + 8 < g_stacks.high) {
        const std::uintptr_t at = context.Rip - g_stacks.base;
        look.at[static_cast<std::size_t>(look.count++)] = at < g_stacks.size ? static_cast<std::uint32_t>(at) : 0;
        DWORD64           image = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &image, nullptr);
        if (function == nullptr) { // (it calls nobody: its caller's address lies on top)
            context.Rip = *reinterpret_cast<const DWORD64 *>(context.Rsp);
            context.Rsp += 8;
            continue;
        }
        void   *handler = nullptr;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, context.Rip, function, &context, &handler, &frame, nullptr);
    }
}

// A walk may meet a call half begun, whose addresses lead nowhere: that look ends there, never the game.
LONG CALLBACK WalkLost(EXCEPTION_POINTERS *fault) {
    if (!g_stacks.walks || GetCurrentThreadId() != g_stacks.looker) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    g_stacks.walks = false;
    g_stacks.lost = true;
    *fault->ContextRecord = g_stacks.back;
    return EXCEPTION_CONTINUE_EXECUTION;
}

} // namespace

void coop::testhooks::StacksStepBegins() {
    if (!Asked()) {
        return;
    }
    GetCurrentThreadStackLimits(&g_stacks.low, &g_stacks.high);
    g_stacks.taken = 0;
    g_stacks.from = CounterNow();
}

void coop::testhooks::StacksStepEnds() {
    if (!Asked()) {
        return;
    }
    g_stacks.from = 0;
    while (g_stacks.inside) { // (a look under way: it is over in some microseconds)
        SwitchToThread();
    }
    g_stacks.ended = std::exchange(g_stacks.taken, 0);
    std::copy_n(g_stacks.looks.begin(), g_stacks.ended, g_stacks.ended_looks.begin());
}

void coop::testhooks::StacksLook() {
    g_stacks.inside = true;
    if (const LONGLONG from = g_stacks.from; from != 0 && CounterNow() - from > kFromMs * g_stacks.per_ms && g_stacks.taken < kMost &&
                                             SuspendThread(g_stacks.thread) != static_cast<DWORD>(-1)) {
        CONTEXT context{};
        context.ContextFlags = CONTEXT_FULL;
        if (GetThreadContext(g_stacks.thread, &context)) {
            if (g_stacks.looker == 0) {
                g_stacks.looker = GetCurrentThreadId();
                AddVectoredExceptionHandler(1, WalkLost);
            }
            g_stacks.lost = false;
            RtlCaptureContext(&g_stacks.back);
            if (!g_stacks.lost) { // (true: come back here from its fault)
                g_stacks.walks = true;
                Walk(context, g_stacks.looks[static_cast<std::size_t>(g_stacks.taken)]);
            }
            g_stacks.walks = false;
            ++g_stacks.taken;
        }
        ResumeThread(g_stacks.thread);
    }
    g_stacks.inside = false;
}

std::vector<std::string> coop::testhooks::StacksTaken() {
    std::vector<std::string> said;
    for (int i = 0; g_stacks.on && i < g_stacks.ended; ++i) {
        const Look &look = g_stacks.ended_looks[static_cast<std::size_t>(i)];
        std::string line;
        for (int k = 0; k < look.count; ++k) {
            char at[12];
            std::snprintf(at, sizeof at, " %x", static_cast<unsigned>(look.at[static_cast<std::size_t>(k)]));
            line += at;
        }
        said.push_back(line);
    }
    return said;
}
