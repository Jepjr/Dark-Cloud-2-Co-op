// ui_native.hpp: the one wrapper over the game's own UI parts (plan.md 8.3; own-ui-rule). Jep, 2026-12-08.
// Everything view draws goes through here and is one of the game's elements, named with the place the game uses it:
//   LifeRow     the status board's life row (DrawMainUnitStatusBord: the heart and bar frame, the fill, the digits), at a scale
//   HitCount    a Spheda count under a life row: the life row's digits and Spheda's ball (CSphida::DrawStatusSprite's), tinted
//   Portrait    the Character page's faces (CMenuChrCngMenu: texture chr0, the layout's parts fc<chr>), each in the gold ring of the
//               status board's quick-use slots (DrawMainUnitStatusBord's tray)
//   Text        the game's font (CFont::DrawDirect, the shadow the menus' names have)
//   BoardNumber the make board's figures (CommonBoardDraw: PrimDrawNumber2 on "makebrd")
//   SmallMessage  the floor's small message line (ClsMes: Preset 4, window mode 7), one of our own
//   BoxPicture  the message window (MessageWindow) on a picture of its own, for the split screen's window
//   MapArrow    the floor map's own arrow (CMiniMapSymbol::DrawSymbol_Chara), in a player's colour
//   *LockCorners  the lock-on's four corners (CLockOnModel::Draw), in a player's colour
//   PlaceTitle  a place's name as the save list and the menu say it (GetMapTitle)
//   Title*      the title menu's plates (TitleModeDraw's sprites on the title atlas: a game row's own cell, lettered by the
//               port's DrawTitleLettering as the game's are; our words on the port's blank plate, in its ChronicleTwoTitle lettering)
//   Options*    the port's PC SETTINGS parts (port/src/options/draw.cpp: its tab and value plate, its text, its fill), in the
//               page's own units through the page's own view: handed by its draw each frame (the options seams)
// Places are the HUD's own (the game's 2D space, the status board's corner of the screen: HudScope). Every draw answers the
// box it covered, for the rows' numbers (anything drawn is checked by numbers).
// modlint refuses a draw routine of the game's named in any other file of view.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/core/may_play.hpp" // WornItems
#include "coop/core/player_types.hpp"

namespace coop {
struct PlayerFace; // (view.hpp)
}

class CActionChara;
class CMenuCostumeSel;
class mgCTexture;

