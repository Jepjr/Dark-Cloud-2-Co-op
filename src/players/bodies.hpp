// bodies.hpp: the place's bodies, internal to players (bodies.cpp). Jep, 2026-12-08.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"

class CScene;
class CUserDataManager;

namespace coop {

// The player is a member of the place (its SHARED floor row holds a body): its passes run here.
bool InPlace(PlayerNo player);
// The member's alias: the scene slot that holds its body whoever's pass runs (a dungeon floor's 120 + its row; slot 0 is
// "the player whose pass runs"). What a monster's target_no and a prim's owner name between passes. Nothing in a town or
// for a player not in the place.
std::optional<BodySlot> AliasOf(PlayerNo player);
// A session is open in this copy (some player joined): the per-actor statics register (CoopSeamActorStatic, water_cnt).
bool SessionOpen();
// The body's lines of the record registry (records.hpp): what a leaving member held in the world, and its body record to {}.
void LeaveBody(PlayerNo player);
// The member that leads the place (players.hpp Resident), leaving one member out (one on its way out), or nothing.
std::optional<PlayerNo> Leader(std::optional<PlayerNo> leaving);
// After the tick's loans changed (pads.cpp, at the tick's read, before any pass) and after a trade (RunDueTrade, outside the
// passes): the globals go to the leader if another member holds them (a loan that began or ended, or persons that changed
// players, changed which member's person is the story's).
void FollowLeader();
void ResetPassing(PlayerNo player); // (passes.cpp: no pass runs for the player)
void ResetViewPass(PlayerNo player); // (passes.cpp: no view pass runs for the player)
void ResetShot(PlayerNo player);     // (photo.cpp: no picture record of a shot of the player's)
void ResetKeptPictures(PlayerNo player); // (pictures.cpp: no picture of the player's waits for the step)
void ResetBody(PlayerNo player);
void BuildOver(const char *why); // (body_build.ipp: a body being built is dropped; its player stands in the old one)
void ResetBuilding();              // (the registry's: the place or the session is over)
void BuildLooks();                // ... at a frame's end, if the world does not go on
void WornStart(); // (worn.ipp: the checksum's part of what each body was loaded from)
// The monster a badge (Character::badge) stands in the world as: the form it was last played as, saved with it (decision 191), or its first
// form while the box does not hold it.
int BadgeForm(const CUserDataManager &user, int badge);
// The monster number the player's body loads by: a badge's its own form (BadgeForm), a hero's none (it loads as its person).
short MonsterToLoad(PlayerNo player, const CUserDataManager &user);
short OwnMonster(PlayerNo player, const CUserDataManager &user); // (the one it keeps with its character: a hero's too)
// The monster form the four-body measurement gives a player nobody is (DC2_BODY_ROOM_MEASURE=forms:<n>:<n>; bodies.cpp Measure). Nothing without it.
std::optional<int> MeasuredForm(PlayerNo player);
// A free spot for the player's body round `at`, from the side of who faces yaw there (beside.hpp), on the ground there, clear of walls and of every body; false: none, spot untouched.
// from_chests: a chest is no nearer to it than that either (0: not asked).
// drop: how far below `at` its ground may lie.
bool FreeSpotBeside(PlayerNo player, const float *at, float yaw, float *spot, float from_chests = 0.0f, float drop = 40.0f);
// Whether another player has that point: its body stands there, or walks there on its way in (beside.hpp SpotHeld).
bool SpotIsHeld(PlayerNo player, const float *point);
// Everyone else in the place stands beside the first player, on a free spot, turned as it is; between passes. what: the log's word for it.
void StandBesideFirst(const char *what);
void ResetArrival(); // (bodies.cpp: no arrival is under way)
// A town's map load starts (EditMapJump: the town's own start and a jump in its loop): its arrival is under way until ArrivalStep finds it over.
void ArrivalBegins();
// Once a town's arrival event is over: the others stand beside the first player where the event left it. Every step of a town's walk
// (CoopSeamTownStep), before the bodies' own.
void ArrivalStep();
// A town's load is over: whom one door brought together (the game stands each at the door's one point) stand apart. On every copy, before its first frame.
void DoorArrives();
// The place's scene (the dungeon's DngMainScene, the town's MainScene), or nullptr.
CScene *PlaceScene();
// The texture block of the game's own body on a floor (dng_main.cpp:635).
inline constexpr int kDngGameTexb = 16;

} // namespace coop
