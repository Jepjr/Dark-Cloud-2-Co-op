// state/game_api.hpp: every game name the state module uses (plan.md 8.1 R6: one listed surface). Jep, 2026-12-09.
// The world's checksum parts (world_parts.cpp; s7-lockstep, the parts the moments' hash proved on M1a and M4): GetSaveData,
// CSaveData and its config (SV_CONFIG_OPTION: fast_time, message_speed), USER_PICTURE_INFO::image (left out: an address),
// GetMainScene, CScene::IsActive / GetCharacter, SCENE_DATA_CHARA, CCharacter2::GetPosition / GetRotation / velocity,
// ActiveMonster (CMonsterMan::GetActiveMonster, MONSTER_ACTIVE_MAX), CActiveMonster's state, life, now_status, prog_no,
// damage_time, target_dist, ACTIVE_MONSTER_NONE, PortLoopNo, LOOP_DUNGEON, DngStatus.mode, BattleAreaScene's timer,
// pause_flag and floor_status.
// The step's time (step_time.cpp, s7-av-frames): ClockGetTickCallback / ClockSetTickCallback / ClockTickRate, audio::DefaultMixer
// and Mixer::Rate / Render.
// The world's hold (world_hold.cpp, s7-world-hold): PlayTimeCount / GetPlayTimeCountFlag (mainloop.hpp), sndPortSqPause /
// sndPortSqReplay with SND_PORT_EVENT and SND_PORT_BGM, SND_STREAM_STATE_PLAYING (snd_mngr.hpp), CSnd's StreamGetState /
// StreamPause / StreamRePlay (sound.hpp).
// The anchor (anchor.cpp, s8-join): SaveSlotWriteAutosave, SaveSlotsRoot, SaveSlotRefresh, SaveSlots / SaveSlot / SaveSlotState
// (save_slots.hpp), CMemoryCardManager::InitForMC / LoadFromMc / error (memcard.hpp), SaveDocument and SaveJsonWrite /
// kSaveJsonMaxBytes (save_json.hpp), PortLoopNo, InitArg / INIT_LOOP_ARG, DebugFlag, LOOP_EDIT / LOOP_DUNGEON, GamePad__2's
// pad, axis_threshold, key_lock and key_lock2 (mainloop.hpp, gamepad.hpp); the main scene's skip_load_bgm, skip_play_bgm,
// now_map_no and old_map_no (scenesnd.hpp CScene; s7-continue-music); SearchMapNo (mapselect.hpp; s10-ending);
// the place it names: GetMapType and GetMapName there, CSaveDataDungeon::GetFloorInfoPtr (savedatadungeon.hpp; s8-anchor-area-checked).
// What the step sees as live (step_live.cpp, s7-villager): CObject (object.hpp, through character.hpp) and its CheckDraw,
// FarClip, show, fade, fade_alpha, far_dist and near_dist; CCharacter2; GetCharacter (event.hpp: the event scene's character
// slot, as the script's set_character_visible names it) and SCENE_CHARA_SLOT_NUM (scenevillager.hpp).
// The retail debug mode's flag (world_parts.cpp's part "debug", s7-debug-state): DebugFlag (mainloop.hpp).
// The state as bytes (snapshot.cpp, state_heap.cpp; s8-raw-copy): Kazarov's ArenaBlock and ArenaMemory, and ArenaForEach, which our recipe K1593 adds to
// arena.cpp (declared here: a recipe touches no header).
// The set's words that are each copy's own (own_words.cpp): mgTexManager's pool (mglib.hpp, mg_texture.hpp), MessageTable::Line
// (nd_meswin.hpp) with GetSystemMesBuffer, GetSysMesBuffer (sysmes.hpp) and GetMenuMainMessageBuffer (menumain.hpp), CharaSndBuffer (menuchr.hpp), AutoMapGen::room_info, the scene's maps and CMap::resource_dependencies; a motion set's anchor
// (Mot_List::unk_1C, tagMOTION_TYPE: gameutil.hpp, through character.hpp) and character_motion::Actions / Action (character_motion.hpp).
// An own menu's textures (own_textures.cpp, s8-menu-return): the same pool's free lists, name links and blocks (mgCTextureManager,
// mgCTextureBlock, mgTEXTURE_HASH, MG_TEXTURE_HASH_SIZE: mg_texture.hpp). A stand-in there: MgTextureEnterCatalog (texture_runtime.hpp).
// The arena lease register (arena_leases.cpp): ReadLeases, WriteLeaseRow, WriteLease, WriteLeaseRecord, WriteLeaseNeed and
// LeasesChanged, which recipe 1599's last line of mg_memory.cpp puts in that file (arena_leases.hpp).
// The town's place and its layouts (state_carry.cpp, town_layouts.cpp; s8-state-town): PortTownLoopMode / PortTownControlMode
// (town_control.hpp) with EDIT_LOOP_* and EDIT_CONTROL_* (editloop.hpp), SubGameRunning (subgame.hpp), GetMainMapNo, GetSubMapNo
// and InInterior (mapjump.hpp), CScene's bg_load_step and event_run; PortFindTownLayout, PortTownLayout, PortClearTownLayout and
// TownLayout (save_json.hpp), SAVE_EDIT_DATA_MAX. PrizeTable: GetFishPrize, LoadFishPrize, InitFishPrize, FISH_PRIZE_INFO and
// FishTournamentGoodsType (menuaqua.hpp, stubs/menuaqua.hpp). ReadMapNumbers and WriteMapNumbers: mapjump.cpp's map numbers, which recipe 1600's
// last line of mapjump.cpp puts in that file (map_numbers.hpp).
// Values made in play (arena_leases.cpp, s8-one-way-in): dc2::world::FrameNameBinding's fields (mdslist.hpp), dc2::memory::ArenaBuffer,
// ArenaResource and ArenaLifetime (mg_memory.hpp), dc2::character::ResourceState.
// The scripts read ahead (script_files.cpp, s9-return-body): luau_bytecode::Bytecode, PathsDisplay, and the script machine's own
// luau_load, lua_getref, lua_pushvalue, lua_setfield and lua_pop (lua.h), called as the port's PushModuleFunction calls them.
// What the port keeps across a load (arena_leases.cpp, s9-old-holders): luau_runtime::Owns with a CRunScript, mgTexManager's GetTextureBlock,
// block_max and MG_TEXTURE_BLOCK_FIX, dc2::memory::ArenaLifetime.
#pragma once

