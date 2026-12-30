// event_loads.hpp: needed where a friend comes to a floor while a player's own event runs there (a chest, a circle, a menu): its copy never loaded that
// event's characters, and no state carries a model's document. What such an event has loaded (s10-own-event). Jep, 2026-12-23.
// An own event has no end while its player reads a question or picks in its menu, so nobody may wait for it. All of a running event is in
// the state (its slot, its script) but the files it loaded: each copy has only its own. So the comer loads the same characters itself, in
// the event's order, before the state is put, as it does a body (body_as_giver.ipp: a first load says how far the giver's numbers are ahead, a second counts from there). One
// load that comes out otherwise is said, the state's own check refuses, and the comer waits for the event's end, as for a shared scene.
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "coop/core/player_types.hpp"

class mgCMemory;

namespace coop {

namespace state {
class GiverArenas;
}

// One character an own event's script asked for: _LOAD_CHARA's and _LOAD_ITEM's own values.
struct EventLoad {
    char path[96]{};
    char name[32]{};
    int  stack = 0, chara = 0, mode = 0;
    int  player = 0; // whose event's (its number); 0: the floor's Spheda course, nobody's (course_loads.hpp)
};

void ResetEventLoads(PlayerNo player); // its event begins or is over; the registry's line (start.cpp)

// Its script, or the one of everyone's scene, has asked for files in the background (CoopSeamEventFileAsked; the
// scene's: taker.hpp SceneFilesAsked). EventReadsUnderWay: one of them is not done yet on this copy, so
// the script waits, or will, for as many ticks as its files are many. No state holds that: the game's queue is the port's own object, and a
// copy that takes the state has an empty one, so its script waits for nothing and runs ahead. None is taken till they are done (link OfferState).
void NoteEventFileAsked();
bool EventReadsUnderWay();

// Beside a state: the loads of the own events that run, in their order. EventLoadsOf: read back, each value checked; none: malformed.
// The floor's Spheda course goes with them.
std::vector<unsigned char>            EventLoadsNow();
std::optional<std::vector<EventLoad>> EventLoadsOf(const unsigned char *bytes, std::size_t size);

// ... less a course this copy has as the giver has it.
std::vector<EventLoad> EventLoadsDue(std::vector<EventLoad> loads, const state::GiverArenas &giver);
// The picture an event's script loads (CoopSeamEventPicture): the course's is noted (course_loads.cpp).
void NoteCoursePicture(const char *path);
// On the comer's copy, in its own floor with no event there, before the put. EventLoadsOver: the state did not go in, and they
// go again (after a put they are the world's).
void LoadEventsAsGiver(const std::vector<EventLoad> &loads, const state::GiverArenas &giver);
void EventLoadsOver(const std::vector<EventLoad> &loads);
// The arenas those loads lie in: made again here as the giver's.
std::vector<const mgCMemory *> EventLoadArenas(const std::vector<EventLoad> &loads);

} // namespace coop
