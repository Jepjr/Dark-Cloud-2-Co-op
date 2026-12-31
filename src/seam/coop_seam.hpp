// coop_seam.hpp: the seam functions, the only co-op names a recipe may call (plan.md 8.1 R1, R2). Jep.
// Plain functions: ints and pointers to the game's own types (forward-declared), or the port's own small input records by value
// (the eye view's reads), no co-op types. Each is one line of
// seams.tsv (seamlint.py). A recipe includes this header as "coop/seam/coop_seam.hpp" and nothing else of ours.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

int CoopSeamLanguageSelectSkipped(); // 1: no language-select art on this disc (USA): start in English, skip the select
// The opening cards (s7-skip-cards): the Sony text's fade loop and hold (SCElogoFade) ask once a frame or vsync: co-op reads
// this copy's pad and answers 1 once a skip was pressed this boot (the hold ends there; a fade runs on). The title's copyright
// step (TitleCopyRightStep) asks once: 1 when this boot's cards were skipped, so the Level-5 movie is not shown.
int CoopSeamBootCardPress();
int CoopSeamBootCardsSkipped();
// 1: a message file with header words (count, word1) is the same file as the known one (known_count, known_word1) from the
// other disc's edition (USA's English menu and system messages are PAL's with other header words), so the port's PC-save
// wording replaces its memory-card text there too
int CoopSeamMessageFileSameAs(int count, int word1, int known_count, int known_word1);
// An accented letter on an English copy, whose font page has none (font.cpp's lookups, discs-names; view accents.cpp). The font number of
// a single byte (FontAccent) or of the text's "[UNI00e9]" tag (FontAccentTag), 0: the game's own answer. Of a font number: whether it is
// such a letter, half-width (FontHalf); 1 and its cell, the plain letter's where the bitmap is drawn (FontCell); the letter it
// draws (FontCharacter), 0: the game's own.
int      CoopSeamFontAccent(unsigned char byte);
int      CoopSeamFontAccentTag(std::string_view text);
int      CoopSeamFontHalf(int font_no);
int      CoopSeamFontCell(int font_no, int *tex_no, int *x, int *y, int *width, int *height);
char32_t CoopSeamFontCharacter(int language, int font_no);
// Start and Select (view ui_native.cpp). ButtonCell: where on the font's sheet the port paints a controller's symbol for one (button_glyphs.cpp).
// ButtonSheet: before the port paints a controller's symbols on a sheet, the font's one made larger; ButtonRims: after it, their light rim.
// ButtonWide: how far a text goes on after one (GetGaijiW), 0: the game's own answer.
void     CoopSeamButtonCell(const char *name, int *x, int *y, int *w, int *h);
int      CoopSeamButtonWide(int code);
void     CoopSeamButtonSheet(std::string_view texture, std::vector<std::vector<std::uint8_t>> *levels, std::uint32_t *width, std::uint32_t *height);
void     CoopSeamButtonRims(std::string_view texture, std::uint32_t scale, std::vector<std::vector<std::uint8_t>> *levels, std::uint32_t width);
// After the port's bounded copy of a text a player may have typed (dc2::text::Copy of text into field, size bytes): in a European language
// the copy cuts it off at an accented letter that ends it or stands before a space; the field gets the text whole, as far as it has room.
void     CoopSeamTextWhole(char *field, std::size_t size, const char *text);
// The same for a name cut into a string of at most most bytes (the fish a password is typed for: its name is the password's key).
void     CoopSeamNameWhole(std::string *kept, std::size_t most, const char *name);

struct INIT_LOOP_ARG;
struct SDL_Gamepad;
class CFadeInOut;
namespace vfs {
class Ref;
}
namespace texture_catalog {
struct Source;
}
class CMapParts;
namespace gfx {
struct DisplayList;
}
namespace vfs {
class Mount;
}
// --jump event: (test_hooks.cpp ReadEventTable, testhooks/boot_row.cpp): the event table read through the datapacks,
// as the game reads it. True: `bytes` filled; false: the port's own read of the disc's archive.
bool CoopSeamEventTable(std::vector<std::uint8_t> *bytes);
// Saved moments (testhooks/moment.cpp; debug\test\moments.py, saved_moment_v2): each does nothing unless DC2_MOMENT_MAKE or
// DC2_MOMENT_LOAD is set.
// MainLoop, after GamePrepareJump: co-op may choose the first mode (a copy loading a moment starts in its area).
void CoopSeamStart(int *loop_no, INIT_LOOP_ARG *arg);
// MainLoop, around the title's own setting of the main memory (`after` 0, then 1): a copy's first mode gets it whichever mode that is, so every
// copy's main memory begins at one address (state arena_pin.cpp).
void CoopSeamMainMemory(int *extra, int after);
// MainLoop, before LoopInit: co-op is told an area (a mode's start) begins.
void CoopSeamAreaStart(int loop_no);
// MainLoop, at each mode change, once the next mode and its argument are in place (after InitArg = NextInitArg): co-op may choose
// the mode (a copy arriving in a session takes its leader's anchor there, s8-join: link).
void CoopSeamModeNext(int *loop_no, INIT_LOOP_ARG *arg);
// GameDeveloperMenuRequested (test_hooks.cpp), first: 1, the mode ends now by MainLoop's developer-menu exit (its next mode then
// co-op's at CoopSeamModeNext: a copy apart from its session whose offer is whole comes back by the one way in, s7-drop-hold:
// link); 0, the game's own answer. `mode`: the loop it is asked in.
int CoopSeamModeLeave(int mode);
// mgEndFrame, after the frame count moves: co-op is told a frame ended.
void CoopSeamFrameEnd(int frame);
// mgEndFrame, once the frame's display list is recorded and before it is rendered: co-op may take the list, and the game goes
// on as with no list: nothing rendered, nothing shown, the window as it was (a copy catching its group up: view\ui_native.cpp,
// s7-slow-catchup). read: non-zero when something reads this very frame's picture (a photo's shot, the pause picture, the
// letterbox's clear, the exit's screenshot): its list is left.
void CoopSeamFrameList(std::shared_ptr<const gfx::DisplayList> *list, int read);
// MainLoop, before the mode's LoopMain: co-op is told the game's frame starts (players: the session's options go in).
void CoopSeamFrameStart();

// M8 probe seams (plan.md stage 4 M8; debug\scratch\m8-menus). Answered by testhooks; each does nothing unless DC2_M8_WAY is set.
// SetMenuFrameRate: co-op goes first; non-zero when it set the rate itself (the menu at the world's rate).
int CoopSeamMenuFrameRate(int value);
// LoopDungeonMain, before the menu's key: the world's own step and draw beside the menu (told).
void CoopSeamDngMenuWorld();
// LoopDungeonMain's first lines: the loop's field frame (its DNG_STATUS_FIELD case: the key, then the step unless the key
// opened the menu), moved unchanged into DngFieldFrame, which CoopSeamDngMenuWorld runs as the world's frame (told). once:
// the world's own frame, once a tick and in no player's pass, as the loop runs it (steplint: no writer seed).
void CoopSeamDngFieldFrame(void (*once)(int &key));
// LoopDungeonMain, after the field's key: the world's step on the frame a menu opens (retail skips it) (told).
void CoopSeamDngMenuOpenStep();
// MenuCapture, in the frame its grab adds inside the menu's open: the world's frame there (told).
void CoopSeamMenuCaptureFrame();
// EditLoop, before the menu's loop: the town's own step and draw beside the menu (told).
void CoopSeamTownMenuWorld();
// LoopDungeonMain / EditLoop: the frame's start (where 0, 10) and the probe points around the menu's calls (told).
void CoopSeamMenuProbe(int where);
// rand (runtime.cpp), first line: co-op is told a random number is drawn (the M8 probe's call-site count; m8-past-1110). Does
// nothing unless DC2_M8_SITES is set.
void CoopSeamRandCall();

class CScene;
class CPadControl;
class CGamePad;
class mgCTextureManager;
class mgCTexture;
class mgCMemory;
namespace dc2::memory {
class ArenaBuffer;
}
class CMonsterMan;
// The three cuts (plan.md stage 6 tasks 3-4, K3; shape a of M2, SD 102). Each pass seam is handed the game's own block, moved
// unchanged by a recipe into a static function, and runs it once for each player in the place: the place's first player in the
// game's own globals, then each other player with its actor swapped into them (players\passes.cpp). draw: a drawing pass.
void CoopSeamPlayerPass(void (*pass)(), int draw);
void CoopSeamPlayerBodyPass(void (*pass)(float, float *), float power, float *wind);
void CoopSeamPlayerDraw(void (*draw)(mgCTextureManager *), mgCTextureManager *tex_man);
// In a player's draw on a floor, where the game selects the texture block its body is drawn with (a literal, the game's own body's):
// the passing player's own body's block, whose texture animations (the blink) step as it is selected.
void CoopSeamPlayerTextures(void (*draw)(mgCTextureManager *), mgCTextureManager *tex_man);
void CoopSeamPlayerShadow(void (*draw)(float (&)[4], float (&)[4], float (&)[4]), float (&dir)[4], float (&pos)[4], float (&normal)[4]);
void CoopSeamTownCharaPass(void (*pass)(CScene *, CPadControl *), CScene *scene, CPadControl *pad);
void CoopSeamTownScenePass(void (*pass)(CScene *), CScene *scene, int draw);
// The numbers a mod may change for one player or for all (players mod_numbers.hpp), each told beside the game's own value: the value times
// the number of the player whose turn it is; untouched, the value is not written. WalkSpeed: HumanMoveIF, MonsterMoveIF and the town's
// CharaControl; DamageTaken: CActionChara::CheckDamage, a hit's damage after its own chance and before the defence.
void CoopSeamWalkSpeed(float *speed);
void CoopSeamDamageTaken(float *damage);
// A per-actor static of the game's that only its own file can name: co-op carries its bytes in the swap (told, from the
// routine that uses it, each time it runs; the first time registers it).
void CoopSeamActorStatic(void *address, int size, const char *name);
// The same for a static that holds an address of this process (a pointer into the save's user data): carried in the swap,
// never summed or sent.
void CoopSeamActorAddress(void *address, int size, const char *name);
// DngStep's body pass (dng_main.cpp): the water-ripple count of the player whose pass runs (census 1, PER_ACTOR), in place of
// the function static water_cnt (recipelint-exceptions.tsv, kind static).
int &CoopSeamWaterCnt();
// Before the dungeon reads which body its player has (LoadDungeonMain, ahead of its item icons and its load): in a place that players on
// badges alone come into, their leader's own (players bodies.cpp PlaceBody). The town's is asked in CoopSeamTownReady's first step.
void CoopSeamDngBody();
// The dungeon has set up its player (LoadDungeonMain, before the stage takes the rest of the arena): co-op loads the bodies of
// the place's other players with the game's own SetupMainUnit.
void CoopSeamDngReady();
// Around the game's load of its own body at a place's start (SetupMainUnit in LoadDungeonMain, dng_main.cpp; in the town's loop's
// init, editloop.cpp; a hero change in a menu, menuop.cpp ManualPartyBack, and in an event's script, event_func.cpp): its textures
// take the pool's free slots from their far end (state own_textures.hpp BodyTexturesIn).
void CoopSeamBodyTexturesIn();
void CoopSeamBodyTexturesOut();
// mgCTextureManager::EnterTexture, before it takes the pool's next free slot (mg_texture.cpp SearchTexture): in a load that counts
// from a group's record, the slot the record names for this texture is put next (state own_textures.hpp TexturesNamed).
void CoopSeamTextureEnters(mgCTextureManager *manager, const char *name, int width, int height, int bpp, int block);
// EnterCatalog, before it frees a texture whose picture changed so that the next entry takes its slot again (mg_texture.cpp: "The
// next pool allocation returns this header, retaining every material's pointer"): that entry keeps the game's slot.
void CoopSeamTextureReplaced(mgCTextureManager *manager, const mgCTexture *texture);
// The port's table of read model documents (model_assets.cpp Read, Clear), about to be looked in, entered in or emptied (held 1),
// and left again (0): co-op reads a joiner's documents ahead on a thread (players\body_files.cpp).
void CoopSeamDocuments(int held);
// A model's gameplay file (model_assets.cpp ParseGameplay), which the port parses again at every read of the model, the document
// in its table or not: whether co-op read this one ahead (its identity given, the error cleared), the parsed file itself, and
// the port's word that it parsed one.
bool                        CoopSeamSidecarKnown(const std::filesystem::path &gltf, std::string &error, std::string &identity);
std::shared_ptr<const void> CoopSeamSidecar(const std::filesystem::path &gltf);
void CoopSeamSidecarRead(const std::filesystem::path &gltf, const std::string &identity, std::shared_ptr<const void> parsed);
// Read, the table held, before it enters a document: true if the port emptied its tables since co-op's thread began this read. The
// document is not entered then, and the table is left again. Clear, the table held: the port empties them now.
bool CoopSeamDocumentsLate();
void CoopSeamDocumentsCleared();
// EstimateCharacterMemory (model_assets.cpp): whether co-op keeps the bytes it counted for this model and profile before (the error
// cleared), those bytes, and its word of what it counted.
bool        CoopSeamModelMemoryKnown(const std::filesystem::path &gltf, std::string_view profile, std::string &error);
std::size_t CoopSeamModelMemoryKept(const std::filesystem::path &gltf, std::string_view profile);
void        CoopSeamModelMemory(const std::filesystem::path &gltf, std::string_view profile, std::size_t bytes);
// SetupMainUnit's load_file (charasetup.cpp), before each file it loads: a body built over several steps ends its frame here (players body_build.ipp).
// 1: that load is given up, as with a file that is not there.
int CoopSeamLoadStops();
// SelectModel (model_assets.cpp), which copies a model's whole description from its document at each call: whether co-op keeps the one
// made before of this document and model, that one, and the port's word that it made one. Everyone shares a kept one and reads it only;
// own: the next one on this thread is written by its caller (BuildActions, an animation with variants), so it is neither.
bool                  CoopSeamSelectionKnown(const std::shared_ptr<const void> &source, const std::filesystem::path &gltf, std::optional<std::size_t> index);
std::shared_ptr<void> CoopSeamSelection(const std::shared_ptr<const void> &source, std::optional<std::size_t> index);
void                  CoopSeamSelectionMade(const std::shared_ptr<const void> &source, const std::filesystem::path &gltf, std::optional<std::size_t> index, std::shared_ptr<void> selected);
void                  CoopSeamSelectionOwn(bool own);
// MenuItemCharaDataLoad, MenuItemRoboDataLoad, MenuItemChrLoad, MenuMonsterLoadBG (menuchr.cpp): the menu asked for this model's file, and enters the model in a later frame.
void CoopSeamModelAsked(const char *file);
// texture_catalog.cpp (tools\kazarov): its private reader of a picture document (sizes and all; it enters nothing), handed over as the data is
// loaded, for co-op's reader thread (players body_files.cpp). Find, on a document not in its table: whether that thread has read it, and it (a
// copy, for the table there); what is not read the frame parses itself. No library template of ours in that file (sizelint).
void                    CoopSeamTextureReader(void (*parse)(const std::string &path, const vfs::Ref &file, texture_catalog::Source &source));
bool                    CoopSeamTextureDocumentKnown(const std::string &path);
texture_catalog::Source CoopSeamTextureDocument(const std::string &path);
// EnterSource (mg_texture.cpp): a document's pictures are all entered; the log says how long that took where the thread had not done with it.
void                    CoopSeamDocumentEntered();
// mg_texture.cpp: a picture recoloured pixel by pixel (MgTextureCreateColorVariant, its copy and its loop moved into functions): a menu's icon
// sheet, with the pixels it has now (nullptr: the port keeps none of it), may be made already (players icon_sheets.ipp): 1, and its pixels and the
// port's two copies of the game's size are handed over; MakeLogicalPixels, called next on them, has then nothing to do: 1.
bool CoopSeamRecoloured(const mgCTexture *sheet, int mode, const std::vector<std::vector<std::uint8_t>> *now, std::uint32_t now_width, std::uint32_t now_height,
                        std::vector<std::vector<std::uint8_t>> &levels, std::uint32_t &width, std::uint32_t &height,
                        std::vector<std::vector<std::uint8_t>> &logical, std::vector<std::vector<std::uint8_t>> &baseline);
bool CoopSeamLogicalPixelsMade(const std::vector<std::vector<std::uint8_t>> &logical);
// _SET_LOADBG_FILE (event_background.cpp): an event's script asked for this file in the background, and enters it in a later tick.
void CoopSeamEventFileAsked(const char *file);
// The defeat's script passes over GAME OVER in a session (players downs.cpp). _SPRITE_SET_DRAW, told: whether a script's sprite is drawn. _CHK_PAD_CTRL,
// told: whether the button it asks for is pressed. EventLoop, told: the event's script ran for this frame.
void CoopSeamEventSpriteDraw(int *draw);
void CoopSeamEventPadAsked(int *pressed);
class CRunScript;
void CoopSeamEventScriptRan(CRunScript *script);
// The town: step 0 once the hero's storage is bound (co-op takes its bodies' storage from the same arena), step 1 once it is loaded.
void CoopSeamTownReady(CScene *scene, mgCMemory *arena, int step);
// A door's arrival (mapjump.cpp): the game's placement of its body (SaveBeforeInterior's and ExitInterior's lines moved
// unchanged into functions; SetInteriorDoorPos whole) run for every member of the place, each with its own body in, so each
// keeps its own place to come back to and lands at the game's arrival point; the plain game, or inside a pass, once.
// EachBody runs `place` itself; EachBodyFirst (the routine's first line) answers 1 when it ran it, 0 for the routine to go on.
void CoopSeamEachBody(void (*place)(CScene *), CScene *scene);
int CoopSeamEachBodyFirst(void (*place)(CScene *), CScene *scene);
// CGamePad::UpDate, after both ports are read and before the second port's lock: co-op reads each player's pad from its seat.
void CoopSeamPadRead(CGamePad *pad);
struct InputPadState;
// Kazarov's InputGetPad, the view of a pad every reader of it takes (the game's ports through libpad, the port's own screens),
// last: co-op may add to pad 0's view (players: while no pad of this copy is a player's past the first, pad 0 reads every open
// pad, as a player holding any of them expects).
void CoopSeamPadView(int pad, InputPadState *view);
// CGamePad::SetVibration, first, told (the game's one way a motor starts: a blow on a body, a fishing tug): co-op notes the motor
// as the player's whose values the game's pad holds now (view\pad_out.cpp). Called for every CGamePad, co-op's own too.
void CoopSeamPadVibration(CGamePad *pad, int motor, int strength, int duration);
// CGamePad::Step, its send (the port's block moved unchanged into PadMotorsSend: DualSense haptics or every open pad): co-op
// steps each player's own motors there by the game's own Step and sends this copy's players' to their own pads; nobody in, or
// a pad not the game's: send as the plain game does.
void CoopSeamPadMotors(CGamePad *pad, int elapsed, bool small, std::uint8_t large, void (*port_send)(bool small, std::uint8_t large));
struct SDL_Gamepad;
enum class InputGlyphFamily;
// Kazarov's InputPoll, after each pad's device state is read: co-op may make this pad the button art's (its make and type into
// family and pad_type, an SDL_GamepadType *) and give the art back from the keyboard on its press (last_keyboard).
void CoopSeamPadDevice(int pad, SDL_Gamepad *gamepad, const InputPadState &state, InputGlyphFamily *family, void *pad_type,
                       bool *last_keyboard);
