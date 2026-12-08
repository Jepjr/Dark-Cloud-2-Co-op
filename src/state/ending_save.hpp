// ending_save.hpp: the save, and the closing picture, a player taken to the game's last ending from another place gets (s10-ending; DC1 DCO-320: a player in
// another area gets its own save screen at the ending, then its own title). Jep, 2026-12-21.
// Map s60's event 500 shows it the ending and ends at the title with no save, as the boss's own scene does: those at the boss knew of the
// fight, this player was taken from what it was doing. So its exit first opens the game's own save menu (menu type 7), as the first
// ending's scene does (i04h01 event 530), and the exit follows the menu's close. The save names where the player was, not s60: the save
// data's own place, kept as its mode ended; for a player on a floor the dungeon's floor list, as that list's own Save names it
// (dngmenu.cpp DngTreeMapKey, menuop.cpp SaveMapInfo): the game keeps no place on a floor.
#pragma once

namespace coop::state {

// Where a player was, in the save data's own fields (savedata.hpp CSaveData).
struct EndingPlace {
    int   dungeon = -1; // on a floor: the dungeon's number
    short map_no = 0, sub_map_no = -1, prev_map_no = -1, prev_sub_map_no = -1;
    int   area_no = 0;
};

// The place of the player of a copy whose mode `mode` ends for the last ending.
EndingPlace EndingPlaceNow(int mode);
// The scene's exit asked (event_func.cpp _SET_EXIT_FLAG): the save menu opens in its place, for a save at `place`.
void EndingSaveOpen(const EndingPlace &place);
// What the event's loop answers while that menu is asked for: the exit is the scene's last line, so the scene is over in the same tick and
// asks no more (event.cpp EventLoop drops its request); its end is the menu's ask instead, as _GOTO_MENU's (event_func.cpp) is answered.
int EndingSaveRequest(int request);
// Whether that menu is up, at a turn of the main loop: while it is, the save it writes is loaded to the place's own mode.
bool EndingSaveUp(const EndingPlace &place);
// The menu closed: the scene's exit, the game's own.
void EndingSaveExit();
// The picture's file or texture name an event of map s60's asks for: its closing picture is the first ending's (e73601), the boss's own
// scene's is e82401 (d07b01.luau; every language's script but the Japanese has its _1), which is shown. Any other name as it is.
char *LastEndingPicture(char *asked);

} // namespace coop::state
