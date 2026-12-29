// load_steps.cpp: see load_steps.hpp. Jep, 2026-12-29.
#include "coop/players/load_steps.hpp"

#include <exception>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xmmintrin.h>
#endif

namespace coop {

struct StepLoad::State {
    std::function<int()> routine;
    void                *own = nullptr, *caller = nullptr;
    unsigned int         floats = 0; // the caller's rounding: the routine computes as in the caller's frame
    bool                 go = true;
    std::optional<int>   result;
    std::exception_ptr   thrown;
};

namespace {
// SHARED, lifetime: tick (set and cleared around one part of a load, alike on every copy). sum: none: none runs between ticks. The routine that runs now.
void *g_runs = nullptr;
} // namespace

bool StepLoad::Runs() {
    return g_runs != nullptr;
}

#if defined(_WIN32)

StepLoad::StepLoad(std::function<int()> routine) : state_(std::make_unique<State>()) {
    constexpr std::size_t kCommit = 256 * 1024, kStack = 8 * 1024 * 1024; // (address space alone, till it is used)
    state_->routine = std::move(routine);
    const auto main = [](void *at) {
        State &state = *static_cast<State *>(at);
        _mm_setcsr(state.floats);
        try {
            state.result = state.routine();
        } catch (...) {
            state.thrown = std::current_exception();
            state.result = 0;
        }
        SwitchToFiber(state.caller); // (never entered again)
    };
    state_->own = CreateFiberEx(kCommit, kStack, FIBER_FLAG_FLOAT_SWITCH, main, state_.get());
}

StepLoad::~StepLoad() {
    try {
        while (state_->own != nullptr && state_->caller != nullptr && !state_->result) {
            Go(false);
        }
    } catch (...) { // (its failure is nobody's any more)
    }
    if (state_->own != nullptr) {
        DeleteFiber(state_->own);
    }
}

std::optional<int> StepLoad::Go(bool go) {
    State &state = *state_;
    if (state.result) {
        return state.result;
    }
    if (state.own == nullptr) { // (no stack for it: whole, in this frame)
        state.result = state.routine();
        return state.result;
    }
    if (!IsThreadAFiber()) {
        ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
    }
    state.caller = GetCurrentFiber();
    state.floats = _mm_getcsr();
    state.go = go;
    void *const before = std::exchange(g_runs, static_cast<void *>(&state));
    SwitchToFiber(state.own);
    g_runs = before;
    if (state.thrown) {
        std::rethrow_exception(std::exchange(state.thrown, nullptr));
    }
    return state.result;
}

bool StepLoad::Stop() {
    if (g_runs == nullptr) {
        return true;
    }
    State &state = *static_cast<State *>(g_runs);
    if (GetCurrentFiber() != state.own) {
        return true;
    }
    SwitchToFiber(state.caller);
    return state.go;
}

#else // whole, in one frame, as before

StepLoad::StepLoad(std::function<int()> routine) : state_(std::make_unique<State>()) {
    state_->routine = std::move(routine);
}

StepLoad::~StepLoad() = default;

std::optional<int> StepLoad::Go(bool) {
    if (!state_->result) {
        state_->result = state_->routine();
    }
    return state_->result;
}

bool StepLoad::Stop() {
    return true;
}

#endif

} // namespace coop