// MainLoop, after the main frame's CGamePad::UpDate (no other reader's) and the port's quick-loadout pad: co-op's link puts the lockstep's frame for the next step
// into every player's pad (src\link; nothing with no link: the plain game).
void CoopSeamFramePads();
// MainLoop before a mode's LoopExit, the town's in-frame loaders (EditGotoInterior, EditExitInterior, EditMapJump) and the
// dungeon's (a floor's map and monsters by its event: LoadDungeonMapFile, LoadMonsterFile) at their start: co-op is told a load
// starts on the game thread (src\link: this copy's players at rest by its own word while it loads, s7-loads). A load inside a load
// (EditInit's map jump in a mode change) is one load: the seams nest.
void CoopSeamLoadStart();
// LoadDungeonMapFile (dng_event.cpp), right before its CoopSeamLoadStart: the load is of a floor, the save's (src\link: its record's key,
// a floor-to-floor load too, which stays in the dungeon's loop).
void CoopSeamLoadFloor();
// EditMapJump, EditGotoInterior, EditExitInterior (editloop.cpp), right before its CoopSeamLoadStart: the load is of a town's place, the map
// jumped to (map_no; -1: the town's main map) and the house gone into (interior_no; -1: outdoors). src\link: its record's key (s9-town-record).
void CoopSeamLoadTown(int map_no, int interior_no);
// EditStep (editloop.cpp), before it starts an event asked for: one may be put off to the next step. A script's jump to another town asks for the scene there in the step
// that loads it, and a player on a spot asks for one in the step that would begin it: no moment lies between where who joins in the scene could begin (link KeepScene).
void CoopSeamTownEventStarts();
// EditLoop, before the event that runs has its step: non-zero, none does. The script that jumped is over and its things are gone, the next is still to start.
int CoopSeamTownEventHeld();
// CScene::GetNowVillagerTime (scenevillager.cpp), before its return: 1 the night's villagers, 0 the day's; in a load into a town where a player
// of another group stands, those that group has loaded. CScene::LoadSubVillager, around its load: 1, then 0 (src\link; s10-time-of-day).
void CoopSeamVillagerTime(int *night);
void CoopSeamSubVillagers(int sub);
// EditMapJump (editloop.cpp), after its load's start, before it takes its map's number apart: the town to load, 11 to 14 being Palm Brinks with that
// part of it. src\link: the part the group there has (s10-part-given).
void CoopSeamTownPart(int *map_no);
// EditLoop's walk (editloop.cpp) around its LoadSubMap of a part, CScene::LoadMapBGStep (sceneload.cpp) around each step of it, SubMapLoadStep
// (editloop.cpp) around its end: 1 begins, 0 ends, 2 ends and the part is whole. src\link: it is this copy's load as any, so in its record.
void CoopSeamPartLoads(int at);
// EditLoop's walk in Palm Brinks (its lines that read a part of the town, the game's block moved unchanged into a function): once for each player in
// the place, with its actor and its own camera in, each seeing no other's part (players town_parts.hpp; s10-part-each). now_load: the part being read.
class CCharacter2;
class CCameraControl;
class CameraCtrlParam;
void CoopSeamTownWalk(void (*walk)(CCharacter2 *&chara, int &wait_for_map, int &next_sub_map, int &game_progress, float &distance, float *position, float *ground_position, float *line_start,
                                       float *line_end, float *closest, CCameraControl *&camera, CameraCtrlParam *&camera_param, CameraCtrlParam *&default_param),
                      void (*read)(int), int &now_load, CCharacter2 *&chara, int &wait_for_map, int &next_sub_map, int &game_progress, float &distance, float *position, float *ground_position,
                      float *line_start, float *line_end, float *closest, CCameraControl *&camera, CameraCtrlParam *&camera_param, CameraCtrlParam *&default_param);
// ... and its lines that read the one it crossed into (moved into a function).
void CoopSeamTownPartRead(void (*once)(int), int part);
// EditMapJump and EditExitInterior (editloop.cpp), after the town and slot 1's part: the further parts, each by the game's own lines (moved into a function).
void CoopSeamTownRooms(void (*once)(int &, int &));
// CScene::LoadSubVillager: its first texture block, and the ending of its textures' names, as each is known (the other nullptr).
void CoopSeamSubVillagerRoom(int *block, char *ending, int size);
// EditInit (editloop.cpp), after its EditMapJump and the place's set-up, before the arrival event (RunEvent(event_no), 100 by default): the
// place is loaded. src\link: the load's record ends here, so the arrival event's begins are past it, as after a town menu's EditMapJump,
// whose load ends before RunEvent(100) (s9-town-record).
void CoopSeamPlaceLoaded();
// Right after CoopSeamLoadStart: a test's slow disk (src\testhooks: a row's copy held there; nothing otherwise).
void CoopSeamLoadWork();
// MainLoop after the next mode's LoopInit, and the in-frame loaders at each return: co-op is told the load ended (src\link:
// the word taken back, the frames the group took meanwhile taken at once).
void CoopSeamLoadEnd();
// EditDataLoad, at its end (a Georama town's parts put from its record, by its map's load or again): co-op is told, so that the
// town's parts keep their ids and two put on one spot by groups apart are settled (src\sync-items; s9-items-by-id).
void CoopSeamTownPartsLoaded();
class CActiveMonster;
// The floor's things that name a player (plan.md stage 6 tasks 6-7; players\world.cpp). Each does nothing with no player
// joined in the place: the plain game.
// CMonsterMan::ThinkHost, for each live monster before it reads its target: co-op sets the monster's target_no to the scene
// slot of the player the one target rule chooses (players\target_rule.hpp).
void CoopSeamMonsterTarget(CActiveMonster *monster);
class CActionChara;
// CMonsterMan::SetActiveMonster (told), once the monster in this slot is live and before its script begins: it has a number of its own
// there, so what co-op keeps of a monster is never taken for the next one's (players\monster_near.cpp).
void CoopSeamMonsterMade(int slot);
// CMonsterMan::ThinkHost: a monster's distance to the player it goes after (the game's block, measuring it against the body it is
// handed): also measured for every other player in the place, whose own it is in that player's passes (players\monster_near.cpp).
void CoopSeamMonsterNear(void (*measure)(CActiveMonster *, CActionChara *, float *, float *), CActiveMonster *monster, CActionChara *target,
                         float *target_pos, float *own_pos);
// CMonsterMan::ThinkHost, at its end, after PriorityLevelCheck: co-op is told the monsters are ranked (each player's ranks
// are made); measure as in CoopSeamMonsterNear, for a step in which no monster thought.
void CoopSeamMonstersRanked(void (*measure)(CActiveMonster *, CActionChara *, float *, float *));
// BattleAreaBGMCtrl: the battle stance of a body by the distance of its nearest monster (the game's lines): each player's own.
void CoopSeamBattleStance(void (*stance)(CActionChara *, float), CActionChara *player, float distance);
// StatusWarningSnd: the low-life warning (the game's lines; their step count is a static of the passing player's): each player's own, heard on its copy alone (view own_sound.cpp).
void CoopSeamLowLife(void (*warning)());
// CMonsterMan::CollisionCheck, after it takes scene slot 0 as the body a monster is pushed off: the body of the player nearest
// the monster.
void CoopSeamMonsterPushBody(CActiveMonster *monster, CActiveMonster **body);
// DngStep: the monsters' check of the hits on them (the game's block), once for each player in the place with that player in
// the game's globals.
void CoopSeamMonsterDamagePass(void (*pass)());
// DngStep: a pickup's step and take (the game's block; index: its PullItem row; player_at: the position the game hands it),
// run as the player who takes it.
void CoopSeamPickupPass(void (*pass)(int, float *), int index, float *player_at);
// Random streams (state/rand_streams.hpp; plan.md K5): the world's step draws the game's numbers, a copy's draw, decorations and
// menus their own. srand and rand, before the generator's state is read or written: co-op goes first and puts in it the
// stream of the innermost open scope.
void CoopSeamRandState(unsigned int *state);
// The clock an event counts down (the falling moon's), counted by the floor's step and not by its draw (state countdown.cpp). count: EventTimeDraw's two
// lines, moved unchanged into EventTimeCount. Ready: EdEventMapInit hands it in. Draw: in their place, elapsed is what is left, nothing counted. Step:
// DngStep, after the monsters thought and before a stopped field ends it, one count.
void CoopSeamCountdownReady(void (*count)(std::uint64_t &elapsed));
void CoopSeamCountdownDraw(void (*count)(std::uint64_t &elapsed), std::uint64_t &elapsed);
void CoopSeamCountdownStep();
// A scope's start and end around a site whose numbers are this copy's own; scope: 1 a copy's draw of the world (DngMainDraw,
// EditDraw), 2 the step's decorations placed by the camera (map_effect.Step in DngStep; the floor load's: below), 3 a menu's own step and draw
// (MenuMainKey, MenuMainDraw). Every start has its end on the same path (the rows check none is open between frames).
void CoopSeamRandLocal(int scope);
void CoopSeamRandLocalEnd(int scope);
// The floor load's warm-up (LoadDungeonMapFile: the map effect's sixteen steps by the copy's camera), its start and end: in the
// decorations' scope (2), as DngStep's steps are.
void CoopSeamFloorWarmup();
void CoopSeamFloorWarmupEnd();
// A floor is about to be built (LoadDungeonMapFile, its map loaded, its plan not yet rolled; s9-same-floor): told, so the world's random
// stream is put to the state another player's build of it began with (link/link_floor.ipp).
void CoopSeamFloorBuild();
class CObject;
// What the world's step sees as live (state/step_live.hpp; s7-villager, DC1 DCO-160). CObject::CheckDraw, first: non-zero when
// the world's step asks it (outside every own scope above), and then CoopSeamStepLive answers it: the game's own CheckDraw with
// the object's camera terms (its fade and its far and near distances, which each copy's own camera decides) out, so a
// character's step, the walk's bump into it and the scene's step of it are the same on every copy. A copy's draw asks the game's.
int CoopSeamStepDraw(CObject *object);
int CoopSeamStepLive(CObject *object);
class CCharacter2;
// A script's fade-out is the world's (step_live.hpp): _SET_CHARA_SHOW (event_func.cpp), last, starts the step's own alpha of it
// (the script's own start); CCharacter2::Step, after its CheckDraw, steps that alpha a frame by the game's FarClip with no
// camera term, as the draw does on main; CoopSeamStepLive answers a fading-out character by it.
void CoopSeamScriptFade(CCharacter2 *character);
// _ADD_ITEM (event_func.cpp), before its giving: a script gives an item (players chest_event.hpp: a floor chest is told as its item is given).
void CoopSeamScriptItemGiven();
void CoopSeamCharaStepped(CCharacter2 *character);
// A script's read of the active camera (_GET_CAMERA_POS: ref 0, _GET_CAMERA_REF: ref 1; event_func.cpp), and the fishing
// cast's (SelectCastingPoint, fishing.cpp: a camera within 30 of the hero forbids the cast; ref 0), after the game's read
// put it in vector[0..2]: the world's step reads no copy's own camera (design-principles B2), so with a player in the
// place co-op puts in the camera its input carries (players\pads.cpp): the passing player's (an event's taker in its pass),
// else the holder's. The plain game's read stays.
void CoopSeamScriptCameraRead(float *vector, int ref);
// _GET_BEFORE_CAMERA_* likewise: in a player's own event, the camera that player had as it began (players\event_slot.hpp).
void CoopSeamScriptCameraBefore(float *vector, int ref);
// IsEventRun (dng_main.cpp), after the monsters and the mimics' chests are counted: the mimics between the two, in a player's own event.
void CoopSeamMimicsComing(int *num);
// _ADD_WHP and _ADD_HP_RATE2 (event_func.cpp), last: an event's script takes what forcing a chest costs.
void CoopSeamEventPaid();
// EdEventLoopInit (event_func.cpp), first: where that file keeps a running event's effect scripts, their heap and its sword trail; they are in
// each own event's slot (players event_slot.cpp).
void CoopSeamEventOwners(dc2::memory::ArenaBuffer *effects, mgCMemory **heap, dc2::memory::ArenaBuffer *sword);
// EditInit (editloop.cpp) and memoryInit (dng_main.cpp), as a town or a floor has just emptied the main memory, and PrepareEditMapJumpStorage (editloop.cpp), as a town
// has emptied the map's part of it for the next: what lay there before goes, so the bytes a
// place does not write itself are the same on every copy (state arena_pin.cpp).
void CoopSeamMainMemoryEmptied(mgCMemory *memory);
// memoryInit (dng_main.cpp), after the texture table has its size, before it is emptied: blocks past the game's for the players' own events.
void CoopSeamDngTextureTable(mgCMemory *memory);
// EditInit (editloop.cpp), after the town's texture table has its size, before it is emptied: blocks past the game's for a hero change that runs
// beside this copy's own menu (players menu_aside.ipp).
void CoopSeamTownTextureTable(mgCMemory *memory);
// mgCTextureManager::SearchHash (mg_texture.cpp), at each texture of the name: 1, it is another player's own event's, so the look goes on (asked:
// the block asked for, below 0 any).
int CoopSeamTextureElsewhere(const mgCTextureManager *manager, int block, int asked);
// CScene::AssignStack (scene.cpp), before the next stack gets what one leaves: a floor's stack 5 begins behind the own events' memory (players event_rooms.hpp).
void CoopSeamSceneStack(const CScene *scene, int index, unsigned __int128 **source, int *remaining);
// _SND_LOAD_SOUND (event_func.cpp), before the port is emptied: 1, a player's own event loads it, on that one's copy, into its own memory (view
// own_sound.cpp); sound_id: the number the script gets.
int CoopSeamEventSoundLoad(int port, unsigned int *pack, int *sound_id);
// _LOAD_CHARA and _LOAD_ITEM (event_func.cpp), before the load: an event's script loads this character; one who comes while a player's own
// event runs loads the same (players event_loads.hpp).
void CoopSeamEventCharaAsked(int stack_no, const char *path, const char *name, int chara_no, int mode);
// ThinkHost, a monster's turn, first: non-zero for the one a player talks to in its own event: it stands, animated, and the others go on.
int CoopSeamMonsterTalks(CActiveMonster *monster, int number);

