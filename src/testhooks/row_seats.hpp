// row_seats.hpp: which players each copy of a link row plays, and from which pad (s14-two-seats; DC1 six-players.md D4 "seats per copy").
// Jep, 2026-12-21. DC2_LINK_SEATS=<n>: n players a copy, in their order: with 2, copy 1 plays players 1 and 2, copy 2 plays 3 and 4. Unset:
// one, copy c plays player c. In a real game every player has a copy, a pane of a split screen too (design-principles H2), and a copy that comes in brings
// that one: so a copy with more ends its row as it would meet a group it parted from (link_frame.ipp). The one place a copy's number and a player's meet: everything of a row that needs one from the
// other asks here (playerlint copy_as_player refuses the rest). Game-free: seats-selftest.cpp plays its session without the game.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <optional>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/wire/datagram.hpp"

namespace coop::testhooks {

// The pad ports the game reads on a copy (CGamePad::pad; players_roster.ipp holds the two equal). A seat past them reads nothing.
inline constexpr int kCopyPads = 2;

class RowSeats {
public:
    constexpr explicit RowSeats(int each = 1) : each_(std::clamp(each, 1, kMaxPlayers)) {}

    constexpr int each() const { // players a copy
        return each_;
    }
    // Whether so many copies' players are all players there can be (else the row is refused, never played with fewer).
    constexpr bool Fits(int copies) const {
        return copies >= 1 && copies <= kMaxPlayers / each_;
    }
    constexpr int CopyOf(PlayerNo player) const {
        return player.row() / each_ + 1;
    }
    // Copy c's players; none for a copy no player is left for.
    constexpr wire::PlayerSet PlayersOf(int copy) const {
        wire::PlayerSet set;
        for (PlayerNo player : AllPlayers()) {
            set = CopyOf(player) == copy ? set.With(wire::PlayerSet::Of(player)) : set;
        }
        return set;
    }
    // The players of copies 1 to `copies`: the row's session.
    constexpr wire::PlayerSet PlayersIn(int copies) const {
        wire::PlayerSet set;
        for (int copy = 1; copy <= copies; ++copy) {
            set = set.With(PlayersOf(copy));
        }
        return set;
    }
    // Copy c's first player: the one a row's act of "copy c's player" is for.
    constexpr std::optional<PlayerNo> FirstOf(int copy) const {
        for (PlayerNo player : AllPlayers()) {
            if (CopyOf(player) == copy) {
                return player;
            }
        }
        return std::nullopt;
    }
    // The pad of its copy a player plays from, a different one for each player of a copy. By the player's number over the copy's ports,
    // so with one player a copy copy 2's still reads the second port, as every such row's pads are written.
    constexpr std::optional<Seat> PadOf(PlayerNo player) const {
        return Seat::FromPadIndex(player.row() % std::max(each_, kCopyPads));
    }

private:
    int each_;
};

// The row's (DC2_LINK_SEATS), read anew each time: a copy's environment never changes.
inline RowSeats LinkSeats() {
    const char *each = std::getenv("DC2_LINK_SEATS");
    return RowSeats(each != nullptr ? std::atoi(each) : 1);
}

} // namespace coop::testhooks
