// session_settings.hpp: the session settings in force (core\session_setting.hpp; design-principles B1, B4, B3 one way in;
// DCO2-NEW-coop-s7-host-settings, DC1's DCO-26, 147, 194). Jep, 2026-12-14.
// One value of each on every copy of a session: the Hello's six step settings (config.json's game.*, which the game reads from
// its running Config), Time Speed (the save's fast_time: pads.cpp) and the Co-op page's three (coop_settings.hpp). They come in
// two ways only: an arriver takes the leader's with its anchor (TakeSessionSettings: a join, a rejoin, a return alike), and the
// leader changes one in its own page or menu (ChangeSessionSetting: over a link its ask, the leader's command, in force on every
// copy from its tick, HearSettings; with no link, here at once). A copy whose step settings in force are not its own player's
// (an arriver's, the host's) keeps its own in config.json: ConfigSave writes its own (CoopSeamConfigSaving), and the session's
// end puts its own back in force (SessionSettingsEnded). Summed: the world part "session settings".
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/core/session_setting.hpp"
#include "coop/players/player_table.hpp"

struct Config; // (the port's running settings)

namespace coop {

// The value in force (0 to its high: core\session_setting.hpp SessionSettingHigh).
int SessionSettingNow(SessionSetting setting);
// The Game page's row of a step setting ("game.more_monsters"), or nothing; and a step setting's value in a Config.
std::optional<SessionSetting> SessionStepSettingOfKey(const std::string &key);
int                           StepSettingIn(const Config &config, SessionSetting setting);
// Whether a change goes as the leader's command (a link is up: LockstepInputsOn), not in force at once.
bool SessionSettingsByCommand();
// The leader's own change, from its page or menu here: over a link the player's ask (its own row's settings), else in force now.
void ChangeSessionSetting(PlayerNo player, SessionSetting setting, int value);
// The asks' way (asks.cpp RunWorldAsks, every copy on one step): each in force, said; from a player this copy plays, its own file too.
void HearSettings(PlayerNo player, PlayerSettings &kept);
// The anchor's carry (link RowsBytes, TakeRows): every value in force, a byte each, and the arriver's take of them (false: not this
// build's, nothing taken; `put` false: only whether they are).
std::vector<unsigned char> SessionSettingsBytes();
bool                       TakeSessionSettings(const unsigned char *bytes, std::size_t size, bool put = true);
// The session's end on this copy (link Close): its own step settings in force again, as config.json holds them. Gives the Time
// Speed its player set itself in the session, or nothing: its save's keeper (state OwnOptionsEnded) puts that one back.
std::optional<int> SessionSettingsEnded();
// The copy's start: the world part "session settings".
void SessionSettingsStart();

// pads.cpp: the session's Time Speed set (a command heard, a take), and the one in force.
void SetSessionTimeSpeed(int fast_time);
int  SessionTimeSpeed();
// The session's end (SessionSettingsEnded): no Time Speed held; the next pad read takes the save's (this copy's own, put back
// by state OwnOptionsEnded).
void SessionTimeSpeedEnded();

} // namespace coop