class CActionChara;
class CBattleCharaInfo;
class CCameraControl;
class mgCCamera;
// Each player's own camera (plan.md stage 6 task 8; design-principles B2; view\camera.cpp). The camera part of MainKeyCore,
// moved unchanged into a function (it returns 0 where the game's block left MainKeyCore, 1 at its end), and the town's camera
// call (EditControl): run once for each player in the place seated on this PC, with that player's actor and its own camera in
// the game's camera object; after them the object holds the camera of the player this copy draws. The dungeon's answer is the
// pass's own for the place's first player (the game's: 0 leaves MainKeyCore).
int CoopSeamPlayerCameraPass(int (*pass)(CActionChara *, CCameraControl *), CCameraControl *camera);
void CoopSeamTownCameraPass(void (*pass)(CScene *, CPadControl *), CScene *scene, CPadControl *pad);
// A player's own part of MainKeyCore (the eye view's start and end, the camera item's start, the script pass and the camera
// part, or the eye camera), moved unchanged into a function (0 where the game's block left MainKeyCore, 1 at its end): run
// once for each player in the place with its actor and its own camera in, so one player's eye view holds no other player's
// script or camera pass. The pass seams called inside it run once, for the player whose pass it is. The answer is the
// place's first player's. The pass is handed its player's battle record (the game's GetBattleCharaInfo, asked with its actor in).
int CoopSeamPlayerKeyPass(int (*pass)(CBattleCharaInfo *, CCameraControl *), CCameraControl *camera);
// DngMainDraw and the town's step, after the place's camera moved one frame toward its target (camera->Step(1)): co-op is
// told, and moves every other seated player's camera the same way with the game's own Step.
void CoopSeamCameraStepped(mgCCamera *camera);
// A static of the game's that is a player's own view (the camera routines' zoom, eye and fixed-camera state, the help
// window's request) and that only its own file can name: co-op exchanges its bytes with the camera record of the seated
// player whose camera pass runs, and never sums or carries them (told, from the routine that uses it, each time it runs; the
// first time registers it).
void CoopSeamViewStatic(void *address, int size, const char *name);
// A static of the game's that a player's own part keeps for itself (MenuMainKey's refresh_cnt: the own menu's frames count it,
// and so do the step's own runs of the menu's keys, the hero change; MenuSeiton's sort_top_type, the order the next sort starts from): inside a player's own part (its menu, its panel) co-op
// holds the player's own value in it, outside the world's, never summed (told, from the line after its declaration, each
// time its routine runs; the first time registers it).
void CoopSeamOwnStatic(void *address, int size, const char *name);
namespace dc2::io {
struct FileReadState;
}
// DataReadIndex (dataread.cpp), at the copy's start and each later index: the copy's one background-read queue (owned_bg_slots:
// the slots StartReadBG empties, LoadFileBG fills, ReadBGSync polls, FindBackgroundRead names by place), handed in. A player's
// own part (its menu, its panel) exchanges them for a queue of its player's own where it begins and ends, so its reads never
// cancel, hold or stand in for the world's (told).
void CoopSeamReadQueue(std::shared_ptr<dc2::io::FileReadState> *slots, int count);
// MenuMainInit and MenuMainKey's UserDataRefresh (the townsfolk's points and refresh hour, the aquarium's hours, the items'
// timers: the save's), handed in: inside a player's own menu on this copy it is the player's ask, which every copy's step
// runs in the player's pass on one tick (over a link a command with its input); anywhere else the game's call as it is.
void CoopSeamMenuRefresh(void (*refresh)());
// MenuExitCore's SetActiveChrNo (the hero's battle status set again at a menu's close: its timers cleared, its values
// refreshed and stamped with the world's time), handed in with its hero: inside a player's own menu on this copy it is the
// player's ask, which every copy's step runs in the player's pass on one tick; anywhere else the game's call as it is.
void CoopSeamMenuActive(void (*active)(int), int hero);
// DisablePadReset (menumain.cpp: MenuInitCore sets, MenuExitCore clears the floor's pause flag DNG_PAUSE_PAD_RESET, which says
// this copy's menu is open): non-zero inside a player's own menu on this copy, where the bit is that menu's alone and the
// world's flags are left as they are; zero anywhere else (the game's own write).
int CoopSeamMenuPadReset();
class CGameDataUsed;
// A player's own menu's acts on its items (DCO2-NEW-coop-s7-own-menu-acts), told at the top of the game's routine that makes
// each: MenuDataSwap (menusys.cpp: the item page's pick-up, drop and equip between two places, the hand among them) and
// CMenuItemUse::UseItem (menucls1.cpp: an item used on a target). Inside a player's own menu on this copy the act goes to the
// player's own row, for every copy's step to run the same routine in its pass at one tick; the routine still runs here, on
// the menu's own view of the world. Anywhere else nothing.
void CoopSeamMenuSwap(CGameDataUsed *destination, CGameDataUsed *source, int quantity);
void CoopSeamMenuSwapEnd(); // (MenuDataSwap's end: its GameDataSwap inside is its own act's)
void CoopSeamGameSwap(CGameDataUsed *first, CGameDataUsed *second, int mode);
// MenuSeiton, before its first line and after the static above it: the bag is sorted from the kind of item `first` (told: a player's own page
// hands the whole sort to every copy as one act; the act's own run puts its start in `first`).
void CoopSeamBagSort(CGameDataUsed *items, int count, short *first);
void CoopSeamMenuUse(CGameDataUsed *item, int target_type, void *target);
// What a player's own menu does to the album (inventmn.cpp; s9-photos-together), told at the top of the game's routine: a place emptied
// (Init_USER_PICTURE_INFO: thrown away, or moved to the album file), a picture copied into one (Copy_USER_PICTURE_INFO: from the album
// file), a sort and by what (PictureSeiton: its own key, which a step's run of it has another value in). Each is the player's own, run by every copy's step; anywhere else nothing.
struct USER_PICTURE_INFO;
void CoopSeamPhotoOut(USER_PICTURE_INFO *picture);
void CoopSeamPhotoIn(const USER_PICTURE_INFO *from, const USER_PICTURE_INFO *to);
void CoopSeamPhotoSort(const USER_PICTURE_INFO *photos, signed char &by);
// What a player's own inventions page does to the world (inventmn.cpp; view\\own_invent.cpp; s10-inventions), each told before the page's own
// line: an idea registered (CheckPhotoFlag), an invention created on a card (CMenuInvent's create question), a making's materials taken
// (IsMakeObject: its effect begins) and the items put, some 110 menu frames on (the making's one act). Anywhere else nothing.
void CoopSeamIdea(int idea);
void CoopSeamInvent(int card, int item_no);
void CoopSeamMakeBegins();
void CoopSeamMake(int item_no, int count);
// How many of the item the page's maker has, for the page's most (its own count, which co-op may set): of an item everyone shares, the
// world's (s10-inventions: a key item another player made is not laid on a board while its own menu is open, so the page offered a second Aquarium).
void CoopSeamMakeOwned(int item_no, int *owned);
struct MENUFORM_MAKEBRD_INFO;
// The make board, the Georama's and the inventions page's one (menudraw.cpp; view friends_have.cpp): the item a row counts (each page's CalcMakeBrd),
// the board as it is set, with its names' widths (CalcCommonBrdDrawInfo's end), and as it draws (CommonBoardDraw): each row's place (where its own number ends,
// its top, where its red number begins), and its end, the board's left. Co-op writes what the friends hold beside the rows its maker is short of.
void CoopSeamMakeBoardItem(int row, int item_no);
void CoopSeamMakeBoard(const MENUFORM_MAKEBRD_INFO *info, const int *name_widths);
void CoopSeamMakeBoardRow(int row, int right, int top, int red);
void CoopSeamMakeBoardDrawn(float left);
// A shop's page (menushop.cpp CShopMenu::KeyStep; view own_shop.cpp; s10-own-event-town). Told before the page's own lines: a purchase and a sale, which
// in a player's own menu are its acts. Refused, after the frame's command and before its refusals: one the step refused, in the game's own numbers
// (goods: the page's list; back: the mode its words go back to). SongOver: 1, the scene's song never stopped, so the page puts none back.
void CoopSeamShopBuy(int item_no, int count, int total, int mode);
void CoopSeamShopSell(CGameDataUsed *item, int count, int total, int mode);
class CShop;
void CoopSeamShopRefused(int &refuse, int &item_no, const CShop &goods, short &back);
int  CoopSeamShopSongOver();
// A house's window (editmenu.cpp CRemovalMenu::KeyStep; view own_house.cpp; house-window-own). HouseMove, told before the page's own two lines: who lives in
// the house of that part, and who moves in (0: the one there leaves); in a player's own window it is its act. HousePage, before the frame's keys: the page's
// list and its questions follow the world, where another player moved somebody (remake, reload: the page's own, its list and its person anew).
void CoopSeamHouseMove(int part, int lives, int moves_in);
class CRemovalMenu;
void CoopSeamHousePage(CRemovalMenu &page, int &remake, int &reload);
// What a player's own menu does to the aquarium's fish (s9-aquarium-acts), each told before its lines run, the fish as its place in the
// save: put in from the bag (menusys.cpp), taken out, moved to another tank, fed (its food's item), trained by a fight, dead (menuaqua.cpp),
// bred (both parents; recipe 1770 moves the lines of the last four that a step runs into routines), named (nameregi.cpp), and its health's
// change (CGameDataUsed::AddFishHp, userdata.cpp). Each is the player's own, run by every copy's step; anywhere else nothing.
// CoopSeamAquaStep (CAquarium::Step's top): the tank shown is made what the aquarium now has, as another player's acts left it.
class CAquarium;
class CAquaFishEff;
class CScene;
void CoopSeamFishPut(CGameDataUsed *item);
void CoopSeamFishTaken(CGameDataUsed *fish);
void CoopSeamFishMoved(CGameDataUsed *fish, int tank);
void CoopSeamFishFed(CGameDataUsed *fish, int food);
void CoopSeamFishTrained(CGameDataUsed *fish);
void CoopSeamFishHp(CGameDataUsed *fish, int change);
// The menu's frame, the item page's loads and the return from the pages under it (menumain.cpp, menusys.cpp, menuchr.cpp), as each part
// ends: its name, and its file if it has one, for the stand marks (testhooks frame_parts.cpp).
void CoopSeamFramePart(const char *name, const char *file = nullptr);
// ... and a model's document and textures (model_assets.cpp), by number: a text in that file renumbers its constants (sizelint).
void CoopSeamModelPart(int part);
void CoopSeamFishDead(CGameDataUsed *fish);
void CoopSeamFishBred(CGameDataUsed *first, CGameDataUsed *second);
void CoopSeamFishNamed(CGameDataUsed *item, const char *name);
void CoopSeamAquaStep(CAquarium *aquarium, CAquaFishEff **effects, CScene *scene);
// The item page's moves (the Equip, Set Active Item, Unequip and Remove commands: menusys.cpp CommonSetMoveItemClass and the
// Set Active Item's set-aside, menucls1.cpp CMenuMoveItem), told line by line before each line that writes an item: the lift's
// copy of one of its two items (copy 0 or 1, the lift's own record and the item), a copy of one item into another, an Init, a
// DeleteNum, an item set on its way (its flight, CMenuMoveItem::info's index, and the lift's record it takes), its landing (the
// game's landing block, moved whole into a routine of its own and handed in: run here after it is told),
// and the bag's keep-one trim (CheckEnableHaveItemNum, at its top). Inside a player's own menu on this copy each is the
// player's act, which every copy's step runs as the same line in its pass at one tick; anywhere else nothing.
struct MENU_ITEM_MOVE_INFO;
void CoopSeamMoveLift(int copy, MENU_ITEM_MOVE_INFO *lift, CGameDataUsed *source);
void CoopSeamItemCopy(CGameDataUsed *destination, CGameDataUsed *source);
// The bait commands' lines (Set Bait, Remove Bait): one more item of the kind that lies in a place, put into another (CopyDataItem).
void CoopSeamItemGive(CGameDataUsed *destination, CGameDataUsed *like);
// The item page's put-back of a carried item (CMenuItemInfo::IsCancelLoadItem, its cancel; IsCancelNoneLoadItem, its
// leave-page key and the mouse's refused drop): its two locals' copies of the place's item (copy 0) and the hand's (copy 1)
// before its ReturnItemMenu, and their CopyGameData back after it, each told before its line as the moves' lines are (an act
// inside a player's own menu here).
void CoopSeamItemKeep(int copy, CGameDataUsed *source);
void CoopSeamItemPutBack(CGameDataUsed *destination, int copy);
void CoopSeamItemInit(CGameDataUsed *item);
void CoopSeamItemDelete(CGameDataUsed *item, int count);
void CoopSeamMoveTake(int flight, MENU_ITEM_MOVE_INFO *request);
void CoopSeamMoveLand(void (*land)(MENU_ITEM_MOVE_INFO *), int flight, MENU_ITEM_MOVE_INFO *entry); // (then the handed landing runs)
void CoopSeamHaveItemTrim();
// The rest of the item page's acts (DCO2-NEW-coop-s7-own-menu-rest), told as the moves' lines are: Spectrumise's set-aside
// (TransSpectolDataSave, at its top: the item and the count taken), its spectrum made from the set-aside in a place (before its
// gather's two calls of ToSpectolTrans), and a weapon's build-up (BuildUpWeaponTrans, at its top: the weapon and the new
// weapon's number). Discard is told through CoopSeamItemInit (the menu's hand) and CoopSeamItemDelete (the place's count).
void CoopSeamSpectrumAside(CGameDataUsed *item, int count);
void CoopSeamSpectrum(CGameDataUsed *aside, CGameDataUsed *place);
void CoopSeamBuildUp(CGameDataUsed *weapon, int item_no);
// ... and what the menu writes into an item in place, each told before it runs (view own_writes.cpp): a spectrum put into a weapon (IsSpectolFusion,
// as its effect is over), a fish boiled, a new name (name nullptr: the item as it was before the game's lines). The Ridepod's own name has none: the
// game offers Rename on weapons and Ridepod parts alone (GetItemCommandMsg), and the core is neither.
void CoopSeamFuse(CGameDataUsed *weapon);
void CoopSeamBoil(CGameDataUsed *fish);
void CoopSeamItemNamed(CGameDataUsed *item, const char *name);
// ... and its two marks that are each player's own (players own_marks.hpp): the Ridepod's voice turned on or off, and photos looked at (one, before its
// mark goes; nullptr: all, PhotoCheckEnd).
void CoopSeamRidepodVoiceSet(int on);
void CoopSeamPhotosSeen(USER_PICTURE_INFO *photo);
// CUserDataManager::CheckRoboVoiceFlag, last, with the voice part fitted: whether the passing player's Ridepod speaks (players menu_writes.cpp).
void CoopSeamRidepodVoiceOn(int flag, int *on);
// ... and the Escape Powder a YES of the item page takes for the way out of a dungeon, before its line.
void CoopSeamEscape(CGameDataUsed *powder);
// ... and the half purse the floor map's jump takes from a floor not cleared (dngmenu.cpp), before its lines: both are paid as the way out goes.
void CoopSeamJumpPays();
// ... and a page's YES that closes the menu for good on a way out, as its fade begins (menuchr.cpp, menumap.cpp, dngmenu.cpp; view menu.cpp).
void CoopSeamWayPicked(int dungeon, int called);
// The Seal-Breaking Scroll read on the item page (its Break Seal command), before its two lines: told as the moves' lines are.
void CoopSeamBreakSeal(CGameDataUsed *scroll);
// DngMenuClose and TownMenuClose, at their fishing pieces (recipes 1271, 1272: the close's sub-game lines moved unchanged into
// DngMenuFishing; TownMenuFishingExit and TownMenuFishingStart), piece 0 the dungeon's, 1 the town's end of a running sub game,
// 2 the town's start: co-op goes first. Non-zero: the piece is a player's own menu's ask (its close's fishing), run by every
// copy's step in the player's pass (players asks.cpp), not here; zero: the game's piece runs here.
int CoopSeamMenuFishing(int piece);
// DngMenuClose, at its end of the eye view (recipe 1350: its ResetEyeView line moved unchanged into DngMenuEyeView), co-op
// first; and before it at its CheckWeaponEnable (recipe 3070, moved into DngMenuWeapons: a floor that has weapons put away hides
// them there). Non-zero: an own menu's close asked both of the step (the player's key pass runs the two on every copy), not
// here; zero: the game's line runs here.
int CoopSeamMenuEyeView();
// LoopDungeonMain and EditLoop, each frame: the closes' fishing pieces, which the step runs for an own menu's close (told).
// once: the close's own piece, once a tick in the asking player's pass; its sub game's start makes that player its taker.
struct SubGameInfo;
void CoopSeamDngFishing(void (*once)());
void CoopSeamTownFishing(void (*once)(), void (*start)(SubGameInfo *));
// MenuSePlay (menucommon.cpp) and the cure sound of MenuUseItemCheckFunc, handed in: an act's sound is the menu's that made it,
// on its copy: non-zero (quiet), and the handed sound not run, while a step runs a player's act on every copy.
int  CoopSeamMenuSoundQuiet();
void CoopSeamMenuActSound(void (*sound)(CScene *), CScene *scene);
// The camera object a routine names itself (the dungeon's MainCamera) is the one the camera passes are handed: co-op
// exchanges it whole with the passing player's camera record around each of those passes (told, from the camera block).
void CoopSeamViewCamera(void *address, int size, const char *name);

struct InputKeyboardMovement;
struct InputMouseLook;
struct InputPadState;
// The port's first-person view reads the PC itself, beside the pad (players\eye.cpp; s7-eye-view): its keyboard walk
// (InputGetKeyboardMovement), its mouse look (InputGetMouseLook) and its look stick (InputGetLookPad). Each read hands the
// seam the device's value and takes back the value the step reads: in a member's pass the member's input, between passes the
// holder's (its PlayerInput's eye part, the same on every copy); the device's own with nobody in (the plain game). The mouse
// look's read count is then the world's step, so the routines' once-a-read gates run once a tick for each member.
InputKeyboardMovement CoopSeamKeyboardMovement(InputKeyboardMovement device);
InputMouseLook        CoopSeamMouseLook(const InputMouseLook &device);
InputPadState         CoopSeamLookPad(InputPadState device);
// The floor's eye step (CCameraControl::Step past the camera's frame: the keyboard walk and the mouse turn of the first-person
// view) is the world's: it runs in each member's key pass, after the eye camera (DngPlayerKeyPass: CoopSeamPlayerEyeStep runs
// the camera's own Step there for the passing member), never in a copy's draw. CoopSeamEyeStepDraw, in Step after the frame's
// move: 1 where the eye step is the key passes' and this is no pass (the draw's Step), so Step returns; 0 for it to go on.
int  CoopSeamEyeStepDraw(CCameraControl *camera);
void CoopSeamPlayerEyeStep(CCameraControl *camera);
// The town's follow camera (CameraControl's EditCameraControl, moved unchanged into a function): a seated player's own
// camera, run under the write guard for each member seated here; the rest of CameraControl (the eye view's start and end, its
// camera, the camera item's loop) is the world's and runs in every member's control pass (view\camera.cpp).
void CoopSeamTownFollowCamera(void (*follow)(CScene *, CPadControl *), CScene *scene, CPadControl *pad);
// EditCameraControl's cross-fade at a fixed camera's change (its two lines moved unchanged into FixCameraFade): in co-op never
// on the world's fade, which the world's step reads (DCO2-NEW-coop-s7-own-camera-fade): in a player's pass on that player's own
// screen fade when the player is seated here, outside a pass on the drawn player's (the camera object holds its image), else
// nothing (no screen here shows that camera). The plain game (single player): the lines.
void CoopSeamFixCameraFade(void (*fade)(CScene *), CScene *scene);
// EditLoop's scene fade step and draw: after each, the own fades the players' own parts left running outside a menu on this
// copy are stepped (once a world frame, as the world's) and the drawn player's drawn over the screen (view own_effects.cpp).
void CoopSeamTownOwnFadeStep();
void CoopSeamTownOwnFadeDraw();
// Right after a fade of the scene's begins at a way to another place: a town's door (editevent.cpp), a town's start (EditInit), and, script
// 1, a script's own (_SET_FADE_IN, _SET_FADE_OUT): under Transitions: Fast it runs in 10 frames at most (players transitions.cpp).
void CoopSeamTransitionFade(CFadeInOut *fade, int script);

class mgCTextureManager;
// A player's menu and pause are its own (plan.md stage 6 task 8, the menu part; design-principles B2; view\menu.cpp). The
// game's one menu on a copy is the menu of the player that copy draws; the world goes on beside it. Each does nothing with
// no player joined in the place: the plain game.
// MainKeyCore's map key (select) and the camera item's loop (the eye camera and LoopTakePhoto), each moved unchanged into a
// function: once for each player in the place with its actor, its pad and its own view values in (the map's size is a
// player's own option; the camera item is its user's).
void CoopSeamPlayerOwnPass(void (*pass)());
// MainKeyCore's menu requests (the hero change's L3 and R3, the menu's triangle), moved unchanged into a function (0 where
// the game's block left MainKeyCore, 1 at its end): once for each player in the place with its actor and pad in. A request
// never changes the world's mode: the asker's key pass is left out this frame (the game's own rule for the asker) and the
// menu opens on the copy that draws the asker. The answer is the game's own with no player joined, else 1.
int CoopSeamPlayerMenuRequest(int (*request)());
// LoopDungeonMain, after the world's draw: a menu asked this frame by the player this copy draws opens now (the game's own
// MenuMainInit follows).
void CoopSeamDngMenuOpen();
// LoopDungeonMain, a menu frame, after the world's frame beside the menu: non-zero when the world left the field (a death, an
// event, the floor's exit), or the menu's own page asked its close (CoopSeamChrPageChange), and the menu was closed by the
// game's own close block.
int CoopSeamDngMenuEnded(void (*own)());
// The Character page's YES (CMenuChrCngMenu::KeyChangeMain, CHR_CNG_ACTION_CHANGE), handed the hero or form picked: non-zero
// inside a player's own menu on this copy, where the pick is the player's hero change by the trade (its TradeSay::kAsk: every
// copy's step makes it an ask of the player who plays the person, else the player's own change, run as a quick change's is)
// and the menu closes by the loop's own close; the page's change lines do not run. Zero anywhere else (the plain game, the
// game's own menu that holds the world): the page's own change.
int CoopSeamChrPageChange(int chr);
// The Monster Transform page's transform (CMenuMosSelect::KeyStep, MOS_SELECT_ACTION_TRANSFORM), handed the badge's place in
// the box (the page's select) and the form's in the badge's list (its list's cursor): non-zero inside a player's own menu on
// this copy, where the form picked is the player's act, handed with the menu's close (every copy's step writes the badge's form
// and the player's, then makes the transform the player's pick of the monster form by the trade); the menu closes by the
// loop's own close (with no room for the act, nothing asked) and the page's transform lines do not run. Zero anywhere else
// (the plain game, the game's own menu that holds the world): the page's own transform.
int CoopSeamMonsterTransform(int badge, int form);
// The Monster Transform page's class change (CMenuMosSelect::KeyStep; DCO2-NEW-coop-s7-own-badge-class), told as the
// build-up is, each before its lines run (recipe 1390: the first two are the page's lines moved into MosClassUp and
// MosClassReward): the badge's class raised (CLASS_EFFECT: the badge's place in the box, the form's place in the page's list
// of what the badge may grow into), the reward made from the badge in the bag's first free place (CLASS_DONE: the badge's
// place, the page's reward table's entry for it), and the last class's item got (CLASS_REWARD, before the page's GetItem:
// the badge's place, the item and its count).
void CoopSeamBadgeClassUp(int badge, int form);
void CoopSeamBadgeReward(int badge, int entry);
void CoopSeamBadgeItem(int badge, int item_no, int count);
// The same (recipe 2530; DCO2-NEW-coop-s10-class-reward-kept): what the class change owes from the moment the class is up, should its menu end
// before the presses that give it (just before the class-up's seam, whose act carries it: the page's reward table's entry
// and the last class's item), and that the page found no free place for the reward and gives none (CLASS_DONE's other branch).
void CoopSeamClassOwes(int entry, int item_no);
void CoopSeamClassNoPlace();
// PortShowQuickChangeBanner (menuchr.cpp: the quick change's name banner, a picture of this copy's screen), handed the hero:
// non-zero inside the pass of a player this copy does not draw (its change runs on every copy: the banner is its own screen's,
// view trade.cpp RunChange), where the banner is not shown; zero anywhere else (the plain game, the drawn player's change).
int CoopSeamQuickChangeBanner(int chara);
// LoopDungeonMain, a menu frame's draw: non-zero when the menu was closed earlier in this frame.
int CoopSeamDngMenuGone();
// LoopDungeonMain: the game's close block (MenuMainExit and what follows it, moved unchanged into a function), run with the
// menu's player in.
void CoopSeamDngMenuClose(void (*own)());
// LoopDungeonMain, before the pause's check: the frame's own readers of the pad (the pause) read the pad of the player this
// copy draws; a pause of that player's own draws its picture and reads its keys here.
void CoopSeamFramePad();
// PauseLoop, after its check that a pause is on: non-zero when the pause is the own pause of the player this copy draws:
// MainLoop does not wait in it, the world's frames go on, and the pause's picture (frame) and keys are run each frame.
int CoopSeamPauseOwn(void (*own)(mgCTextureManager *), void (*keys)(int &));
// PauseFrame's first frame (stop non-zero: the clock's stop) and PauseEnd (stop 0: the clock back), outside every pass: runs
// own, the pause's lines on the world's play-time count, unless the pause is a player's own (the world goes on) or the stop
// was skipped.
void CoopSeamPauseClock(void (*own)(), int stop);
// GetPauseFlag, first: non-zero when the pause it would answer is a player's own (its pauser's copy alone) and a step pass reads
// it: a step pass reads the world's pause, and the world never pauses for one player (TownMenuRequest's quick change).
int CoopSeamPauseIsOwn();
// A value of the world's that a pass's block writes and its seam puts back as it was before the block ran (the mode a menu
// request sets): told from the block's first line each time it runs; co-op takes the value as it is then and the seam that
// runs the block puts it back after (steplint counts exactly this range as covered).
void CoopSeamHeldValue(void *address, int size, const char *name);
// The town (EditLoop). The control of the player (the game's EditControl with its lock check, moved unchanged into a
// function): once for each player in the place with its actor, its pad and its own camera in.
void CoopSeamTownControlPass(void (*pass)());
// The menu request (triangle, the sub-game's full bag, the quick change; the game's block moved unchanged into a function):
// once for each player in the place; the menu opens on the copy that draws the asker, and no other copy's open_menu moves.
void CoopSeamTownMenuRequest(void (*request)(int &, int &, int &, int &, int &, int &, int &, int &), int &open_menu, int &menu_mode,
                             int &change_mode, int &menu_requested, int &menu_button, int &quick_change, int &next_chara,
                             int &menu_enabled);
// EditLoop's first line: non-zero when the town's frame is left out: a frame of the own menu alone (the game's menu block,
// moved unchanged into a function, at the menu's own pace between two frames of the world's), or a held frame (linked: the
// world's hold, from every member's input), with this copy's own menu or pause alone.
class CCharacter2;
struct SubGameInfo;
int CoopSeamTownMenuOnly(void (*own)(int &, CCharacter2 *, SubGameInfo *));
// EditLoop, before CoopSeamTownMenuOnly: the end of the game's menu frame (its scene's fade step and draw, moved unchanged
// into a function), which each frame of an own menu runs after the menu's block on the player's own fade, as the game's
// menu frame does.
void CoopSeamTownMenuFrameEnd(void (*own)());
// TownMenuOpen's end of a running cross-fade (its lines moved unchanged into a function): an own menu's open runs it on the
// player's own fade, never the world's; anywhere else the game's lines as they are (DCO2-NEW-coop-s7-own-fade).
void CoopSeamTownMenuOpenFade(void (*open_fade)());
// EditLoop, after the frame's draws: the own menu's frame over the world's (the same block), the menu's end when the world
// left the walk, and the own pause's picture and keys. finish: the loop's own end flag (a menu's world move sets it).
void CoopSeamTownMenuOver(void (*own)(int &, CCharacter2 *, SubGameInfo *), int &finish);
// LoopDungeonMain, after its probe 0: non-zero at a held frame (linked: the world's hold, from every member's input) on a copy
// with no own menu open: the floor's frame is left out (its loop returns 0), and this copy's own pause, if up, runs alone, else the
// world is drawn as it stands, under a question.
int CoopSeamDngHeldFrame();
// EditLoop, after the pause's check: the frame's step pad is back in (CoopSeamFramePad put the view's real read in).
void CoopSeamFramePadEnd();
// A path as the game's own std::filesystem::path holds it (its c_str()).
#ifdef _WIN32
typedef wchar_t CoopPathChar;
#else
typedef char CoopPathChar;
#endif
// datapacks::Load and Clear (datapacks.cpp): each pack of the game's load order, told twice: with no mount as the game goes to open it (one
// that stays so is missing or cannot be read), then with its mount (its archive or folder). No location: the game's packs are cleared.
// The Hello compares what the mounts hold (lobby\hello_packs.ipp).
void CoopSeamDataPack(const CoopPathChar *location, const std::shared_ptr<const vfs::Mount> &mount);
// ... and the game plays without any: it could not read one of them, or their list (datapacks.json).
void CoopSeamDataPacksOff();
// No pack replaces this name (packed: one does): the disc's own entry under the name the port asks for (lobby), or null.
const std::vector<vfs::Ref> *CoopSeamDiscPicture(const std::shared_ptr<const vfs::Mount> &base, std::string_view name,
                                                 bool packed);
