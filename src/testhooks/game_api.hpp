// testhooks/game_api.hpp: every game routine and global the test hooks use (plan.md 8.1 R6: one listed surface). Jep.
// The support rows (players_support.ipp): CUserDataManager::GetPartyCharaStatus, JoinPartyChara, SetPartyCharaStatus, GetPartyCharaInfo,
// npc_refresh_day and npc_refresh_hour; CGameDataUsed::LevelUp and its weapon record; GetWeaponInfoData.
// Saved moments (moment.cpp, from the M4 probe) use: GetSaveData, GetMainScene, CScene::IsActive / GetCharacter, CCharacter2 positions,
// CActiveMonster and CActionChara status fields, MainChara__2, DngStatus, BattleAreaScene, PortLoopNo, InitArg, DebugFlag,
// mgFrameRate, mgGetVSyncCount, GamePad__2, PortDungeonFieldControl, PortTownFieldControl, mgPortFrameCount, rand / srand (the port's retail generator),
// SaveSlotWriteAutosave, SaveSlotAutosavePath, SaveSlotRefresh, SaveSlots, CMemoryCardManager::InitForMC / LoadFromMc,
// InputScriptParse, InputScriptInstall, InputScriptApply, ActiveMonster (CMonsterMan::GetActiveMonster, MONSTER_ACTIVE_MAX).
// The exit rows (players_row.cpp): CActiveMonster::life / max_life, CCharacter2::SetRotation, CUserDataManager::GetItemNotOver /
// GetNowPartyMember / robo_data / active_chr_no, ITEM_ID_CORE and the Ridepod's four first parts (gamedata.hpp).
// M8 probe (m8_menu_probe.cpp; debug\scratch\m8-menus, merged with main by the retakes branch): the menus, EditLoop, the display list.
// The photo row (players_row.cpp): GetBattleCharaInfo, CBattleCharaInfo::GetActiveItemInfo, CUserDataManager::CopyGameData,
// DngStatus.active_item, the album's USER_PICTURE_INFO::used.
// The event taker rows (players_row.cpp): RandomCircle (CRandomCircle pos, active, SetCircle: the random circle row),
// TreasureBoxMan's boxes (CTreasureBox state, TREASURE_BOX_MAX), the town's villager slots (SCENE_VILLAGER_SLOT_TOP .. SCENE_TALK_SLOT_END),
// CVillagerMngr::GetTalkRect.
// The pause's skip row (players_row.cpp): InitDramaScene (what a drama's script runs: its pause offers the skip) and
// EdEventInfo.skip_state (event_func.hpp).
// The story scene and the jump rows (players_frame.ipp): LoadScript, SetScriptBuffer (mapjump.hpp), BuffScriptData (dng_main.hpp): a script read in.
// The lobby row's reach (lobby_row.cpp): CScene::GetActiveMap, CMap::GetEvent, MAP_EVENT_CHECK_ACTION, CFuncPoint's event, FUNC_EVENT_DOOR, InInterior.
// The link row (link_row.cpp): CUserDataManager::last_refresh_time, GetPlayTimeCountFlag and PlayTimeCount (the world's play-time count);
// the part dump (DC2_ROW_PART): GetMainScene, CScene::GetCharacter, CCharacter2::name (the characters part's bodies' names);
// the script fade row: GetCharacter (event.hpp: the event scene's character slots), SCENE_CHARA_SLOT_NUM, CObject's show, fade
// and fade_alpha (the draw's); EventScript's ext_func_table / ext_func_num (stubs/event.hpp), EVENT_EXT_SET_CHARA_SHOW
// (event_func.hpp), RS_STACKDATA, RS_INT, RS_FLOAT, dc2::script::RunArguments and InvokeRunFunction (runscript.hpp): the game's
// own set_character_visible, run as a script runs it (players_row.cpp FadeVillager).
// The menu storage row (players_row.cpp): MenuArg's chara_stack, base_chara_stack and chara_tex_block (menumain.hpp).
// The music row (players_row.cpp): CScene::GetActiveBgmInfo (load_no, play_no), DNG_PAUSE_BATTLE_MUSIC, audio::DefaultMixer's
// IsPlaying and kMoviePortAudioPort (video/movie_playback.hpp: the port a movie's sound plays on).
// The language rows (lang_data_row.cpp; DCO2-NEW-coop-s7-pal-lang): LanguageCode, LanguageChange, read_buffer
// (mainloop.hpp); LoadFile2, LOAD_FILE_SIZE (dataread.hpp); GetMapType, GetMapName, MAP_TYPE_GEORAMA, dc2::world::MapPath
// (mapselect.hpp: the Georama maps' part info); native_config::ReadGame and nlohmann::json (platform\native_config.hpp: the
// configuration documents, as the game's loaders read them).
// The Hello's pack rows (lang_data_row.cpp): ArchiveMountOpen, vfs::OpenDirectory (a pack mounted as datapacks::Load does), datapacks::Base.
// The Hello's scripts row (lang_data_row.cpp): luau_runtime::SetScriptsRoot, ModuleForScript (luau_runtime.hpp), PathsExecutable (platform/paths.hpp).
// The blink row (players_lines.ipp EyeLines): mgTexManager.GetTexAnime, mgCTextureAnime's groups and records (mg_texture.hpp).
#pragma once

