// event_asked.hpp: whether an event is a scene everyone here watches, by what its script does (story_place.cpp asks it ahead). Jep, 2026-12-29.
// DC1: coop_worlds.cpp EventWatched and SceneKind: an event is a scene when its script takes the camera off the player; never an arrival's (it has the story's
// shots in it either way), a floor's walk-in or a door's. The game's scripts say more here: what the game calls a drama scene, which its players may skip,
// begins with a command of its own (event_func.cpp InitDramaScene). No key door, save point or way out has it; a floor's gates and walk-in do.
// Game-free: built into debug\build\selftest\event-asked-selftest.cpp.
#pragma once

namespace coop {

struct EventAsked {
    bool story = false;   // a save flag changes
    bool speaks = false;  // it opens a message window
    bool motions = false; // it puts motions on the player
    bool jumps = false;   // another map
    int  menu = -1;       // the menu it opens (_GOTO_MENU's number)
    bool shots = false;   // it moves the camera by shots of its own (one place for the camera is any arrival's: where the player's view begins)

    // The story's scene. (An arrival that sets a flag and no more is the game's own note: Palm Brinks and the channel's entrance set and clear flag 40 each
    // time. A scene speaks, or puts motions on the player: s01's first walk in says nothing.)
    constexpr bool Story() const { return story && (speaks || motions); }
    // A save point's, and nothing else: another event of that number is the place's own business (a scene, a way out).
    constexpr bool Saves() const {
        constexpr int kSaveMenu = 7;
        return menu == kSaveMenu && !story && !speaks && !motions && !jumps;
    }
    // An arrival's: a scene is to come there, or behind the map it goes on to.
    constexpr bool ToCome() const { return Story() || jumps; }
};

struct EventBegins {
    bool pressed = false; // a player asked for it: a talk, a spot, a door
    bool arrival = false; // a town's after a door, a floor's list and walk-in
};

// Whether the event is a scene from its start. A talk or a spot that sets a flag and speaks is a talk: with a hero's motions it is that hero's scene.
constexpr bool SceneFromStart(const EventAsked &asked, EventBegins begins) {
    return begins.pressed ? asked.story && asked.motions : asked.Story() || (asked.shots && !begins.arrival);
}

// ... and as it runs: a script may first ask, or say a word, and then begin one. drama: the game's word for it now. floor_way: a floor's list, gate or
// walk-in, whose drama is the way itself.
constexpr bool SceneNow(bool from_start, bool drama, bool floor_way) {
    return from_start || (drama && !floor_way);
}

} // namespace coop
