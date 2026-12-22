// ending_captions.cpp: the last ending's captions from the boss's own script (ending_captions.hpp). Jep, 2026-12-22.
#include "coop/players/ending_captions.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/script_host.hpp"

namespace coop {
namespace {

constexpr int              kShrinkAndEnding = 18200; // (d07b01's cutscene_majin_shrink_and_ending: the boss's last words, one scene to skip, then the movie)
constexpr std::string_view kBossMap = "d07b01";
constexpr int              kMostSteps = 60; // (the scene's skip, then a few frames' wait before the captions)

// The language asked and the captions set are the game's own commands; its movie, and all else, does nothing.
int Answer(int no, dc2::script::RunArguments arguments, int count) {
    if ((no == EVENT_EXT_GET_LANGUAGE || no == EVENT_EXT_SET_MOVIE_CC) && EventScript.ext_func_table != nullptr) {
        return dc2::script::InvokeRunFunction(EventScript.ext_func_table[no], arguments, count, no);
    }
    return 1;
}

} // namespace

void LastEndingCaptions() {
    if (SwitchOn(TestSwitch::kEndingCaptionsOff)) {
        return;
    }
    const std::string          path = dc2::world::MapPath(std::string(kBossMap));
    std::optional<std::string> module = luau_runtime::ModuleForScript(path + "_" + std::to_string(LanguageCode) + ".stb");
    if (!module) {
        module = luau_runtime::ModuleForScript(path + ".stb"); // (Japanese: the plain one, as LoadMapScript finds it)
    }
    if (module) {
        // (it turns them on last, right before its movie, and off after the wait behind it: done at that wait)
        script_host::Run<&Answer>(*module, kShrinkAndEnding, kMostSteps, true, [] { return EdEventInfo.caption_enable != 0; });
    }
    LogLine("players: the last ending's captions from the boss's script (%s, language %d): on=%d", module ? module->c_str() : "none",
            LanguageCode, EdEventInfo.caption_enable);
    for (int i = 0; EdEventInfo.caption_enable != 0 && i < EVENT_CAPTION_NUM; ++i) {
        const std::string_view words(EdEventInfo.caption_text[i]);
        std::uint32_t          sum = 0;
        for (const char c : words) {
            sum = sum * 31 + static_cast<unsigned char>(c);
        }
        if (!words.empty()) {
            LogLine("players: the last ending's caption %d: start %d length %d words %u", i, EdEventInfo.caption_start[i], EdEventInfo.caption_frames[i], sum);
        }
    }
}

} // namespace coop