// BuildIndex (luau_runtime.cpp): the scripts the game runs, each by its name and its file, from the one folder it takes them from
// (not called when it has none). The Hello compares them (lobby\hello_fill.cpp).
void CoopSeamScripts(const std::unordered_map<std::string, std::filesystem::path> &modules);
// BuildIndex (luau_runtime.cpp), last: the folder it found the scripts in, and the game's own place for a set one (SetScriptsRoot), which it
// asks first. Without it the game asks the disc for the folder at every require of every script it starts: 15 of the 43 ms of the frame in
// which a floor's ways out were asked ahead, on a Steam Deck.
void CoopSeamScriptsRoot(const std::filesystem::path &found, std::optional<std::filesystem::path> *set);
// An asset archive's mount (archive_mount.cpp), as it opens: the file headers read by then, of all its files (none: each is read at
// its file's first use; s12-cold-start); and a file of it that could not be read, by name. Said in the game's log from our side
// (lobby\archive_log.cpp): the port's log macros in that file would grow its globals.
void CoopSeamArchiveOpened(const std::string &archive, std::uint64_t headers_read, std::uint64_t files);
void CoopSeamArchiveFailed(const std::string &file, const char *why);
// Each player's bag is saved with the save, in co-op's own file beside it (plan.md stage 6 task 9, K7; players\bags.cpp).
// One commit of a save and its bags: the bags are taken when the game builds the save's image, and written only once the
// game's own write of that image succeeded.
struct SaveDocument;
// BuildDocument (memcard.cpp), once the image is built (a floor's entry, a town autosave, SaveToMc): co-op takes every
// joined player's bag at the same moment, for that document.
void CoopSeamSaveImage(const SaveDocument *document);
// SaveToMc and SaveSlotWriteAutosave, before each write of a document they built to path: co-op is told which document
// goes where (a write the game makes of any other document, a converted legacy save, has no bags of this session).
void CoopSeamSaveWrite(const CoopPathChar *path, const SaveDocument *document);
// SaveSlotWrite (save_slots.cpp, the one writer of every save), before the game's write: co-op's files for that document
// are staged beside it. 1: they cannot be, nothing was touched: the game writes nothing and its save fails.
int CoopSeamSaveStage(const CoopPathChar *path, const SaveDocument *document, int replace);
// ... after the game's write: written 1 when the save is in place: co-op then moves its files in beside it, or puts
// the older save back; a write that failed or found the name taken (0) leaves every file as it was.
void CoopSeamSaveWritten(const CoopPathChar *path, const SaveDocument *document, int written);
// ... and then: 1: the older save was put back: the game's save fails.
int CoopSeamSaveUndone();
// LoadFromMc, once the save's image is in the game's record: co-op gives each player the bag saved under its profile.
void CoopSeamSaveLoaded(const CoopPathChar *path, unsigned long long counter);
// InitSaveData (mainloop.cpp), once the game's save data is set to a new world's (a new game, the title, an extra): co-op
// lets go of every profile's bag of the world before.
void CoopSeamSaveDataNew();
// The one way in's anchor (s8-join; state\anchor.hpp): SaveSlotWriteAutosave, before it reads the list of saves for the newest one's
// number: true while co-op makes an anchor (the document is built with the highest number, which the game
// writes in no save, so no file beside one can be taken for the anchor's), else false
// (the game's own autosave goes on).
bool CoopSeamAnchorTakes();
// The same line, the anchor's document built: co-op takes its text, and the game writes no file. True: it is taken.
bool CoopSeamAnchorDocument(const SaveDocument *document);
// PlayTimeReset (play_time.cpp), at each reset of the port's play-time credit (the sixths of a saved unit its ticks have not
// yet made; one static of the port's): co-op is told where the credit lives. The one way in's anchor carries it (s8-join).
void CoopSeamPlayTimeCredit(int *credit);
struct AutosaveSpawn;
// SaveSlotSetPendingSpawn (save_slots.cpp), at each call: co-op is told where the port keeps the spot a loaded town autosave puts
// its player at. The one way in's anchor carries it (s7-autosave-spot).
void CoopSeamKeptSpot(std::optional<AutosaveSpawn> *spot);
// AutosaveTown (mainloop.cpp), once the game's player and camera are put at that spot: co-op stands the others of the place beside
// it (players\bodies.cpp), as a place's start does.
void CoopSeamKeptSpotTaken();
// ... and before it writes: 1, not in this frame (a player's talk here is half done).
int CoopSeamAutosaveWaits();
// SaveSlotWriteAutosave (memcard.cpp), before a floor's record is written: 1, it is left out (a friend's talk was half done as it was taken).
int CoopSeamFloorEntryHalf(const SaveDocument *document);
struct SV_CONFIG_OPTION;
// A player's own HUD (plan.md stage 6 task 8; design-principles B2; view\hud.cpp). DngMainDraw's HUD part (the lock-on, the
// gauges, the damage numbers and notices, the status board, the minimap, the message strip and windows, the camera item's
// screen, the help window), moved unchanged into a function: run once, with the actor of the player this copy draws in.
void CoopSeamViewHudDraw(void (*draw)(mgCTextureManager *, SV_CONFIG_OPTION *), mgCTextureManager *tex_man, SV_CONFIG_OPTION *config);
// EditDrawCore's HUD part (the camera item's screen, the town's icons, the windows) shares its routine's locals and statics
// and cannot move: co-op is told its start (1) and its end (0), and holds the actor of the player this copy draws in between.
void CoopSeamViewTownHud(int start);
// MainKeyCore's map reveal (the game's three lines, moved unchanged into a function): once for each player in the place,
// where that player stands (the map is the floor's, one for every player).
void CoopSeamPlayerMapPass(void (*pass)());
struct USER_PICTURE_INFO;
class CInventUserData;
// The camera item's shot (design-principles C4: a photo is its taker's event; players\photo.cpp). The game finishes a shot
// inside its draw (DrawTakePhoto and the HUD block after it: the shutter's and the store's state, the picture, the shutter
// count); those writes, moved unchanged into functions, run in the taker's pass on every copy, and the draw of the copy
// that shows the taker only makes the shot's content. Each answers as the plain game with no player joined in the place.
// DrawTakePhoto: non-zero when the draw writes the photo's state itself (the plain game).
int CoopSeamPhotoInDraw();
// SetTookPhotoData, first (the draw's blocks call it once a picture is stored): non-zero when the shot is counted now (the
// plain game's draw; the taker's pass); zero in a copy's draw, which leaves it to the taker's pass.
int CoopSeamPhotoTook();
// The same, where the draw fills the picture: the record it fills (the game's own free place in the plain game; else the
// shot of the player this copy draws, or nullptr when the game found no free place).
USER_PICTURE_INFO *CoopSeamPhotoPicture(USER_PICTURE_INFO *picture);
// LoopTakePhoto, first: the passing player's shutter goes on to the store (shutter_done), and the store, once the taker's
// shot is in with its pad, fills the album's free place from it and ends (store_done, then the game's SetTookPhotoData).
void CoopSeamPhotoStep(void (*shutter_done)(), void (*store_done)(), CInventUserData *user);
// EditDrawCore, for its ExModeVillager line (game): the villager the photo's view found goes to the step with its player's input
// instead (a draw never poses one). CScene::StepVillager, first: every player's villager poses, by the game's own ExModeVillager.
// CVillagerMngr::Step, after the direction from the camera to a posing villager: from the camera of the player it poses for.
void CoopSeamVillagerPose(void (*game)(int), int slot);
void CoopSeamVillagerPoses(CScene *scene);
void CoopSeamVillagerCamera(float *direction, const float *pos, int slot);
// EditLoop, after the game kept the villagers near its one player still for this tick (CScene::StayNearVillager): those near every other player here too,
// by the same routine. stay: whom the tick's end lets go again (CancelStayVillager), by villager.
void CoopSeamVillagersStay(CScene *scene, int (&stay)[32]);
// The party rows and the players on the floor map (plan.md stage 6, mockup 5; view\party_rows.cpp). Each does nothing with no
// player joined in the place: the plain game.
// DngHudDraw after the status board, EditDrawCore before the town's message windows: co-op is told, and draws a row for
// every other player under the status of the player this copy draws. shown: the game shows its own HUD here now.
void CoopSeamViewPartyRows(int shown);
// DngHudDraw, around the game's own arrow on the floor map: at its start (1) co-op draws the arrow of every other player on
// the floor with the game's own arrow routine, each in its player's colour, and gives the game's arrow the colour of the
// player this copy draws; at its end (0) the colour is the game's again.
void CoopSeamViewMapArrows(int start);
// DngHudDraw, around the game's own lock-on (mockup lock-on; view\lock_on.cpp): at its start (1) co-op draws the corners of every other
// player here who is locked on, each in its colour, and gives the game's the colour of the player this copy draws; at its end (0)
// the colour is the game's again.
void CoopSeamViewLockOn(int start);
// CLockOnModel::Draw (dng_hud.cpp), locked on, as it has the places of its four corners (sixteenths; the first and the last one's):
// co-op moves another player's a step outward, draws them fainter and says what was drawn (view\ui_native.cpp).
class CPreSprite;
void CoopSeamLockOnCorners(CPreSprite *corners, int *top_left, int *bottom_right);
// The hero trade (plan.md stage 6, mockup 3; players\trade.hpp, view\trade.cpp).
// LoopDungeonMain's first line, handed the menu-open block and the menu-close block: a trade that the tick before made due
// runs here, between two ticks: the game's own hero change (its menu's open, keys and close) for each of the two players.
// (once: the menu's open block. The change is the game's menu, opened and closed inside this one call, once a tick in the
// changing player's pass on every copy: steplint's once class, its writes the game's once-a-tick writes.)
void CoopSeamDngHeroChange(void (*once)(), void (*close)());
// MenuItemCharaDataLoadPack (a hero change's weapon) and CMenuItemInfo::ExitEnd (an equipment change's reload), where the
// game names its one sword-trail arena (game: SwordEffectStack): the arena of the body the menu loads, its player's own (a
// further body's room holds one; the game's own body, and the plain game, take the game's). The arena's lifetime is the
// object's: one arena re-shared for a second body retires the first body's trail (and so its whole character).
mgCMemory *CoopSeamTrailStack(mgCMemory *game);
// What a hero puts on in a menu (players worn.ipp): with players in the place the step loads it into the world's body on every copy, from the
// record, and the menu its preview alone. MenuWorldBody: the item page's word that its load goes into the world too, just set (CheckLoadInfo, the
// page's start, its change of hero). MenuWorldBodyOver: the page's end (ExitEnd), before it enters the hero's sounds and its body of another
// weapon class. MenuBodyByStep: non-zero, so the page's end starts no script anew and the menu's close empties no hand of a rod. All of it
// the game's own lines in the plain game.
void CoopSeamMenuWorldBody(signed char *into_world);
void CoopSeamMenuWorldBodyOver(unsigned char *sound, short *body);
int  CoopSeamMenuBodyByStep();
// CManualMenu::KeyStep, a movie topic of the manual (menuop.cpp; game: the bodies' character storage MenuArg.chara_stack,
// cleared for the topic's help file): the storage the file is read into. In a player's own menu it is a block of the menu's
// own, the same size: the bodies are the world's, which runs beside the menu (DCO2-NEW-coop-s7-menu-workbuf). Else the game's.
void CoopSeamManualStorage(mgCMemory **storage);
// CManualMenu::KeyStep and MenuManualDraw (menuop.cpp): whether the manual frees the party's bodies for a movie topic and
// builds them again at its end (ManualPartyOut, ManualPartyBack, moved unchanged): 1 for the game's own menu, 0 in a player's
// own menu, whose topic leaves the world's bodies as they are (CoopSeamManualStorage gave it its own storage).
int CoopSeamManualParty();
// CManualMenu::KeyStep and MenuManualDraw (menuop.cpp): whether the manual's movie topic stops and puts back the world's music
// (ManualMusicStop, ManualMusicPlay, ManualMusicBack, ManualBattleMusic, moved unchanged): 1 for the game's own menu, 0 in a
// player's own menu, beside which the world's music goes on (DCO2-NEW-coop-s7-own-menu-music).
int CoopSeamManualMusic();
// What a copy hears of a player's own things (view own_sound.cpp; DCO2-NEW-coop-s7-sound-owner).
// CSound::SetVol (sound.cpp), first: a driver port's volume into the mixer (256 whole), kept as the game's; the music's and the
// environment's ports are played at it times this copy's scale (a player's own menu's fades: never the scene's volume).
void CoopSeamPortVolume(int port, int *volume);
// CSound's stream calls (sound.cpp), first: inside a part of a player's own, the stream is the player's own channel.
void CoopSeamStreamChannel(int *channel);
// CRoboVoiceSystem::StopVoice and Step (dng_object.cpp), around their work (on 1, then 0), told: the Ridepod's voice that runs is the
// passing player's, its stream the player's own channel (players ridepod_voice.hpp); a friend's is placed (view own_sound.cpp).
void CoopSeamRidepodVoice(int on);
// RouteSlot (ezbgm.cpp), first: non-zero keeps the line off this PC's pad speaker (a Ridepod another copy's player rides).
int CoopSeamPadSpeakerOff();
// sndSePlaySeID (snd_mngr.cpp), first: non-zero leaves the sound out on this copy (a system sound of a player's pass, on a copy
// that does not seat the player).
int CoopSeamSoundLeftOut(unsigned int snd_id, int se_no);
// PauseFrame's first frame and PauseEnd (nowload.cpp), around the pause's own sound (on 1, then 0), told: it is this copy's player's.
void CoopSeamPauseSays(int on);
// The copies that play into one output (view sound_share.cpp; debug\notes\split-sound.md): each does nothing in a copy alone on its own.
// sndSetMicPos (snd_mngr.cpp), told: where this copy listens from. sndGetVolPan, last, told: a sound's place, with the volume and side
// the game made of it. sndSePlayVPf, first: a placed sound's volume, as loud as from this copy's player's body beside another copy.
void CoopSeamSoundListener(const float *position);
void CoopSeamSoundPlaced(float vol, float pan, const float *pos, float near_dist, float far_dist);
void CoopSeamSoundPlacing(unsigned int snd_id, int se_no, float *vol, float pan);
// CLoopSeMngr::Step (snd_mngr.cpp), around its work (on 1, then 0), told. sndSePlaySeID (starts 1) and sndSetSeVol (0), after the
// sequences' part: a sound's volume on its way to the mixer; a loop's times this copy's gain.
class CLoopSeMngr;
void CoopSeamLoopSounds(CLoopSeMngr *loops, int on);
void CoopSeamLoopVolume(unsigned int snd_id, int se_no, int *vol, int voice, int starts);
// CSound::StreamSetVol (sound.cpp), after its channel: a stream another copy plays runs here at 0. MovieStartAudio (movie.cpp), before it
// plays: a story's movie sounds on one copy.
void CoopSeamStreamVolume(int channel, int *left, int *right);
void CoopSeamMovieSound();
// AudioOutputStart (Kazarov's audio.cpp), its stream just opened on this PC's default device and not yet sounding (*stream null: none was):
// co-op may put another in its place, on a device of its own choice with the same feed, then and later (view\sound_device.cpp).
struct SDL_AudioStream;
void CoopSeamSoundOpened(SDL_AudioStream **stream, void (*feed)(void *, SDL_AudioStream *, int, int));
// PortStepQuickChangeEffect (menuchr.cpp; the frame loop calls it once a frame): the hero change's white flash and stars (the
// routine's body, moved unchanged), run once for each member of the place in its pass, so a change plays on the changing
// player's body with that player's effect state (its lines of the swap set, handed in by CoopSeamActorStatic calls at the
// top of PortDrawQuickChangeBanner, outside every pass). No member (the plain game): once.
void CoopSeamQuickChangeEffect(void (*step)());
// PortQuickLoadoutPad's kept target (quick_loadout.cpp KeptTargetBack: the lock-on a reload kept, given back), which the frame
// loop calls once a frame after the frame's pad read: a routine of the world's step, run for each member in its pass once for
// each world step the frame loop meets (a frame of a member's own menu alone runs none) and counted as no step of its own.
// No member (the plain game): once a frame.
void CoopSeamFrameStepPass(void (*pass)());
// MenuCharaSoundEnter, after it gave chara the bank it read (told). open_port: the game emptied the one character sound port
// first (sndInitPort), so every other member's bank in it is gone: co-op loads each again, beside chara's.
void CoopSeamCharaPortOpened(CActionChara *chara, int open_port);
class mgCTexture;
// CopyActiveIconTexture (menu_icons.cpp), after it filled textures (the status board's two staging images, icon_dmy1 and 2)
// with the active items and weapons of the game's character chara_no (told): co-op notes which hero the images now show.
void CoopSeamActiveIconsCopied(mgCTexture **textures, int chara_no);
// EditLoop's first world line (never an own menu's menu-only frame), handed TownMenuRequest's quick-change lines (the menu's
// kind, its hero, its loop mode), the loop's menu-open block and its menu-close block: as CoopSeamDngHeroChange in the town.
// A trade or change the tick before made due runs here, between two ticks, with the world in its walk: the game's own hero
// change for each player of it.
void CoopSeamTownHeroChange(void (*once)(int &open_menu, int &menu_mode, int next_chara), void (*open)(int menu_mode),
                            void (*close)(int &finish, CCharacter2 *chara, SubGameInfo *current_subgame));
