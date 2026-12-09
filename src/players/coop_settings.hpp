// coop_settings.hpp: the co-op settings a player changes in the game (the Co-op page of PC SETTINGS; mockup 7, SD 119; DC1's
// Options > Co-op page): the values in force, SHARED. Jep, 2026-12-09.
// Three, as DC1's: Trade only together (DC1 coop_swap_same_zone), Revive from anywhere (coop_revive_anywhere), Transitions
// (coop_fast_transitions). Each copy keeps its own in co-op's own file (view\settings_page.cpp: LOCAL, never read by the step);
// the values in force are one, the same on every copy: the leader's (the session's lowest player in; with nobody in, the
// copy's own player). They come in only by TakeCoopSettings: at the copy's start from its own file, then, linked, from the
// session (players session_settings.cpp: the leader's page change is its command, kSetting, in force on every copy at its
// tick; a joiner takes the session's with the anchor), and at the session's end from the copy's own file again. A joiner's
// own file is never changed by the host's values (DC1).
// What they do in play is stage 10's: each is read by one function here, and only there.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

namespace coop {

struct CoopSettings {
    bool trade_only_together = false; // On: a hero trade is asked only in the same area. Off (the default, as DC1): from anywhere
    bool revive_anywhere = false;     // On: a call for help reaches every player and anyone revives from anywhere (plan.md a10)
    bool fast_transitions = false;    // Fast: doors, area cards and fades as short as they can be, single player too
    // Decision 55 (DC1 game.coop_fishing_shared): the aquarium and all its features shared, the default; Off (decision 161, the page's fourth
    // row): each player's own aquarium, kept with its profile's bag (players bags.cpp; DC1's view over each one's own,
    // coop_inventory_fishpools.ipp:3-21, but one aquarium each, not everyone's added up: a DC2 aquarium holds 12 fish, userdata.hpp:497).
    bool aquarium_shared = true;
    // Decision 59 and 160 (s10-support-own): no two players with the same support character, the default ON. No page row and no file key
    // yet (its row waits for a mockup), so ON alone is in force: every copy has it from its start.
    bool support_unique = true;
    bool operator==(const CoopSettings &) const = default;
};

// The values in force (the leader's).
const CoopSettings &CoopSettingsInForce();
// The values in force from now (the one way in: the copy's start, the session's settings: session_settings.cpp).
void TakeCoopSettings(const CoopSettings &settings);
// Whether player may change them: the session's leader, or anyone with nobody in. Every other player's page shows them dimmed
// and refuses a change.
bool SetsCoopSettings(std::optional<PlayerNo> player);
// The session's leader, the one every leader's rule asks (the settings pages, the Time Speed ask): linked, the member table's
// at the frame taken last (link hands it down each frame: SetSessionLeader), the one that judges a leader's command; else the
// lowest player in. One source: a page that let a player change what the table then refused locked the settings (12-14 review).
std::optional<PlayerNo> SessionLeader();
// Link's, each frame it takes (FollowApplied), and nothing at the session's end (the lowest player in again).
void SetSessionLeader(std::optional<std::optional<PlayerNo>> table_leader);
// The record registry's (start.cpp): a player that leaves, or a session's start, takes the table's leader with it when it was
// the leader (the lowest player in until link's next frame hands the table's down).
void ResetTableLeader(PlayerNo player);

// The one reader of each (stage 10's rules ask these, nothing else). Trade only together and Revive from anywhere matter
// only in co-op (false with nobody in); Transitions applies in single player too.
bool TradeOnlyTogether();
bool ReviveFromAnywhere();
bool FastTransitions();
bool AquariumShared(); // (players bags.cpp PickAquarium: which aquarium the game's record holds)
bool SupportUnique();  // (support.cpp; false with nobody in)

} // namespace coop
