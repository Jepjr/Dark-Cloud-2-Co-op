// game_api.hpp: the game routines and globals view uses (plan.md 8.1 R6: the only file of view that includes a game header). Jep.
#pragma once
#include "dataread.hpp"   // LoadFile2, LOAD_FILE_SIZE: whether an asset is in the disc data
// sound_out.cpp (this copy's sound in linked play): AudioUsesTickClock, AudioInit / AudioShutdown, AudioOutputStart,
// audio::DefaultMixer's Rate.
#include "audio/mixer.hpp"
#include "audio_init.hpp"
#include "platform/audio.hpp"
// camera.cpp (each seated player's camera): CCameraControl and its base mgCCameraFollow (angle, Step), mgCCamera::Iam,
// CAMERA_KIND_CONTROL, CScene::GetCamera and active_camera.
#include "cameracontrol.hpp"
#include "mg_camera.hpp"
#include "mg_math.hpp" // camera.cpp ViewCameraBehind: mgAngleLimit
#include "scene.hpp"
#include "scenesnd.hpp"
#include "scenevillager.hpp" // camera.cpp DrawBite: SCENE_CHARA_EXCLAMATION
#include "sphida.hpp" // GetSphidaPtr, CSphida: a shot beside the floor (shot.cpp)
// hud.cpp (what the HUD draw showed): CUserDataManager::active_chr_no, CBattleCharaInfo::GetNowHp_i / GetMaxHp_i, MsgTaskMan's
// head line (dng_main.hpp, dng_event.hpp).
#include "dng_event.hpp"
#include "dng_hud.hpp" // ui_native.cpp: the lock-on (CLockOnModel, its texture's corners); lock_on.cpp: DNG_CHARA_SLOT_MONSTER
#include "dng_main.hpp"
#include "userdata.hpp" // GetBattleCharaInfo: the battle record of the player whose actor is in (the key pass is handed it)
// dungeon_eye.cpp's ResetEyeView (no header declares it; dng_main.cpp declares it as here): the end of the eye view the key
// pass runs for a player's own menu's close (camera.cpp), with MainChara__2 (dng_main.hpp), the player's actor in.
void ResetEyeView(CActionChara *chara);
// ui_native.cpp (the game's own UI parts, plan.md 8.3): the status board's texture (TEX_SystenFrame) and sprite builder
// (CPreSprite), the font (CFont), the floor map's arrow (AutoMapGen.mini_map.DrawSymbol_Chara), the place names (GetMapTitle),
// the Character page's pack and layout (dc2::menu::ReadMenuFile, AssetDirectoryRead, mgCTextureManager), the port's texture
// colour variants (MgTextureSetDrawVariant) and its HUD anchor.
#include "asset_directory.hpp"
#include "automap.hpp"
#include "drawwin.hpp" // OffsetYesNoWin: a question window's least width (the trade's boxes, ui_native.cpp)
#include "font.hpp"
#include "maintex.hpp"
#include "mapselect.hpp"
#include "menucommon.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "platform/arena.hpp"
#include "platform/texture_bundle.hpp"
#include "prespr.hpp"
#include "render/renderer.hpp" // camera.cpp OwnViewBack: mgPortCutInterpolation
#include "render/texture_runtime.hpp"
#include "texture_color.hpp"
#include "button_glyphs.hpp" // ui_native.cpp BoxPictureLook: ButtonGlyphsStyle, the look of the buttons now
// menu.cpp (a player's own menu and pause): DngStatus and its modes, MenuArg, the dungeon's DngMainKey, DngStep and DngMainDraw,
// mgFrameRate, mgActiveLighting, MenuFrameTex with mgPortRenderTarget and
// gfx::BlitTexture (the backdrop the game's MenuCapture makes), GamePad__2 and PadCtrl (CPadControl::Update), GetMainScene,
// CCharacter2's position and rotation, GetPauseFlag, PauseEnd, PauseCancel, mgTexManager, mgScreenWidth and mgScreenHeight.
// The town (EditLoop): LoopMode and ControlMode with their values, the menu block's SubGameInfo, MenuMainExit; the save's
// config (the map's size, a player's own option).
// menu.cpp's own menu work storage (DCO2-NEW-coop-s7-menu-workbuf): ArenaBlock (platform/arena.hpp), mgCMemory's stSetBuffer,
// stReset, stGetSize and stack, MENU_INIT_ARG's stack, ReadBufferBytes (mainloop.hpp: the place's read buffer).
// georama.cpp (a builder's own parts menu): CMapParts' place, turn and scale, GetPenkiItemNo, EDIT_MODE_*, the save's Georama records.
// ... and every builder's part in hand (CoopSeamTownEditHands): IsEditMode, DrawEditCursorParts; and pointer: DrawEditCursor, mgCFrame::SetAttrParam.
#include "editloop.hpp"
#include "editeff.hpp" // EditPEffectStep (georama.cpp)
#include "editmap.hpp"
#include "editmenu.hpp"
#include "stubs/editloop.hpp" // camera.cpp CoopSeamTownMarks: RedBicMark
#include "editmode.hpp"
#include "mapjump.hpp" // GetMainMapNo
#include "object/world/town_control.hpp"
#include "savedata.hpp"
#include "save_slots.hpp" // SaveSlotNew (a yes that waits: menu.cpp CoopSeamSaveYes)
#include "subgame.hpp"
#include "actionchara.hpp"
#include "dng_main.hpp"
#include "dngmenu.hpp" // MakeDngTreeMapJumpNo: the loop and map of a floor picked on the floor map (menu.cpp CoopSeamWayPicked)
#include "gamepad.hpp"
#include "mainloop.hpp"
#include "platform/game_loop_state.hpp" // PortLoopNo: the acts' view takes the floor's practice record (acts_view.cpp)
// own_effects.cpp: the floor's effect manager FxScriptMan (dng_main.hpp), CEffectScriptMan's list (slot, now, head, tail,
// work_memory) and AllClearEffSpt, _EFF_SCRIPT, EFF_SPT_OWNER_MAX and EFF_SPT_OWNER_SLOT_MAX; mgCMemory's SetHeapMem and name.
#include "effscript.hpp"
#include "event_func.hpp" // EdEventInfo's sound numbers, EVENT_SND_BUFFER_SIZE; sndInitPort, sndLoadSound: an own event's bank (own_sound.cpp)
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menu_mouse.hpp" // MenuMouseSample: the pointer at rest that the world's step reads (menu.cpp CoopSeamMenuMouseRest)
#include "menucls1.hpp"
#include "inventmn.hpp" // CInventDataManage, its recipes: a making's materials (own_invent.cpp)
#include "stubs/inventmn.hpp" // InventManagePt: the same
#include "menuaqua.hpp" // MenuDCMsg: the game menu's message objects (its help window is the first: ui_native MenuHelp)
#include "object/character/quick_change_presentation.hpp"
#include "snd_mngr.hpp"
#include "sysmes.hpp"
#include "mglib.hpp"
#include "nowload.hpp"
#include "platform/clock.hpp" // menu.cpp PaceBehind, PaceOnClock, PaceMove: ClockUnbounded, ClockSetUnbounded, ClockTickRate, ClockSetTickRate
#include "padcontrol.hpp"
#include "render/renderer.hpp"
#include "stubs/menumain.hpp"
// settings_page.cpp (the Co-op page of PC SETTINGS, mockup 7): the port's options screen, its pages and rows (options::Pages,
// Page, Row, SelectPage, g_screen and its layout's constants: kPages, kLeft, kRight, kRowY, kRowStep, kVisibleRows), the
// port's Config the rows' values take, and the retail Options page's row numbers (OPTION_ITEM_*); co-op's own settings file
// beside the port's config.json: PathsSaveRoot, FilesRead, FilesWrite.
// own_options.cpp (this copy's own options outside a save): the save's options SV_CONFIG_OPTION, the sound's CSnd
// (SetStereoMode), and its file beside the same config.json: PathsSaveRoot, FilesRead, FilesWrite.
#include "menuop.hpp"
#include "options/rows.hpp"
#include "options/screen.hpp"
#include "platform/config.hpp"
#include "platform/input.hpp" // pad_out.cpp: InputSetRumble, InputSetLightbar, InputGlyphFamilyForGamepad (each pad of this copy)
#include <SDL3/SDL_gamepad.h> // pad_out.cpp: the art pad's make (SDL_GetGamepadType, Vendor, Product, Name)
#include "platform/window.hpp" // window_copies.cpp: WindowCurrentMode, WindowMode, WindowDisplaySize, WindowHandle
#include "platform/datapacks.hpp" // picture_files.cpp: the files' candidates, ReadFileBytes, PrefetchEntries
#include "platform/files.hpp"
#include "platform/glyphs.hpp" // ui_native.cpp: CurrentStyle, the button symbols shown now
#include "platform/paths.hpp"
#include "platform/texture_catalog.hpp" // ... and a sheet's document (Find, the game's thread alone)
#include <gfx/gfx.hpp>
// ui_native.cpp CoopSeamFrameList: a frame's display list (gfx::DisplayList, its entries) and presentation::BeforeCanonical.
#include "present.hpp"
#include <gfx/displaylist.hpp>
// ui_native.cpp, the title's plates (s7-lobby): the port's title lettering (dc2::text TitleMenuLabels, TitlePlatePieces,
// DrawLettering, LetteringAdvance, LetteringStyle; font.hpp's Typeface) and the menu sprites' PrimQuad (menudraw.hpp).
#include "mg_drawprim.hpp"
#include "text/bounded.hpp" // accents.cpp: View, IsShiftJisLead
#include "text/lettering.hpp"
#include "text/title_lettering.hpp"
// ui_native.cpp, the game menu's Multiplayer row (s7-lobby, mockup 6 frame 09 answer (b)): the menu rows' lettering
// (menu_label.hpp MenuLabelGeometryOf) and the menu's sprite state (menudraw.hpp SetSpriteEnv).
#include "text/menu_label.hpp"
// title_rows.cpp (the title's Multiplayer rows): the title's rows (title.hpp TITLE_MENU_*), MenuArg and MENU_OPEN_NAME_REGIST
// (menumain.hpp), the name entry's keyword (nameregi.hpp SetEventKeyword), the pad's Up and Down (GamePad__2), the menu's
// buttons (MENU_PUSH_BUTTON_*).
#include "menushop.hpp" // CShop: a shop's goods, how many are left (own_shop.cpp)
#include "nameregi.hpp"
#include "stubs/nameregi.hpp" // NameRegiMenuPtr: the entry open (its text and caret: name_code.cpp, lobby_screen.cpp)
// name_code.cpp (a code pasted on the name entry): the keys held and the letters typed (InputBindSourceHeld, InputTakeText), and the
// clipboard (SDL_GetClipboardText).
#include "platform/input.hpp"
#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>
// ui_native.cpp SmallMessage (a line of co-op's: s8-notices): the game's ClsMes, its MES_WIN_BOTTOM and MakeMesWin, Step, DrawMesWin.
#include "nd_meswin.hpp"
#include "title.hpp"
#include "menudraw.hpp" // items_page.cpp: MenuDrawItemInfo, MENUFORMPARTS_TYPE, MENU_ITEM_ICON_BUILD_UP; ui_native.cpp NamePlate: MenuPosData, MENU_BASETEXINFO
#include "menusys.hpp"  // items_page.cpp: CMenuItemInfoPt, MenuUserParam, MenuCommonInfo, MENU_ITEM_VIEW_*, ITEM_MENU_PANEL_*, CheckBuildUp, MenuMoveItemPtr
#include "menuchr.hpp" // CMenuCostumeSel, MenuActionChara, MenuLoadInfo: the lobby on the Select Costume screen (s7-lobby)
// boot_cards.cpp (the opening cards, s7-skip-cards): GamePad__2's UpDate and Down, PAD_CIRCLE and PAD_START (the Level-5 movie's own
// skip), mgPortFrameCount.
#include "gamepad.hpp"
#include "render/renderer.hpp"
// own_sound.cpp (what a copy hears of a player's own things): CScene's BGM_INFO (vol, volf, snd_id) and environment sound
// (env_bgm_volf, env_bgm_vol, se_env_id), sndPortInfo (port, sq_port) and the game ports SND_PORT_BGM, SND_PORT_BGM2 and
// SND_PORT_ENV, SYSTEM_SE_MESSAGE, sndGetVolPan, sndSePlay and sndGetSeDefVol (snd_mngr.hpp), SystemSND_ID, CSnd.StreamSetVol and VoiceUnit (mainloop.hpp, dng_main.hpp), the mixer's SetVolume and IsPlaying with
// kMoviePortAudioPort (video/movie_playback.hpp), and the game's port table PortInfo, which no header declares (snd_mngr.cpp
// declares it as here).
#include "snd_mngr.hpp"
#include "runscript_opcodes.hpp" // nowMonster: the monster whose script plays a sound (sound_share.cpp)
#include "video/movie_playback.hpp"
extern sndPortInfo PortInfo[SND_PORT_NUM];