// DngPlayerMenuRequest's quick change (L3, R3), the game's answer made (unit: the hero or form ChangeSetUnit picked): handed the
// request's own change lines (open: the voice stopped, the menu's arguments and mode, the fade, the status bar off, the carried
// item put down, the warnings off). The plain game, or no member's pass: co-op runs them, as the game does. In a member's pass
// the change is the trade's (an ask changes nothing until a yes): co-op takes the answer and runs the lines only at the change.
// (once, here and in the seam below: as CoopSeamDngHeroChange's, the change's pieces run once a tick in the changing player's
// pass at the change (bodies.cpp ChangeHero): steplint's once class.)
void CoopSeamDngChangeOpen(void (*once)(int unit), int unit);
// LoopDungeonMain's first line, before CoopSeamDngHeroChange: the same change lines, which the change the step runs begins with.
void CoopSeamDngChangeLines(void (*once)(int unit));
// The Co-op page of PC SETTINGS (mockup 7, SD 119; view\settings_page.cpp). The port's options screen (port/src/options) has
// six pages fixed by its header (kPages, its tab step, the per-page rows of options::g_screen), which no recipe touches: the
// Co-op page is shown in the Game page's slot of the port's own state, swapped in for the routine's run and out after it
// (InPage), and co-op draws the seven tabs through the port's own parts. With the page closed or no Co-op page shown, the
// port's own (every seam: 0 or nothing).
namespace options {
struct Page;
struct State;
} // namespace options
// The function each options seam is handed is a draw's piece (its parameter named draw: steplint seeds it as a draw pass), but
// Run's (the menu's own step, run by the copy's one menu owner).
// options::Run and options::Draw, first line: co-op goes first and runs the routine itself inside the Co-op page's swap (1;
// Run's answer is CoopSeamOptionsRunAnswer); 0 inside it (the routine runs on).
int CoopSeamOptionsRun(bool (*run)());
int CoopSeamOptionsRunAnswer();
int CoopSeamOptionsDraw(void (*draw)());
// options::Pages (rows.cpp), after the port's pages are made: inside the swap, the pages as the page in the Game slot shows
// them (count of them: CoopSeamOptionsPageCount), else nullptr: the port's own.
const options::Page *CoopSeamOptionsPages(const options::Page *pages, int count);
int CoopSeamOptionsPageCount(int count);
// options' Change (screen.cpp), first line: a Co-op row is co-op's to change; a host's row on a joiner's page is refused with
// the game's refusal sound. 1: done (the port's change does not run).
int CoopSeamOptionsChange(int direction);
// options::SelectPage, first line: the Co-op page's place (after Gamepad, before Display) and a tab click co-op's hit test
// gave. 1: done.
int CoopSeamOptionsSelectPage(options::State *state, int page);
// options::HitTest, before the tabs: the tab under (x, y) among the seven co-op draws, as the index SelectPage takes, plus 1;
// 0: none (the port's own test runs).
int CoopSeamOptionsTabAt(float x, float y);
// options::Draw, before its tabs: co-op draws the seven tabs through the port's own Plate and Text (hover: the tab under the
// pointer, as CoopSeamOptionsTabAt gave it, or -1), and CoopSeamOptionsTab(p) is 1 for each of the port's own (left out).
void CoopSeamOptionsTabs(void (*draw)(int, int, int, int, bool), void (*text)(std::string, int, int, int, bool, int), int hover);
int CoopSeamOptionsTab(int page);
// options::Draw, its page count's line (moved unchanged into DrawPageNumber): run counting the Co-op page.
void CoopSeamOptionsPageNumber(void (*draw)());
// options::Draw, after the rows (first: the first row shown): a host's row on a joiner's page is drawn dimmed through the
// port's own DrawScaledFill.
void CoopSeamOptionsRowsDrawn(void (*draw)(int, int, int, int, int, int, int, int), int first);
// CMenuOption::KeyStep (menuop.cpp), its decide: a session's option (Message Speed, Time Speed: pads.cpp) on a joiner's page
// is refused with the game's refusal sound (1: the decide does nothing).
int CoopSeamOptionRefused(int row);
// This copy's own options outside a save (view own_options.cpp; DCO2-NEW-coop-s7-own-options-kept). TitleInit's TITLE_INFO, as the
// title makes it, its options the game's defaults (told): the ones this copy's player keeps go in. CMenuOption::KeyStep, as the
// page closes, before its options go into the save's (told): as they were when it opened, and as they go. Spheda's map size
// key, after its line (told; the floor's own is CoopSeamPlayerOwnPass's).
struct SV_CONFIG_OPTION;
void CoopSeamTitleOptions(SV_CONFIG_OPTION *options);
void CoopSeamOptionsPageClosed(const SV_CONFIG_OPTION *before, const SV_CONFIG_OPTION *after);
void CoopSeamMapSizeKey(int size);
// The port's quick loadout (quick_loadout.cpp; plan.md a11: each player's own, its equip a command of the player's input).
// DngMainKey's request block (the port's Equip of the panel's slot; a return 0 inside), moved unchanged into a function
// ending return 1, handed with the panel's request and slots (slot_bytes in all, entry_bytes each, slots_per_chara a
// character): each member's request this tick (PlayerTickRow.loadout, made by its seat's panel) is equipped by the block in
// the member's pass, its slot and entry in the panel's for that run; its quick change is the trade's (as L3, R3) and the
// member's key pass waits for it. The answer: the block's with no member (the plain game), else 1.
int CoopSeamPlayerLoadoutKey(int (*key)(), int *request, void *slots, int slot_bytes, int entry_bytes, int slots_per_chara);
// PortQuickLoadoutPad, after the kept target's pass, handed the panel's block (its toggle, slot presses and swallow): the
// panel is the player's this copy draws, run as that player's own (its actor and its seat's real pad in); the slot it asked,
// with its entry, goes to the player's input (its next pad read's; over a link this frame's, CoopSeamFramePads running after
// it), and the face buttons it took come off the player's read before any input is made of it. (own: a copy's own routine, steplint's own class.) The plain game: the block as it is.
void CoopSeamQuickLoadoutPanel(void (*own)(), int *request, void *slots, int slot_bytes, int entry_bytes, int slots_per_chara);
// LoopDungeonMain's menu open (DngMenuOpen: the menu's stack, then MenuMainInit), handed in a function: the menu asked by the
// player this copy draws opens as that player's own (its actor and seat's pad in), as its close does. (own.)
void CoopSeamDngMenuInit(void (*own)());
// LoopDungeonMain's step of the scene's fade after its mode's frame (its line moved unchanged into DngFadeStep): a loop frame
// of an own menu steps the player's own fade, and the world's frame beside it steps the world's. once: the world's own fade
// step, once a world frame and in no player's pass, as the loop runs it (DCO2-NEW-coop-s7-own-fade).
void CoopSeamDngFadeStep(void (*once)());
// LoopDungeonMain's render setup (the floor's light, the camera item's zoom, the stress fixture's projection): its start (1)
// and end (0); between them the values of the player this copy draws are in (the camera item's zoom is its own view).
void CoopSeamViewDngProjection(int start);
// The event's taker (design-principles A5; players\taker.cpp): an event or a sub game runs in the pass of the player whose own
// pass asked it, so "the player" its routines read (scene slot 0, MainChara__2, player_chara, the pads, the active character,
// the scripts' get_player_character_slot) is that player's. With no player joined in the place, each leaves the game's line.
class CMiniMapSymbol;
class CSphida;
struct DNG_BATTLE_AREA;
struct SYSTEM_SCRIPT_INFO;
class CCharacter2;
// MainKeyCore's event check (IsEventRun, moved unchanged into a function): once for each member in its pass, until one asks.
void CoopSeamPlayerEventCheck(void (*check)());
// DngHudDraw's two draws of the "!" over a head: the one the event check asks for (place: the game's lines that put it over the player), and the
// scene's slots' (a bite). Once for each player here.
void CoopSeamFloorMarks(void (*place)(), void (*draw)());
void CoopSeamFloorSlotMarks(void (*draw)());
// A fall while another member stands (players\downs.cpp; death-rule.md rules 1, 2, 5): RunScript's death, after the game's lines started
// the death program: the floor's event 1200 (ActionDeadEvent, recipe 1890) only when no other member stands, else the player lies down.
void CoopSeamPlayerFalls(void (*event)(CScene *), CScene *scene);
// DngPlayerScriptPass (script 1) and DngPlayerEventCheck (0), first (recipe 1891): non-zero while the passing player lies down; life
// again gets it up; with nobody standing any more, its script pass runs the fall again (the defeat).
int CoopSeamPlayerLies(CActionChara *body, int script);
// LoadDungeonMain, after the floor's own effects are loaded: the Ridepod's smoke with them (players\downs.cpp).
class CEffectScriptMan;
struct _EFF_SCRIPT;
void CoopSeamFloorEffects(CEffectScriptMan *effects);
// DngStep, before it pauses the monsters' effects and steps the floor's: each player's own effects step in its pass and stand still for the
// floor's step (players\hero_effects.cpp). Stepped: that step is over.
void CoopSeamFloorEffectsStep();
void CoopSeamFloorEffectsStepped();
// CEffectScriptMan::UnlinkEffectScript, before it deletes the effect's hit by the effect's owner: the hit of a player's effect is under it again.
void CoopSeamEffectEnds(_EFF_SCRIPT *effect);
// CEffectScriptMan's clear of a character's effects (1: this one is another player's, and the walk is past it) and its delete by number (1: another
// player's has it now): in a player's pass only that player's end.
int CoopSeamEffectsPast(_EFF_SCRIPT *&effect);
int CoopSeamEffectAnothers(const _EFF_SCRIPT *effect);
// LoopDungeonMain, before its exit flag: the defeat of everyone down goes to the dungeon's town (DngMenuMove), half of each purse.
void CoopSeamDefeatExit(void (*once)(), int exit_flag);
// MainKeyCore, before the game's own Spheda step: the same step for each member in its pass; non-zero: a shot began that is the floor's.
int CoopSeamPlayerSphidaStep(CSphida *sphida);
// A Spheda shot is its player's alone (s10-spheda; players shot.cpp, view shot.cpp); with none, or in the plain game, each does nothing.
// CSphida::Step, first: non-zero outside every player's pass: each member's step has run in its own.
int CoopSeamSphidaAside();
// DngFieldFrame, first: the shot's tick (the game's RunMainEvent), once a tick in its player's pass; the floor's field frame follows.
void CoopSeamDngShot(int (*once)());
// DngStep's status bar, its lines moved unchanged into a function: once for the world's bar, and once for the bar of who shoots.
void CoopSeamDngStatusBar(void (*once)(DNG_BATTLE_AREA *), DNG_BATTLE_AREA *area);
// DngMainDraw's start (1) and end (0): the shot's screen on the copy that shows its player, none of it on another. No pass: no player's
// values go in (a parameter named start would tell steplint they do, and hide the whole draw's reads from it).
void CoopSeamShotDraw(int begins);
// Around each piece the game draws at the foot of the screen (view ui_native.cpp LowBegin, low_edge.hpp): begins 1, its end 0; 2 begins one that is not at
// the foot (a message window of another mode), which stays as it is; 3 one that belongs to
// the side it is on, 4 to the left one whole and 5 to the right one (text, drawn letter by letter). In a pane taller than 4:3 the piece stands at the pane's bottom edge; in a wider one, or a wide screen, one of a side stands there; else nothing.
void CoopSeamLowEdge(int begins);
// DngHudDraw's event window: the one of the event this copy shows.
void CoopSeamShotWindow(void (*draw)());
// Spheda with a ball for each player (players shot.cpp). _DELETE_CHARA, first: 1 keeps the course's characters as one player's shot ends.
// CSphida::DrawMiniMapSymbol, first: 1 when each ball's marks were drawn. _GET_ACTIVE_CHR_NO and _GET_EQUIP_ITEMNO, last: a shot's hero and club.
// _POST_TREASURE_BOX, before the chest stands: a ball's prize, its place. _GET_FLOOR_INFO, the hole's count, last: as a shot asks for the medal.
int  CoopSeamScriptCharaKept(int slot);
int  CoopSeamSphidaSymbols(CSphida *sphida, CMiniMapSymbol *symbol);
void CoopSeamSphedaPrize(float *position);
void CoopSeamSphedaCount(int *times, int flag);
void CoopSeamSphedaHero(int *chr_no);
void CoopSeamSphedaClub(int *item_no);
// DngStep and DngMainDraw, the scene's event characters, their loops moved unchanged into functions: once for the place's, and once for
// each player's own event (players\event_slot.hpp) with its characters in the scene's places.
void CoopSeamEventCharaStep(void (*step)(float, float *, int), float power, float *wind, int first);
void CoopSeamEventCharaShadow(void (*draw)(float (&)[4], float (&)[4], float (&)[4]), float (&dir)[4], float (&pos)[4], float (&normal)[4]);
void CoopSeamEventCharaDraw(void (*draw)(mgCTextureManager *), mgCTextureManager *tex_man);
void CoopSeamEventCharaEffectDraw(void (*draw)());
void CoopSeamTownEventEffects();
// DngMainDraw's Spheda draw, with its player's values in on the copy that shows that player.
void CoopSeamSphidaDraw(void (*draw)(CSphida *), CSphida *sphida);
// The mouse's camera (camera_mouse.cpp) and the quick panel (quick_loadout.cpp), first: non-zero for a player whose shot runs.
int CoopSeamShotKeys();
// MainKeyCore's event start (EventScriptSetup, moved into a function): once, in the taker's pass (once: steplint's once class).
void CoopSeamDngEventSetup(void (*once)(SYSTEM_SCRIPT_INFO *), SYSTEM_SCRIPT_INFO *script);
// RunEvent, first: non-zero when co-op ran it (once, in the taker's pass) and put its answer in *event_no.
int CoopSeamEventStart(int (*once)(int, CScene *), int *event_no, CScene *scene);
// EventLoop, first: non-zero when co-op ran it (once a tick, in the taker's pass) and put its request in *request.
int CoopSeamEventLoop(int (*once)(), int *request);
// sgLoopSubGame, first: non-zero when co-op ran it (once a tick, in the taker's pass) and put its answer in *finished.
int CoopSeamSubGameLoop(int (*once)(), int *finished);
// The sub game's other routines (subgame.cpp), first: non-zero when co-op ran it (in the fisher's pass; players fish_body.cpp: a
// hero with no fishing clips fishes in its own body) and put its answer in *answer. type: the sub game sgInitSubGame starts, -1
// sgLoopSubGame2 (whose answer is always 0: none is put), 0 the rest.
int CoopSeamSubGameBody(int (*once)(int, SubGameInfo *), int type, SubGameInfo *info, int *answer);
// CCharacter2::Step, as its motion has posed it, before its hair and cloth step: that body's pose (players fish_body.cpp).
void CoopSeamCharaPosed(CCharacter2 *character);
// Each player's own fishing (s9-fishing-own; players taker.cpp, fisher_slot.cpp; view camera.cpp and hud.cpp). SubGameRunning, GetSubGameNo and
// sgGetItemOver, first: non-zero where the globals hold a player who is not the sub game's taker (none runs for it: the
// game's answer is 0). sgDrawSubGameSystem, first: non-zero on a copy that draws another player than the sub game's taker
// (its gauge and banners are the fisher's screen). EditLoop's player branch while a sub game runs: its tick (the game's
// line, moved unchanged into a function) in its taker's pass with that player's camera in, then the town's own branch (the
// game's block, moved unchanged into a function) for everyone else.
class CCharacter2;
int  CoopSeamSubGameAside();
// The next: non-zero when co-op asked it of a fisher outside whose pass the game asks; the answer is then CoopSeamSubGameSays.
int  CoopSeamSubGameOf(int (*once)());
int  CoopSeamSubGameSays();
// sgDrawSubGameChara and sgDrawSubGameSystem, first: non-zero when co-op drew them, once for each fisher with its words in.
int  CoopSeamSubGameDraw(int (*draw)());
int  CoopSeamSubGameSystemApart();
void CoopSeamTownSubGame(void (*sub)(), void (*town)(int &, int &, int &, int &, CCharacter2 *&), int &event_result, int &reset_event, int &open_menu,
                         int &menu_mode, CCharacter2 *&chara);
// MainKeyCore's sub game (its loop and its menu's triangle, moved unchanged into a function: 0 where the block left MainKeyCore, 1 where none runs):
// once, in its taker's pass, and the floor's step goes on for the others (view\menu.cpp).
int CoopSeamFloorSubGame(int (*sub)());
// EditLoop's walk, before it asks whether a sub game runs: the world's step begins, its asks run (players passes.cpp).
void CoopSeamTownStep();
// The fishing's three sound banks, read ahead on a thread (players bank_files.cpp). sgInitFishing: the fishing starts in this scene.
// SoundLoadBundleData (snd_mngr.cpp): its own reader of a document, handed over, and asked first whether the thread has that one
// read already. SoundLoadBankJson and SoundLoadSequenceJson (sound.cpp): the same of a parsed bank, and of a parsed
// sequence, which the seam hands to the game's own entering of it (its lines, moved unchanged into a function): 1.
// Each is given once; not ready: the game's own lines, as without us.
namespace audio {
class Bank;
class Mixer;
class SqFile;
}
void                         CoopSeamFishingBanks(CScene *scene);
// ... and, there too, where fishing.cpp's own words lie, for a copy that gives or takes a state with a fishing in it (players
// fishing_as_giver.ipp): the loop's mode, the hero's, whether the cast's moves are read and not loaded, whether the bite's fish is read, the
// bait by its place in its list, that list, the bite's fish, and the memory its files are read into.
struct FISH_DATA;
void                         CoopSeamFishingRead(const int *loop, const int *mode, const int *moves, int *fish_read, const int *bait, const int *baits, FISH_DATA *fish,
                                                 std::span<unsigned char> (*into)());
void                         CoopSeamSoundReader(std::string (*read)(const std::string &uri, std::string_view kind));
bool                         CoopSeamSoundTextReady(const std::string &uri, std::string_view kind);
std::string                  CoopSeamSoundText(const std::string &uri, std::string_view kind);
bool                         CoopSeamSoundBankReady(std::string_view document);
std::shared_ptr<audio::Bank> CoopSeamSoundBank(std::string_view document);
bool                         CoopSeamSoundSequence(std::string_view document, int port, const char *name, audio::Mixer &mixer,
                                                   void (*enter)(int, const std::shared_ptr<audio::SqFile> &, const char *, audio::Mixer &));
// The reader is a lambda of the load's that takes nothing of it in (no bytes: refused here else), so a plain function can run it, on
// the thread too. Plain pointers, here and above: a std::function in a game's file makes tables there (sizelint).
template <class Read, class Json> void CoopSeamSoundReader(const Read &, const Json &) {
    static_assert(__is_empty(Read) && __is_trivially_copyable(Read));
    CoopSeamSoundReader([](const std::string &uri, std::string_view kind) -> std::string { return __builtin_bit_cast(Read, char{})(Json(uri), kind); });
}
// sgLoopFishing and its loader (fishing.cpp), as each part of the fishing's start ends: its name, for a measurement's lines
// (testhooks fish_load.cpp; nothing otherwise).
void CoopSeamFishingPart(const char *name);
// ... and each part of a sound bundle's load (scenesnd.cpp, snd_mngr.cpp, sound.cpp), by its number in fish_load.cpp's list: a text
// here would renumber the compiler's own constants in those files, which sizelint reads as new ones.
void CoopSeamSoundPart(int part);
// The Georama editor, each builder's own (s9-georama-own; players georama_own.hpp). EditLoop's editor step, its turn into the mode
// and out of it, its wait before the parts menu, and its draw (each the game's lines moved unchanged into a function): for each
// builder (the turn: each member) with its own editor in. Keep: the analysis the mode's end compares with, kept as it starts. Lock:
// the control's lock for the event after a build (lock 1), and its end (0).
void CoopSeamTownEdit(void (*edit)());
// CEditMap::GroundBalance (editmap2.cpp), before its four pieces of ground go to their new heights (balance_pos): who stands on one goes with it.
class CEditMap;
void CoopSeamGroundMoves(CEditMap *map);
void CoopSeamTownEditSwitch(void (*turn)(int &, int &, CCharacter2 *&, CCameraControl *&, CCameraControl *&, float &, int &, int &, int &, int &), int &open_menu, int &change_mode, CCharacter2 *&chara, CCameraControl *&camera, CCameraControl *&walk_camera, float &camera_angle,
                            int &debug_move, int &edit_enabled, int &main_map_no, int &change_event);
void CoopSeamTownEditPreMenu(void (*pre)(int &, int &), int &open_menu, int &menu_mode);
void CoopSeamTownEditDraw(void (*draw)());
void CoopSeamTownEditHands(CScene *scene);
// EditDrawCore, after the walk's draw of the shadows and bodies (the game's lines, moved unchanged): on a builder's screen the same draw, of everybody
// here who does not build, and of the townsfolk (geo-see-each-other). Nothing with nobody else here. (The name draw is what steplint knows a draw by.)
void CoopSeamTownBodiesSeen(void (*draw)(mgCTextureManager *, mgCTexture *&, CCharacter2 *&), mgCTextureManager *tex_manager, mgCTexture *&screen, CCharacter2 *&chara);
// ... and before its draw of the editor's cursor: the pointers of the others who build here with empty hands, each in its player's colour, and the light
// the game's own draw of this player's pointer takes: its colour too, or the game's blue for a player alone (geo-pointer).
void CoopSeamTownEditPointers(CScene *scene);
// A placing animation is set going in that place of the game's list; and whether the one there is another builder's than the one whose editor
// is in (non-zero: it neither hides this builder's part in hand nor ends with this builder's undo, menu, start or end).
void CoopSeamPlaceAnimeSet(int place);
int  CoopSeamPlaceAnimeBeside(int place);
// The sparkles of a put and of paint, about to be ended: non-zero, they stay (the editor that ends them is not the one this copy draws).
int  CoopSeamPlaceEffectsKept();
// The town's start: where the game keeps one of its cursor models that the editor steps, moves and colours (which: 0 to 3), or its pointer (4).
void CoopSeamEditCursor(int which, void *at, int size);
void CoopSeamTownEditKeep(void (*once)());
void CoopSeamTownEditLock(void (*once)(), int lock);
// TownMenuClose's parts menu branch (moved unchanged into a function): the menu's answer goes to the builder whose menu it was.
void CoopSeamTownEditMenuClose(void (*once)());
// EditLoop, each frame: that branch's function, for the step, which runs it with a builder's own parts menu's answer (s9-georama-parts-menu).
void CoopSeamTownEditAnswer(void (*once)());
// EditLoop, each frame: the mode's end once the walk is back (its lines moved unchanged into a function), for the leave step, which runs it for a
// builder who left with the mode open.
void CoopSeamTownEditEnds(void (*end)(int &));
// EditLoop, each frame: which of the town's requests were met as the build under way began (beforeAnalyze), which the mode's end compares: for an editor opened
// again after its player met friends (town-build-meets), whose own building is told at that end still.
void CoopSeamTownEditMet(int *before);
// The parts menu's writes of the world (editmenu.cpp), each told before it is made: parts made (count below 0: scrapped), a material paid
// (back 1: given back), and around what its open tells the player of (done 0, then 1).
void CoopSeamPartsMade(int part, int count);
void CoopSeamPartsPaid(int item_no, int count, int back);
void CoopSeamPartsTold(int town, int done);
// ... the town's own model it is about to show, and its list of the parts held: none left for this builder (non-zero), else how many.
void CoopSeamPartsShown(CMapParts *part);
int  CoopSeamPartsNoneLeft(int part, int owned);
void CoopSeamPartsLeft(int part, int &count);
// EditLoop's talk check (moved unchanged into a function): once for each member in its pass, until one asks.
void CoopSeamTownTalkPass(void (*talk)(CCharacter2 *&), CCharacter2 *&chara);
// EditLoop's walk, after the town's branch: each player's own talk has its tick (players\event_slot.hpp). once: EditLoop's event branch (once a tick for each
// talk, in its slot's values: CoopSeamEventLoop's way), start: EditStep's start of an event, each moved unchanged into a function.
void CoopSeamTownTalks(void (*once)(int &, int &, int &, int &, int &, int &), void (*start)(int), int &finish, int &change_mode, int &open_menu,
                       int &menu_mode);
