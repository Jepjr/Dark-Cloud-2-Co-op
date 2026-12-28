// transitions.cpp: Transitions: Fast (transitions.hpp). Jep, 2026-12-26.
#include "coop/players/transitions.hpp"

#include <algorithm>

#include "coop/core/switches.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/story_place.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

constexpr int   kArrivalEvent = 100;  // (editloop.cpp: after a door, a map jump, a town's start)
constexpr float kBlackFull = 128.0f;  // (effectlist.cpp CFadeInOut::FadeOut: the alpha a fade runs to, by speed a frame)

// SHARED, lifetime: floor. The event that runs is a place's arrival with no story scene in it: its script's fades are the transition's.
bool g_plain_arrival = false;

bool Fast() {
    return FastTransitions() && !SwitchOn(TestSwitch::kTransitionsNormal);
}

} // namespace

// Asked before the script's first tick, while the save's flags are still as the scene's own choice will read them.
void NoteArrival(int event_no) {
    g_plain_arrival = false;
    if (event_no == kArrivalEvent && PortLoopNo == LOOP_EDIT && Fast()) {
        const SceneFor scene = StorySceneFor(event_no);
        g_plain_arrival = !scene.story && scene.persons == 0;
    }
}

void ResetPlainArrival() {
    g_plain_arrival = false;
}

} // namespace coop

using namespace coop;

void CoopSeamTransitionFade(CFadeInOut *fade, int script) {
    if (!Fast() || (script != 0 && !g_plain_arrival) || fade->speed <= 0.0f) { // (speed 0: held as it is)
        return;
    }
    if (fade->r != 0.0f || fade->g != 0.0f || fade->b != 0.0f || fade->cross != 0) {
        return;
    }
    fade->speed = std::max(fade->speed, kBlackFull / static_cast<float>(kFastFadeFrames));
}
