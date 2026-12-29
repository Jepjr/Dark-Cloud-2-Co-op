// builder_view.hpp: whose bodies a builder's own screen shows (geo-see-each-other; DC1's coop_town.cpp CoopGeoramaDrawWalker and coop_georama_own.cpp
// CoopGeoramaDrawVillagers). The game draws nobody while the Georama mode is open; with somebody else in the town the walkers and the townsfolk
// are drawn there too, and nobody who builds. A builder with the town to itself sees it as the game alone shows it.
// Game-free: built into the selftest (debug\build\selftest\builder-view-selftest.cpp). Jep, 2026-12-29.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop {

struct BuilderSees {
    bool people = false;           // the townsfolk (and the walkers with them): the game's two draws run
    bool walker[kMaxPlayers]{};    // the player's body, by row
};

template <class Here, class Builds> BuilderSees SeenByBuilder(PlayerNo builder, Here &&here, Builds &&builds) {
    BuilderSees sees;
    for (const PlayerNo player : AllPlayers()) {
        if (player != builder && here(player)) {
            sees.people = true;
            sees.walker[player.row()] = !builds(player);
        }
    }
    return sees;
}

} // namespace coop
