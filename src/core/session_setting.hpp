// session_setting.hpp: the settings of a session (design-principles B1, B4; DCO2-NEW-coop-s7-host-settings). Jep, 2026-12-14.
// One value on every copy of a group, the leader's to change (DC1's kSharedKeys and kCmdSetting): the Hello's six step settings in
// its StepSetting order (session\hello.hpp; a joiner takes the host's for the session, its own config.json kept), then the game's
// Time Speed (its save's fast_time, the world clock's pace) and the Co-op page's three rows, and the aquarium shared (decision 55). Here in core, each with its name
// (its config.json key) and range, so that session (the Hello and the command) and players (the values in force,
// players\session_settings.cpp) read the one list.
#pragma once

#include <cstdint>

namespace coop {

enum class SessionSetting : std::uint8_t {
    kMoreMonsters,
    kTransformationStats,
    kTransformationExp,
    kSharedBadgeExp,
    kSphedaHandicap,
    kAutoUseEventItem,
    kTimeSpeed,
    kTradeOnlyTogether,
    kReviveAnywhere,
    kFastTransitions,
    kAquariumShared, // decision 55, the host's; 0: each player's own aquarium (decision 161, the Co-op page's fourth row)
    kCount
};
inline constexpr int kSessionSettings = static_cast<int>(SessionSetting::kCount);
inline constexpr int kSessionStepSettings = static_cast<int>(SessionSetting::kTimeSpeed); // the first, the Hello's step settings

struct SessionSettingLine {
    const char *name; // its config.json key: "game.more_monsters", "game.time_speed", "coop.transitions"
    int         high; // its values are 0 to this
};
inline constexpr SessionSettingLine kSessionSettingLines[kSessionSettings] = {
    {"game.more_monsters", 1},
    {"game.transformation_stats", 1},
    {"game.transformation_exp", 1},
    {"game.shared_badge_exp", 1},
    {"game.spheda_handicap", 5},
    {"game.auto_use_event_item", 1},
    {"game.time_speed", 1},
    {"coop.trade_only_together", 1},
    {"coop.revive_from_anywhere", 1},
    {"coop.transitions", 1},
    {"coop.aquarium_shared", 1},
};

constexpr const char *SessionSettingName(SessionSetting setting) {
    return setting < SessionSetting::kCount ? kSessionSettingLines[static_cast<int>(setting)].name : "?";
}
constexpr int SessionSettingHigh(SessionSetting setting) {
    return setting < SessionSetting::kCount ? kSessionSettingLines[static_cast<int>(setting)].high : 0;
}

} // namespace coop
