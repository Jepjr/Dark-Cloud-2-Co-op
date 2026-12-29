// sync-world/game_api.hpp: every game name the module uses (plan.md 8.1 R6: one listed surface). Jep, 2026-12-16.
// The save's record: GetSaveData, CSaveData's bit_flag, short_flag, map_flag (CMapFlagData), game_progress, day, now_time, time_stop, CheckTourBoot,
// save_dungeon.floor_info (DNG_FLOOR_SAVE), its stage_id, floor_id and GetFloorInfoPtr, quest_data.play (QUEST_PLAY_DATA), monster_book.entry (MONSTER_BOOK_ENTRY,
// MONSTER_BOOK_KILL_MAX), build_parts_num, edit_data; GetUserDataMan, CUserDataManager's used_data, chara_data (CHARA_DATA),
// robo_data (ROBO_DATA), monster_box (CMonsterBox), invent_data (CInventUserData: neta_id, created_item, scoop, photo,
// CheckNetaFlag, SetNetaFlag, IsAlreadyCreatedItem, SetCreateItemFlag), aquarium, party_member, photo_subject, yarikomi_medal,
// costume_bit, fish_record; the fishing contest (contest.cpp): fish_tournament (CFishingTournament, FISH_TOURNAMENT_ENTRY, EntryRemain, EntryFish, ResetRecord,
// SetRank), CSaveData's tour (SAVE_TOUR_INFO), ForceBootTour, FinishTour. An item's place: CGameDataUsed (used_type, item_no), GetItemDataType, ITEM_DATA_NONE,
// ITEM_DATA_KEY_ITEM. The plain numbers (Plain, s9-items-plain): CEditData's save_count, culture_point and analyze
// (EditDataAnalyze, EDIT_ANALYZE_*_MAX), LevelCheck with USER_PICTURE_INFO, AddShutterNum, AddYarikomiMedal, CFishingRecord
// (FISH_RECORD), party_chara (PARTY_CHARA_INFO) with JoinPartyChara, special_item_bought, esa. An idea's highest number: INVENT_NETA_ID_SCOOP_END. Only the record is read and written, never the
// place's loaded things, but a town's chests and what lies about (town_things.cpp: CScene's map slots, SearchMapNo, CMap's chests, DeleteTrBox, func_point and
// GetPlaceParts) and a floor's (floor.cpp): TreasureBoxMan's boxes (CTreasureBox), AutoMapGen.GridCells (CAutoMapParts' parts_no,
// visible), the floor script's flags (GetLocalFlag, SetLocalFlag: its gates are 0 to 4 in every dungeon), PortLoopNo, LOOP_DUNGEON, DngStatus, DNG_STATUS_FIELD,
// GetMainScene's battle_area.minimap_reveal (MINIMAP_REVEAL_ROOMS, MINIMAP_REVEAL_SYMBOLS), its event_run, time_step, villager_time and sub_villager_time.
#pragma once

#include "automap.hpp"
#include "dng_event.hpp"
#include "dng_main.hpp"
#include "event_func.hpp"
#include "gamedata.hpp"
#include "inventmn.hpp"
#include "mainloop.hpp"
#include "map.hpp"
#include "mapselect.hpp"
#include "platform/game_loop_state.hpp"
#include "quest.hpp"
#include "savedata.hpp"
#include "savedatadungeon.hpp"
#include "scenesnd.hpp"
#include "userdata.hpp"
