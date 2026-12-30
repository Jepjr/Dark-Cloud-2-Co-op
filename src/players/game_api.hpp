// players/game_api.hpp: every game name the players module uses (plan.md 8.1 R6: one listed surface). Jep, 2026-12-08.
// support.cpp: CUserDataManager::NowPartyCharaID, RefreshNPCStatus, npc_refresh_day, npc_refresh_hour, unk_44dc8; CSaveData day, now_time.
// hero_game.cpp: USER_CHARA (HeroId's numbers) and CScene::chara (BodySlot's count).
// The cuts (passes.cpp, swap_set.cpp, bodies.cpp, pads.cpp; stage 6 tasks 3-5): the swap set's game globals (census 1, PER_ACTOR):
// MainChara__2, CScene::player_chara and chara[], BattleParamater (CBattleCharaInfo::SetChrNo, Initialize), CUserDataManager's
// active_chr_no, monster_id, used_data, money and party_chara[].status, GamePad__2, PadCtrl (CPadControl::Update), DngStatus's active_item,
// eye_view, status_count, viewAngleH__2 and viewAngleV__2 (the first-person view's angles), action_info, nowScene__2, BTsubo, BTsubo2, BTsuboCol; DngUserData, GetUserDataMan, DngMainScene; the
// bodies' loading: SetupMainUnit, GetCharaMemAllocSize, CHARA_MEM_STACK_NUM, MainBuffer__2, BuffReadData, ReadBufferBytes,
// mgTexManager, CScene::AssignChara / SetType / SetCharaTexb / GetCharacter / GetCamera / GetCameraID, dc2::memory::NewObject,
// dc2::scene::CharacterResource; the cameras the step turns the stick by: mgCCameraFollow::angle (HumanMoveIF's
// action_info.camera, the town's active CCameraControl); PortLoopNo.
// A joiner's body in the running place (bodies.cpp LoadJoinersBody): dc2::character::PrepareUnitReload and mgTexManager's
// DeleteBlock (a room used again), CScene::GetColPoly, CCPoly, CheckHit and CheckHitVertical (gameutil.hpp): where it stands.
// The camera a player's copy shows the place by, its input's eye (pads.cpp; s7-event-12294): CScene::active_camera, mgCCamera's
// pos and ref.
// The floor's things that name a player (world.cpp; stage 6 tasks 6-7): CActiveMonster::target_no, CCharacter2::GetPosition,
// mgDistVector, AutoMapGen (UpdateNaviMap, navi_depth), ColPrimMan's prims (active, owner, target, hit_characters), PullItem
// (state, pos), CBattleCharaInfo::GetNowHp_i, SCENE_DATA_ASSIGNED.
// How near each monster is to each player (monster_near.cpp): ActiveMonster (CMonsterMan::GetActiveMonster, PriorityLevelCheck, IsBattleStyleDist,
// MONSTER_ACTIVE_MAX), CActiveMonster's state, target_dist, priority, catch_state and frame, ACTIVE_MONSTER_NONE, ACTION_CATCH_HELD.
// A player's own notices and camera item (bodies.cpp; stage 6 task 8): LevelupInfo, DamageScore2, MsgTaskMan (dng_main.hpp);
// TakePhotoMode, AddProj, CameraTexb, ShutterAnmCnt, ShowTakePhotoCnt, OpenMenu (stubs\photo.hpp).
// The camera item's shot (photo.cpp): USER_PICTURE_INFO, CInventUserData::IsPhotoSpace and photo_work, SetTookPhotoData,
// TAKE_PHOTO_SHUTTER and TAKE_PHOTO_STORE (photo.hpp); a picture its own menu brought in or took out (s9-photos-together):
// Copy_USER_PICTURE_INFO, INVENT_PHOTO_SORT (inventmn.hpp), CInventUserData::DeletePhotoData and PictureSeiton.
// Whose a hero's effect is (hero_effects.cpp): _EFF_SCRIPT's user_id, value, state, level, texb and colprim, CEffectScriptMan's Step and DeleteEffSpt,
// EFF_SPT_STATE_*, CColPrim's owner, BattleAreaScene's pause_flag with DNG_PAUSE_MONSTER_AI.
// The bags beside the save (bags.cpp; s6-bags-save): SaveDocument's image.unique_counter (save_json.hpp), FilesWrite (the
// game's own writer of a save: a new file renamed into place; platform\files.hpp).
// Who goes along (leave.cpp AlongAct, CoopSeamDngLeave; s9-come-along): BattleAreaScene's floor_manager (CDngFloorManager::GetDngMapNextFloorID),
// CSaveDataDungeon::SetFloorID and GetFloorInfoPtr, DNG_FLOOR_SAVE's flag, DNG_EVENT_FLOOR_START (dng_main.hpp).
// Its own town loaded again (leave.cpp AgainWaits, TownAgain, KeepPlace; s14-friend-meets-host): SAVE_FLAG_HEIM_FIRE_OUT, EDIT_ANALYZE_MAP_HEIM
// (editanalyze.hpp), InInterior, CSaveData's prev_sub_map_no, AutosaveSpawn (save_json.hpp) and SaveSlotSetPendingSpawn (save_slots.hpp).
// The event's taker (taker.cpp): CScene::event_run, BattleAreaScene's script.event_no, DngStatus.mode, SubGameRunning,
// CSphida::Step, EVENT_REQUEST_NONE and EVENT_REQUEST_SUB_MODE (event.hpp).
// A fisher in its own body (fish_body.cpp): model_assets::LoadCharacter and CharacterLoadOptions into an arena of co-op's (ArenaBlock, mgCMemory's
// stSetBuffer, stReset and stGetUsed, mgCTextureManager's SetTableBuffer), CActionChara's Initialize, SetMotion, SetStep, GetStep, NormalDrive,
// UpdatePosition and DeleteExtMotion, CHRINFO_KEY_SET, mgCFrame's GetLocalMatrix, GetLWMatrix, SetTransMatrix and SearchFrame, SubGameInfo,
// SUBGAME_FISHING, GetHariPos (fishingobj.hpp), CCharacter2's StepDA and CDynamicAnime's frames, poses and first points (dynamicanime.hpp).
// A floor event's chests (taker.cpp ChestOpenings): TreasureBoxMan's boxes (state, TREASURE_BOX_STATE_UNOPENED, TREASURE_BOX_MAX), DNG_STATUS_EVENT,
// DNG_STATUS_EVENT_MENU, LOOP_DUNGEON.
// A hero's sounds (bodies.cpp, each member's bank): MenuCharaSoundLoad, MenuCharaSoundEnter and the menu's part workspaces
// MorattaStack they load into, CharaSndBuffer (the file Enter would load; menuchr.hpp).
// The files a hero's body loads from (body_files.cpp): MainCharaModelName (userdata.hpp), ItemFilePath (gamedata.hpp),
// dc2::character::ModelAssetPath and SoundAssetPath, GetRoboPartsInfo (charasetup.hpp), PortQuickLoadoutTarget (quick_loadout.hpp: whose an item is), the
// bag and the Ridepod's parts (CUserDataManager's used_data, robo_data).
// The fishing's sound banks (bank_files.cpp): CScene's GetDefBgmNo, CheckLoadBGM and GetBgmFile, LanguageCode, dc2::io::ReadResourceFile,
// dc2::assets::MemberName and ResolveDirectoryMember (the pack's member's own path); on its thread AudioDocuments,
// audio::Bank::CreateFromJsonCandidates, audio::SqFile::CreateFromJson, datapacks::Candidates: each reads files into what it returns.
// The hero loan (loan.cpp; SD 122): CUserDataManager's party_member (the story's party; written only around one condition,
// put back after), chara_data (each person's own record, CHARA_DATA, its equip), active_chr_no, used_data and
// SearchSpaceUsedDataPtr; CGameDataUsed's used_type and item_no, CopyGameData and Init;
// GameDataSwap (the equip's own swap); LeaveMonicaItemCheck (the story's return of Monica's active items); GetUserDataMan;
// PortLoopNo, LOOP_DUNGEON and LOOP_EDIT (the game's world, where a loan is).
// A player's own asks of the world (asks.cpp): UserDataRefresh, CUserDataManager::SetActiveChrNo, USER_CHARA_NUM; the pause's
// event skip: CheckEventSkip, SkipEventStart (event.hpp).
// A player's own menu's acts (acts.cpp): CUserDataManager's used_data, chara_data (equip, active_item), robo_data (parts),
// monster_box and GetActiveEsa; CGameDataUsed (item_no) and GetItemDataType, ITEM_DATA_NONE; the item use CMenuItemUse
// (MenuItemUse, UseItem, item_no, target_type), CItemUseTarget and ITEM_USE_TARGET_*, MenuUsedTarget, MenuUsedItemNo,
// MenuUsedItemType, MenuUsedNotErrorCode (menucls1.hpp); MenuCommonInfo's have_item (the menu's hand), MenuUserDataManPtr
// (menumain.hpp); CoopGameMenuDataSwap (recipe 1220: menusys.cpp's MenuDataSwap, reachable); the overlay's region: GetSaveData,
// CSaveData (config, user_data), BattleAreaScene's practice_actions. The item page's moves: MENU_ITEM_MOVE_INFO and
// MENU_MOVE_ITEM_* (menucls1.hpp), CGameDataUsed's Init and DeleteNum, dc2::memory::CopyTrackedBytes, CheckEnableHaveItemNum,
// MenuMoveTempGameDataUsed (menusys.hpp), MenuMoveItemPtr (menumain.hpp), CoopGameMenuMoveItemLand (recipe 1221). The badge's class
// change: MOS_CHANGE_PARAM's CheckClassChange, monster_progress_tbl, get_monster_tbl_bajjilevel, MOS_SELECT_LEVEL_MAX,
// CUserDataManager's SearchSpaceUsedDataPtr and GetItem, CoopGameMosClassUp and CoopGameMosClassReward (recipe 1390).
// A story scene still to come (story_place.cpp): CRunScript (an instance of ours), luau_runtime's module names, EventScript's command
// table, dc2::world::MapPath, GetMapName, GetMapType, LanguageCode, CSaveData::GetBitFlag, EditEvent.
// A floor's entrance (entrance.cpp): EventObjHandleMother's handles and SetMotion, _LOAD_MOTION_sub, dc2::event::ReadFile, CScene::GetStack,
// CCharacter2's sound_info, DeleteExtMotion and ResetDAPosition, DNG_PAUSE_PLAYER_CONTROL.
// The door's arrival (bodies.cpp CoopSeamEachBody): CScene (mapjump.cpp's placement routines take it).
// The message windows the step reads (text_windows.cpp; DCO2-NEW-coop-s7-pal-lang): ClsMes (mes_no, page_wait, scroll_wait,
// reveal_num, char_num, page, page_num, tbl, State, GoNextPage, GetPageAutoFlg), CLSMES_SHOWN, CLSMES_PAGE_WAIT and
// MES_WIN_TBL_MAX (nd_meswin.hpp); LanguageCode (mainloop.hpp);
// PAD_CROSS, PAD_CIRCLE.
// A town's door one player goes through (taker.cpp, bodies.cpp; s9-part-house): EditEvent (type, step, map_name, data),
// EDIT_EVENT_TYPE_DOOR, _TREASURE_BOX and _BOOK, EDIT_EVENT_STATE_RUNNING, PortTownLockChara (town_control.hpp), EDIT_DOOR_STEP_APPROACH, EDIT_EVENT_RESULT_* (editevent.hpp), SearchMapNo; CCharacter2's SetPosition,
// SetRotation and ResetDAPosition, mgAngleLimit (as mapjump.cpp's ExitInteriorChara stands one outside); SetInteriorDoorPos,
// InInterior (mapjump.hpp) and CScene's active_camera (one who comes into a house another is in, s9-meet).
// The session settings (session_settings.cpp): Config and its six game.* step settings, ConfigGet, ConfigChange,
// kSphedaHandicapMax (platform\config.hpp).
// The trap of M2 (report 11): dng_main.cpp compiles with stubs\dng_main.hpp, which renames its MainBuffer to MainBuffer__2: the
// dungeon's arena here is MainBuffer__2, never mainloop's MainBuffer.
// The eye view's own reads of the PC (pads.cpp's read, eye.cpp's seams; s7-eye-view): InputGetKeyboardMovement,
// InputGetMouseLook, InputGetLookPad and their records (platform\input.hpp); CCameraControl::Step (the floor's eye step).
// A player's own Georama editor (georama_own.cpp; s9-georama-own): PortTownLoopMode with EDIT_LOOP_*, CScene's active_camera, before_camera,
// GetCamera and GetMap, CMap::Iam, CEditMap's focus_parts, mgGetProjection, mgSetProjection, PortEditCursorLock, EditModeControlUnLock,
// KeepEditAnalyze, EditDataSave, InInterior, GetMainMapNo, CSaveData's build_parts_num; MenuMainExit (taker.cpp); EVENT_REQUEST_EDIT_MODE.
// Its parts menu's acts (RunPartsAct): CSaveData's AddBuildPartsNum, GetBuildPartsNum, GetEditData, SetBitFlag, save_dungeon; CUserDataManager's
// DeleteItem, GetItemNotOver; MenuArg's end_code and result; GetPenkiItemNo (editmenu.hpp); CEditMap's GetePartsInfoAtID, GetePlacePartsAtInfoID,
// GetePlaceParts; CEditParts' state, GetInfoID, GetPosition; UNDO_DATA (editmode.hpp).
// Each player's Ridepod voice (ridepod_voice.cpp): VoiceUnit (dng_main.hpp), CRoboVoiceSystem's Step and StopVoice with ROBO_VOICE_*
// (dng_object.hpp), EzBgmChannel (audio/sound_runtime.hpp) and its StreamChannel's Position, State, IsOpen, Advance, Stop and Close (audio/stream.hpp), DefaultMixer's Rate, ClockTickRate.
// The rod's holder (rod.cpp; s9-fishing-monica-rod): ITEM_ID_FISHING_ROD, ITEM_ID_LURE_ROD (gamedata.hpp), CHARA_DATA's equip, WEAPON_USED's attribute,
// SearchEquipType, IsItemtypeWhoisEquip, CheckFishingWeapon, SetFishingGamePreEquip (userdata.hpp), MenuUserParam (menusys.hpp), CheckTrushWeapon.
// A breakdown shown (downs.cpp): FxScriptMan (dng_main.hpp) and CEffectScriptMan's LoadBaseEffSpt, CreateEffSpt, DeleteEffSpt, Step, slot,
// head, tail, texb_used, texb_num, _EFF_SCRIPT's prev and next (effscript.hpp); CActionChara's SetMotion, muteki_time, damage_req with
// ACTION_DAMAGE_REQ_*; PadCtrl (its btn's config and value) and PAD_BTN_CONFIRM; CheckRunEvent, GamePad__2.
// A player's own event (event_slot.cpp; s10-own-event): ExchangeEventProgram, DropEventProgram and AnswerEventItem, which recipe 2180's last line of
// luau_runtime.cpp puts in that file (event_program.hpp); EventScriptSetup, RandomCircle and DNG_EVENT_RANDOM_CIRCLE (dng_main.hpp).
// The parts of a town (town_parts.cpp; s10-part-each): ReadMapNumbers and WriteMapNumbers, mapjump.cpp's map numbers, which recipe 1600's
// last line of mapjump.cpp puts in that file (coop/state/map_numbers.hpp).
// The open menu put by for a hero change (menu_aside.ipp; s7-menu-beside-change): MenuArg, mgRenderInfo, mgActiveLighting, PauseEnable (nowload.hpp), and
// MenuRowsOut and MenuRowsBack, which recipe 1599's last line of mg_memory.cpp puts in that file (arena_leases.hpp).
#pragma once

