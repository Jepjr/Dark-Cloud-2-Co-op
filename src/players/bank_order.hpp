// bank_order.hpp: the order the characters' sound port is filled in again (body_as_giver.ipp FillPort, worn.ipp BanksAnew; s10-weapon-back). Jep, 2026-12-26.
// A bank's number is its place in the order the port was filled in (snd_mngr.cpp:2140, :2202), and the state names the banks by it: filled by the numbers
// the banks have, each has its number again. No game header: players-selftest.cpp fills a port of its own.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/core/switches.hpp"

namespace coop {

// Those players by their banks' numbers (`banks` by player row; none, -1: last), the lowest first.
inline std::vector<PlayerNo> BankOrder(std::vector<PlayerNo> players, const std::array<std::int32_t, kMaxPlayers> &banks) {
    const auto number = [&](PlayerNo player) {
        const std::int32_t bank = banks[static_cast<std::size_t>(player.row())];
        return bank == -1 ? 0x100u : static_cast<unsigned>(bank) >> 16 & 0xFF;
    };
    std::stable_sort(players.begin(), players.end(), [&](PlayerNo a, PlayerNo b) { return number(a) < number(b); });
    return players;
}

// As the port is filled anew for a change in the place (the twin: the lowest player first).
inline std::vector<PlayerNo> BankOrderAnew(const std::vector<PlayerNo> &players, const std::array<std::int32_t, kMaxPlayers> &banks) {
    return SwitchOn(TestSwitch::kWornBanksByPlayer) ? players : BankOrder(players, banks);
}

} // namespace coop
