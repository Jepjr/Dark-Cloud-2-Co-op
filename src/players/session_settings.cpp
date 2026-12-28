// session_settings.cpp: the session settings in force (session_settings.hpp). Jep, 2026-12-14.
// DC1's answer, ported (DCO-26 NetplayHelloAdopt and its ConfigSetSession restore; DCO-147, 194 kSharedKeys and kCmdSetting):
// a joiner plays on the host's settings for the session and its config.json keeps its own; a change of one while linked is the
// leader's word (player 1's in DC1), run on every copy from one tick; the changer's file keeps it, another copy's does not.
// DC2 differs from DC1: the joiner takes them with its anchor (TakeRows: every arrival, one way in), not from the Hello, which only
// names them (the joiner's answer says which: lobby\join_heard.cpp); Time Speed is the save's (pads.cpp), not config.json's; and
// the port's ConfigSave always writes, so the seam pair round its write (recipe 1470) puts the copy's own values in what it writes.
#include "coop/players/session_settings.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

// CONST. The six step settings, each its Config field, in the Hello's order (their names and ranges: core session_setting.hpp
// SessionSettingName, SessionSettingHigh, the Hello's too).
struct StepLine {
    SessionSetting setting;
    int (*get)(const Config &config);
    void (*set)(Config &config, int value);
};
constexpr StepLine kStepLines[] = {
    {SessionSetting::kMoreMonsters, [](const Config &c) { return c.more_monsters ? 1 : 0; },
     [](Config &c, int v) { c.more_monsters = v != 0; }},
    {SessionSetting::kTransformationStats, [](const Config &c) { return c.transformation_stats ? 1 : 0; },
     [](Config &c, int v) { c.transformation_stats = v != 0; }},
    {SessionSetting::kTransformationExp, [](const Config &c) { return c.transformation_exp ? 1 : 0; },
     [](Config &c, int v) { c.transformation_exp = v != 0; }},
    {SessionSetting::kSharedBadgeExp, [](const Config &c) { return c.shared_badge_exp ? 1 : 0; },
     [](Config &c, int v) { c.shared_badge_exp = v != 0; }},
    {SessionSetting::kSphedaHandicap, [](const Config &c) { return std::clamp(c.spheda_handicap, 0, kSphedaHandicapMax); },
     [](Config &c, int v) { c.spheda_handicap = std::clamp(v, 0, kSphedaHandicapMax); }},
    {SessionSetting::kAutoUseEventItem, [](const Config &c) { return c.auto_use_event_item ? 1 : 0; },
     [](Config &c, int v) { c.auto_use_event_item = v != 0; }},
};
static_assert(std::size(kStepLines) == static_cast<std::size_t>(kSessionStepSettings), "a line for each step setting, in order");

bool IsStep(SessionSetting setting) {
    return static_cast<int>(setting) < kSessionStepSettings;
}
const StepLine &LineOf(SessionSetting setting) {
    return kStepLines[static_cast<int>(setting)];
}

// LOCAL, lifetime: link (ended at its close). This copy's own step settings (its config.json's) while the ones in force may be
// another's: from the session's first take or heard change on this copy (held) to its end (SessionSettingsEnded). ConfigSave writes these; the
// session's are kept beside them across the write (in_force).
struct OwnStep {
    bool held = false;
    int  own[kSessionStepSettings] = {};
    int  in_force[kSessionStepSettings] = {};
};
OwnStep g_own_step;
// LOCAL, lifetime: link (ended at its close). The Time Speed this copy's player set itself while linked (the session's leader then),
// or nothing: the one its save keeps at the session's end (SessionSettingsEnded's answer; state OwnOptionsEnded puts it there).
std::optional<int> g_own_time_set;

void Hold() {
    if (g_own_step.held) {
        return;
    }
    g_own_step.held = true;
    for (const StepLine &line : kStepLines) {
        g_own_step.own[static_cast<int>(line.setting)] = line.get(ConfigGet());
    }
}

const char *Name(SessionSetting setting) {
    return SessionSettingName(setting); // (the one list of names and ranges: core session_setting.hpp)
}

int High(SessionSetting setting) {
    return SessionSettingHigh(setting);
}

// One value into force on this copy. own: this copy's player made it (its config.json keeps it, as the changer's in DC1).
void PutInForce(SessionSetting setting, int value, bool own, const char *why) {
    value = std::clamp(value, 0, High(setting));
    if (IsStep(setting)) {
        Hold();
        if (own) {
            g_own_step.own[static_cast<int>(setting)] = value;
        }
        Config config = ConfigGet();
        if (LineOf(setting).get(config) != value) {
            LineOf(setting).set(config, value);
            ConfigChange(config); // (the port's own store of a change; ConfigSave writes this copy's own: CoopSeamConfigSaving)
        }
    } else if (setting == SessionSetting::kTimeSpeed) {
        SetSessionTimeSpeed(value);
        if (own && SessionSettingsByCommand()) {
            g_own_time_set = value;
        }
    } else if (setting == SessionSetting::kAquariumShared) {
        if (SwitchOn(TestSwitch::kAquariumOwnRefused)) { // (the twin: a 0 heard stays shared, as before)
            value = 1;
        }
        CoopSettings next = CoopSettingsInForce();
        next.aquarium_shared = value != 0;
        TakeCoopSettings(next);
        if (!SessionSettingsByCommand()) { // (no link: in force at once; linked, the world step's start puts it in: asks.cpp RunWorldAsks)
            PickAquarium();
        }
    } else {
        CoopSettings next = CoopSettingsInForce();
        (setting == SessionSetting::kTradeOnlyTogether ? next.trade_only_together
         : setting == SessionSetting::kReviveAnywhere  ? next.revive_anywhere
                                                       : next.fast_transitions) = value != 0;
        TakeCoopSettings(next);
    }
    LogLine("players: session setting %s is %d on this copy (%s%s)\n", Name(setting), value, why,
            IsStep(setting) && !own && g_own_step.own[static_cast<int>(setting)] != value ? "; config.json keeps this copy's own" : "");
}

