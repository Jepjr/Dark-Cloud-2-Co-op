// script_host.hpp: one program of a script of the game's, run by the game's own script machine in an instance of ours, its commands ours
// (story_place.cpp: what an arrival would do; ending_captions.cpp: the last ending's captions). Jep, 2026-12-22.
// kAnswer(<command's number>, <arguments>, <their count>) answers every command the script gives, 1 for done: nothing of the game's is
// touched but by it. The machine lets one script's command run another script (luau_runtime.cpp CurrentGuard).
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "coop/players/game_api.hpp"

namespace coop::script_host {

// A loop that waits for a value nobody gives here (the fishing contest's results, i03h03 502) ends as the runtime ends a script
// that never waits, by its count of interrupts: soon here, 300 ms at the runtime's own count (luau_runtime.cpp kDefaultBudget).
constexpr std::int64_t kMostInterrupts = 50000;
constexpr std::int64_t kRuntimeInterrupts = 10000000;

// The script runtime's limit of a script that never waits, lower while it lives and the runtime's own again after, however it ends.
struct FewInterrupts {
    FewInterrupts() { luau_runtime::SetInterruptBudget(kMostInterrupts); }
    ~FewInterrupts() { luau_runtime::SetInterruptBudget(kRuntimeInterrupts); }
    FewInterrupts(const FewInterrupts &) = delete;
    FewInterrupts &operator=(const FewInterrupts &) = delete;
};

// SHARED, lifetime: tick. A script is asked ahead now, past its load: nothing of the game's ends in it, so its lists rest (CoopSeamStateMapRests).
inline bool g_ahead_now = false;
struct AheadNow {
    bool was = std::exchange(g_ahead_now, true);
    AheadNow() = default;
    ~AheadNow() { g_ahead_now = was; }
    AheadNow(const AheadNow &) = delete;
    AheadNow &operator=(const AheadNow &) = delete;
};

template <auto kAnswer, int kNo> int Command(dc2::script::RunArguments arguments, int count) {
    return kAnswer(kNo, arguments, count);
}

template <auto kAnswer, int... kNo>
constexpr std::array<dc2::script::RunFunction, sizeof...(kNo)> Commands(std::integer_sequence<int, kNo...>) {
    return {&Command<kAnswer, kNo>...};
}

// That program, until it is over, `done` says so, or it waited most_steps times. skip_scene: at its first wait the scene it is in is
// skipped as the game skips one (CRunScript::skip): its commands dropped to the scene's end, and the program goes on after it.
// with: what is to hold of the script while it runs, made once it is loaded (shot.hpp AnswersAhead).
using With = std::function<std::shared_ptr<void>(const CRunScript &script)>;
template <auto kAnswer> void Run(const std::string &module, int event_no, int most_steps, bool skip_scene, const std::function<bool()> &done, const With &with = {}) {
    std::string                                               handle = luau_runtime::MakeHandle(module);
    std::array<dc2::script::RunFunction, EVENT_EXT_FUNC_NUM> commands = Commands<kAnswer>(std::make_integer_sequence<int, EVENT_EXT_FUNC_NUM>());
    std::array<RS_STACKDATA, 16>                              values{};
    std::array<RS_CALLDATA, 4>                                calls{};
    CRunScript                                                script;
    const FewInterrupts                                       few;
    script.ext_func(commands.data(), static_cast<int>(commands.size()));
    if (script.load(std::span<u8>(reinterpret_cast<u8 *>(handle.data()), handle.size()), values, calls) && script.check_program(event_no) != 0) {
        const std::shared_ptr<void> held = with ? with(script) : nullptr;
        const AheadNow ahead;
        const int      state = script.run(event_no);
        for (int steps = 0; state == 1 && script.end == 0 && steps < most_steps && !done(); ++steps) {
            if (skip_scene && steps == 0) {
                script.skip();
            } else {
                script.resume();
            }
        }
    }
    script.DeleteProgram();
}

} // namespace coop::script_host