#include <nlohmann/json.hpp> // a model's document (story_place.cpp MotionsOf)

#include <audio/hdbank.hpp> // Bank, SqFile: the fishing's banks read ahead (bank_files.cpp), with the next five
#include <audio/sq.hpp>
#include <audio/stream.hpp>

#include "actionchara.hpp"
#include "coop/players/event_program.hpp"
#include "coop/state/arena_leases.hpp"
#include "asset_directory.hpp"
#include "audio/mixer.hpp"
#include "audio/sound_runtime.hpp"
#include "audio_assets.hpp"
#include "dataread.hpp"
#include "assets/data_registry.hpp" // DataReadBufferPath: the menus' main file's own path (body_files.cpp)
#include "platform/datapacks.hpp"
#include "character_motion.hpp" // Actions: whether a body's motion set is posed here (world.cpp BodyTreesSay)
#include "actscript.hpp"
#include "cameracontrol.hpp"
#include "automap.hpp"
#include "charasetup.hpp"
#include "colprim.hpp"
#include "dng_object.hpp"
#include "monster.hpp"
#include "dng_main.hpp"
#include "gamepad.hpp"
#include "gameutil.hpp" // CheckHit, CheckHitVertical, GetFootPoly: where a joiner stands (bodies.cpp FreeSpotBeside, GroundAt)
#include "input/camera_control_state.hpp"
#include "mainloop.hpp"
#include "nowload.hpp" // PauseEnable (menu_aside.ipp)
#include "nd_meswin.hpp" // ClsMes, CLSMES_*: the message windows the step reads (text_windows.cpp)
#include "menuchr.hpp"
#include "menudraw.hpp" // MenuPosData: the menu the hero change's effect asks about (passes.cpp CoopSeamQuickChangeEffect)
#include "menumain.hpp"
#include "menucls1.hpp"
#include "menucommon.hpp" // MenuSeiton (acts.cpp kSort)
#include "menushop.hpp" // CShop: what a shop has and takes (shop_acts.cpp)
#include "stubs/menushop.hpp" // NowSellMode: the same
#include "menusys.hpp"
#include "nameregi.hpp" // CheckDeleteNameRegisteItem: what the game takes a name ticket for (menu_writes.cpp)
#include "savedata.hpp"
#include "editanalyze.hpp"
#include "save_slots.hpp" // SaveSlotSetPendingSpawn (leave.cpp KeepPlace)
#include "memory/tracked_copy.hpp"
#include "object/world/town_control.hpp"
#include "editloop.hpp"
#include "editeff.hpp" // EDIT_PLACE_ANIME_MAX (georama_own.cpp)
#include "editmap.hpp"
#include "editmenu.hpp"
#include "editmode.hpp"
#include "object/world/georama_camera.hpp"
#include "mapjump.hpp"
#include "mapselect.hpp"
#include "mg_camera.hpp"
#include "mg_math.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "padcontrol.hpp"
#include "photo.hpp"
#include "stubs/photo.hpp"
#include "platform/clock.hpp"
#include "platform/arena.hpp" // ArenaBlock (fish_body.cpp)
#include "platform/config.hpp" // Config, ConfigGet, ConfigChange, kSphedaHandicapMax: the step settings (session_settings.cpp)
#include "platform/files.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/input.hpp"
#include "platform/datapacks.hpp" // PrefetchEntries: a picture document's pictures read ahead (body_files.cpp), with texture_catalog's Find
#include "platform/model_assets.hpp" // EstimateCharacterMemory: a model's document read ahead (body_files.cpp)
int CoopReadPictures(const std::filesystem::path &gltf); // ... and its pictures (model_pictures.ipp, the last line of model_assets.cpp: recipe 2400)
// A picture's levels, a copy of co-op's own, recoloured in place, and the port's two copies of the game's size made (icon_sheet_pixels.ipp, the
// last line of mg_texture.cpp: recipe 2563), by the port's own lines; on any thread. Its size as the port keeps it, then in the game.
void CoopRecolour(std::vector<std::vector<std::uint8_t>> &levels, std::vector<std::vector<std::uint8_t>> &logical, std::vector<std::vector<std::uint8_t>> &baseline,
                  std::uint32_t physical_width, std::uint32_t physical_height, int width, int height, int mode);
