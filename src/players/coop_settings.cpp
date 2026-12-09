// coop_settings.cpp: the co-op settings in force (coop_settings.hpp). Jep, 2026-12-09.
#include "coop/players/coop_settings.hpp"

#include "coop/players/roster.hpp"

namespace coop {
namespace {

// SHARED, lifetime: process. The values in force: the leader's, as TakeCoopSettings last gave them (the same on every copy
// once stage 7 carries the leader's as its command).
struct InForce {
    CoopSettings settings;
};
InForce g_in_force;

// SHARED, lifetime: session (from link's first frame taken to its close). The member table's leader at the frame taken last,
// the same on every copy at every frame (members.hpp); nothing unlinked.
struct TableLeader {
    std::optional<std::optional<PlayerNo>> leader;
};
TableLeader g_table_leader;

bool InSession() {
    return roster::LowestIn().has_value();
}

} // namespace

const CoopSettings &CoopSettingsInForce() {
    return g_in_force.settings;
}

void TakeCoopSettings(const CoopSettings &settings) {
    g_in_force.settings = settings;
}

std::optional<PlayerNo> SessionLeader() {
    return g_table_leader.leader ? *g_table_leader.leader : roster::LowestIn();
}

void SetSessionLeader(std::optional<std::optional<PlayerNo>> table_leader) {
    g_table_leader.leader = table_leader;
}

void ResetTableLeader(PlayerNo player) {
    if (g_table_leader.leader && (!*g_table_leader.leader || **g_table_leader.leader == player)) {
        g_table_leader.leader.reset();
    }
}

bool SetsCoopSettings(std::optional<PlayerNo> player) {
    const std::optional<PlayerNo> leader = SessionLeader();
    return !leader || (player && *player == *leader);
}

bool TradeOnlyTogether() {
    return InSession() && g_in_force.settings.trade_only_together;
}

bool ReviveFromAnywhere() {
    return InSession() && g_in_force.settings.revive_anywhere;
}

bool FastTransitions() {
    return g_in_force.settings.fast_transitions;
}

bool AquariumShared() {
    return g_in_force.settings.aquarium_shared;
}

bool SupportUnique() {
    return InSession() && g_in_force.settings.support_unique;
}

} // namespace coop
