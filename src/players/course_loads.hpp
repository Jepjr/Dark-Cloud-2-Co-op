// course_loads.hpp: needed where a friend comes to a floor whose Spheda course stands: its copy never loaded that course's models, and no state carries a
// model's document. What the floor's clear event loaded for it (spheda-late). Internal to players.
// Jep, 2026-12-28.
// The course is the floor's: the game's Spheda object, its panel's picture, the two balls, the pin's two parts and the hole's collision lie in the
// scene's memory 4 (minigame.luau set_up_sphida_course), and a copy that was not here as the floor was cleared has none of them. So it loads them itself
// before the state is put, as it does an own event's characters (event_loads.hpp), by the script's own commands; where the ball and the pin lie, their
// colours, the par and who plays are the state's. They go with the own events' loads, as loads of no player's.
#pragma once

#include <vector>

#include "coop/players/event_loads.hpp"

namespace coop {

// An EventLoad of the course: player 0, stack 4, chara the model's own number or one of these; mode: 1, that model stands there now (the game lets
// the four go as the par is used up).
inline constexpr int kNoPlayers = 0;
inline constexpr int kCoursePicture = -1, kCourseHole = -2;

void ResetCourseLoads(); // the registry's line (start.cpp)
// The clear event's script loads this model. True: it is the course's.
bool NoteCourseModel(int stack_no, const char *path, const char *name, int chara_no);

// The course here, in its script's order; none: no course was laid on this floor, or its memory was given to something else.
std::vector<EventLoad> CourseLoadsNow();
// Whether these, read back from another copy, are a course's: each once, in that order, from the game's own files of it.
bool CourseLoadsSound(const std::vector<EventLoad> &course);
// This copy has them already as the giver has.
bool CourseAlike(const std::vector<EventLoad> &course, const state::GiverArenas &giver);
void LoadCourseAsGiver(const std::vector<EventLoad> &course, const state::GiverArenas &giver);
void CourseLoadsOver(); // the state did not go in: they go again
std::vector<const mgCMemory *> CourseArenas();

} // namespace coop
