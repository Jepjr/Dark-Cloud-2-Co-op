// body_steps.hpp: a body built over several steps beside the one that stands, and which of the two stands at each step: the rule alone, no game in
// it (body_build.ipp does as it says; players-selftest-build.ipp plays it). Jep, 2026-12-29. DC1's: DCO-489 (one model a frame), DCO-246.
// The old body stands, is seen and moves till the new one is whole and its hero stands; then they change places in one step, the same on every copy.
#pragma once

namespace coop::steps {

// Whether the frame ends before the file with that number, from 0, as SetupMainUnit asks for them (a hero's on a floor: body, clothes, weapon, second
// weapon, hat, shoes, script; the Ridepod's legs, arm, body, pack, its Max, his hat, script). The first file alone is about a third of the whole.
constexpr bool StopsBefore(int file) {
    return file == 1 || file == 3 || file == 5;
}

inline constexpr int kWaits = 30; // steps a whole body waits for its hero to stand; then it goes, and is built again once the hero stands: a copy that asks for the world meanwhile waits for it

struct Build {
    bool whole = false;
    int  parts = 0;  // built so far
    int  waited = 0; // steps, whole
};

// The world as a step finds it, alike on every copy.
struct Now {
    bool runs = true;   // the place is in its field, nobody holds it
    bool wanted = true; // the player is here, and what is built is still what it is to wear
    bool stands = true; // nothing keeps its hero from being changed
};

enum class Do { kPart, kStandIn, kWait, kDrop };

// What a step does; asked again in the same step after the part that made it whole.
constexpr Do Next(Build &build, const Now &now) {
    if (!now.runs || !now.wanted) {
        return Do::kDrop;
    }
    if (!build.whole) {
        return Do::kPart;
    }
    if (now.stands) {
        return Do::kStandIn;
    }
    return ++build.waited > kWaits ? Do::kDrop : Do::kWait;
}

} // namespace coop::steps
