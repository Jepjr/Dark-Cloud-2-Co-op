// entrance.hpp: everyone walks in on a floor come to together (s10-arrive-together; DC1 coop_camera_arrival.ipp, DCO-42). Jep, 2026-12-20.
// A floor's ordinary entrance is one event whose script moves one body. That one is the first in the order (Max, then Monica); every
// further member plays the same way in after it, in its own body, a moment behind and never nearer than a step.
#pragma once

#include <array>
#include <optional>

#include "coop/core/player_types.hpp"

namespace coop::entrance {

// The floor just loaded opens with its ordinary entrance: the player whose body its event moves, the first in the order of those who come
// in; nothing when fewer than two do (the event stays nobody's, as alone).
std::optional<PlayerNo> Begins(int stage, int floor);
// One step of the world, before the bodies' own (passes.cpp CoopSeamPlayerBodyPass).
void Step();
// The entrance's event is over and this player still walks in: its pad is at rest and its control waits, its alone.
bool WalksOn(PlayerNo player);
// The spot of its own this player's last walk in goes to: nobody else's meanwhile (bodies.cpp SpotIsHeld). Nothing when it is on none.
std::optional<std::array<float, 3>> HeadsFor(PlayerNo player);
// A player leaves the place, for good or its body kept (bodies.cpp LeaveBody): its walk in is over, so it takes up no old way when it is back.
void GoesOut(PlayerNo player);
// A player comes onto the floor from another place while someone still walks in: it walks in too (bodies.cpp JoinPlace).
void ComesIn(PlayerNo player);

// Around a player's key pass: while it walks in, the game's own pause of the player's control (DNG_PAUSE_PLAYER_CONTROL).
class ControlWaits {
public:
    explicit ControlWaits(std::optional<PlayerNo> player);
    ~ControlWaits();
    ControlWaits(const ControlWaits &) = delete;
    ControlWaits &operator=(const ControlWaits &) = delete;

private:
    bool set_ = false;
};

// The record registry's lines (start.cpp), and the module's start.
void ResetTrail(PlayerNo player);
void ResetWalk(PlayerNo player);
void Start();

} // namespace coop::entrance
