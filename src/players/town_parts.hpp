// town_parts.hpp: Palm Brinks' parts, one for each player who has crossed into one (s10-part-each). Jep, 2026-12-26.
// The game reads a part of the town (maps 11 to 14) as its one player crosses a line and lets the one before go: map slot 1, one stack, eight
// characters. Here every player's walk crosses those lines (its own pass of the game's own lines, CoopSeamTownWalk), a player's part is the last
// it crossed into, and a copy holds the part of everyone who stands in the town: slot 1 as the game has it, slots 2 and 3 with a room each (memory,
// texture blocks, characters). A room is swapped in where the game has slot 1 while the game's own routine reads or lets go its part, so no rule of
// it is written twice. DC1's answer: its towns load whole; nothing of one is read by a walk. DC2's game cannot (LoadSubMap, mapjump.cpp:330).
// One is read at a time, by player number; what nobody has goes. Alike on every copy: it goes by the step and by the words of who stands there.
// Three parts at most (CScene::map has four slots): a fourth player in a fourth part has none, and stops where the town's own ground ends (the ledger).
#pragma once

#include "coop/core/player_types.hpp"
#include "coop/core/town_map.hpp"

class CScene;
class mgCMemory;

namespace coop {

// The player's own part (11 to 14; kTownOfParts: none): the last it crossed into.
int OwnPart(PlayerNo player);
// The parts held here now, by slot (outdoors in Palm Brinks; else none).
TownRooms RoomsNow();
// The hour the villagers of further slot 2 or 3 were loaded for (the scene's sub_villager_time is slot 1's; -1: none), and the part in the game's slot 1 now,
// which is the one being loaded while a room is in its place (0: none, a house).
int RoomFolkTime(int slot);
int PartInGameSlot();
// Both, as its word says them (in a house: the part its door stands in, none held).
PartsWord PartsWordOf(PlayerNo player);
// Who comes into the group here has the part of the one it stands beside; one who stands where it stood itself keeps its own, where that is held.
void PartAsBeside(PlayerNo player, PlayerNo beside);
void PartKept(PlayerNo player, int part);
// Memory for the further rooms, at the start of the town's mode: always, so it lies alike whether a session was open then or not.
void RoomsReserved(mgCMemory *arena);
// Around the game's own work on the part being read (at: CoopSeamPartLoads' own numbers): its room in, and out.
void PartRoomStep(int at);
// A load starts in a town: into a house or away. The further rooms are let go, and the part of who took the door (else of the
// leader of who is here) is slot 1's, the one the game reads again as it comes out (mapjump.cpp SaveBeforeInterior), and everyone's who goes along.
void RoomsOver();
// The town is loaded anew with these parts: slot 1's by the game itself, the others' after it (CoopSeamTownRooms). own: the one the load itself asks.
void RoomsAsked(const TownRooms &rooms, int own);
// A way out of a house starts, and a friend stands outdoors with these: the way out brings them, slot 1's by the game itself (mapjump.cpp ExitInterior), the
// others' after it (CoopSeamTownRooms). False: they and the door's own part have no room together, and it brings that one alone, as with nobody there.
bool RoomsAskedAtDoor(const TownRooms &friends);

// The walk's lines in one player's pass, seen as that player alone would: no other's part in slot 1, no other's read under way. After them:
// whether it stands at a line whose part is still being read, where it is put back a step (the game stops everything there). So is one whose
// part is not here, read later or with no room for it, as it steps off the last ground the place has.
class PartWalk {
public:
    PartWalk(PlayerNo player, int &now_load);
    ~PartWalk();
    PartWalk(const PartWalk &) = delete;
    PartWalk &operator=(const PartWalk &) = delete;
    void Ends(bool at_line);

private:
    PlayerNo player_;
    int     &now_load_;
    int      load_was_, step_was_ = 0;
    char     name_was_ = 0;
    bool     hidden_ = false;
    float    old_[4]{};
};
// After every player's walk: what is due is read, by the game's own lines (read), which come with every walk: a part may be due by the word of a player
// apart, on a copy where nobody ever crossed a line.
void PartsStep(void (*read)(int));

// The record registry's lines (start.cpp).
void ResetTownPart(PlayerNo player);
void ResetTownRooms();
void ResetRoomRead();
void ResetRoomIn();
void TownPartsStart();

} // namespace coop