#include "pot.hpp"
#include "quick_loadout.hpp" // PortQuickLoadoutTarget (body_files.cpp)
#include "save_json.hpp"
#include "scene.hpp"
#include "scenesnd.hpp"
#include "scenevillager.hpp" // SCENE_TALK_SLOT_END: the villagers a photo poses (photo.cpp)
#include "event.hpp"
#include "fishing.hpp" // FISHING_CHARA_MODE_* (fishing_as_giver.ipp)
#include "fishingobj.hpp" // GetHariPos (fish_body.cpp)
#include "event_background.hpp" // dc2::event::ReadFile: an event's file (entrance.cpp)
#include "event_func.hpp" // EVENT_BUTTON_*: the way out a script asks for (leave.cpp); EVENT_EXT_*: an arrival asked ahead (story_place.cpp)
#include "luau_runtime.hpp" // MakeHandle, HandleModule, ModuleForScript: the same
#include "runscript.hpp" // CRunScript, RunArguments, InvokeRunFunction: the same
#include "stubs/event.hpp" // EventScript: the same
#include "effscript.hpp" // CEffectScriptMan::Draw: a script's effects in an own event's slot (event_slot.cpp); with it dng_main.hpp's BuffStageSubChara, dataread.hpp's GetCurrentDir and SetCurrentDir, mgCMemory's stShareBuffer
#include "sphida.hpp"
#include "subgame.hpp"
#include "title.hpp" // CostumeOptionEnv: what a new game offers to wear (outfit.cpp)
#include "userdata.hpp"
#include "inventmn.hpp"
#include "coop/state/map_numbers.hpp"

