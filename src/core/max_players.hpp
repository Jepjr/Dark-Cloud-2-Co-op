// max_players.hpp: kMaxPlayers, the one count every player table, loop, menu and wire field is sized by (design-principles
// A1). Jep, 2026-12-07. Four, two joining at first (the owner, 2026-12-05). The build sets COOP_MAX_PLAYERS only for landcheck's
// compile of src\ at 2 and 8 (build.ps1 -MaxPlayers, maxcompile.py): a table sized by hand or a count assumed stops it there.
// playerlint refuses a second definition of either name.
#pragma once

#ifndef COOP_MAX_PLAYERS
#define COOP_MAX_PLAYERS 4
#endif

namespace coop {
inline constexpr int kMaxPlayers = COOP_MAX_PLAYERS;
static_assert(kMaxPlayers > 1, "co-op needs more than one player");
} // namespace coop
