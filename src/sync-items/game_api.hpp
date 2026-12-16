// sync-items/game_api.hpp: every game name the module uses (plan.md 8.1 R6: one listed surface). Jep, 2026-12-16.
// The towns' record: GetSaveData, CSaveData's edit_data (CEditData, SAVE_EDIT_DATA_MAX), GetEditData, build_parts_num with
// GetBuildPartsNum and SetBuildPartsNum; PortTownLayout, TownLayout, TownPart, TownHouse, TownGrid (save_json.hpp), EditPlaceLog;
// GetUserDataMan, LeaveHouse. The town loaded: GetMainScene, CScene's GetMap, active_map and event_run, GetMainMapNo, InInterior,
// CMap::Iam, CEditMap (SaveData, CheckEditParts, GetePlaceParts, GetePartsInfoAtType, GetePartsInfoAtID, BuildEditParts,
// PlaceEditParts, edit_parts, place_log), CEditParts (EDIT_PARTS_STATE_*, EDIT_PARTS_TYPE_RIVER), EP_PLACE_INFO; RemoveEditParts
// (editmode.hpp: the player's own taking up, with what it gives back), EditDataSave, EditDataLoad (editloop.hpp), GeoUpdateNpcPos
// (editevent.hpp); EditEvent with EDIT_EVENT_STATE_IDLE; PortLoopNo, LOOP_EDIT, PortTownLoopMode with EDIT_LOOP_*.
#pragma once

#include "editevent.hpp"
#include "editloop.hpp"
#include "editmap.hpp"
#include "editmode.hpp"
#include "mainloop.hpp"
#include "mapjump.hpp"
#include "object/world/town_control.hpp"
#include "platform/game_loop_state.hpp"
#include "save_json.hpp"
#include "savedata.hpp"
#include "scene.hpp"
#include "userdata.hpp"