#include <lua.h>

#include <nlohmann/json.hpp>

#include <tracy/TracyC.h> // frame_parts.cpp: our zones on the timeline (core zone.hpp)


#include "actionchara.hpp"
#include "audio/mixer.hpp" // audio::DefaultMixer: the music row (players_row.cpp)
#include "automap.hpp"
#include "character.hpp"
#include "dng_main.hpp"
#include "helpmes.hpp"
#include "dng_object.hpp"
#include "dataread.hpp" // dc2::io::ReadFile: the icon sheets the weapon panel row reads (players_row.cpp)
#include "editanalyze.hpp"
#include "editloop.hpp"
#include "editevent.hpp" // EDIT_GEO_NPC_PARTS_ID: the Georama house (players_moments.ipp)
#include "editmap.hpp"   // CEditMap's placing routines, its parts' door points: the same
#include "editmenu.hpp" // GetPenkiColor, GetPenkiItemNo: a brush's paint (players_live.ipp LiveTool)
#include "editmode.hpp"  // StartEditModeFromMenu, EDIT_MODE_PLACE: the own editor (players_moments.ipp EditorCase)
#include "event.hpp"
#include "nowload.hpp" // GetPauseFlag: the ending row
#include "event_func.hpp" // InitDramaScene, EdEventInfo: the pause's skip row; EVENT_EXT_SET_CHARA_SHOW: the script fade row (players_row.cpp)
#include "runscript.hpp"
#include "stubs/event.hpp"
#include "gamedata.hpp" // GetItemIconNo: the weapon panel's icon (players_row.cpp)
#include "gamepad.hpp"
#include "inventmn.hpp" // CMenuInvent, CInventDataManage: the inventions page row (link_invent.ipp)
#include "stubs/inventmn.hpp" // ... CMenuInventPt, InventManagePt, NetaMemoID
#include "luau_runtime.hpp" // SetScriptsRoot: the Hello's scripts row (lang_data_row.cpp)
#include "mainloop.hpp"
#include "maintex.hpp"  // TEX_DummyIcon2: the status board's weapon panel (players_row.cpp)
#include "mapjump.hpp" // LoadScript: the story scene row (players_frame.ipp)
#include "mapselect.hpp" // GetMapType, GetMapName, MAP_TYPE_GEORAMA, dc2::world::MapPath: the language data row
#include "menuchr.hpp"  // monster_progress_tbl, GetMonsterProgressTableNo, MONSTER_PROGRESS_LEVEL_NUM: the class change row's badge (players_row.cpp)
#include "memcard.hpp"
#include "menuaqua.hpp"     // MenuDCMsg (players_moments.ipp)
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menumap.hpp" // WMAP_POS_DATA: the world map's places (players_ready.ipp)
#include "stubs/menumap.hpp" // ... spi_wmappos_tbl, WorldMapPtr
#include "menushop.hpp" // SHOP_SELL_MODE_MONEY: the shop rows (players_own_event.ipp)
#include "menusys.hpp"
#include "mg_camera.hpp" // mgCCamera's GetPos / GetRef / SetRef: the floor warm-up row (link_row.cpp)
#include "mg_math.hpp" // mgCreateMatrixPY: where a keeper is asked over a counter (players_own_event.ipp)
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "monster.hpp"
#include "object/world/town_control.hpp" // PortTownLoopMode: the own editor (players_moments.ipp SayEditor)
#include "platform/game_loop_state.hpp"
#include "video/movie_playback.hpp" // kMoviePortAudioPort: the music row (players_row.cpp)
#include "stubs/title.hpp" // TitleInfo and its mode (TITLE_MODE_*): the boot cards row (boot_row.cpp)
#include "platform/clock.hpp" // ClockSetUnbounded
#include "platform/config.hpp" // ConfigGet, ConfigChange: the lobby row's copy with a step setting of its own (lobby_row.cpp)
#include "platform/display.hpp" // DisplayUseWindow: the window mode row's window in numbers (players_menus.ipp)
#include "platform/paths.hpp" // PathsSaveRoot: the rows' folders
#include "platform/input_script.hpp"
#include "quest.hpp" // QuestRequestSetFlag: who asks for a word or an item in Palm Brinks (players_own_event.ipp)
#include "nameregi.hpp"     // CNameRegiMenu, Nameregi_Target: the same
#include "stubs/nameregi.hpp" // NameRegiMenuPtr, NameRegistMax: the same
#include "storage/password.hpp" // a fish's password: the same
#include "text/bounded.hpp" // View: the same
#include "platform/archive_mount.hpp" // ArchiveMountOpen: the Hello's pack rows (lang_data_row.cpp)
#include "platform/datapacks.hpp" // Base: the same
#include "platform/vfs.hpp" // OpenDirectory, Find, Read: the same
#include "platform/native_config.hpp" // native_config::ReadGame: the language data row (lang_data_row.cpp)
#include "render/renderer.hpp"
#include "save_slots.hpp"
#include "savedata.hpp"
#include "scene.hpp"
#include "scenesnd.hpp"
#include "scenevillager.hpp"
#include "villagermngr.hpp" // a town's townsfolk, their schedule and routes (players_lines.ipp SayTownsfolk)
#include "fishing.hpp"    // the fisher's row (players_fish.ipp): FISHING_CHARA_MODE_SUCCESS
#include "fishingobj.hpp" // ... EndFishBattle
#include "gameutil.hpp"   // ... CheckHit, CheckHitVertical
#include "pbuggy.hpp"     // the chase's row (players_chase.ipp): PortBuggyPlaying; CCharacter2::GetKeyListPtr
#include "padcontrol.hpp" // ... PAD_BTN_FISH_*, PAD_CTRL_BUTTON_MASK (PadCtrl: mainloop.hpp)
#include "vlgr_info.hpp"
#include "dng_debug.hpp" // dngGetDebugInfo: a hero asks a monster's talk (players_own_event.ipp)
#include "sphida.hpp"   // GetSphidaPtr, CSphida: the Spheda course (players_spheda.ipp)
int SetLocalCnt(int index, int value); // event_func.cpp, no header declares it: Balance Valley's rounds (players_live.ipp)
#include "snd_mngr.hpp" // sndGetSeDefVol: the music line (players_menus.ipp)
#include "sound.hpp"
#include "stubs/dngmenu.hpp" // CMenuTreePt, DngAskMessageDrawFlag: the floor list's line (players_ready.ipp)
#include "stubs/editloop.hpp"
#include "stubs/menumain.hpp"
#include "userdata.hpp"
#include "platform/clock.hpp" // link_row.cpp: a row's copies on the real-time clock, as a player's game (DC2_ROW_PACED)
#include <gfx/displaylist.hpp>
#include <gfx/gfx.hpp>
#include "assets/data_registry.hpp" // DataReadFind, vfs::Read: the event table through the packs (boot_row.cpp)
#include "platform/vfs.hpp"


// The fisher's row (players_fish.ipp), fishing.cpp's own routines, which no header of the game's declares: whether water lies that way from
// a spot, the catch, and the mode it goes on in. Its others: SetChrEquipDirect, COL_AREA_FISHING_WATER, SCENE_CHARA_EXCLAMATION.
int  CheckCasting(CScene *scene, float *position, float *direction);
int  InitSuccess(CScene *scene);
void SetNextMode(int mode);

namespace gfx::detail {
const DisplayList *RecordingList(); // gfx/context.hpp: the list being recorded, or nullptr
}
