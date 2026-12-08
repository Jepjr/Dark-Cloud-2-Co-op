// ending_save.cpp: the last ending's save for a player taken there (ending_save.hpp). Jep, 2026-12-21.
#include "coop/state/ending_save.hpp"

#include <string_view>

#include "coop/core/log_line.hpp"
#include "coop/state/game_api.hpp"

namespace coop::state {

EndingPlace EndingPlaceNow(int mode) {
    const CSaveData &save = *GetSaveData();
    EndingPlace      place{.map_no = save.map_no,
                           .sub_map_no = save.sub_map_no,
                           .prev_map_no = save.prev_map_no,
                           .prev_sub_map_no = save.prev_sub_map_no,
                           .area_no = save.area_no};
    if (mode == LOOP_DUNGEON) { // (SaveMapInfo's own lines)
        place.dungeon = DngStatus.dungeon_no;
        place.prev_map_no = save.map_no;
        place.map_no = static_cast<short>(GetDngMapNo(place.dungeon));
    }
    return place;
}

void EndingSaveOpen(const EndingPlace &place) {
    CSaveData &save = *GetSaveData();
    save.map_no = place.map_no;
    save.sub_map_no = place.sub_map_no;
    save.prev_map_no = place.prev_map_no;
    save.prev_sub_map_no = place.prev_sub_map_no;
    save.area_no = place.area_no;
    if (place.dungeon >= 0) {
        save.save_dungeon.stage_id = place.dungeon;
    }
    MenuArg.open_type = MENU_OPEN_SAVE;
    coop::LogLine("state: the last ending's save: the save menu opens, its place map %d dungeon %d\n", place.map_no, place.dungeon);
}

int EndingSaveRequest(int request) {
    return request == EVENT_REQUEST_END ? EVENT_REQUEST_SUB_MODE : request;
}

bool EndingSaveUp(const EndingPlace &place) {
    const bool up = PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU;
    if (up && place.dungeon >= 0) { // (the menu's opening names the running mode, this town's: menumain.cpp MENU_OPEN_SAVE)
        SetDngTreeFlag(1);
        NowProgramLoopNo = LOOP_DUNGEON;
    }
    return up;
}

void EndingSaveExit() {
    SetDngTreeFlag(0);
    GetMainScene()->exit_flag = 1;
    coop::LogLine("state: the last ending's save: its menu closed, the scene's exit\n");
}

char *LastEndingPicture(char *asked) {
    const std::string_view name(asked);
    const char            *shown = asked;
    if (name.ends_with("/e73601.json")) {
        shown = LanguageCode == 0 ? "textures/event/e800/e824/e82401.json" : "textures/event/e800/e824/e82401_1.json";
        coop::LogLine("state: the last ending's closing picture: %s\n", shown);
    } else if (name == "e73601") {
        shown = "e82401";
    }
    return const_cast<char *>(shown); // (the script commands read it, never write it)
}

} // namespace coop::state
