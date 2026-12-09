// own_options.cpp: this copy's own options outside a save (view.hpp; DCO2-NEW-coop-s7-own-options-kept). Jep, 2026-12-15.
// DC1's options are each copy's own config.json, written at each change its player makes, in a session or not, and every game
// starts from them (netplay.cpp KeepOwnOptions, DCO-145, 146, 211, 212). DC2 keeps its options in the save document
// (SV_CONFIG_OPTION): a joiner's save is never written and the title makes them the game's defaults at each entry, so a change
// made in a session was gone at its end. Our own file holds them, coop_options.json beside the port's config.json (as
// coop_settings.json): {"version": 1, "options": {"<name>": <value>, ...}}, only the options its player ever changed.
//   - Written by the player's own change alone: its Options page closed (CoopSeamOptionsPageClosed: the options the page
//     changed), the map's size key (the floor's, CoopSeamPlayerOwnPass; Spheda's, CoopSeamMapSizeKey). Never a value the
//     session put in force (Time Speed on a page that may not set it) and never one a loaded save brought: neither comes here.
//   - Read as the title makes its options (CoopSeamTitleOptions): its Options page, a join and a New Game start from them, by
//     the game's own copies of the title's options; Continue takes its save's, as the game does. No file: the game's defaults.
//   - A file that is damaged or of a later version gives nothing, said once; a later version's is never written over, a damaged
//     one is at the next change. A name or a value this build does not know is kept in the file and changes nothing here.
// Each copy's own (LOCAL): the step never reads it. Whose seat's options they are is not in it (open: split play's seats).
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

#include <nlohmann/json.hpp>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/player_table.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// CONST. Every option of SV_CONFIG_OPTION: its name (the save document's own, save_json.cpp), its highest value (the Options
// page's choices less one, menuop.cpp choice_num) and its field.
struct OptionLine {
    const char *name;
    int         high;
    std::size_t bytes;
    int (*get)(const SV_CONFIG_OPTION &options);
    void (*set)(SV_CONFIG_OPTION &options, int value);
};
template <auto Field> constexpr OptionLine Line(const char *name, int high = 1) {
    using Value = std::remove_cvref_t<decltype(std::declval<SV_CONFIG_OPTION &>().*Field)>;
    return {name, high, sizeof(Value), [](const SV_CONFIG_OPTION &o) { return static_cast<int>(o.*Field); },
            [](SV_CONFIG_OPTION &o, int v) { o.*Field = static_cast<Value>(v); }};
}
constexpr OptionLine kTimeSpeedLine = Line<&SV_CONFIG_OPTION::fast_time>("fast_time");
constexpr OptionLine kMapLine = Line<&SV_CONFIG_OPTION::map>("map", SV_CONFIG_MAP_LARGE);
constexpr OptionLine kLines[] = {
    Line<&SV_CONFIG_OPTION::cursor_save>("cursor_save"),
    Line<&SV_CONFIG_OPTION::vibration>("vibration"),
    Line<&SV_CONFIG_OPTION::message_speed>("message_speed"),
    Line<&SV_CONFIG_OPTION::sound_mode>("sound_mode"),
    kTimeSpeedLine,
    kMapLine,
    Line<&SV_CONFIG_OPTION::enemy_hp>("enemy_hp"),
    Line<&SV_CONFIG_OPTION::damage_off>("damage_off"),
    Line<&SV_CONFIG_OPTION::unk_24>("unk_24"),
    Line<&SV_CONFIG_OPTION::monster_name>("monster_name"),
    Line<&SV_CONFIG_OPTION::anger_counter>("anger_counter"),
    Line<&SV_CONFIG_OPTION::dof_off>("dof_off"),
    Line<&SV_CONFIG_OPTION::caption_off>("caption_off"),
    Line<&SV_CONFIG_OPTION::pause_overlay_off>("pause_overlay_off"),
    Line<&SV_CONFIG_OPTION::eye_reverse>("eye_reverse"),
    Line<&SV_CONFIG_OPTION::rot_normal>("rot_normal"),
};
constexpr std::size_t LinesBytes() {
    std::size_t bytes = 0;
    for (const OptionLine &line : kLines) {
        bytes += line.bytes;
    }
    return bytes;
}
static_assert(LinesBytes() + sizeof(SV_CONFIG_OPTION::unk_18) + sizeof(SV_CONFIG_OPTION::unk_38) == sizeof(SV_CONFIG_OPTION),
              "a line for every option the game's save holds");

constexpr int            kVersion = 1;
constexpr std::uintmax_t kFileMost = 1u << 16; // the file is a few lines: anything larger is not ours

// LOCAL, lifetime: process. What was said of a file that gives nothing (once each).
struct Said {
    bool damaged = false;
    bool newer = false;
};
Said g_said;

std::filesystem::path KeptPath() {
    return (PathsSaveRoot() / ".." / "coop_options.json").lexically_normal();
}