// EventLoop (event.cpp), before what the script asks is done: non-zero, the event waits as it stands (its one place is in use).
int CoopSeamEventAsks(int request);
// _SET_MENU_ETC (event_func.cpp), before a script's question for its next name entry is noted: non-zero, it is kept with that player's own event.
int CoopSeamEventKeyword(const char *keyword, const char *topic, int code);
// The town's own event (CEditEvent: a door, a chest, a book) for the player whose press began it (s9-part-house): its start, its
// control lock and its step (each the game's line moved unchanged into a function).
void CoopSeamTownEventBegin();
// One was asked, and has started (CoopSeamTownEventBegin on this step) or not: another runs (CEditEvent::StartEvent answers 0).
void CoopSeamTownEventAsked();
void CoopSeamTownEventLock(void (*once)());
// ... and the menu an event opens (a Georama house's, a shop a script opens): its open and its frames, as TownMenuOpen's and
// TownMenuFrame's calls, in the pass of the player whose event it is (its MenuArg, its pad).
// The save screen an event's menu opens, a save point's or the floor list's (view\menu.cpp; DCO2-NEW-coop-s10-own-save). CSaveMenuClass::KeyStep
// (menu_save.cpp), first: 1, this copy leaves its step out (another player's screen, or its player has left it and the word is on its way);
// after it, Shut: 1, its player has left it, and the game's own Close runs here, on every copy at one tick. Close itself, first: 1, it is
// said, not done. MenuSaveDraw, first: 1, this copy draws none of it. No link: 0, the game's own. Whose it is: players\taker.hpp EventMenuPlayer.
class CSaveMenuClass;
int CoopSeamSaveScreenKey(CSaveMenuClass &menu);
int CoopSeamSaveScreenShut(CSaveMenuClass &menu);
int CoopSeamSaveScreenClose();
// Its step, once the buttons are read: what is pushed. A yes waits here while a friend's talk is half done, and is given as it is over.
void CoopSeamSaveYes(CSaveMenuClass &menu, int *pushed);
int CoopSeamSaveScreenDraw();
void CoopSeamTownEventMenuOpen(void (*once)(int), int menu_mode);
void CoopSeamTownEventMenu(void (*once)(int &, CCharacter2 *, SubGameInfo *), int &finish, CCharacter2 *chara, SubGameInfo *current_subgame);
// ... the same on a floor (LoopDungeonMain's DNG_STATUS_EVENT_MENU: an exit door's key, a locked chest's): its keys (any other menu's
// as they are), its draw and its end; its open is CoopSeamDngMenuInit's.
void CoopSeamDngEventMenuKey(void (*once)(int &), int &key);
void CoopSeamDngEventMenu(void (*once)(int), int key);
// ... its result before the game acts on it (a door is its opener's alone: s9-part-house), and the scene's fade's draw.
void CoopSeamTownDoorTaken(int &event_result);
// A way out of the place is its taker's alone (players\leave.hpp; s9-floors-apart). _CHECK_BUTTON's answer before the script has it
// (the press that answers an exit's question is held a step, then each copy reads its own answer); a menu's close on a way out
// (DngMenuClose, TownMenuClose): non-zero when its lines are not run there; and the end of each loop, where the goer's copy runs them.
void CoopSeamEventButton(int button, int *pressed);
int  CoopSeamEventMotionOver(); // non-zero: a body's motion an event asks for is over, whatever its frame (an event that is being ended unseen)
void CoopSeamEventRoll(int range, int *roll); // a whole number a script rolls: the one a floor's rain hangs on is the same for all who come onto one build of it
void CoopSeamEventFlag(int flag, int *value); // a save flag a script asks: a floor's opening scene is held where no hero of the story's is
int  CoopSeamMenuMove();
// EventLoop (event.cpp), first of all: the event's tick, and its answer before the place's loop acts on it: a jump to another place is
// its player's alone (s9-jump-apart), and the last ending's end, for a player taken to it, its save menu (s10-ending). Non-zero: *request is the answer (the tick ran, once: EventLoop came through here again inside it).
int  CoopSeamEventJump(int (*once)(), int *request);
void CoopSeamDngLeave(void (*once)());
void CoopSeamTownLeave(void (*once)(int &), int &finish);
void CoopSeamTownFadeDraw(void (*once)());
// Where the player stands by whom a frame's draw hides what is far (the town's and the floor's map pieces, the floor's circles and its Geostone):
// at is the game's own player's, put to the place of the player this copy draws, or, while a scene everyone sees is shown, of whose it is (s14-draw-own-walker).
void CoopSeamDrawWalker(float *at);
// The town's draw of what is over and on "the player": the body fades close to the camera; the mark at a thing to press. Once for each player here.
void CoopSeamTownBodyFade(void (*draw)(CCharacter2 *&), CCharacter2 *&chara);
void CoopSeamTownMarks(void (*draw)(CCharacter2 *&, int &), CCharacter2 *&chara, int &event_no);
void CoopSeamTownEventStep(void (*once)(int &), int &event_result);
// IsEventRun's support-character count, a per-actor field (the static made reachable: `int& npc_heal_cnt = CoopSeamNpcHealCnt();`).
int &CoopSeamNpcHealCnt();
// The hero loan (players\loan.hpp; setup-decisions 122): a person a player plays and the story has not joined is lent.
// CheckQuickChange, GetEnableCharaChangeFlag, IsCheckParty (userdata.cpp) and the menus' party reads (menuchr.cpp, menusys.cpp, menudraw.cpp,
// menucls1.cpp), after the game read its party: co-op adds the lent persons' bits to *party.
void CoopSeamHeroLoanParty(int *party);
// GetEnableCharaChangeFlag, after it read its change bits: co-op adds the lent persons' bits the game's mask lets through.
void CoopSeamHeroLoanChange(int *change, int change_mask);
// CMenuChrCngMenu's party ability checks (menuchr.cpp: the healing check for "Monica hurt", the power item): 1 before the
// condition reads party_member, 0 after; the lent persons' bits are in the game's party between, the story's put back after.
// Not a pass (steplint's brackets are `int start`): it runs inside whatever runs the menu.
void CoopSeamHeroLoanLend(int lend);
// _DNG_SETUP_MAIN_UNIT (event_func.cpp), a floor sealed for one hero puts the other on it: in a session *chara_no becomes the one who is
// there already, so the script switches nobody; who plays whom is the Roster's (players seal.hpp).
void CoopSeamSealSwitch(int *chara_no, int active);
// _GET_ACTIVE_CHR_NO and _SET_ACTIVE_CHR_NO (event_func.cpp), in the ship battle's event 510 alone (players ship_battle.hpp). DeckHero: the script is
// told the hero whose deck the fight leaves, not the one the event's player is. DeckHeroKept: nobody's hero changes (false: the game's own line runs).
void CoopSeamDeckHero(int *chara_no);
bool CoopSeamDeckHeroKept();
// _RUN_EVENT_SCRIPT, _CREATE_MONSTER and _SET_ATTRIB (runscript_opcodes.cpp), for the ship battle's monsters alone (players ship_battle.hpp). True: the
// ask for the deck change, the flames made twice, the end of the lock-on are not done. Else the game's own lines run.
bool CoopSeamMonsterAsksEvent(const CActiveMonster *monster, int event);
bool CoopSeamMonsterMakes(const CActiveMonster *monster, int made);
bool CoopSeamMonsterAttrib(const CActiveMonster *monster, int mask, int on);
// The same command's load of the hero, in a session: where the body of the player it runs for lies (players scene_hero.ipp). The buffer, the part
// workspaces and the texture block the game names, or that body's own; each of the game's eight blocks from 0x10 is that body's one, for the others are
// the further bodies'. SceneHeroLoaded: it is loaded; the other members' sound banks, gone with the port it emptied, come back beside it.
mgCMemory *CoopSeamSceneHeroBuffer(mgCMemory *game);
mgCMemory *CoopSeamSceneHeroStacks(mgCMemory *game);
int        CoopSeamSceneHeroBlock(int game);
void       CoopSeamSceneHeroLoaded(CActionChara *chara);
// GetEnableCharaChangeFlag, after it read the floor's status: the seal's bits off where a player here is the floor's hero.
void CoopSeamSealChange(unsigned short *flags);
// CMenuTreeMap::StepMapCore (dngmenu.cpp), the floor list's action this frame, before it is acted on: a floor picked whose one hero another
// player plays elsewhere is held while that player is asked (players seal.hpp Held; view ready_box.cpp); *action becomes none while it waits, jump once it goes,
// cancel once it does not. jump, cancel, none: the list's own action numbers. stage, floor: the list's dungeon and the floor the pointer is on.
void CoopSeamSealPick(int *action, int stage, int floor, int jump, int cancel, int none);
// CMenuTreeMap::Draw (dngmenu.cpp), after the list and its information drew: a held pick's window over it, on its goer's screen (view).
void CoopSeamSealPickDrawn();
// _CHECK_ENABLE_CHARA_CHANGE (event_func.cpp), the story's own change check: 1 before it, 0 after; nothing is lent between.
void CoopSeamStoryPartyRead(int start);
// _LEAVE_MONICA_ITEM_CHECK (event_func.cpp), the story taking Monica out, before the game empties her active places into the bag in the game:
// true when her player's own bag took them (the game's own routine, run on that bag). False: nobody holds her, the game's own.
bool CoopSeamMonicaLeaves();
// BuildDocument (memcard.cpp): 1 before the save's image is built, 0 after: the loans are out of the game's record between.
void CoopSeamSaveImageLoans(int start);

// The world's key items (players\key_items.hpp; setup-decisions 142): the same on every player's board, so a board may hold more than its
// places, or than the game's most of one with another hero's.
// CheckItemOver, GetNumStackOverBoard and CheckItemLimmitOver (userdata.cpp), at each place that holds an item they would count:
// 1, it is one everyone shares, and they count it not (the menu neither opens by itself for it nor is held open).
int CoopSeamSharedKeyItem(int item_no);
// PlayerPartyCure and CheckItemDngKey (userdata.cpp), at their end: the routine itself, to run again for each player with a life of its own.
void CoopSeamHeroesCured(void (*cure)());
// CUserDataManager's GetNumSameItem, DeleteItem and SearchAllHaveItem (userdata.cpp), at each hero whose places they go through: 1, another player
// than the one whose bag is in the game holds that hero, so what it wears is neither counted, spent nor found (players\\bags.cpp; s10-inventions).
// CheckItemLimmitOver (the same) and the Items page's full marks (menusys.cpp) the same: nor is it part of the most a player may own (s9-small-losses).
int CoopSeamAnothersHero(int person);
// CActionChara::UsedItemAction (actionchara.cpp), before the hero's active item is used or thrown: 1, it stays where it is, as an empty place is, while
// the answer to its player's trade ask of somebody elsewhere is on its way (players\\bags.cpp; trade.hpp GearStays).
int CoopSeamActiveItemStays();
// CActionChara::ThrowItemObject (actionchara.cpp), before the item in the hand flies and is counted off: 1, the same holds, and it went back by the
// game's own RemoveThrowItem (players\\bodies.cpp).
int CoopSeamThrowItemStays(CActionChara *chara);
// _ADD_ITEM (event_func.cpp: a script gives an item, as a chest's or a story's), before the game's GetItem: the player whose bag takes it
// found it, and one the others hear of is said to those apart (players\finds.hpp; s9-notices-apart).
void CoopSeamScriptGift(int item_no, int count);
// CEohMother::SetMotion and _LOAD_MOTION_sub (event_func.cpp), first: a script gives a body a motion, or loads a pack of them into it. A
// floor's entrance is played by everyone who comes in, each a moment after the one before (players\entrance.cpp; s10-arrive-together).
void CoopSeamEventMotion(int slot, const char *name, int type, float blend);
void CoopSeamEventMotionPack(int stack_no, int chara_no);
// _LOAD_MOTION (event_func.cpp), before the read of its file: a story's motions for "the player" say that the scene has its heroes in it by itself, so
// no other player's body is drawn beside them (players\scene_cast.hpp).
void CoopSeamEventMotionFile(int chara_no, const char *pack);

// Each player's own support character (players\support.hpp; setup-decisions 156-160).
// RefreshNPCStatus (userdata.cpp), the townsfolk's refresh on the world's clock: the whole hours it counted (owed to the players whose
// values are not in it: each one's own run follows in its pass); and at each townsperson its refill would give points to: 1, skip
// it (a player picked it, or the run is a player's own, which refills nothing).
void CoopSeamNpcRefreshHours(int hours);
int  CoopSeamNpcPicked(int chara);
// CGameDataUsed::LevelUp (userdata.cpp): the favour lines, moved unchanged into the handed routine, run for the pick in the globals
// and for each pick of the players in but that one; any that favours the weapon's kind gives the level point.
void CoopSeamWeaponPickFavours(void (*favours)(int &, int, int), int *favoured, int pick, int item_type);
// CUserDataManager::SetPartyCharaStatus (userdata.cpp), at its top: 1, the townsperson is another player's support character and no
// two may have the same (decision 160): nothing is set.
int CoopSeamPartyStatus(int chara, int status);
// The event scripts' calls on the pick (event_func.cpp _GET_NPC_STATUS, _SET_NPC_STATUS, _GET_NOW_PARTY_CHARA), 1 before the game's line, 0
// after: a story scene runs as its hero's player, and its support character is the player's who started it (decision 160): that
// one's pick is in between. Not a pass (as CoopSeamHeroLoanLend).
void CoopSeamScriptPick(int open);
class ClsMes;
// A talk's pick of a townsperson another player has (decision 170; players support_talk.cpp), in the event scripts' calls (event_func.cpp).
// TalkMenu, a townsperson's message number is asked (kind 4: its menu's own choices). TalkPad, the buttons just read. TalkSound,
// TalkCursor, before a list's sound or its cursor's move: 1, not taken. TalkWords, before a window is made: 1, it was made with our words.
void CoopSeamTalkMenu(int npc, int kind);
void CoopSeamTalkPad(int *down);
int  CoopSeamTalkSound();
int  CoopSeamTalkCursor(int window, int cursor);
int  CoopSeamTalkWords(int window, ClsMes *mes);
// ClsMes::DrawMesWin (nd_meswin.cpp), a window about to be drawn: 1, another player's words, not drawn on this copy.
int  CoopSeamMesHidden(ClsMes *mes);
// LoadDungeonMapFile (dng_event.cpp), at Pau's three lines, moved unchanged into the handed routine: run as the game does with nobody in;
// with players in it runs for each as it comes onto the floor (support.hpp FloorReveals).
void CoopSeamFloorPickReveal(void (*reveal)(DNG_BATTLE_AREA *), DNG_BATTLE_AREA *area);
// CMenuChrCngMenu's use of a townsperson's ability (menuchr.cpp; view\ability_acts.cpp). AbilityHeroes: 1 before the page reads which hero is
// hurt, 0 after: only the picker's own hero counts (decision 157). AbilityRun: the four abilities' lines on both heroes, moved
// unchanged into the handed routine, run for the picker's hero alone. AbilityUsed: told before the points are spent: the townsperson, the
// command, the item repaired, the gift and its count: every copy's step runs it. NearStun (CMonsterMan::SetNearAreaPiyori, first): 1,
// the call is an own menu's: the monsters are the world's, the step stuns them.
// Abilities (PortStepQuickChangeEffect, every frame of every copy, before its step): the four's lines handed in, for the step's run of
// an ability on a copy that opened no menu.
void CoopSeamAbilities(void (*cure)(int &used), void (*heal)(int &used), void (*revive)(int &used), void (*power)(int &used));
// AbilityParts: beside them, likewise: the Ridepod's full tank, an item mended, the monsters near stunned, each with the game's own number.
void CoopSeamAbilityParts(void (*recharge)(), void (*repair)(CGameDataUsed *item), void (*stun)());
void CoopSeamAbilityHeroes(int npc, int open);
void CoopSeamAbilityRun(void (*ability)(int &used), int *used, int npc);
void CoopSeamAbilityUsed(int npc, int command, CGameDataUsed *item, int gift, int gifts);
int  CoopSeamNearStun();

