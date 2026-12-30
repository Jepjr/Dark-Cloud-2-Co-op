// story_place.hpp: is a story scene still to come at that place, or behind that event? (s9-story-doors; setup-decisions 144; DC1
// FEATURES.md:98, :99, coop_worlds.cpp CoopWorldsHoldArrivalEvent and CoopWorldsHoldStoryEvent). Jep, 2026-12-16.
// A place in, "its story scene is still to come" out: a door to such a place takes everyone, every other door its opener alone.
// No list of houses: the game itself decides by the save's flags, in the event its place starts as someone comes in (a town and
// its houses: event 100, editloop.cpp EditLoop's two RunEvent(100) after a door, the script's default_event). That event is run
// here ahead of time by the game's own script machine, with commands that only read the save and do nothing else. A floor
// (s9-floors-apart): its dungeon's event 1010, go_to_dungeon's, with that floor picked, and the script that event hands it to; a floor that is
// a town's map (floor 0 is the town), that map's arrival.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/event_asked.hpp"
#include "coop/players/way_answer.hpp"

namespace coop {

// The place a player is about to come into: a house or town by its map number, a floor by its dungeon and floor.
struct PlaceAhead {
    enum class Kind : unsigned char { kTown, kFloor };
    Kind kind = Kind::kTown;
    int  map = -1;   // kTown
    int  stage = -1; // kFloor
    int  floor = -1;
    bool out = false; // kTown: the town again, out of one of its houses
    int  from = -1;   // kTown: the map left, by a town's edge (a door: none, as the game has it)
    int  event = 100; // kTown: the event that starts there (editloop.cpp: 100 after a door, an edge, a jump that names none);
                      // kFloor: an event of the dungeon's own in place of the floor's arrival (s33's way in: 500)
    bool load = false; // kTown: a save's load starts it there (title.cpp's Continue), not a way in: most towns' scripts then play no scene
};

// The same answer on every copy (it reads the shared save alone), asked in the step.
bool StorySceneToCome(const PlaceAhead &place);

// The story scenes that town's arrival by a save's load would play, each by the save flag its script asks before it: read as set, the scene
// waits and the arrival goes on as after it (leave.cpp HeldAtLoad). Empty: none (its script asks for the load first, as most do). Nothing: one
// that no such flag holds. from: the map the save was left from.
std::optional<std::vector<int>> ScenesAtLoad(int map, int from);

// An event of the town the players are in (a talk, a spot, an arrival), by its number in the script that runs: the persons its scene is
// made for, as party bits by USER_CHARA, and whether it is the story's (it changes a save flag). No persons: it puts no motion on the
// player (a talk is its player's own), or changes no flag and plays with whoever sets it off. One that changes no flag and holds one
// hero's motions alone is that hero's too (a time gate while the story's party is Max alone). A scene puts its motions on "the player", and each hero's model holds the motions made for
// it: on another hero they do not load and the game drops the body from the scene. The person is the lowest bit (Max; DC1's Toan).
// A hero's model that cannot be read is said in the log and read again at the next ask.
struct SceneFor {
    unsigned persons = 0;
    bool     story = false;
    EventAsked asked; // what its script does (event_asked.hpp)
    bool     any_heros = false; // no persons, and it puts a hero's motions on whoever sets it off: they fit every hero, and nobody who is none
};
SceneFor StorySceneFor(int event_no);
// Whether that event opens a menu for one thing, the player whose pass this is has it, and giving it starts a story scene (the dish at Starlight
// Temple, the medicine in Lin's house): no scene to StorySceneFor, which gives nothing. For who may still join alone (taker.cpp SpotSceneAsked).
bool SceneBehindItem(int event_no);

// What the answer on that line of that event's question (as its window counts: ClsMes::select) does, by the script that runs (way_answer.hpp): whether it leads
// out of the place, and whether it is its player's alone.
way::AnswerAhead AnswerOf(int event_no, int line);
// Whether that event comes to a question having done nothing but its player's own.
bool AsksAlone(int event_no);

// The story scenes that floor's opening still holds, in their order (a scene seen, another may follow): the save flag each marks
// itself seen by, and the persons it is made for (as StorySceneFor).
struct FloorScene {
    int      flag = -1;
    unsigned persons = 0;
};
std::vector<FloorScene> FloorScenes(int stage, int floor);
// The motions that floor's entrance loads for that hero: the pack's file and the name it is loaded by; empty: it plays the hero's own.
struct EntranceMotions {
    std::string path;
    std::string name;
};
EntranceMotions EntranceMotionsOf(int stage, int floor, HeroId hero);
// A floor's answers are kept while the save's flags, its counters and the floor's visits stay the same, so a "yes" at a gate asks nothing
// anew. AskFloorsAhead: one floor more of that dungeon's that a player can pick now, not asked yet, between two steps (the link, once a
// frame: an ask takes some ms, a late dungeon has over 35 floors); false: none is left. ForgetFloorsTold: the measuring hook's.
bool AskFloorsAhead(int stage);
void ForgetFloorsTold();
// An event is being asked ahead now: a save flag read is that asking's, no running event's.
bool AskingAhead();
// Whether a scene is to come at any floor a player can pick now: the dungeon's floor list (on a floor, its way back to the town too), and
// the floor behind the gate of that number (-1: no gate).
bool AnyFloorSceneToCome(int stage, int gate);

// The place behind the goer's door (a map's number; out: the town again, out of a house): its story scene still to come, the persons it is
// made for (as StorySceneFor's, 0: nobody's in particular); nothing: no scene is to come there.
std::optional<unsigned> StoryBehind(PlayerNo goer, int map, bool out);

} // namespace coop