// The file as it stands: none or damaged, an empty one of this version (said when damaged); nothing at all: not ours to write
// (a later version's, or there and unread).
std::optional<nlohmann::json> KeptFile() {
    const nlohmann::json none = {{"version", kVersion}, {"options", nlohmann::json::object()}};
    std::error_code      error;
    const auto           path = KeptPath();
    if (!std::filesystem::exists(path, error)) {
        return none;
    }
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    nlohmann::json       root;
    if (!error && size > 0 && size <= kFileMost) {
        std::string text(static_cast<std::size_t>(size), ' ');
        if (FilesRead(path, text.data(), text.size()) != text.size()) {
            LogLine("options: coop_options.json could not be read: the game's own options hold\n");
            return std::nullopt;
        }
        root = nlohmann::json::parse(text, nullptr, false);
    }
    const auto version = root.is_object() ? root.find("version") : root.end();
    const bool numbered = root.is_object() && version != root.end() && version->is_number_integer();
    if (numbered && version->get<std::int64_t>() > kVersion) {
        if (!g_said.newer) {
            g_said.newer = true;
            LogLine("options: coop_options.json is a later version's: the game's own options hold, the file kept as it is\n");
        }
        return std::nullopt;
    }
    if (!numbered || !root.contains("options") || !root["options"].is_object()) {
        if (!g_said.damaged) {
            g_said.damaged = true;
            LogLine("options: coop_options.json is not an options file: the game's own options hold\n");
        }
        return none;
    }
    return root;
}

// The lines `changed` says, kept in the file with `options`' values: the rest of the file as it stands.
template <class Changed> void Keep(const SV_CONFIG_OPTION &options, Changed &&changed) {
    if (SwitchOn(TestSwitch::kOwnOptionsUnkept)) { // (the twin: nowhere to keep them, as before)
        return;
    }
    std::string words;
    for (const OptionLine &line : kLines) {
        if (changed(line)) {
            words += std::string(words.empty() ? "" : ", ") + line.name + " " + std::to_string(line.get(options));
        }
    }
    if (words.empty()) {
        return;
    }
    std::optional<nlohmann::json> root = KeptFile();
    if (!root) {
        LogLine("options: this copy's own change not kept (its file is not this build's to write): %s\n", words.c_str());
        return;
    }
    for (const OptionLine &line : kLines) {
        if (changed(line)) {
            (*root)["options"][line.name] = line.get(options);
        }
    }
    const std::string text = root->dump(2) + "\n";
    const bool        kept = FilesWrite(KeptPath(), text.data(), text.size(), true) == FilesResult::kWritten;
    LogLine("options: this copy's own change %s: %s\n", kept ? "kept" : "could not be written", words.c_str());
}

// Whether Time Speed is this copy's player's to change (the session's leader, or nobody in): a joiner's page may not set it
// (CoopSeamOptionRefused), so what the page holds of it is the session's, or the page's own defaults put back (its Square).
bool SetsTimeSpeed() {
    const std::optional<PlayerNo> owner = MenuOwner();
    return SetsCoopSettings(owner ? owner : ViewPlayer());
}

} // namespace

void KeepMapSize(int size) {
    SV_CONFIG_OPTION options{};
    options.map = size;
    Keep(options, [](const OptionLine &line) { return line.name == kMapLine.name; });
}

} // namespace coop

using namespace coop;

void CoopSeamTitleOptions(SV_CONFIG_OPTION *options) {
    if (SwitchOn(TestSwitch::kOwnOptionsUnkept)) { // (the twin: the title's are the game's defaults, as before)
        return;
    }
    const std::optional<nlohmann::json> root = KeptFile();
    if (!root) {
        return;
    }
    std::string words;
    for (const OptionLine &line : kLines) {
        const auto value = (*root)["options"].find(line.name);
        if (value == (*root)["options"].end() || !value->is_number_integer() || value->get<std::int64_t>() < 0 || value->get<std::int64_t>() > line.high) {
            continue;
        }
        line.set(*options, value->get<int>());
        words += std::string(words.empty() ? "" : ", ") + line.name + " " + std::to_string(line.get(*options));
        if (line.name == std::string("sound_mode")) {
            CSnd.SetStereoMode(options->sound_mode == 0); // (the game sets it as its menu closes or a save loads; here neither runs)
        }
    }
    LogLine("options: the title starts from %s\n", words.empty() ? "the game's own options (none kept)" : ("this copy's kept options: " + words).c_str());
}

void CoopSeamOptionsPageClosed(const SV_CONFIG_OPTION *before, const SV_CONFIG_OPTION *after) {
    const bool time_speed = SetsTimeSpeed();
    Keep(*after, [&](const OptionLine &line) {
        return line.get(*before) != line.get(*after) && (time_speed || line.name != kTimeSpeedLine.name);
    });
    if (before->sound_mode != after->sound_mode) {
        CSnd.SetStereoMode(after->sound_mode == 0); // (the game's own close sets it in a game, not on the title)
    }
}

void CoopSeamMapSizeKey(int size) {
    KeepMapSize(size);
}