#include "audio/mixer.hpp"
#include "character.hpp"
#include "character_motion.hpp"
#include "coop/state/arena_leases.hpp"
#include "coop/state/map_numbers.hpp"
#include "dng_main.hpp"
#include "editloop.hpp"
#include "editmap.hpp"
#include "event.hpp"
#include "event_func.hpp" // EdEventInfo: the last ending's save menu (ending_save.cpp)
#include "lua.h"
#include "luau_bytecode.hpp"
#include "luau_runtime.hpp"
#include "mainloop.hpp"
#include "map.hpp"
#include "mapjump.hpp"
#include "mapselect.hpp"
#include "mdslist.hpp"
#include "memcard.hpp"
#include "menuaqua.hpp"
#include "menuchr.hpp"
#include "menumain.hpp"
#include "menuop.hpp" // GetDngMapNo: that save's place
#include "mglib.hpp"
#include "monster.hpp"
#include "object/world/town_control.hpp"
#include "nd_meswin.hpp"
#include "platform/arena.hpp"
#include "platform/clock.hpp"
#include "platform/datapacks.hpp" // Decode and DecodeIdentity, a picture's pixels ahead (texture_sources.ipp)
#include "platform/game_loop_state.hpp"
#include "platform/memory.hpp"
#include "platform/paths.hpp"
#include "platform/texture_catalog.hpp" // ... with its document (Find, the game's thread alone)
#include "render/texture_runtime.hpp"
#include "runscript.hpp"
#include "save_json.hpp"
#include "save_slots.hpp"
#include "savedata.hpp"
#include "scene.hpp"
#include "scenevillager.hpp"
#include "snd_mngr.hpp"
#include "sound.hpp"
#include "stubs/menuaqua.hpp"
#include "subgame.hpp"
#include "sysmes.hpp"
#include "userdata.hpp"

// The sound ports' banks and the file cache (arena_leases.cpp ArenaTurnsTake; s10-floor-word-late): PortInfo, which no header declares (snd_mngr.cpp
// declares it as here), sndPortInfo::bank and sndBankInfo's three storages; InitFileCache, FILE_CACHE_NONE (dataread.hpp).
#include "dataread.hpp"
extern sndPortInfo PortInfo[SND_PORT_NUM];
// What the port holds outside the state, each in its own file (turn_*.ipp, the last line of character_motion.cpp, mg_tanime.cpp and model_assets.cpp:
// recipes 2190 to 2192).
class CoopValueFields;
void CoopTurnMotions(CoopValueFields &fields);
void CoopTurnAnimations(CoopValueFields &fields);
void CoopTurnPictures(CoopValueFields &fields);
// Where a picture came from, and one entered from there or with the pixels it has (the last lines of mg_texture.cpp and model_assets.cpp: recipes 3150 and 3151).
#include "coop/state/texture_from.hpp"

void ArenaForEach(void (*visit)(const void *owner, unsigned char *start, std::size_t lead, std::size_t size, void *context), void *context);