// The title's Multiplayer rows (s7-lobby; mockup 6 frames 01-04).
// TitleModeKey's menu step, before its own Up, Down and choice: 1, co-op answered the frame (its own rows, or a move between
// rows); 0, the game's own lines run with *select set to the game's row co-op's cursor is on (on a frame with no Up or Down:
// its choice, its cancel), and *push with the decide button when co-op chooses that row itself (the lobby's way in: a name
// entry through Options', the lobby through New Game's). A copy with the hard disk row (hdd_row) is the game's own.
class mgCDrawPrim;
int CoopSeamTitleMenuKey(short *select, int *push, int start, float menu_alpha, int hdd_row);
// TitleModeDraw, before its plates, inside its sprite batch on the title atlas: co-op draws its rows, sets the cursor's place
// and *row_num to 0 (the game's loop then draws none); *row_num untouched: the game's own.
void CoopSeamTitleMenuPlates(mgCDrawPrim *prim, int x, int *row_num, int select, float menu_alpha, int omake_enabled, float *cursor_goal_y);
// TitleModeDraw, after its menu and cursor (told): co-op's window over them (the join's message window).
void CoopSeamTitleMenuDrawn();
// TitleLoop, as the title opens the game's menu (told): co-op may name its own menu kind (a name entry screen), and New Game's
// Select Costume screen opens as the lobby when co-op chose it.
void CoopSeamTitleMenuOpen();
// TitleLoop, as the title's menu ended, before its end code is read (told): co-op may hold what the menu handed back and set
// the end code (Host Continue: a save loaded for the host's lobby is held, the title returns to its rows, the lobby opens).
void CoopSeamTitleMenuEnded();
// NameRegistKey, as a keyword entry is answered Yes (told): the text typed, in ASCII.
void CoopSeamNameEntered(const char *text);
// NameRegistKey, before the letters typed on the keyboard are taken (told): a code's entry takes Ctrl+V.
class CNameRegiMenu;
void CoopSeamNameTyping(CNameRegiMenu *menu);
// MenuMainKey, after the open page's key step, its answer in *result (1: the page ended): co-op may turn the menu to another page of
// its own, *result then 0 (the lobby's screen and its friend's code entry). `menu`: the memory a menu opened as one page has (the
// title's); `page`: the game menu's pages'.
class mgCMemory;
void CoopSeamMenuPageEnd(int *result, mgCMemory *menu, mgCMemory *page);
// The lobby on the Select Costume screen (s7-lobby; mockup 6 frames 05-08). CMenuCostumeSel::KeyStep, its choosing step
// before its keys: 1, co-op answered the frame (the lobby's rows; *load_phase: the screen's model load, its own step 1 to
// load the hero the screen's chara names); 0, the screen's own. CMenuCostumeSel::Draw after its tiles: 1, co-op drew the rest
// of the frame (the lobby, from the screen's own parts); 0, the screen's own draw goes on.
class CMenuCostumeSel;
int CoopSeamCostumeKey(CMenuCostumeSel *screen, short *load_phase);
// CMenuCostumeSel::KeyStep and LoadMenuData (its first, as it opens), its load of a hero (chara) begins: the item numbers it is loaded with, by CHARA_EQUIP_SLOT, may be changed (the lobby's).
void CoopSeamCostumeWorn(int chara, short *items);
int CoopSeamCostumeDraw(CMenuCostumeSel *screen, mgCDrawPrim *prim, short load_phase);
// COutLineDraw::Draw (outline.cpp), its pass over the whole screen begins: the scissor may be put back where a hero is drawn cut off (the lobby's frames).
void CoopSeamOutlineCut(int *scissor);
// mgPortApplyScissor (mglib.cpp), a scissor put in a draw's state: whether one that reaches the 4:3 screen's side is carried on to the window's may be changed (as above).
void CoopSeamCutStops(bool &carried);
// MenuItemCharaDataLoadEndCheck and MenuMonsterLoadBGCheck, a part's file read (told): the memory a menu's model part is built in, *memory the game's own for that part;
// a body of the lobby's (its slots' further heroes) has memory of its own.
class CActionChara;
void CoopSeamMenuCharaMemory(const CActionChara *body, int part, mgCMemory **memory);
// The game menu's Lobby and Quit Game rows (s7-lobby; mockup 6 frame 09, answer (b); mockups/1228 1: under the six). MenuInternSelectKey,
// before its Up and Down: co-op's rows take Down from the bottom row and Up from the top one, and while the cursor is on it its keys (*select_key and
// *push cleared where co-op answered; Cross opens the lobby as a page of the menu on page_stack, the menu's next page stack),
// the game's select parked on its bottom row for its own check. After that check (MenuRowPlace): while on co-op's row, no game
// row is chosen (select -1) and the menu's cursor goes to co-op's row. MenuInternSelectDraw after the menu's forms (told):
// co-op letters its rows.
class CMenuInter;
class mgCMemory;
void CoopSeamMenuRowKey(CMenuInter *inter, int *select_key, int *push, mgCMemory *page_stack);
void CoopSeamMenuRowPlace(CMenuInter *inter);
void CoopSeamMenuRowDraw(CMenuInter *inter);
// MenuMainExit, told: the game's menu ends, by its own close or from outside (an event, a world move: every end runs it).
// Co-op's pages of the menu end with it (the lobby page, its rows: s7-own-menu-outside, DC1 DCO-515).
void CoopSeamMenuExit();
// CManualMenu::KeyStep, told (playing 1): the manual's movie topic started, `own` its own end; MenuManualDraw at the movie's
// end, first (playing 0): co-op runs `own`. A menu ended under a playing movie ends it by `own` (CoopSeamMenuExit).
void CoopSeamManualMovie(void (*own)(), int playing);
// The step's time in linked play (state/step_time.hpp, link.cpp): the frames' ticks, the same on every copy.
// EzBgmStep, first: 1 when linked: a stream moves only in the frames' ticks (the mixer's render), never one tick a sound step.
int CoopSeamStepAudio();
// MovieStartClock, told: a movie's clock starts (its play, and each loop's start again).
void CoopSeamMovieStart();
// MoviePump: the movie's time in 90 kHz units, given to `once` (the pump's tail, MovieAt): linked, the step's ticks since its
// clock started; else the port's own `elapsed`. Once a movie frame: an event's movie in the taker's pass (steplint's once class).
void CoopSeamMovieClock(void (*once)(std::int64_t), std::int64_t elapsed);
// The event movie's frame loop, before each frame's end: linked, the frame's ticks (the movie plays inside a frame the step runs).
void CoopSeamMovieFrame();
// Report (crash.cpp), first of all, told: this program reports a crash, its crashed thread held. Any thread's, from inside the crash: one store.
void CoopSeamCrash();
// PlayEventMovie, before anything of it, told: the movie's name; captions: whether captions are drawn (co-op may turn them off, or set others).
void CoopSeamMovieAsked(const char *name, int size, int *captions);
// _LOAD_IMG and _SPRITE_SET_TEXTURE, the picture's file or texture name as the script gave it (co-op may name another).
void CoopSeamEventPicture(char **name);
// _SET_EXIT_FLAG, told: the scene's exit flag as the script set it (co-op may hold it back while the save menu is open, or take it back: a lost
// chase leads to the locomotive before it).
void CoopSeamSceneExit(int *exit);
// The pause's frame and end (PauseFrame, PauseEnd, nowload.cpp; CoopSeamPauseOwn's own routines): its hold of the sound the step
// reads and its replay (`own`: the BGM and event sequences, the voice stream, or the end's replay of them). Co-op runs it, or not
// for a player's own pause: the world goes on, and its sound with it (linked, the world's hold pauses and replays it on every copy
// at its frames: state\world_hold.hpp). Never in a step pass (steplint's own class: its coordinator's line).
void CoopSeamPauseSound(void (*own)());
// PauseKeys' event skip (the game's SkipEventStart, moved unchanged into a function): inside a player's own pause it is the
// player's ask, which every copy's step runs in the player's pass on one tick; anywhere else the game's call as it is.
void CoopSeamPauseSkip(void (*own)());
// The copy's menu pointer (menu_mouse.cpp: MenuMouseTake, each of its answers; MenuMouseButtons, after its take): 1 when the
// reader is this copy's own (a player's own menu or pause, the frame's own pad, the plain game), 0 inside the world's step,
// which every copy runs alike and so reads no copy's pointer. The take itself runs as the game has it wherever it is asked.
int CoopSeamMenuMouseOwn();
// The sample the world's step reads in place of the copy's pointer (MenuMouseTake's answer where CoopSeamMenuMouseOwn is 0):
// at rest, the same on every copy.
struct MenuMouseSample;
const MenuMouseSample *CoopSeamMenuMouseRest();
// The retail debug keys that leave the place (players\debug_keys.cpp; s7-debug-state, DCO2-NEW-coop-s7-debug-state): a
// stand-down until the session's debug keys. GameDeveloperMenuRequested, GameDebugPauseRequested (test_hooks.cpp) and
// DebugModeTakeMenuKey (debug_mode.cpp), before their answer: 1, the press (pressed: the key's own reading) is stood down and
// the routine answers "not requested"; 0, the game's own answer. LoopDungeonMain's and EditLoop's debug exit: told the value
// its block may change as it begins (Before), and after it (After) co-op puts the value back when it stands the key down.
int CoopSeamDebugLeave(const char *what, int pressed);
void CoopSeamDebugExitBefore(int *value);
void CoopSeamDebugExitAfter(int *value, const char *what);
// The message windows the step reads (players\text_windows.cpp; DCO2-NEW-coop-s7-pal-lang, DC1's DCO-946 part 3): linked (any
// data: DCO2-NEW-coop-s7-host-settings), each copy shows, reveals and pages a window in its own language, and what the step reads of it is the same on every
// copy: where the copy of the player it is said to stands, said by that copy on one tick everywhere.
class ClsMes;
// Before a make the step reads (told; _MES_MAKE, the town book's, the fishing catch's): the window's message as it was (a make
// of the same message number turns its page).
void CoopSeamMesMaking(ClsMes *mes);
// After the same makes (told): _MES_MAKE's; the town book's (BookshelfMessageMake) and the fishing catch's (MakeMesWin). The
// window gets its serial, the same on every copy.
void CoopSeamMesMade(ClsMes *mes);
// Around a step's read of the window's state (its State(): the four script reads, the book's, the catch's), told: before it the step's view of the window in (its page wait, reveal and scroll as its sayer's copy said),
// after it this copy's own back.
void CoopSeamMesStepView(ClsMes *mes);
void CoopSeamMesOwnView(ClsMes *mes);
// The step turns the window's page (told; _MES_NEXTPAGE, the book's and the catch's GoNextPage): what it reads goes back to
// revealing on every copy (the page turn itself is each copy's own window's, the game's call).
void CoopSeamMesStepPageTurn(ClsMes *mes);
// MyTextureMake, as it begins (told; the window's Step: the town's in its step, the dungeon's in DngMainDraw): this copy's own
// side of the window alone (its own player's press turns its page where the window is not its own player's; the sayer's copy
// says where its window stands, as that player's command). It writes nothing the step reads.
void CoopSeamMesRevealed(ClsMes *mes);
// The session settings (players\session_settings.cpp; DCO2-NEW-coop-s7-host-settings, DC1's DCO-26): ConfigSave (config.cpp), told,
// round its write: before it, the step settings a session holds (a joiner's host's) out of the Config it writes and this copy's own
// in; after it (every path past the write), the session's back. So config.json keeps the player's own while the game runs the
// session's.
struct Config;
void CoopSeamConfigSaving(Config *config);
void CoopSeamConfigSaved(Config *config);
// The write itself (view\window_copies.cpp, config_write.hpp; DCO2-NEW-coop-s7-settings-write-whole), first, at the head of WriteReplacing: `text` goes
// to `path` through the game's FilesWrite (a temporary name of its own, flushed, moved over). True: done, `written` says whether it was.
bool CoopSeamConfigWrite(const std::filesystem::path &path, std::string_view text, bool &written);
// This copy's window (view\window_copies.cpp; DCO2-NEW-coop-s7-window-mode), all told. Opening: the settings are read, the window not
// made yet (a second copy from this folder takes its own display choices). Opened: it is there (a second copy's goes beside the
// first's). DisplayChosen: PC SETTINGS stepped this row of `config`, not yet in force (Windowed gets a size, so it is a window).
// DisplaySaving and DisplaySaved, round ConfigSave's write as the two above: config.json's display fields in, then this copy's back.
void CoopSeamWindowOpening();
void CoopSeamWindowOpened();
void CoopSeamDisplayChosen(const char *row, Config *config);
void CoopSeamDisplaySaving(Config *config);
void CoopSeamDisplaySaved(Config *config);

// The state as bytes (s8-raw-copy; state/state_heap.cpp). Objects of the world the game makes on the C++ heap, and the script VM,
// live in one pinned block, so a copy of the state taken on one PC is put back at the same addresses on another.
// Memory from that block and back to it (a full block ends the copy, said in its log). object: one of the game's own objects, by
// what it is for: each kind has places of its own at the block's far end (state_heap.hpp), a map its scene slot's (kCoopStateMap + the slot).
enum CoopStateObject : int { kCoopStateScripts = 0, kCoopStateModelHeap, kCoopStateEffectHeap, kCoopStateMonsters, kCoopStateMap };
void *CoopSeamStateTake(std::size_t bytes, int object = 0);
void  CoopSeamStateGive(void *block);
// The game's own objects made in it: the monster slots and a script's record (held by a shared_ptr whose count lies there too),
// the monsters' manager, and the script records' map. Plain templates on purpose: a standard one over a type of ours leaves
// constants and tables of its own in the game's unit (sizelint). They are header code, no seams: what crosses is Take, Give and Hold.
std::shared_ptr<void> CoopSeamStateHold(std::size_t bytes, void (*destroy)(void *), void **block);
template <typename T>
void CoopStateDestroy(void *object) {
    static_cast<T *>(object)->~T();
}
template <typename T, typename... From>
std::shared_ptr<T> CoopStateShared(From &&...from) {
    static_assert(alignof(T) <= 64);
    void                       *block = nullptr;
    const std::shared_ptr<void> held = CoopSeamStateHold(sizeof(T), CoopStateDestroy<T>, &block);
    return std::shared_ptr<T>(held, ::new (block) T(std::forward<From>(from)...));
}
// CDynamicAnime::Load (dynamicanime.cpp), last: the cloth it built and the model it is of, noted for its own script alone. Nobody asks for them after
// it: they go, or the memory of a scene that is over (its hero's model had cloth) counts as in use, and no state of the place goes in where it never ran.
class CDynamicAnime;
class mgCFrame;
void CoopSeamClothLoaded(CDynamicAnime **cloth, mgCFrame **top);
// What an object of a type is for, where the type alone says it: any other's maker names it, or the build stops.
template <typename T>
struct CoopStateKind;
template <>
struct CoopStateKind<CMonsterMan> {
    enum { kKind = kCoopStateMonsters };
};
template <>
struct CoopStateKind<mgCMemory> { // (a model heap is made by CoopStateList, which names it)
    enum { kKind = kCoopStateEffectHeap };
};
template <typename T>
T *CoopStateMake(int object = CoopStateKind<T>::kKind) {
    static_assert(alignof(T) <= 64);
    return ::new (CoopSeamStateTake(sizeof(T), object)) T();
}
template <typename T>
void CoopStateDrop(T *&owner) {
    T *object = owner;
    owner = nullptr;
    if (object != nullptr) {
        object->~T();
        CoopSeamStateGive(object);
    }
}
// An owner's object let go (CSceneMap's map, scene.cpp; sceneload.cpp): one of the block's ends in place, any other as the owner would.
int CoopSeamStateHolds(const void *object);
template <typename T>
void CoopStateLetGo(std::unique_ptr<T> &owner) {
    T *object = owner.release();
    if (object != nullptr && CoopSeamStateHolds(object)) {
        CoopStateDrop(object);
    } else {
        delete object;
    }
}
// A text of such an object (a script's record: the name of the module it runs), kept in the block too. A std::string keeps one over 22
// characters on the process's heap: a state put back then led to a name given back since, or to another copy's (s8-joiner-body).
char *CoopSeamStateText(char *old, const char *text, std::size_t size);
struct CoopStateText {
    char       *text = nullptr;
    std::size_t size = 0;
    std::size_t spare = 0; // (a std::string's size in all)

    CoopStateText() = default;
    CoopStateText(const CoopStateText &) = delete;
    CoopStateText &operator=(const CoopStateText &) = delete;
    ~CoopStateText() {
        CoopSeamStateText(text, nullptr, 0);
    }
    CoopStateText &operator=(std::string_view from) {
        text = CoopSeamStateText(text, from.data(), from.size());
        size = from.size();
        return *this;
    }
    operator std::string_view() const {
        return {text, size};
    }
};
namespace dc2::text {
class MessageTable;
}
// ClsMes::SetBuff and SetBuff_system (nd_meswin.cpp), last: co-op is told where a window keeps its message table, a pointer into a
// file this copy loaded in its own language (state\own_words.hpp: a put of the state leaves it alone).
void CoopSeamMesTable(const dc2::text::MessageTable *holder);
// MenuExitCore (menumain.cpp), told: the menu's memory is given back on its next line. The windows that lay there are gone, so none of
// them holds a message table from here on (state own_words.cpp).
void CoopSeamMenuMemoryOver(const mgCMemory &memory);
// sgExitFishing (fishing.cpp), told at its end, however a fishing ends: nothing of it is asked for again, as the next one loads all of it
// anew. Its own arenas (the bait's, the sounds', the fish's, the hero's moves', the files read) and the one it loaded into are given back,
// so no state names a thing in them (players fisher_slot.cpp); while another fishes on, what its sounds lie in stays.
struct SubGameInfo;
void CoopSeamFishingOver(const SubGameInfo *info, mgCMemory &bait, mgCMemory &sounds, mgCMemory &fish, mgCMemory &moves, mgCMemory &read);
// StepLoadThread (fishing.cpp), round its one turn of the loader's thread (1 before, 0 after); and StepDataLoading, that thread, at its start and after each turn it
// gave away: it goes on in its own fishing's step alone, where the scene's player is the one who fishes, and the memory the fishing that is in reads
// into (now) is the one this loader began with (its), which no other fishing has (players fisher_slot.cpp).
void CoopSeamFishingLoads(int own_step);
void CoopSeamFishingLoader(int (*turn)(), const unsigned __int128 *its, unsigned __int128 *(*now)());
// The heads of sgInitFishing, sgRestartFishing, StepDataLoading, sgLoopFishing, InitCasting and InitSuccess (fishing.cpp): the arenas of the fishing
// of the player whose pass runs, in place of the file's own of that name (EsaStack, SndStack, MotionBuff, ReadStack, FishStack). The port knows an
// arena by its address, so each player has its own objects; the plain game, and the first row, the file's (players fisher_slot.cpp).
mgCMemory &CoopSeamFishingBaitArena();
// TownMenuFishingStart (editloop.cpp), at its head: the memory its start binds, which is the first row's; another's in a later row's pass.
mgCMemory &CoopSeamTownFishingRoom();
// ReplayPrevBGM (fishing.cpp), first: non-zero while another player fishes on, so the fishing's song stays. read: the game's note that it was loaded.
int CoopSeamFishingSongStays(int *read);
mgCMemory &CoopSeamFishingSoundsArena();
mgCMemory &CoopSeamFishingMovesArena();
mgCMemory &CoopSeamFishingReadArena();
mgCMemory &CoopSeamFishingFishArena();
struct Mot_List;
// RegisterActions (model_assets.cpp), after character_motion::Register: co-op is told a motion set's anchor, whose registration
// stamp (Mot_List::unk_1C, character_motion.cpp Register) is a number of this copy's process, checked by every pose (state\own_words.hpp).
void CoopSeamMotionSet(const Mot_List *anchor);
// CoopStateMap::erase_if: non-zero while a script is asked ahead (players script_host.hpp), as nothing the maps hold ends then. The game cleans
// Instances' map before each step of a script, a lock and a search an entry: a defeat's script, asked ahead through its hundreds of waits for
// each hero, held the frame 40 ms on a Steam Deck. The next call after it cleans as ever.
int CoopSeamStateMapRests();
// Instances' map (luau_runtime.cpp): the calls the game makes of it, and its size (40 bytes). The game walks it whole at every
// call as it is, so finding by a walk costs no more. Nothing of it runs at the program's end: Shutdown has emptied it by then.
template <typename K, typename V>
struct CoopStateMap {
    struct Entry {
        K first;
        V second;
    };
    Entry      *entries = nullptr;
    std::size_t count = 0;
    std::size_t room = 0;
    std::size_t spare[2] = {};

    Entry *end() {
        return entries + count;
    }
    Entry *find(K key) {
        Entry *at = entries;
        while (at != end() && at->first != key) {
            ++at;
        }
        return at;
    }
    void remove(Entry *at) {
        const V gone = std::move(at->second); // (its end may come back here)
        Entry  *last = entries + --count;
        if (at != last) {
            at->first = last->first;
            at->second = std::move(last->second);
        }
        last->~Entry();
    }
    void erase(K key) {
        Entry *at = find(key);
        if (at != end()) {
            remove(at);
        }
    }
    template <typename Test>
    void erase_if(Test test) {
        if (CoopSeamStateMapRests() != 0) {
            return;
        }
        for (std::size_t i = count; i-- > 0;) {
            if (i < count && test(entries[i])) {
                remove(entries + i);
            }
        }
    }
    void clear() {
        while (count != 0) {
            remove(entries + count - 1);
        }
    }
    V &operator[](K key) {
        __asm__ volatile("" : : "r"(this) : "memory"); // (its address taken: the linker keeps it one global, not one a field)
        Entry *at = find(key);
        if (at != end()) {
            return at->second;
        }
        if (count == room) {
            const std::size_t more = room == 0 ? 64 : room * 2;
            Entry            *grown = static_cast<Entry *>(CoopSeamStateTake(more * sizeof(Entry)));
            for (std::size_t i = 0; i < count; ++i) {
                ::new (grown + i) Entry{entries[i].first, std::move(entries[i].second)};
                entries[i].~Entry();
            }
            CoopSeamStateGive(entries);
            entries = grown;
            room = more;
        }
        return (::new (entries + count++) Entry{key, V()})->second;
    }
};
// EditMapStorage's model heaps (editmap.cpp), the calls the game makes of them, and their size (48 bytes): each element made once in the
// block and never moved, since an arena's place hangs on its head's address. As the map above, nothing of it runs at the program's end.
template <typename T>
struct CoopStateList {
    T         **entries = nullptr;
    std::size_t count = 0;
    std::size_t room = 0;
    std::size_t spare[3] = {};