namespace coop::ui {

struct Box {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    bool  drawn() const {
        return w > 0.0f && h > 0.0f;
    }
};

// While one lives, draws stand at the foot of a pane taller than the frame, whole, and in any other where the frame puts them (low_edge.hpp).
class LowScope {
public:
    LowScope();
    ~LowScope();
    LowScope(const LowScope &) = delete;
    LowScope &operator=(const LowScope &) = delete;
};

// While one lives, draws keep to the screen's top left corner at any window shape, as the status board's own draws do.
class HudScope {
public:
    HudScope();
    ~HudScope();
    HudScope(const HudScope &) = delete;
    HudScope &operator=(const HudScope &) = delete;

private:
    struct Held;
    std::unique_ptr<Held> held_;
};

// How far the status board has slid in (0 to 1: the game's statusbar_rate; 1 with no floor).
float StatusBoardRate();
// The status board's life row for life of most, its frame's top left at (x, y), at scale of the game's size.
Box LifeRow(float x, float y, float scale, int life, int most);
// "2/5" in that row's own digits, on the line of its numbers and left of them, for the life row whose frame's top left is (x, y); before it the
// ball in its colour (0 red, 1 blue; none: no ball, the digits where they were). Answers the box each covered.
struct HitCountShown {
    Box  count, ball;
    bool sheet = false; // the ball is from Spheda's sheet, which the game has loaded while a course stands (else the status board's jewel)
};
HitCountShown HitCount(float x, float y, float scale, int hits, int par, std::optional<int> ball_color);
// CONST. The status board's ailment icons in a party row (mockup party-ailments): half the board's 24, half its step of 26, and where the
// board's own end (the drawn player's, dng_status.cpp DrawMainUnitStatusBord: from 74 down).
inline constexpr float kAilmentSize = 12.0f, kAilmentStep = 13.0f;
inline constexpr float kOwnAilmentsBottom = 98.0f;
// The icons of the ailments (the game's CHARA_STATUS bits) side by side in the board's order, the last one ending at right, their top at y.
// The box round them all; nothing drawn for none, or without the game's sheet. AilmentsWidth: how wide they are.
Box Ailments(float right, float y, unsigned ailments);
float AilmentsWidth(unsigned ailments);
// Each frame's end, whatever the game shows: of what the party's rows and arrows are drawn with (the letters' font, the faces' sheet, a town's life
// row and ailment icons, and, linked, each player's arrow), the next piece whose files the thread has read is entered (picture_files.hpp). From the
// program's first frames on, so before any place: no load and no frame somebody first shows in reads or decodes one (s9-pictures-ahead). What is
// not there yet is not drawn: Portrait, LifeRow and Ailments answer no box.
void PicturesStep(bool linked);
// Whether Text may draw the party's letters without opening the font's file in that frame.
bool LettersReady();
// CONST. A portrait's sizes, across, in the pixels of the mockup's frames (1280 by 960; four-players\index.md, "The ring round every
// portrait"): the face, the whole ring and the ring's thickness, whose inner edge lies a pixel over the face's.
enum class PortraitSize { Row, Box }; // (a party row's; a row's of the ready box)
struct PortraitPixels {
    float face, ring, thick;
};
inline constexpr PortraitPixels kPortraits[] = {{56.0f, 66.0f, 6.0f}, {40.0f, 48.0f, 5.0f}}; // by PortraitSize
// The frames' pixels to one of the HUD's places: the game's screen is 512 by 480 (mainloop.cpp: MG_SCREEN_MODE_512X480).
inline constexpr float kPixelsX = 1280.0f / 512.0f, kPixelsY = 960.0f / 480.0f;
// The box of a circle so many pixels across round (x, y), in the HUD's places; and a portrait's ring's, for the layouts' own checks.
constexpr Box RoundBox(float x, float y, float pixels) {
    return {x - pixels / kPixelsX / 2.0f, y - pixels / kPixelsY / 2.0f, pixels / kPixelsX, pixels / kPixelsY};
}
constexpr Box RingBox(float x, float y, PortraitSize size) {
    return RoundBox(x, y, kPortraits[static_cast<int>(size)].ring);
}
// The Character page's face of the game's character chr_no, its middle at (x, y), and the ring over its edge. Nothing drawn when the
// page's data is not there; the face alone when the ring's texture is not. Answers the box each covered.
struct PortraitShown {
    Box face, ring;
};
PortraitShown Portrait(float x, float y, PortraitSize size, int chr_no);
// The same of a player: its monster's own face once that is there (PicturesStep), else the page's.
PortraitShown Portrait(float x, float y, PortraitSize size, const PlayerFace &who);
// The frame being drawn, copied into the game's menu backdrop texture as its MenuCapture copies it (half size, smoothed).
void MenuBackdropFromFrame();
// The two sizes of a row's text: a name (the game's font at two thirds) and the words under it (at four fifths).
// (Message: the game's message windows' own; BoardHeading: at four fifths of the make board's rows', with their dark rim)
enum class TextSize { Name, Words, Message, BoardHeading };
// A line in the game's font from (x, y), in a colour, at fade of its full strength (1: all of it).
Box Text(float x, float y, const char *text, PlayerRgb colour, TextSize size, float fade = 1.0f);
// The width Text draws it at.
float TextWidth(const char *text, TextSize size);
// A number in the make board's own grey figures, as the board draws a row's "x4" (menudraw.cpp CommonBoardDraw: PrimDrawNumber2 on its texture
// "makebrd"), ending at right in the row whose top is row_top; inside the board's draw. Nothing without the board's texture. And how wide it is.
Box   BoardNumber(float right, float row_top, int number);
float BoardNumberWidth(int number);
// The floor map's arrow of a body, in the player's colour. Between PlayerColourIn and PlayerColourOut the game's own arrow
// and its lock-on's corners draw in that colour too.
void MapArrow(CActionChara *body, PlayerNo player);
void PlayerColourIn(PlayerNo player);
void PlayerColourOut();
// A lock-on's corners as they were drawn (CLockOnModel::Draw; mockup lock-on): the outer edges in sixteenths of the HUD's places, the
// colour they had and how strong (0x80: whole). Not drawn: off the screen, or the monster is not near the player this copy draws.
struct LockCorners {
    bool      drawn = false;
    int       left = 0, top = 0, right = 0, bottom = 0;
    PlayerRgb colour{0, 0, 0};
    int       strength = 0;
};
// The corners of a player who is locked on, whose actor is in (BesideViewPass), in its colour and fainter, so many steps outside the
// game's place. Never for one who is not locked on: the game draws the yellow diamond then, which is each player's own.
LockCorners BesideLockCorners(PlayerNo player, int step);
// Around the game's own draw of the lock-on: in this player's colour (nothing: the game's red). Out says what it drew.
void        OwnLockCornersIn(std::optional<PlayerNo> player);
LockCorners OwnLockCornersOut();
// The name of the place whose map the game numbers map_no, or "".
const char *PlaceTitle(int map_no);

// The main menu's place plate ("Palm Brinks") made narrow, a player's name on it, the two buttons that turn a page at its ends: over the Items
// page's top left (decision 166; mockup send-items, A1). Inside the menu's draw. Where it was drawn; nothing without the menu's pictures.
Box NamePlate(const char *name);

// The game's message window (CDC2Mes, its preset "general_2": a window that waits for no button) with text in it (its lines
// parted by line feeds), centred, its top at y.
Box MessageWindow(const char *text, int y);
// The game menu's message of its own over its rows (menumain.cpp CMenuInter::PushOk: its preset 10, in the middle of the screen), by its number.
Box MenuMessage(int message);
// The same window on a picture of its own, for a split screen's window, which has no game to draw it (pane_words.cpp): drawn inside the frame (false:
// not now), read between frames once that frame was rendered (false: not yet). RGBA as large as the window itself, its alpha 0xFF whole.
struct BoxPicture {
    std::uint32_t             width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};
std::string BoxPictureLook(); // what it depends on beside its text: this copy's size, and the buttons' look now
bool BoxPictureDraw(const char *text);
bool BoxPictureRead(BoxPicture &picture);
void BoxPictureRest(); // between frames, each: what it was drawn on goes a while after the read, and the next box may be drawn
// The game's small message (ClsMes as the floor's MsgTaskMan has its own, "You found ...": no window, letters with a black edge,
// centred at the foot of the screen), in an object of ours, up higher than the game's own line, at fade. Answers the line's box.
// Two may stand in one frame, each laid out once: our notice, and a fallen player's prompt.
enum class SmallUse : int { kNotice, kPrompt, kCount };
Box   SmallMessage(const char *text, int up, float fade, SmallUse use = SmallUse::kNotice);
float SmallMessageWidth(const char *text, SmallUse use = SmallUse::kNotice);
// How many units past the frame's side this copy's picture shows, where what belongs to a side then stands (low_edge.hpp SidesMove); else 0.
float PaneAside();
// The game's defeat message (message.luau show_defeat_message: the system message 60 + the fallen hero's chr_no, "<hero> was
// incapacitated.", in the event window's preset 4 and window mode 4), centred, its frame's top at y.
Box DefeatMessage(int chr_no, int y, const char *name = nullptr); // (name: who is no hero, in the hero's place in those words; English alone, else the hero's)
// The same window with a frame of a size of our own (a list's: the ready question's box), centred, its top at y: each line at its own place
// from the frame's corner, dim ones in the grey of what cannot be taken; the game's pointer before line `pointer` (below 0: none).
struct ListLine {
    std::string text;
    float       x = 0.0f, y = 0.0f;
    bool        dim = false;
};
// margin above 0: w is the least width, and the frame is as wide as its longest line needs with that much right of it.
Box ListWindow(float w, float h, int y, std::span<const ListLine> lines, int pointer, float margin = 0.0f);
// The game's YES/NO question (CDC2Mes, its preset "yesno") with text over its two choices, the pointer on choice
// (0: yes, 1: no), centred, its top at y.
Box Question(const char *text, int choice, int y);
// How many letters (spaces too, no line's end) the last Question's words were laid out as.
int QuestionLetters();
// The game menu's help window (MenuDCMsg[0], where MenuMainDraw puts a row's help line): the menu message numbered message
// (allmenu.mes, as the game numbers its rows' lines), or words of ours, their lines parted by line feeds.
void MenuHelp(int message);
void MenuHelp(const char *words);
// How wide the help window draws a line (its own measure), and the room it has for one.
float MenuHelpWidth(const char *line);
inline constexpr float kMenuHelpRoom = 240.0f; // (menucls1.cpp MsgPreset MENU_SCRIPT_MES_SYSTEM: 272 wide, 16 in at each side)
// The menu's help window as it stands: "msg:<n>" (the system message it shows) or "words:<its own text>".
std::string MenuHelpNow();
// The save screen's own window for what it has to tell, with a line of ours (menu_save.cpp Notice, without its button: no press goes on from it).
void SaveNotice(const char *words);
// Drawn as it ends, last of the place's frame: the game's own black over it while an arrival is held (ArrivalBlackSet, each frame: link HoldArrival), then its own fade in, as the
// game brings a place in (editloop.cpp EditInit's 30 frames).
struct ArrivalBlackOver {
    ArrivalBlackOver() = default;
    ArrivalBlackOver(const ArrivalBlackOver &) = delete;
    ArrivalBlackOver &operator=(const ArrivalBlackOver &) = delete;
    ~ArrivalBlackOver();
};
void ArrivalBlackSet(bool on);
// The game's system sounds a box of ours makes, as its menus make them.
enum class Se { Cursor, Decide, Cancel, Refused, Window, PutDown };
void Sound(Se sound);
// The quick change's banner (the port's change_logo strip) naming the game's character chr_no; below 0: no banner.
void HeroBanner(int chr_no);
// The status board's item and weapon panels' two staging images (TEX_DummyIcon1, 2; dng_status.cpp) filled for the game's
// character chr_no as the game fills them: its icon sheets entered (allitem.json, read into its own storage), the menu's own
// CopyActiveItemAndWeapon from the user data the globals hold, the sheets deleted. Nothing when the sheets cannot be read.
void StatusIcons(int chr_no);
// Told by the game's fill (CoopSeamActiveIconsCopied): when textures are the two staging images, notes they now hold chr_no's
// icons (true); any other textures, false.
bool StatusIconsCopied(mgCTexture *const *textures, int chr_no);
// The game's character whose icons the two staging images hold, as their last fill left them; -1 when not known.
int StatusIconsHero();

// The port's PC SETTINGS parts, as its Draw hands them for the frame (nullptr: not handed; nothing is drawn). Boxes are in
// the page's own units (the port's 512 by 480 layout of the page, before its view's scale).
using OptionsPlatePart = void (*)(int x, int y, int w, int h, bool lit);
using OptionsTextPart = void (*)(std::string text, int x, int y, int width, bool gold, int size);
using OptionsFillPart = void (*)(int x, int y, int w, int h, int alpha, int r, int g, int b);
void OptionsParts(OptionsPlatePart plate, OptionsTextPart text, OptionsFillPart fill);
// A tab or value plate (lit: the selected one's).
Box OptionsPlate(int x, int y, int w, int h, bool lit);
// A line of the page's text (gold or the page's grey), cut with "..." to width as the port cuts it.
Box OptionsText(const char *text, int x, int y, int width, bool gold, int size);
// A row drawn dimmed: the page's own ground laid half over it (the words fall to the dimmed grey, the selection's gold to its
// darker half: mockup 7, frame 03).
Box OptionsDim(int x, int y, int w, int h);

// The title menu's plates, drawn into TitleModeDraw's own sprite batch on the title atlas (its seam CoopSeamTitleMenuPlates,
// defined here, holds the batch while view's rows draw: TitleRowsPlates; outside it nothing is drawn), each with the shadow the
// game draws under its plates, at the menu's alpha (0 to 128), dimmed as the game dims Extras when it is shut. A game row:
// the atlas's cell of that row. Words: the port's blank plate (the Extras cell's frame, TitlePlatePieces) with the words in
// the lettering the port gives the game's own plates (DrawTitleLettering's), narrowed to fit as it narrows a long label.
enum class TitleGameRow { kNewGame, kContinue, kExtras, kOptions };
Box TitleGamePlate(float x, float y, TitleGameRow row, bool dim, float alpha);
Box TitleWordsPlate(float x, float y, const char *words, bool dim, float alpha);

// The Select Costume screen's parts (CMenuCostumeSel::Draw's sprites on its tile texture, the screen New Game opens), drawn
// while its draw seam (CoopSeamCostumeDraw, defined here) holds the screen for view's lobby (LobbyScreenDraw); outside it
// nothing is drawn. Each with the shadow the screen draws under its parts (4 right and down, black at 0x30), lit in the grey
// the screen gives its selected line (0xA4) or its own (0x80), dimmed in the title's dimmed grey.
//   CostumeTitle    the screen's title, at its place
//   LobbyTitle      the lobby's: the title's "Select", then the Character page's title "Character", as "Select Character"; on
//                   sheets that do not hold the two words there (another language's, a changed one) CostumeTitle, said once
//   CostumeTab      a line's tab, stretched to w (the plate of the screen's OK button, the tabs' own wood: its two ends and the
//                   texels after the first, which no language's lettering covers)
//   CostumeTabWord  a word on a tab, in the bold lettering of the game's own ("Hat", "Clothes"), in the middle, narrowed where it would reach the ends
//   CostumeTabLettering  for the rows: how many texels of that plate are a word's (0: plain wood; -1: no texture to read)
//   CostumeBar      a line's bar, stretched to (w, h)
//   CostumeArrows   the bar's two arrows at a scale, the left one's left edge at left and the right one's at right, pushed out by wave as
//                   the screen bobs them, their middle at middle_y
//   HeroModel*      a hero's model for each slot that shows it (below)
enum class Lit { kOwn, kSelected, kDim };
Box CostumeTitle();
struct LobbyTitleShown {
    Box         box;
    const char *words = ""; // the title drawn, for the rows: "Select Character", or "Select Costume" for the screen's own
};
LobbyTitleShown LobbyTitle();
Box CostumeTab(float x, float y, float w, float h, Lit lit);
Box CostumeTabWord(const Box &tab, const char *words, PlayerRgb colour, Lit lit);
int CostumeTabLettering();
Box CostumeBar(float x, float y, float w, float h, Lit lit);
Box CostumeArrows(float left, float right, float middle_y, float wave, float scale, Lit lit);
void CostumeArrowDown(float middle_x, float top, float scale, Lit lit); // (the right one, turned to point down)
Box CostumeFrame(const Box &box);                      // the bar's own edge round a dark ground: the hero's place
void ColourOutline(const Box &box, PlayerRgb colour); // round a chosen bar or tab, in its player's colour, a dark line inside it
// The heroes' models, every hero's loaded at once so that a slot changes hero with no load (the lobby's cards; DC1 coop_lobby_models).
// The screen loads Maximilian as it opens; each further hero is then loaded by the screen's own load into bodies and memory of ours.
//   HeroModelsForget  the screen opened again: its load made its own model anew, and ours are loaded again
//   HeroModelsLoad    once a key step: begins the next load when the screen's is done
//                      monsters: by character number, the monster one who is no hero stands as (kNoMonster: none), loaded after the heroes, first those in
//                      on_cards (character numbers), as the game's Badge Box loads one; the screen's own load is not in it, so it opens no later
//                      worn: by hero number, what each has on (kWornUnknown: as the game's record says); a hero loaded in other things is loaded again
//   HeroModelLoads    the screen's load of a hero begins (CoopSeamCostumeWorn): what it is loaded in
//   HeroModelReady    whether a hero's model can be drawn
//   HeroModel         draws the hero standing in the box, its feet at the box's foot, facing the player, in `light` of its
//                      own light (nothing until it is ready)
void HeroModelsForget();
void HeroModelsLoad(CMenuCostumeSel &screen, short *load_phase, std::span<const int, Character::kCount> monsters, std::span<const int> on_cards,
                    std::span<const WornItems, Character::kHeroes> worn);
void HeroModelLoads(int hero, const WornItems &worn);
bool HeroModelReady(int hero);
Box  HeroModel(int hero, const Box &box, float light);
//   HeroPart          the same, cut off at `cut`, the hero's thin outline with it, at any place of the window
//   HeroPoint         where parts of the hero's body are as it was drawn last, the middle between them: in shares of its height, right of its middle and up
//                     from its feet; nothing: it has none of them
struct HeroAim {
    float right = 0.0f, up = 0.0f;
};
Box                    HeroPart(int hero, const Box &box, const Box &cut, float light);
std::optional<HeroAim> HeroPoint(int hero, std::span<const char *const> parts);
// A slot changed hero: no frame is drawn between the last one's place and this one's.
void HeroModelsCut();
// The Select Costume screen as its draw found it: its mode (1 opening and loading, 0 taking keys, 2 ending), its load
// phase (4: the model loaded) and its load wait; -1 outside its draw.
struct CostumeState {
    int  mode = -1, phase = -1, wait = -1, chara = -1; // chara: the screen's, USER_CHARA_MAX or USER_CHARA_MONICA
    bool lobby = false; // (CostumeLast: the lobby drew it, not the game's own lines)
};
CostumeState CostumeNow();
// The same, as the screen's last draw found it, whether the lobby has it or not (the row's line after the lobby ends it).
CostumeState CostumeLast();
// What the window shows of the game's 2D space, from left to right (0 to 512 at 4:3, more at both sides of a wider one).
struct Across {
    float left = 0.0f, right = 0.0f;
};
Across ScreenAcross();

// The game menu's rows' lettering (the port letters the menu's six row words itself: menu_label.cpp, the Menu typeface in its
// first style, MenuLabelGeometryOf(Words)): words set as a row's are, the pen at pen_x and the baseline at base_y, at the
// menu's alpha (0 to 128), white when chosen as the game's own, dimmed in the grey the title dims a shut row's plate (mockup 6 frame 09, answer (b): the one part of
// the UI made rather than cut from the game). Drawn into a sprite batch of its own, as the menu draws each of its sprites.
Box MenuRowWords(float pen_x, float base_y, const char *words, bool dim, bool chosen, int alpha);
// The line under the last row (mockups/1228 1): the menu's own picture's line under its fourth row, that picture's pixels again lower down with
// their edges faded into it, to its ring. It goes with the picture as the menu opens and closes.
Box MenuRowLine();

inline constexpr PlayerRgb kWhite{255, 255, 255};
// The grey of the game's own menu words, in its bars and its lines alike, as its menu font has it (CMenuFont's own colour: 213, 211, 207).
PlayerRgb MenuGrey();
// CONST. The grey of a list's row that says nothing yet (mockup 4, frame 05).
inline constexpr PlayerRgb kGrey{150, 150, 150};
// CONST. The grey the title draws a shut row's words in (Extras dimmed: 122, measured for mockup 6 frame 06b).
inline constexpr PlayerRgb kDimWords{122, 122, 122};
// CONST. A pick's words in the lobby's lines (DC1 coop_lobby_draw.ipp: its card and its rows, the pick in yellow).
inline constexpr PlayerRgb kPicked{255, 230, 80};

} // namespace coop::ui
