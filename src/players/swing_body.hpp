// swing_body.hpp: a hero with no Spheda swing takes its shots in its own body (spheda-monica; decision 52). Jep, 2026-12-28.
// DC1's answer: coop_fishbody.cpp:1, as this port's fishing has it (fish_body.hpp): an unseen lead, the hero whose model holds the clips, stands in the
// player's slot while the shot's script runs, so the script loads its motions on the lead and plays them there; in the shooter's own step its frames are
// worked out from the lead's. The swing differs: the club is in the RIGHT hand and needs no help (the game hangs a hero's weapon on that hand); the
// left hand reaches for it; and the hips give way where the arm is too short for the club to stand on the ground as the lead's does.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

class CCharacter2;

namespace coop {

// The shooter's slot holds the lead while this lives: around one tick of its shot's script (event_slot.cpp TickEvent).
class ShooterBodyIn {
public:
    explicit ShooterBodyIn(PlayerNo player);
    ~ShooterBodyIn();
    ShooterBodyIn(const ShooterBodyIn &) = delete;
    ShooterBodyIn &operator=(const ShooterBodyIn &) = delete;

private:
    std::optional<PlayerNo> in_;
};

bool SwingsByLead(PlayerNo player); // its shot runs by a lead
bool AnySwingByLead();              // (no state is put meanwhile: the lead is this copy's own)
void SwingPosed(CCharacter2 *character); // its body as its own motion has posed it, before its hair and cloth step
void SwingOver(PlayerNo player);         // its shot ended or was called off, its body and its event's memory still there
void ResetSwing(PlayerNo player);        // (the registry's line: start.cpp)

// What a row reads, from the frames as they are drawn, in the game's units.
struct SwingSays {
    bool  shot = false;  // a stroke's motion runs (else the stance, or what comes after)
    float share = 0.0f;  // how far the pose is the lead's
    float hold = 0.0f;   // how far the left hand is held to the club (1: there)
    float left = 0.0f;   // ... and how far off its place on it
    float club = 0.0f;   // the club to where the lead's is
    float ankles = 0.0f; // the worse ankle to where the lead's stands
    float hips = 0.0f;   // how far the hips give way
};
std::optional<SwingSays> SwingNow(PlayerNo player);

} // namespace coop
