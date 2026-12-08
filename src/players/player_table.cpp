// player_table.cpp: the player table's rows (player_table.hpp). Jep, 2026-12-08.
#include "coop/players/player_table.hpp"

namespace coop {
namespace {

// SHARED, lifetime: session. One row per player, row 1 player 1.
PlayerSessionRow g_session_rows[kMaxPlayers];
// SHARED, lifetime: floor.
PlayerFloorRow g_floor_rows[kMaxPlayers];
// SHARED, lifetime: tick.
PlayerTickRow g_tick_rows[kMaxPlayers];
// LOCAL, lifetime: session.
PlayerOwnRow g_own_rows[kMaxPlayers];
// LOCAL, lifetime: floor.
PlayerOwnFloorRow g_own_floor_rows[kMaxPlayers];

} // namespace

PlayerSessionRow &SessionRow(PlayerNo player) {
    return g_session_rows[player.row()];
}
PlayerFloorRow &FloorRow(PlayerNo player) {
    return g_floor_rows[player.row()];
}
PlayerTickRow &TickRow(PlayerNo player) {
    return g_tick_rows[player.row()];
}
PlayerOwnRow &OwnRow(PlayerNo player) {
    return g_own_rows[player.row()];
}
PlayerOwnFloorRow &OwnFloorRow(PlayerNo player) {
    return g_own_floor_rows[player.row()];
}

std::optional<LocalPlayer> LocalPlayerOf(PlayerNo player) {
    const std::optional<Seat> seat = g_own_rows[player.row()].seat;
    if (!seat) {
        return std::nullopt;
    }
    return LocalPlayer(player, *seat);
}

void ResetSessionAway(PlayerNo player) {
    g_session_rows[player.row()].away = {}; // (who is gone stands in no place: no house, no door behind it)
}
void ResetUserData(PlayerNo player) {
    g_session_rows[player.row()].user = {};
}
void ResetFloorRow(PlayerNo player) {
    g_floor_rows[player.row()] = {};
}
void ResetTickRow(PlayerNo player) {
    g_tick_rows[player.row()] = {};
}
void ResetOwnRow(PlayerNo player) {
    g_own_rows[player.row()] = {};
}
void ResetOwnFloorRow(PlayerNo player) {
    g_own_floor_rows[player.row()] = {};
}

} // namespace coop
