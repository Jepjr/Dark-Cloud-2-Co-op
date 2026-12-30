// seat_read.hpp: where a pad read goes. Jep, 2026-12-29.
// A seat's own read is this copy's alone (PlayerOwnRow.read): the link sends it as its player's input. The tick rows are what the step reads. With no
// link the read is the step's input too. Over a link the step's is the group's frame, put in by the link (pads.cpp PutFrameInputs), and no read of the
// pads writes it: the game also reads them where no frame is taken (between two modes, in a movie, a pause's loop), and such a read put this copy's own
// stick over the frame in hand (DCO2-NEW-coop-desync-stays; DC1 netplay_api.ipp NetplayPad: every read of a pad gets the group's).
#pragma once

#include <array>

#include "coop/players/player_table.hpp"
#include "coop/players/records.hpp"
#include "coop/players/roster.hpp"

namespace coop {

// A tick starts at a pad read: every record of a tick's lifetime to {}. linked: but the frame's input of who is in.
inline void ReadStartsTick(bool linked) {
    std::array<PlayerTickRow, kMaxPlayers> frame;
    for (PlayerNo player : AllPlayers()) {
        if (linked && roster::In(player)) {
            PlayerTickRow &kept = frame[static_cast<std::size_t>(player.row())];
            kept.pad = TickRow(player).pad;
            kept.held = TickRow(player).held;
        }
    }
    StartLifetime(Lifetime::kTick);
    for (PlayerNo player : AllPlayers()) {
        TickRow(player) = frame[static_cast<std::size_t>(player.row())];
    }
}

// own: the player's OwnRow read. The player's seat as this copy read it now (input.read false: no seat of its here), and what holds the player here.
inline void PutSeatRead(PlayerNo player, PlayerSeatRead &own, const PlayerInput &input, const PlayerHeld &held, bool linked) {
    own.pad = input;
    own.held = input.read ? held : PlayerHeld{};
    PlayerTickRow &row = TickRow(player);
    row.pad_image = false; // (made again, from the pads as they stand now)
    if (linked && roster::In(player)) {
        return;
    }
    row.pad = input;
    if (input.read) {
        row.held = held;
    }
}

} // namespace coop