    struct Each {
        T **at;
        T &operator*() const {
            return **at;
        }
        Each &operator++() {
            ++at;
            return *this;
        }
        bool operator!=(const Each &to) const {
            return at != to.at;
        }
    };
    Each begin() {
        return {entries};
    }
    Each end() {
        return {entries + count};
    }
    std::size_t size() const {
        return count;
    }
    T &operator[](std::size_t i) {
        return *entries[i];
    }
    void emplace_back() {
        if (count == room) {
            const std::size_t more = room == 0 ? 8 : room * 2;
            T               **grown = static_cast<T **>(CoopSeamStateTake(more * sizeof(T *)));
            for (std::size_t i = 0; i < count; ++i) {
                grown[i] = entries[i];
            }
            CoopSeamStateGive(entries);
            entries = grown;
            room = more;
        }
        entries[count++] = CoopStateMake<T>(kCoopStateModelHeap);
    }
};
// EnsureState (luau_runtime.cpp), lua_newstate's allocator: the VM's memory, from that block.
void *CoopSeamLuaMemory(void *context, void *block, std::size_t was, std::size_t bytes);
// EnsureState, whether the VM makes native code: no (its code pages lie where the system puts them), but with DC2_LUA_NATIVE=1.
int CoopSeamLuaNative(int supported);
struct lua_State;
// PushModuleFunction (luau_runtime.cpp), before it opens a script's files: true, the script's function was made from bytes read
// ahead and is on the stack and in the cache, as its own load leaves it; false, it reads the files itself (state\script_files.hpp).
bool CoopSeamScriptRead(lua_State *lua, int cache, const std::filesystem::path &file, const std::string &key);
namespace dc2::memory {
class ArenaBuffer;
class ArenaResource;
class ArenaLifetime;
} // namespace dc2::memory
namespace dc2::world {
class FrameNameBinding;
class PieceView;
}
// A value the port stores beside an allocation (ArenaResource::Store), as its fields, for the state set (state arena_leases.cpp,
// s8-one-way-in): one walk writes a value made in play beside the set, another reads it back through the checked reader and makes it
// anew. Each kind's fields are named below by a structured binding, so a field the port adds stops the build here.
class CoopValueFields {
public:
    virtual bool        Reading() const = 0;
    virtual bool        Turning() const { return false; } // the handles of a value kept here changed in place (state arena_turns.ipp)
    virtual void        Word(std::uint64_t &word) = 0;
    virtual void        Place(void *&place) = 0; // a pointer into the world
    virtual void        Buffer(dc2::memory::ArenaBuffer &buffer) = 0;
    virtual void        Handle(dc2::memory::ArenaResource &handle) = 0;
    virtual void        Lifetime(dc2::memory::ArenaLifetime &lifetime) = 0;
    virtual void        Name(std::optional<std::string> &name) = 0;
    virtual void        Binding(dc2::world::FrameNameBinding &binding) = 0;
    virtual void        Piece(dc2::world::PieceView &piece) = 0;
    virtual std::size_t Count(std::size_t count) = 0; // a list's length: written, or read and bounded by the bytes left
    // A value another record holds too (field 0 a character's model, 1 its clone inputs): true, named by that record (read: taken
    // from this copy's own same record) or refused; false, its fields follow.
    virtual bool Shared(int field, std::shared_ptr<const void> &value) = 0;

protected:
    ~CoopValueFields() = default;
};
using CoopValueWalk = void (*)(CoopValueFields &fields, std::shared_ptr<const void> &value); // reading: the value made
// The six Stores a play can make (mg_visual.cpp VisualCloneInputs::Publish, mg_frame.cpp FrameCloneInputs::Publish and PublishChanges,
// mdslist.cpp FrameGraph::Capture, character.cpp PublishResources, mapparts.cpp PublishPieceBindings), after each: the record stored, its kind's walk and name
// (CoopValueWalkFor and CoopValueKindName below, of the value stored).
void CoopSeamValueStored(const dc2::memory::ArenaResource &handle, CoopValueWalk walk, const char *kind);
template <typename T>
void CoopValueWord(CoopValueFields &f, T &value) {
    std::uint64_t word = static_cast<std::uint64_t>(value);
    f.Word(word);
    if (f.Reading()) {
        value = static_cast<T>(word);
    }
}
template <typename T>
void CoopValuePlace(CoopValueFields &f, T *&place) {
    void *word = const_cast<void *>(static_cast<const void *>(place));
    f.Place(word);
    if (f.Reading()) {
        place = static_cast<T *>(word);
    }
}
template <typename T, typename Each>
void CoopValueList(CoopValueFields &f, std::vector<T> &list, Each each) {
    const std::size_t count = f.Count(list.size());
    if (f.Reading()) {
        list.assign(count, T{});
    }
    for (T &one : list) {
        each(one);
    }
}
template <typename T>
void CoopValueFieldsOf(CoopValueFields &f, T &v);
template <typename T>
void CoopValueWalkOf(CoopValueFields &f, std::shared_ptr<const void> &value) {
    std::shared_ptr<T> made = f.Reading() ? std::make_shared<T>() : nullptr;
    CoopValueFieldsOf(f, f.Reading() ? *made : *const_cast<T *>(static_cast<const T *>(value.get())));
    if (f.Reading()) {
        value = std::move(made);
    }
}
template <typename T>
void CoopValueFieldsOf(CoopValueFields &f, T &v) {
    if constexpr (requires { v.material_count; }) { // VisualCloneState (mg_visual.cpp)
        auto &[object, kind, material, material_count, materials] = v;
        f.Buffer(object);
        CoopValueWord(f, kind);
        CoopValuePlace(f, material);
        CoopValueWord(f, material_count);
        f.Buffer(materials);
    } else if constexpr (requires { v.attr_storage; }) { // FrameCloneState (mg_frame.cpp)
        auto &[object, attr, bound, attr_storage, bound_storage] = v;
        f.Buffer(object);
        CoopValuePlace(f, attr);
        CoopValuePlace(f, bound);
        f.Buffer(attr_storage);
        f.Buffer(bound_storage);
    } else if constexpr (requires { v.search_order; }) { // FrameGraphState (mdslist.cpp)
        auto &[root, records, search_order, character_storage, character] = v;
        CoopValuePlace(f, root);
        CoopValueList(f, records, [&f](auto &record) {
            auto &[frame, object, parent, child, brother, elder, name_pointer, name, name_storage, table, table_count, table_storage, table_frames] = record;
            for (auto *link : {&frame, &parent, &child, &brother, &elder}) {
                CoopValuePlace(f, *link);
            }
            f.Buffer(object);
            CoopValuePlace(f, name_pointer);
            f.Name(name);
            f.Buffer(name_storage);
            CoopValuePlace(f, table);
            CoopValueWord(f, table_count);
            f.Buffer(table_storage);
            CoopValueList(f, table_frames, [&f](auto *&one) { CoopValuePlace(f, one); });
        });
        CoopValueList(f, search_order, [&f](auto &one) { CoopValueWord(f, one); });
        f.Buffer(character_storage);
        CoopValuePlace(f, character);
    } else if constexpr (requires { v.model_context; v.clone_inputs; }) { // ResourceState (character.hpp)
        auto &[anchor, producers, model_context, clone_inputs] = v;
        f.Buffer(anchor);
        CoopValueList(f, producers, [&f](auto &producer) {
            auto &[channel, index, lifetime] = producer;
            CoopValueWord(f, channel);
            CoopValueWord(f, index);
            f.Lifetime(lifetime);
        });
        f.Shared(0, model_context); // (never by its fields: the model's own, of the body the record names)
        using Aux = std::remove_const_t<typename std::remove_cvref_t<decltype(clone_inputs)>::element_type>;
        std::shared_ptr<const void> inputs = clone_inputs;
        if (!f.Shared(1, inputs)) {
            CoopValueWalkOf<Aux>(f, inputs);
        }
        if (f.Reading()) {
            clone_inputs = std::static_pointer_cast<const Aux>(inputs);
        }
    } else if constexpr (requires { v.deform_count; v.sounds; }) { // CloneAuxState (character.cpp)
        auto &[graph, entries, objects, deform, deform_count, sounds] = v;
        using Graph = std::remove_cvref_t<decltype(graph)>; // (dc2::world::FrameGraph: its one field the graph's record)
        using Handle = std::conditional_t<sizeof(T) != 0, dc2::memory::ArenaResource, void>;
        static_assert(sizeof(Graph) == sizeof(Handle) && std::is_trivially_copyable_v<Graph>);
        auto handle = std::bit_cast<Handle>(graph);
        f.Handle(handle);
        if (f.Reading() || f.Turning()) {
            graph = std::bit_cast<Graph>(handle);
        }
        for (auto &binding : entries) {
            f.Binding(binding);
        }
        for (auto &binding : objects) {
            f.Binding(binding);
        }
        for (auto &binding : deform) {
            f.Binding(binding);
        }
        CoopValueWord(f, deform_count);
        for (auto &sound : sounds) {
            auto &[pointer, count, capacity, storage] = sound;
            CoopValuePlace(f, pointer);
            CoopValueWord(f, count);
            CoopValueWord(f, capacity);
            f.Buffer(storage);
        }
    } else if constexpr (requires { v.front().view.NodeStorage(); }) { // PieceBindings (mapparts.cpp)
        CoopValueList(f, v, [&f](auto &one) {
            auto &[name, view] = one;
            std::optional<std::string> said = name;
            f.Name(said);
            if (f.Reading()) {
                name = said.value_or(std::string());
            }
            f.Piece(view);
        });
    } else {
        static_assert(sizeof(T) == 0, "a value the state set cannot carry");
    }
}
// The seam's two words for a stored value, by its type alone (a moved-from value is null): its walk, its kind's name.
template <typename T>
CoopValueWalk CoopValueWalkFor(const T *) {
    return &CoopValueWalkOf<std::remove_const_t<T>>;
}
template <typename T>
const char *CoopValueKindName(const T *) {
    if constexpr (requires(const T &v) { v.material_count; }) {
        return "VisualCloneState";
    } else if constexpr (requires(const T &v) { v.attr_storage; }) {
        return "FrameCloneState";
    } else if constexpr (requires(const T &v) { v.search_order; }) {
        return "FrameGraphState";
    } else if constexpr (requires(const T &v) { v.front().view.NodeStorage(); }) {
        return "PieceBindings";
    } else {
        return "ResourceState";
    }
}
struct ArenaMemory;
// MapBlock (Kazarov's arena.cpp), before it maps an owner's block: 1, the block is mapped at the owner's pinned place (memory);
// 0, it has none and goes where the system puts it. Under the arenas' lock: it calls no arena function.
int CoopSeamArenaMap(const void *owner, std::size_t bytes, std::size_t lead, ArenaMemory *memory);
// ArenaBlock, a block its owner outgrew: 1, it lies at a pinned place, which the larger one takes, so it is unmapped, not kept.
int CoopSeamArenaOutgrown(const void *map);
// ArenaBlock, round an outgrown block's end and the larger one's mapping; ArenaClearAll, round its zeroing: 1, blocks' pages go away
// now; 0, they are back. A thread of co-op's that reads arenas beside the game reads none between (snapshot_prep.cpp).
void CoopSeamArenaAway(int away);
// InvalidateArenaGeneration (the port's mg_memory.cpp), as it ends: an arena begun anew, its old turn's records pruned, and its three
// numbers in the port's register. In a load that counts from a group's load record (state arena_leases.cpp, s9-return-in) they are
// set to the record's for that arena; every load notes them as its own record. Under the register's lock: it reads the register only
// through arena_leases.ipp's NamingLocked, never through a call that locks.
void CoopSeamArenaBegun(const void *arena, std::uint64_t *generation, std::uint64_t *next_lease, std::uint64_t *next_text);
// RecordArenaAllocation and BorrowProof (mg_memory.cpp), before either takes the register's lock: the first one after a begin set from a
// record. The arena is still empty, so whatever the port kept of it is dead: the game's own routines drop it (state arena_leases.cpp).
void CoopSeamArenaAllocates();
// mgCMemory::stSetBuffer and SetHeapMem (mg_memory.cpp), before the new binding is proved: this memory, whether it is bound to anything (false:
// let go since its last bind), the block and size asked, whether that is a piece of another memory just allocated, and a heap or a stack. A
// row's log says a kept block bound smaller than before and never let go (testhooks kept_blocks.cpp; nothing otherwise).
void CoopSeamMemoryBinds(const void *memory, bool bound, const void *block, int size, bool child, bool heap);
namespace dc2::memory {
class ArenaLifetime;
}
// EnterTextureSet, LoadCharacter and ReplaceCharacterTextureDocument (model_assets.cpp), before each reads or adds to the map of characters' pictures:
// `end` is asked for each arena whose turn co-op set since the last call (CoopHeldImages below; ended none: counted alone).
void CoopSeamHeldImages(int (*end)(const void *arena, const dc2::memory::ArenaLifetime *ended));
// The map's picture sets of that arena, each lifetime made the ended one; how many read live. An entry stays: its pictures are deleted by it.
template <typename Held>
int CoopHeldImages(Held &held, const void *arena, const dc2::memory::ArenaLifetime *ended) {
    int live = 0;
    for (auto &[character, images] : held) {
        for (auto &image : images) {
            if (image.memory == arena && image.lifetime.HasValue()) {
                live += image.lifetime.IsLive() ? 1 : 0;
                if (ended != nullptr) {
                    image.lifetime = *ended;
                }
            }
        }
    }
    return live;
}
// The fishing rod in any hero's hands (players rod.cpp: the holder is the hero the player plays whose values are in; s9-fishing-monica-rod).
// With Max the holder, or nobody seated, each leaves the game's lines. RodPlace: the holder's slot, or nullptr for the game's own.
CGameDataUsed *CoopSeamRodPlace();
void CoopSeamRodSlot(CGameDataUsed **slot);                          // ... put in the place of Max's
int  CoopSeamRodStatus(int *out);                                    // GetRodStatus: 1, the five are the holder's rod's
void CoopSeamRodOwner(int item_no, int *category, int *slot);        // IsItemtypeWhoisEquip: a rod is the holder's, for its melee slot
void CoopSeamRodType(int item_no, int *type);                        // a rod's type where the menu asks whether it fits a slot
void CoopSeamRodSeek(int *chara_no, int item_no);                    // SearchEquip: whether Max has a rod on, asked of the holder
void CoopSeamRodPutBack(int *chara_no, CGameDataUsed *weapon);       // SetChrEquip: the weapon the rod took the place of, to its own hero
void CoopSeamRodAway();                                              // ReEquipFishingGameWeapon, at its end: told, that place is forgotten
void CoopSeamBattleTime(float *time, float kept);                    // RefreshParamater's stamp: kept in a part of a player's own, its act stamps it
int  CoopSeamRodNoAbs(int chr_no, int slot, CGameDataUsed *equip);   // CBattleCharaInfo::AddAbs: 1, the holder has a rod on
int  CoopSeamRodSpare(CGameDataUsed *place, CGameDataUsed *item);    // CheckTrushWeapon: 1, another weapon of the holder's
int  CoopSeamRodTrush(CGameDataUsed *item, int *show);               // IsDispTrushCommand: 1, show says whether it may be thrown away
void CoopSeamRodRecord(int *chara_no, int in);                       // the menu's reads of Max's record: the holder's, in and out around one
// The Bait board on the holder's Item page (view rod_page.cpp; mockup monica-fishing 5).
void CoopSeamRodPoints(CGameDataUsed *rod);                          // the points page's YES (menusys.cpp): what it bought is told (view rod_points.cpp)
class CMenuPosDataForm;
void CoopSeamBaitBoard(CMenuPosDataForm **view_form);                // AttachFormInfo: the holder's page has the board's parts
void CoopSeamBaitPanel(CMenuPosDataForm *form, int *chara_no);       // MenuItemCharaActWepInfoDraw: whose page shows it
void CoopSeamBaitPos(int *pos);                                      // MenuMoveItemPos: where a bait flies to and from
void CoopSeamBaitPage(short *view_mode, short *sub_view, int in);    // "Max's page" where the menu asks for the bait's: in and out around it; 2: in on the holder's page alone
// A player's bag for each page of the Items page (view items_page.cpp; s10-items-pages).
struct MENUFORMPARTS_TYPE;
void CoopSeamItemPages(int *view, int *chara, int *arg, int *num, int view_mode, int dir); // LRCheck, its list made: co-op's, the page it is on and the one it turns to
void CoopSeamItemPageHeld(int *held_type);                           // ... about to turn: what the hand holds, as the game's rule of weapons reads it
int  CoopSeamItemPagePush(int trigger);                              // PushKey, before the game reads the press: 1, it was co-op's
void CoopSeamItemPageFrame(MENUFORMPARTS_TYPE *icons);               // CalcTex, after the help window's words and the bag's marks
void CoopSeamItemPageDraw();                                         // MenuItemDrawCore, over the page's forms
struct VkDeviceCreateInfo;
// CreateDevice (Kazarov's renderer.cpp), before the device is made: co-op may add the driver's fault record to what it asks for.
void CoopSeamCardDevice(VkDeviceCreateInfo *info);
// ... and once it is made.
void CoopSeamCardMade();
// Submit, a frame about to go to the card: noted for the report; between: 1, drawn for the screen between two steps of the game.
void CoopSeamCardFrame(int between);
// Check, a failed Vulkan call (its VkResult), before the game ends on it. 1: the device was refused with the fault record and is
// now made without it, so nothing failed. A lost device ends the game here, with what the driver says. 0: as it was.
int CoopSeamCardFailed(int result, const char *call);

// Split screen's view mode (plan.md stage 11, present\split_view.cpp; s11-split-ring). NotePresented (present.cpp), a picture just
// shown, outside a frame: a view queues its copy for the session's ring. main's ClockSetUnbounded (main.cpp), after it: a view
// runs on the real-time clock, offscreen as it is. ShutdownRenderer (main.cpp), before RendererShutdown: a view's copies end.
void CoopSeamPresented();
// BetweenTicks (present.cpp), before it draws a picture between two ticks; next_tick_ns is the next tick's moment (steady clock). True: draw,
// always outside a view. A view (s11-split-pace) waits here until the split screen's reader asks for its next picture; false: the tick is
// due and nobody asked, so nothing is drawn.
bool CoopSeamPresentAsked(long long next_tick_ns);
void CoopSeamClockSet();
void CoopSeamRendererEnding();
// main's Run (main.cpp), once the window and its renderer are made, before the game starts. True: this process is a split screen's
// window (DC2_SPLIT_WINDOW, present\split_window.cpp) and has run to its end, no game loaded. False, always outside one: the game goes on.
bool CoopSeamSplitWindow(bool headless);
// Told where the game leaves out what nobody would see, as a copy without a window (`*seen` its answer, `wanted` what a copy with one has): a player's
// half of a split screen has none and is seen all the same, so there *seen = wanted. PresentSettingsFor (main.cpp): the FPS counter (DC1
// DCO-495); CrashInit (crash.cpp): the box that says it crashed. Nothing in any other copy, a test's own halves too.
void CoopSeamPaneSeen(bool *seen, bool wanted);
// Kazarov's SyncGamepads (input.cpp), before a controller is opened: false in a split screen's copy for every controller but its own
// pane's, so its rumble, its light and its button pictures are its player's alone (DC1 DCO-499, 612). True, always outside one: opened.
bool CoopSeamPadOpens(unsigned int joystick);
// The same routine, for each controller already open, before it looks whether it is still there: one that is another player's on this PC from now
// on (the lobby's local seats) is closed, *pad null. Nothing else.
void CoopSeamPadKept(SDL_Gamepad **pad);
// EnsureOpen (controller_speaker.cpp), first: true, with more than one player on this PC, when no PlayStation controller's sound device there is
// known to be this copy's player's: the sounds stay on the main output and the rumble goes by the motors, as with no such device. *speaker, if open, is
// then silent; it is closed when this player's device is another one from now on, for the game to find it anew. False, always for one player alone.
bool CoopSeamControllerSpeakerOff(SDL_AudioStream **speaker);
// FindDevice (controller_speaker.cpp), for each sound device by its name: true when this copy's player's controller has another one, and it is
// passed by. False, always for one player alone: the first controller's speaker there is, as the game has it.
bool CoopSeamControllerSpeakerNot(const char *name);
// SaveSlotsRoot (save_slots.cpp), the one function that names the saves folder: in a split screen's pane past the first whose seat a lobby
// named, its profile's saves folder (lobby\seat_saves.hpp, DC1's DCO-292); null, always outside one: the game's own. The text stays as
// it is to the next lobby's Start.
const CoopPathChar *CoopSeamSeatSaves();
// SaveSlotScan (save_slots.cpp), its list made, before it lets go of the headers it has not seen: a load's list (load: the one with the
// autosave) in a pane past the first gets the saves its player may have made in another folder too (lobby\seat_saves.cpp); header is the
// game's own reader of one. A save screen's list is left as it is, so none of them can be written over; they are only seen, so their
// headers are kept. Nothing, always outside a split screen.
struct SaveSlot;
struct SAVEDATA_INFO;
enum class SaveSlotState;
void CoopSeamSavesListed(std::vector<SaveSlot> *saves, std::set<std::filesystem::path> *seen, bool load,
                         SaveSlotState (*header)(const std::filesystem::path &, SAVEDATA_INFO &));
// CachedInfo (save_slots.cpp), before it reads a save's file whole for its header: a line of the log's save=debug.
void CoopSeamSaveHeaderRead(const CoopPathChar *save);
// CMemoryCardManager::GetUpdateFile (memcard.cpp), at each save as it looks for the newest, the row a list opens on: true for a save
// CoopSeamSavesListed added, passed over, so the list opens on the row it had without them. False, always outside a split screen.
bool CoopSeamSaveAdded(const CoopPathChar *save);
// CSaveMenuClass::KeyStep (menu_save.cpp), Cross on a row, before an autosave is loaded with no question: for an autosave
// CoopSeamSavesListed added, entry is a copy of the row that says it is none, so the game asks as for any save. Left as it is, always
// outside a split screen.
void CoopSeamSaveAsks(const SaveSlot **entry);
// The buggy chase (pbuggy.cpp; players chase.cpp, view camera.cpp). sgLoopBuggy, first: the player's bomb state, and whether the first words are
// up. Its words' close: once for each member. CharaControl and BombControl, first: non-zero when co-op ran it, the player's control once for
// each member in its pass, the bomb's tick once, as the player who has the bomb. TakeBombCheck, first: non-zero when another player has it.
class CPadControl;
void CoopSeamChaseStatus(int *status, int words);
class ClsMes;
void CoopSeamChaseWords(void (*close)(CScene *, CPadControl *, ClsMes *&), CScene *scene, CPadControl *pad, ClsMes *&message);
int  CoopSeamChaseControl(void (*control)(CScene *, CPadControl *), CScene *scene, CPadControl *pad, const int *status);
int  CoopSeamChaseBomb(void (*step)(CScene *), CScene *scene, unsigned int *bomb);
int  CoopSeamChaseBombTaken();
// sgExitBuggy, first: the chase is over.
void CoopSeamChaseOver();
// _GOTO_MENU (event_func.cpp), before an event's menu is asked for. Non-zero: the fish race's choice of a fish, answered as
// cancelled in results while the race cannot be run (view race_closed.cpp); no menu opens.
int CoopSeamGyoRaceClosed(int open_type, int *results);