// A state with a fishing in it (fishing_as_giver.ipp): fishing.cpp's own routines, which no header of the game's declares: the cast's moves read, and
// loaded as the cast begins. Its others: sgLoopSubGame, sgBreakSubGame, GetNowSubGameInfo, FISHING_CHARA_MODE_*, ReadBGSync.
int LoadExMotionBG(SubGameInfo *info);
int InitCasting(CScene *scene);
int FishLoadBG(FISH_DATA *fish, std::span<u8> buffer); // ... and the bite's fish read

// The place's local counters (event_func.cpp; no header declares them): Balance Valley's rounds (shot.cpp).
int GetLocalCnt(int index);
int SetLocalCnt(int index, int value);

// recipe 1220: menusys.cpp's MenuDataSwap (file-static), reachable for the step's run of an own menu's act (acts.cpp).
int CoopGameMenuDataSwap(CGameDataUsed *destination, CGameDataUsed *source, int quantity);
// recipe 1221: menucls1.cpp's landing block of CMenuMoveItem::CheckMove, moved whole into a routine, reachable (acts.cpp).
void CoopGameMenuMoveItemLand(MENU_ITEM_MOVE_INFO *entry);
// recipe 1390: menuchr.cpp's class change lines of the Monster Transform page (CMenuMosSelect::KeyStep's CLASS_EFFECT and
// CLASS_DONE), moved whole into routines, reachable (acts.cpp kClass, kClassReward).
void CoopGameMosClassUp(MOS_CHANGE_PARAM *select_badge, int *level_monster, int select_monster_save, int &view_monster);
void CoopGameMosClassReward(CGameDataUsed *place, int select, MOS_CHANGE_PARAM *select_badge, s8 *convert_table, int &level_max);
// recipe 1832: menusys.cpp's two lines of the Seal-Breaking Scroll (the item's one, the floor's seals off), moved whole into a
// routine, reachable (seal.cpp).
void CoopGameBreakSeal(CGameDataUsed *scroll, DNG_BATTLE_AREA *battle_scene);
// recipe 1770: menuaqua.cpp's training and eating lines (CAquaFish::ParamStep) and its child lines (CAquarium::CombineFish), moved whole
// into routines, reachable (fish_acts.cpp).
void CoopGameAquaFishTrained(CGameDataUsed *data);
void CoopGameAquaFishFed(CGameDataUsed *data, int eat_item);
void CoopGameAquaFishBred(CGameDataUsed *data1, CGameDataUsed *data2);
// recipe 3112: the tank menu's questions of one fish (an electric one stays; one with feeds to go does not breed; training ends at 100), reachable.
bool CoopGameAquaFishElectric(CGameDataUsed *data);
bool CoopGameAquaFishNotReady(CGameDataUsed *data);
bool CoopGameAquaFishTrainable(CGameDataUsed *data);
// recipe 3113: menuchr.cpp's lines at the end of a hero change, each moved whole into a routine, reachable (trade_bodies.ipp): the flash and stars asked
// for, and in a town the new body put down and the controls begun.
void CoopGameChangeFxAsked();
void CoopGameTownBodyStands(CScene *scene, CCharacter2 *chara);
// recipe 2061: inventmn.cpp's lines of a making (CMenuInvent::IsMakeObject): the story marks an item sets, and what is made put in the bag,
// each moved whole into a routine, reachable (invent_acts.cpp).
void CoopGameInventMarks(int make_item_no);
void CoopGameInventPut(int make_item_no, int make_num);
// recipe 2911: dngmenu.cpp's lines of the floor map's jump, what it costs (way_price.cpp).
void CoopGameJumpPay();
// recipe 2405: menushop.cpp's lines of a purchase and a sale (CShopMenu::KeyStep) and its count of the bag's room, each moved whole into a routine,
// reachable; shop: the page's for the call (shop_acts.cpp).
void CoopGameShopRoom(CUserDataManager *user, CDataCommon *common, int item_no, int &room);
void CoopGameShopBuy(CShop *shop, CUserDataManager *user, int item_no, int num, int total);
void CoopGameShopSell(CShop *shop, CGameDataUsed *item, int num, int total);
// recipe 3110: the page's two questions of a purchase, what is left of the most one may hold and whether the money is short (shop_acts.cpp).
int  CoopGameShopCanHave(CDataCommon *common, int has);
bool CoopGameShopCannotPay(CShop *shop, int total);
// recipe 3111: nameregi.cpp's lines of a name taken: the weapon that turns into the one named (becomes, 0: none), the ticket, the name; each moved whole
// into a routine, reachable (menu_writes.cpp, fish_acts.cpp).
void CoopGameNameTaken(CGameDataUsed *item, int becomes, char *name);
// recipe 3001: editmenu.cpp's lines of a house's window (CRemovalMenu::KeyStep) for one who leaves the house and one who moves in, each moved whole into a
// routine, reachable (house_acts.cpp).
void CoopGameHouseLeave(CUserDataManager *user, CEditHouse *house);
void CoopGameHouseMoveIn(CUserDataManager *user, CEditHouse *house, int npc);
// dungeon_eye.cpp: a player's first-person view over, as every change of hero ends it (trade_bodies.ipp).
void ResetEyeView(CActionChara *chara);
// menusys.cpp: a second weapon of the rod's holder in the bag, no header declares it (rod.cpp).
CGameDataUsed *CheckTrushWeapon(CGameDataUsed *item);
// A fishing's words and arenas (fisher_slot.cpp; s10-fishers-own), which the last lines of fishing.cpp, fishingobj.cpp and subgame.cpp name (recipes 2701 to 2703).
#include "coop/players/fishing_word_list.hpp"
namespace coop::words {
void          AddFishingWords(const WordSink &fields);
void          AddFishingLineWords(const WordSink &fields);
void          AddSubGameWords(const WordSink &fields);
int           SubGameWord();
FishingArenas FishingArenasOfGame();
} // namespace coop::words
