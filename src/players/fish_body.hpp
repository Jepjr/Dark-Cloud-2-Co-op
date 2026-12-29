// fish_body.hpp: a hero with no fishing clips fishes in its own body (s9-fishing-monica-body; the owner, decision 148). Jep, 2026-12-19.
// DC1's answer: src/coop/coop_fishbody.cpp:1, its retarget sums: a role's bone turns as the clip's hero's does from an agreed reference, the
// feet stand where they do, the rod is rigid in the hand. DC2 has its fishing clips for one model alone (c01_fishing), and fishing.cpp
// finds its hand, its catch point and its motions on whoever stands in the player's slot.
// So the game's own fishing runs on an unseen lead: that hero's model, never drawn, in the fisher's slot for the sub game's routines only
// (FisherBodyIn). In the fisher's own step its frames are worked out from the lead's, before the game steps its hair and cloth
// (CoopSeamCharaPosed); then the lead's rod frame and catch frame are put where the fisher's hands are, so the rod, the line and the fish
// follow with no line of fishing.cpp changed. Everything is read from the player's own disc in the game; no number of a model is kept here.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

class mgCMemory;

namespace coop {

// The fisher's slot holds the lead while this lives, when the fisher fishes by one (nested: the first alone). At its end, with the sub
// game over, the body is its own again.
class FisherBodyIn {
public:
    FisherBodyIn();
    ~FisherBodyIn();
    FisherBodyIn(const FisherBodyIn &) = delete;
    FisherBodyIn &operator=(const FisherBodyIn &) = delete;

private:
    std::optional<PlayerNo> in_; // whose
};

// The arena of the lead that player fishes by (none: it fishes by no lead). A state carries it, and who takes one loads the lead there first, at the giver's
// numbers (fishing_as_giver.ipp).
const mgCMemory *LeadArena(PlayerNo player);
void ResetFishBody(PlayerNo player); // (the registry's line: start.cpp)

// What a row reads, from the frames as they are drawn (test_fishing_body.py), in the game's units.
struct FishBodySays {
    int   player = 0;
    char  motion[40]{};     // the lead's motion, as hex (the game's names are cp932)
    float full = 0.0f;      // how far the whole body is the lead's (0: its own walk and run, the arms and the rod the lead's)
    float rod = 0.0f;       // the left palm to the rod's hold
    float hold = 0.0f;      // how far the right hand is held to the lead's place on the rod (1: there)
    float reach = 0.0f;     // ... and how far off that place it is
    float fingers = 0.0f;   // the right fingertips to the string's end, the fish's mouth: the string that is seen
    float lead = 0.0f;      // ... the lead's own
    float fish = 0.0f;      // the hook, where the fish is drawn, to the string's end at the hand
    float ankles = 0.0f;    // the worse ankle to where the lead's stands
    float tail = 0.0f;      // the long hair's first link to its place on the head
    float tail_end = 0.0f;  // ... and its last link (it swings: not one number)
    float foot_wanted[2][2]{}; // each ankle over the ground, x and z: where the lead's stands ...
    float foot_stands[2][2]{}; // ... and where the fisher's does
};
std::optional<FishBodySays> FishBodyNow();

} // namespace coop