void SettingsPart(state::Fields &fields) {
    std::int32_t values[kSessionSettings] = {};
    for (int i = 0; i < kSessionSettings; ++i) {
        values[i] = SessionSettingNow(static_cast<SessionSetting>(i));
    }
    fields.Field("values", values, sizeof values);
}

} // namespace

int SessionSettingNow(SessionSetting setting) {
    if (IsStep(setting)) {
        return LineOf(setting).get(ConfigGet());
    }
    const CoopSettings &coop = CoopSettingsInForce();
    switch (setting) {
        case SessionSetting::kTimeSpeed: return SessionTimeSpeed() != 0 ? 1 : 0;
        case SessionSetting::kTradeOnlyTogether: return coop.trade_only_together ? 1 : 0;
        case SessionSetting::kReviveAnywhere: return coop.revive_anywhere ? 1 : 0;
        case SessionSetting::kFastTransitions: return coop.fast_transitions ? 1 : 0;
        case SessionSetting::kAquariumShared: return coop.aquarium_shared ? 1 : 0;
        default: return 0;
    }
}

std::optional<SessionSetting> SessionStepSettingOfKey(const std::string &key) {
    for (const StepLine &line : kStepLines) {
        if (key == SessionSettingName(line.setting)) {
            return line.setting;
        }
    }
    return std::nullopt;
}

int StepSettingIn(const Config &config, SessionSetting setting) {
    return IsStep(setting) ? LineOf(setting).get(config) : 0;
}

bool SessionSettingsByCommand() {
    return LockstepInputsOn();
}

void ChangeSessionSetting(PlayerNo player, SessionSetting setting, int value) {
    if (!SessionSettingsByCommand()) {
        PutInForce(setting, value, true, "its own change, no link");
        return;
    }
    PlayerSettings &asks = OwnRow(player).settings;
    if (asks.count >= PlayerSettings::kMost) {
        LogLine("players: player %d's change of %s with %d not handed on yet: dropped\n", player.number(), Name(setting), asks.count);
        return;
    }
    asks.list[static_cast<std::size_t>(asks.count++)] = PlayerSetting{static_cast<int>(setting), value};
    LogLine("players: player %d asks %s %d (its command, in force on every copy from its tick)\n", player.number(), Name(setting), value);
}

void HearSettings(PlayerNo player, PlayerSettings &kept) {
    for (int i = 0; i < kept.count; ++i) {
        const PlayerSetting &one = kept.list[static_cast<std::size_t>(i)];
        if (one.setting < 0 || one.setting >= kSessionSettings) {
            continue;
        }
        char why[64];
        std::snprintf(why, sizeof why, "player %d's word", player.number());
        PutInForce(static_cast<SessionSetting>(one.setting), one.value, OwnRow(player).PlaysNow(), why);
    }
    kept = PlayerSettings{};
}

std::vector<unsigned char> SessionSettingsBytes() {
    std::vector<unsigned char> bytes;
    for (int i = 0; i < kSessionSettings; ++i) {
        bytes.push_back(static_cast<unsigned char>(SessionSettingNow(static_cast<SessionSetting>(i))));
    }
    return bytes;
}

bool TakeSessionSettings(const unsigned char *bytes, std::size_t size, bool put) {
    if (size != static_cast<std::size_t>(kSessionSettings)) {
        return false;
    }
    for (int i = 0; i < kSessionSettings; ++i) {
        if (bytes[i] > High(static_cast<SessionSetting>(i))) {
            return false;
        }
    }
    for (int i = 0; put && i < kSessionSettings; ++i) {
        PutInForce(static_cast<SessionSetting>(i), bytes[i], false, "the leader's, with its anchor");
    }
    return true;
}

std::optional<int> SessionSettingsEnded() {
    SessionTimeSpeedEnded();
    std::optional<int> set = std::exchange(g_own_time_set, std::nullopt);
    if (SwitchOn(TestSwitch::kOwnTimeBefore)) { // (the twin: the one from before the session, whoever changed it, as before)
        set.reset();
    }
    if (!g_own_step.held) {
        return set;
    }
    Config config = ConfigGet();
    for (const StepLine &line : kStepLines) {
        line.set(config, g_own_step.own[static_cast<int>(line.setting)]);
    }
    g_own_step = OwnStep{};
    ConfigChange(config);
    LogLine("players: the session ended: this copy's own step settings in force again\n");
    return set;
}

void SessionSettingsStart() {
    state::AddWorldPart("session settings", SettingsPart);
}

} // namespace coop

using namespace coop;

void CoopSeamConfigSaving(Config *config) {
    if (config == nullptr || !g_own_step.held || SwitchOn(TestSwitch::kConfigSession)) { // (the twin: the session's written, as before)
        return;
    }
    for (const StepLine &line : kStepLines) {
        g_own_step.in_force[static_cast<int>(line.setting)] = line.get(*config);
        line.set(*config, g_own_step.own[static_cast<int>(line.setting)]);
    }
}

void CoopSeamConfigSaved(Config *config) {
    if (config == nullptr || !g_own_step.held || SwitchOn(TestSwitch::kConfigSession)) {
        return;
    }
    for (const StepLine &line : kStepLines) {
        line.set(*config, g_own_step.in_force[static_cast<int>(line.setting)]);
    }
}
