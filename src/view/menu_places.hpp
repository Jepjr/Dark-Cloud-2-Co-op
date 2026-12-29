// menu_places.hpp: where each player's own menus were left (the page's cursor, the list's top line), kept from one open to the next as the game
// alone keeps it (own_part.cpp; DCO2-NEW-coop-town-small-things). The save has one record of it (CMenuSystemData) and a player's own menu's writes
// of the save are put back as its part ends, so each player's is kept here and laid in the record while that player's part runs.
// Game-free: built into the selftest (debug\build\selftest\menu-places-selftest.cpp). Jep, 2026-12-29.
#pragma once

#include <algorithm>
#include <span>
#include <vector>

#include "coop/core/player_types.hpp"

namespace coop {

class MenuPlaces {
public:
    // The player's own over the save's; one who has opened no menu yet begins from the save's, as the game does.
    void In(PlayerNo player, std::span<unsigned char> record) {
        world_.assign(record.begin(), record.end());
        if (const std::vector<unsigned char> &own = of_[player.row()]; own.size() == record.size()) {
            std::ranges::copy(own, record.begin());
        }
    }
    // What the part left is the player's, and the save's record is the world's again.
    void Out(PlayerNo player, std::span<unsigned char> record) {
        if (world_.size() != record.size()) {
            return; // (none was laid in)
        }
        of_[player.row()].assign(record.begin(), record.end());
        std::ranges::copy(world_, record.begin());
        world_.clear();
    }
    void Forget(PlayerNo player) { of_[player.row()].clear(); }

private:
    std::vector<unsigned char> of_[kMaxPlayers];
    std::vector<unsigned char> world_; // the save's own bytes while a part runs
};

} // namespace coop
