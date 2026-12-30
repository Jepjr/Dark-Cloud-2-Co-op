// view.hpp: the view module's own face (camera.cpp, menu.cpp) and the one setting a test may give it. Jep, 2026-12-08.
#pragma once

#include <functional>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/players.hpp"
#include "coop/players/way_price.hpp"
#include "coop/view/ui_native.hpp"

class CCameraControl;
class CScene;
class ClsMes;

class CMenuCostumeSel;
class CMenuInter;
class CNameRegiMenu;
class mgCMemory;

namespace coop {

// The player this copy draws: its camera, HUD, menus and pause (the lowest member of the place seated on this PC, until split
// screen gives every seated player a view). Nothing: no member is seated here.
// The role's type compares with no player and no other role (player_types.hpp): ask ViewPlayer or IsView.
std::optional<ViewNo>   View();
std::optional<PlayerNo> ViewPlayer(); // the same, as a player to draw for
bool                    IsView(PlayerNo player);
unsigned                TownMarksDrawn(); // whose mark the town's last draw put over them, a bit by row (a test's)
// The copy's start, after players': view's lines of the record registry (players\records.hpp), in their one order.
void ViewStart();
// Their functions: a leaving player's menu and pause on this copy are nobody's, and at a place's start no player's are open
// (menu.cpp); the town's HUD part holds no player in (hud.cpp).
void LeaveOwnMenu(PlayerNo player);
// Round each step pass of a builder's (players SetBuilderLooks, given at ViewStart; georama.cpp).
void BuilderLooksIn(PlayerNo player);
void BuilderLooksOut();
void ResetOwnMenu(PlayerNo player);
void OwnMenuPut(PlayerNo player); // (another copy's state is in: which event's menu was left here is of the world before)
void ResetSaveHere(); // (this copy's side of an event's save screen: the record registry's line)
// The player whose menu the game's menu on this copy is (menu.cpp), or nothing: no player's (the title, the plain game).
std::optional<PlayerNo> MenuOwner();
bool                    PanelRests(); // the quick-loadout panel's routine runs under a window of its player's own: not to be used (menu.cpp)
bool                    OwnSaveWaits(); // this copy's player has said yes to its own save, and a friend's talk is half done (menu.cpp CoopSeamSaveYes)
// The floor's status bar (BattleAreaScene's four values) is the world's: its events slide it, every copy's step reads it. Kept from
// the begin of a part of one player's menu to its end, where it is put back as it was (menu.cpp; DCO2-NEW-coop-s12-status-bar-own):
// what the game's lines write for that player stays that player's. Off a floor nothing is kept.
class WorldStatusBar {
public:
    WorldStatusBar();
    ~WorldStatusBar();
    WorldStatusBar(const WorldStatusBar &) = delete;
    WorldStatusBar &operator=(const WorldStatusBar &) = delete;

private:
    bool        kept_ = false;
    signed char show_ = 0, show_old_ = 0;
    float       rate_ = 0.0f, speed_ = 0.0f;
};
// This copy's own menu's work storage (menu.cpp OwnMenuWork; DCO2-NEW-coop-s7-menu-workbuf), as a row reads it while the menu
// is open: own, its stack is a block of the menu's own; apart, that stack lies outside the place's read buffer (the world's load
// target); world_writes, the world's frames beside it since its open that changed its bytes (counted only while a row watches:
// WatchOwnMenuWork); manual_topics, the manual's movie topics it started since its open.
struct OwnMenuWorkSeen {
    bool      own = false;
    bool      apart = false;
    long long world_writes = 0;
    long long manual_topics = 0;
};
void WatchOwnMenuWork(bool watch);
OwnMenuWorkSeen OwnMenuWorkNow();
void ResetTownHud(PlayerNo player);
// The hero trade's boxes (trade.cpp; mockup 3). TradeBoxesFrame: once a frame, each seated player's box keys (the asked's
// YES/NO, the asker's cancel) from its seat's real read, and the sounds of what happened. TradeBoxesDraw: the view's
// player's box, over the HUD (shown: the game shows its own HUD here now). TradeRequest: a member's menu request the game's
// own block just made is a quick change: to a hero another player plays, the ask is made; to one nobody else plays, the
// player's own change is made the step's (trade::Changes, run on every copy between two ticks); true: no menu opens.
// QuestionsFrame: the frame's one call for the windows that ask: each one's frame, then each seated player's one "asked" value
// (PlayerOwnRow.asked: it holds the player as its pause does); a new window that asks adds its own there.
// EndOwnMenu (menu.cpp): the game's menu open on this copy ends by the loop's own close block.
const char *CharacterName(Character character); // (a character's short name, for every box that names one: trade.cpp)
void ResetTradeBox(PlayerNo player); // (the record registry's line for the boxes)
// CONST. A question's top in the middle of the screen, one place for every question (SD 141); and the half second (in 60ths, as
// mgFrameRate counts) in which a box that came up takes no key: a press on its way then counts for nothing, and a button held from before
// or pressed in it only once let go (DC1 coop_worlds.cpp kAnswerGrace).
inline constexpr int kQuestionTop = 200;
inline constexpr int kAnswerGrace = 30;
// The ready question of a story scene (ready_box.cpp; mockup 4, frames 05 to 07; the question itself: sync-story). ReadyBoxesFrame: once
// a frame, each seated player's keys on its own box. ReadyBoxesDraw: the view's player's, where the trade's are drawn.
void ResetReadyBox(PlayerNo player);
void ReadyBoxesFrame();
void ReadyBoxesDraw();
// What this copy's last frame drew of them, for the rows' numbers.
struct ReadyShown {
    long        frames = 0;       // frames that drew one
    bool        box = false;      // the last HUD frame drew the starter's box
    bool        question = false; // ... an asked player's question
    bool        start_now = false; // the box offers Start now
    int         choice = -1;      // the pointer: the box 0 start now, 1 cancel; the question 0 yes, 1 no
    float       x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    int         letters = 0;      // the question's words as laid out: how many letters
    std::string text;             // the question's words, or the box's rows: "<player> <name>: <answer>", parted by "/"
    int         gave_way = 0;     // the game's own windows not drawn, as they would have covered it (counted a frame each)
    std::string rings;            // the box's rows' rings: "<player>@<x>,<y>,<w>,<h>" (w 0: not drawn), parted by "/"
};
const ReadyShown &ReadyBoxShown();
// A window of the place's scene is about to be drawn: whether it gives way to the box or the question this frame drew (talk_words.cpp).
bool ReadyBoxHides(const ClsMes *mes);
// A test's word: the box draws each asked player's row so many times, so two copies can show it as it is with more players.
void SetReadyBoxRows(int each);
// The floor list's window of a pick held for a floor's call (ready_box.cpp CoopSeamSealPickDrawn; mockup limited-floor frame 01): its words
// (empty: none in the last list frame), its box, and how many frames drew one.
struct FloorWaitShown {
    long        frames = 0;
    std::string text;
    float       x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
const FloorWaitShown &FloorWaitDrawn();
void OwnListOver(); // this copy's own menu ended: its world map's list waits for no pick (menu.cpp CloseMenu)
// "Come along?" (along_box.cpp; mockup 4, frames 01, 03, 04). AskAlong: between two steps, as the link parts a player who took a floor's way
// out from those who stay (link_leave.ipp), each of this copy's players on that floor is asked, its YES being that act (players AlongAct;
// nothing: nobody is asked). AlongBoxesFrame: once a frame, each seated player's keys on its own question. AlongBoxesDraw: the view's
// player's, where the trade's are drawn. ResetAlongBox: the registry's line (a new floor closes it).
void AskAlong(PlayerNo from, const std::optional<PlayerAct> &act);
void AlongBoxesFrame();
void AlongBoxesDraw(bool shown);
void ResetAlongBox(PlayerNo player);
struct AlongShown {
    long        frames = 0;       // frames that drew one
    bool        question = false; // the last HUD frame drew the question
    int         choice = -1;      // its pointer: 0 yes, 1 no
    float       x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    std::string text;
};
const AlongShown &AlongBoxShown();
// The items between two players (items_page.cpp; mockup send-items, A). ItemsBetweenFrame: once a frame, each seated player's question, the ends of
// what it gave and asked, the landings its copy asks. ItemsBetweenDraw: the view's player's question. The two resets: the registry's lines.
void ItemsBetweenFrame();
void ItemsBetweenDraw(bool shown);
void ResetItemsBetween(PlayerNo player);
void ItemsBetweenPut(PlayerNo player); // (another copy's state is in: its last landing is no news here)
void ResetItemPage();
struct ItemsShown {
    bool        question = false;
    std::string text;
};
const ItemsShown &ItemsBetweenShown();
// A fallen player's own box and the question beside one (down_box.cpp; mockup downs, frames 01, 01b, 02; decision 161). DownBoxesFrame:
// once a frame, each seated player's keys on its own box or question. DownBoxesDraw: the view's player's, where the trade's are drawn.
// ResetDownBox: the registry's line (a new floor closes them).
void DownBoxesFrame();
void DownBoxesDraw(bool shown);
void ResetDownBox(PlayerNo player);
void ResetCallsHeard(PlayerNo player); // (the calls for help this copy heard of the player: the session's)
struct DownShown {
    long        frames = 0;        // frames that drew one
    bool        box = false;       // the last HUD frame drew the fallen player's box
    bool        question = false;  // ... the question beside a fallen one
    int         choice = -1;       // its pointer: the box 0 Leave, 1 Escape Powder, 2 Priest Bruno; the question 0 yes, 1 no
    bool        escape_dim = false; // the box's Escape Powder row dimmed (none in the bag)
    bool        bruno = false;     // the box's third choice stands (frame 03)
    float       x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;           // the choices' window, or the question
    float       dx = 0.0f, dy = 0.0f, dw = 0.0f, dh = 0.0f;       // the defeat message's window
    float       px = 0.0f, py = 0.0f, pw = 0.0f, ph = 0.0f;       // the help prompt's line
    std::string text;              // the defeat message's words, or the question's
};
const DownShown &DownBoxShown();
// The face a player's row shows (party_rows.cpp): the person it plays, or the picture for a second player of one person.
int FaceOf(PlayerNo player);
// ... and the monster it stands in the world as, whose own face is shown once it is there (kNoMonster: a hero, by its face above).
struct PlayerFace {
    int chr_no = -1;
    int monster = kNoMonster;
};
PlayerFace FaceNow(PlayerNo player);
// A copy's own part (own_part.cpp): a pass of one member for a routine of that player's own on this copy alone (its menu's
// open, keys, draw and close, its quick-loadout panel), begun as players' BeginOwnPass: inside it the game's own statics the
// part keeps for itself (CoopSeamOwnStatic) hold the player's own values, and what it asks of the world (the menu's refresh)
// becomes the player's ask (players PlayerAsks). False as BeginOwnPass. ResetOwnPart: the record registry's line.
bool BeginOwnPart(PlayerNo player);
void EndOwnPart();
// The own-write guard (own_part.cpp, DC2_OWN_GUARD): a span of this copy's own code for a player (its own part, its pause's
// frame), begun and ended by its site's name; every field the step sums is compared at its end, and a change is said with its
// part and field. Off without the setting.
void OwnGuardBegin(PlayerNo player, const char *site);
void OwnGuardEnd(const char *site);
void DrawGuard(bool begins); // ... over this copy's draw of the world (testhooks moment.cpp hands it to state's WatchDraws)
void ResetOwnPart(PlayerNo player);
void OwnStacksIn(PlayerNo player); // (round a player's own part on a floor: the scene's stacks 4 and 5 are its menu's own: own_stacks.cpp)
void OwnStacksOut();
void ResetOwnReads(PlayerNo player); // (a player's own read queue: the record registry's line)
// The world's values of the game's statics an own part keeps for itself (CoopSeamOwnStatic: MenuMainKey's refresh_cnt, MenuSeiton's sort_top_type), as an
// anchor carries them (link's part of it, s7-drop-hold): their bytes in one order, OwnStaticsWorldBytes long, and taken from an
// anchor (a static not handed in yet takes its value at its first hand-in).
std::size_t                OwnStaticsWorldBytes();
std::vector<unsigned char> OwnStaticsWorld();
void                       TakeOwnStaticsWorld(const unsigned char *bytes);
void                       ResetOwnStaticsPending(); // an anchor's values not handed in yet let go (the link's open and close)
// A player's own menu's acts on its items (acts_view.cpp; players acts.cpp runs them; DCO2-NEW-coop-s7-own-menu-acts).
// The act to the player's own row, handed to a tick with its input as its refresh is (false: no room left, said once).
bool AskAct(PlayerNo player, const PlayerAct &act);
void ActRoomForTest(int most); // (a row's: as if a player's row held that many acts at most)
// Whether acts the player asked for on this copy have not all run yet.
bool ActsPending(PlayerNo player);
// The player whose own menu's part runs now, its acts the world's (own_part.cpp); nothing: the game's own menu, or no part.
std::optional<PlayerNo> ActOwner();
// A builder's own parts menu (georama.cpp; s9-georama-parts-menu). OpenPartsMenu (menu.cpp): the record of the player this copy draws asks
// its menu and none is open here: it is this copy's one menu from now (true). PartsAnswer: the act its close answers with, from its
// MenuArg (closed false: a menu ended from outside, nothing in hand). PartsShownIn, Out, End: around each part of it, the town's own
// model it shows has the menu's place, and the world's again after; at its end it is forgotten (ResetPartsShown: the record registry's line).
bool      OpenPartsMenu();
PlayerAct PartsAnswer(bool closed);
void      PartsShownIn();
void      PartsShownOut();
void      PartsShownEnd();
void      ResetPartsShown(PlayerNo player);
// The parts in hand this copy's last town draw ran the game's own draw of (georama.cpp CoopSeamTownEditHands; s9-georama-walkers-hands):
// whose, which part, where its cursor held it, and whether it was the drawn player's own. For a row: what was drawn, by numbers.
struct HandDrawn {
    PlayerNo player;
    int      part = -1;
    float    x = 0.0f, z = 0.0f;
    bool     own = false;
};
const std::vector<HandDrawn> &HandsDrawn();
// One more act of its menu's on its way, told another way (its pictures: own_part.cpp): the view holds till as many have run.
void CountAct(PlayerNo player);
// A row's: from the player's next part with its menu open, that menu throws the album's picture in the place away (DeletePhotoData, the line
// its question's answer runs: inventmn.cpp INVENT_ASK_DELETE).
void PictureOutForTest(int player, int place);
// The times the world's result differed from the player's menu's view on this copy when its acts had run (the world's stood).
int ActsWorldWon(PlayerNo player);
// An act its menu made that names a place no act names: said once (its menu's view alone).
void SayUnnamedAct(PlayerNo player, const char *what);
// The menu's own view of the world on this copy while its acts are on their way (the overlay), around a part of the player's
// own (inside its own pass): Begin keeps the world's bytes and lays the view over them (or, every act run, drops it: the
// world's result wins); End takes what the part left as the view while acts are on their way (else a write is said once: no
// act carries it) and puts the world back. ResetActsView, ResetViewPart: the record registry's lines.
void BeginActsView(PlayerNo player);
void EndActsView();
// A player's own aquarium menu (own_aqua.cpp; s9-aquarium-acts), inside the acts' view of each of its parts: its shown fish's health over
// the world's, and out again; as its menu closes, the last of it told. ResetOwnAqua: the record registry's line.
void BeginOwnAqua(PlayerNo player);
void EndOwnAqua(PlayerNo player);
void CloseOwnAqua(PlayerNo player);
void ResetOwnAqua(PlayerNo player);
// A player's own fishing rod's points page (rod_points.cpp; s10-rod-points), inside the acts' view of each of its parts: what the page changed so
// far on the rod, and off it again. ResetOwnRod: the record registry's line.
void BeginOwnRod(PlayerNo player);
void EndOwnRod(PlayerNo player);
void ResetOwnRod(PlayerNo player);
// A player's own inventions page (own_invent.cpp; s10-inventions): its acts asked, as its seams do (a row's hook too); as its menu closes, a
// making cut off in its effect is not waited for. ResetOwnInvent: the record registry's line.
void AskIdea(PlayerNo player, int idea);
void AskInvention(PlayerNo player, int card, int item_no);
void AskMaking(PlayerNo player, const MakeNote &note);
void CloseOwnInvent(PlayerNo player);
void ResetOwnInvent(PlayerNo player);
void ResetOwnHouse(PlayerNo player); // (own_house.cpp) the record registry's line
void OwnShopOpens(PlayerNo player); // (own_shop.cpp) its shop's page opens here: what was refused before it is not said on it. Also the record registry's line.
void ResetRodPage(); // the Bait board on an Item page (rod_page.cpp): the record registry's line
void ResetActsView(PlayerNo player);
// The price of the way out picked in a player's own menu (own_writes.cpp; players way_price.hpp): held from the menu's YES, put into the
// act that asks the way (AskAct), dropped as the menu ends any other way (ResetOwnFade). While it is held the menu shows it as paid.
void HoldWayPrice(PlayerNo player, WayPrice price);
// A way out picked in this copy's own menu, asked as its fade begins (menu.cpp; players way_ahead.hpp): the numbers its close will have. One not asked so
// is asked by the close. WayFades: that menu is open still, or the loop just run was its frame alone.
void AskWayAhead(int loop, int map, int floor);
bool WayFades(PlayerNo player);
bool WayPriceHeld(PlayerNo player);
void PutWayPrice(PlayerNo player, PlayerAct &act);
void EndWayPrice(PlayerNo player); // (also the record registry's line)
void ActsViewPut(PlayerNo player); // (another copy's state is in: its count of the acts run is not the one this copy's menus counted on)
void ResetViewPart(PlayerNo player);
void ResetMenuPlaces(PlayerNo player); // (own_part.cpp: where the player's own menus were left) the record registry's line
// MenuDataSwap's run on this copy (its seams at its top and its end): a GameDataSwap inside it is its act's, not one of its own.
void MenuSwapBegin();
void MenuSwapEnd();
bool InMenuSwap();
void ResetMenuSwap(PlayerNo player);
// A player's own effects on this copy (own_effects.cpp): inside a part of its own the floor's effect manager holds the
// player's own list and heap in place of the world's (what its menu makes and steps there, the item use's sparkle, is its
// own, never stepped by the world); End puts the world's back, ending the player's own when its menu is shut.
void BeginOwnEffects(PlayerNo player);
void EndOwnEffects();
void ResetOwnEffects(PlayerNo player);
void ResetEffectsPart(PlayerNo player);
// What a copy hears of a player's own things (own_sound.cpp; DCO2-NEW-coop-s7-sound-owner): inside a part of its own the
// scene's music volume holds the player's own (its menu's fades and put-backs), which this copy hears as a scale over the
// world's, and its streams are its own channel; End puts the world's back. DropOwnMusic: its menu closed (menu.cpp).
// HeardMusicScale: the scale this copy plays the world's music at now (1: as the world sets it).
void BeginOwnSound(PlayerNo player);
void EndOwnSound();
void DropOwnMusic(PlayerNo player);
void OwnMenuSong(PlayerNo player); // the menu it opens now plays a song of its own: heard here in place of the world's until it closes
void ResetOwnMusic(PlayerNo player);
void ResetMusicPart(PlayerNo player);
void ResetSoundPart(PlayerNo player);
float HeardMusicScale();
// The volume this copy's mixer plays the music's port at now (256 whole; -1: no music port), the music row's.
int PlayedMusicVolume();
// The menu sounds of the system set played in each player's passes on this copy: played here (its seat is here) or left out (own_sound.cpp).
struct PassSoundsSeen {
    long played = 0;
    long left = 0;
    int  last_se = -1;
};
PassSoundsSeen PassSoundsOf(PlayerNo player);
// A fallen player's call for help as this copy hears it (own_sound.cpp; DC1 HelpCallSound): its hero's own hurt voice, once, at the bank's
// own volume wherever it lies, when this copy seats a player on its floor other than the caller.
// From another place that bank is not loaded here (it comes with a hero's body): the game's own window sound, on this copy.
void HelpVoice(PlayerNo caller);
// Inside its life the sounds are a window's of ours, on this copy alone: no other copy of the output makes them (own_sound.cpp).
struct OwnUiSound {
    OwnUiSound();
    ~OwnUiSound();
    OwnUiSound(const OwnUiSound &) = delete;
    OwnUiSound &operator=(const OwnUiSound &) = delete;
};
// A player's own screen fade on this copy (own_effects.cpp): inside a part of its own the scene's fade is the player's own in
// place of the world's (what its menu fades and steps is its own, never read by the world's step); End puts the world's back,
// ending the player's own when its menu is shut, unless what the part set going still runs: then it is left running outside
// the menu, the player's until it ends (DC1 DCO-223), stepped and drawn by StepLeftFades and DrawLeftFade. ResetOwnFade: its
// fade clear (a menu's close; the registry's line). A fade begins as the world's as it stands (a menu, as the game's menu
// finds the screen) or clear (a camera's cross-fade, over whatever the world's shows).
// Begin returns the swap it made (none when a fade is already in: an enclosing part's, which stays), and End takes
// it: it puts back only what its own Begin swapped, and refuses, logged, a swap that is not the one in.
struct OwnFadeSwap {
    std::optional<PlayerNo> player;
};
enum class OwnFadeFrom { kWorld, kClear };
[[nodiscard]] OwnFadeSwap BeginOwnFade(PlayerNo player, OwnFadeFrom from = OwnFadeFrom::kWorld);
void EndOwnFade(OwnFadeSwap swap);
void ResetOwnFade(PlayerNo player);
void ResetShotDraw(); // shot.cpp: no floor draw is under way
// What this copy's last draw of the floor did with a Spheda shot: none runs, its player's screen shown, or its screen left out.
enum class ShotShown : unsigned char { kNone, kShown, kLeftOut };
ShotShown ShotShownHere();
void StepLeftFades();
void DrawLeftFade(PlayerNo player);
// The fades as a row reads them (testhooks), outside every part: the world's (the scene's) and the player's own on this copy.
struct FadesSeen {
    int  world_mode = 0; // effectlist.hpp FadeMode: -1 out, 0 none, 1 in
    int  world_end = 0;
    bool own = false; // the player's own fade runs (begun at its menu's first part)
    int  own_mode = 0;
    int  moved = 0; // the parts since its menu opened that faded or stepped the player's own (a page's fade, in one frame)
    bool  left = false; // it runs outside a menu (a camera's cross-fade), the player's until it ends
    float own_alpha = 0.0f;
    int   drawn = 0; // the frames its left fade was drawn over this copy's screen (DrawLeftFade)
};
FadesSeen SeeFades(PlayerNo player);
void ResetFadePart(PlayerNo player);
void TradeBoxesFrame();
void QuestionsFrame();
// boxes.cpp: the one way a box of ours comes up, or stays up: wanted, and its player free for it (players free.hpp BoxFree). Whether it is up.
bool BoxComesUp(PlayerNo player, Question asks, BoxOnScreen &box, bool wanted);
void TradeBoxesDraw(bool shown);
bool TradeRequest(PlayerNo player, HeroId wants);
// Whether the request block that just ran asked for a quick change (the hidden menu the game's change runs in). A quick change
// is the Roster's (each player a different hero), so it is the step's even while every member is held (menu.cpp).
std::optional<HeroId> TownChangeAsked();
// The floor's request pass of a member takes a quick change for the trade (TakeChange(true) before the game's request block,
// ChangeTaken after it: the hero or form the block answered, its own change lines not run; CoopSeamDngChangeOpen).
void TakeChange(bool taking);
std::optional<HeroId> ChangeTaken();
void EndOwnMenu(void (*close)());
// EndOwnMenu is asked before a hero change, and leaves the menu open where the change is another player's (menu.cpp, players menu_aside.ipp);
// this one shuts it whatever comes.
void ShutOwnMenu(void (*close)());
// The start of a view: the players' module gets what puts the open menu by.
void OwnMenuStart();
// An area's mode ends from outside its loop (link CoopSeamModeLeave: the session over, a return): the player's own menu open on
// this copy ends with it, by the game's own exit (menu.cpp).
void EndOwnMenuWithMode();
// A floor's loop ends by a player's way out (players FloorLeft): this copy's own menu and pause end with it, by the game's own exit (menu.cpp).
void EndOwnMenuWithFloor();
// This copy's own menu and pause ended between two frames, whatever the place (another copy's state is put: link_state.ipp).
void EndOwnMenuHere();
// Run by this copy's loop at its next hero change block, with the block's own pieces, until it says true (a return's bodies: players
// LoadBodiesAsGiver); null: not any more.
void LoadAtHeroChange(std::function<bool(const HeroChange &)> load);
// The frame unit beside a menu (plan.md 2.1, K10): while this copy's menu runs at its own pace the game's loop runs the world
// once in each of the world's own frames. TakeMenuOnlyFrame: the loop just run was the menu's frame alone, the world not
// stepped in it (said once: the next ask says false until another). WorldFrameRate: the world's own rate (mgFrameRate as the
// world runs it, the menu's own pace aside). The link counts the lockstep's frames by both.
bool TakeMenuOnlyFrame();
int  WorldFrameRate();
// A copy behind its group (s7-loads: out of a load, the frames the group took meanwhile to take at once, B3's replay to live):
// its frames run without the clock's wait while it is behind, at the game's own pace again once it is not (the clock as it was).
// The step never asks (replaylint): only this copy's pace.
void PaceBehind(bool behind);
// One frame's clock wait given up: true till the next frame begins, false there. The frame is drawn and shown as any other; the clock counts on from
// where it is told false. Nothing for a copy whose clock is unbounded, or that is behind its group (it has no waits).
void PaceFree(bool free);
// DC1's NetplayCatchingUp, its one question for a join, a held copy and a load alike: such a copy's frames are not drawn either
// (ui_native.cpp CoopSeamFrameList). PaceFrame: one more frame ended while it is behind, rendered all the same or not.
// PaceDrawn: how many of them were rendered since it fell behind (the link's line; output only).
bool PacedBehind();
void PaceFrame(bool rendered);
int  PaceDrawn();
// Whether this copy's frames run on the real-time clock (not unbounded: a headless copy's own, or one behind its group): only
// then do they start at a time, against its group's inputs (session pace.hpp).
bool PaceOnClock();
// This copy's frame clock moves to where its group's inputs came (s7-pacing; session pace.hpp ClockPhase says when): called right
// after the lockstep's wait, it holds `margin_ms` more and then re-anchors the clock there, its count kept (the platform's
// ClockSetTickRate at its own rate), so the frame that waited ends a whole frame later and the next ones start as late against
// their inputs. The picture holds once by the margin alone: a frame's picture is published before its clock's wait (the port's
// mgEndFrame: PresentPublishTick, then PresentWaitFrame), and the waiting copy's pictures came a frame apart, with its inputs,
// so the moved frame's comes 33.3 ms + the margin after the last (41.3 ms, under the 50 ms bar of a frame gap; the row's after-
// start gap check). Nothing on a clock not on real time. Only this copy's pace: the step never asks (replaylint).
void PaceMove(long long margin_ms);
// How long those moves held this copy in all, its sleeps' late waking in it (a test row's gap line asks).
long long PaceMovedUs();
// This copy's sound in linked play (sound_out.cpp; state/step_time.hpp), output only. SoundOutStart (the link's open): the
// platform stops rendering the mixer (its tick hook, the device's thread) and this copy's device, if it plays, plays a ring.
// SoundOutPush: what a step tick rendered, into the ring. SoundOutEnd (the close): the audio as before the open.
void SoundOutStart();
void SoundOutPush(const float *samples, int frames);
void SoundOutEnd();
// What this copy says of itself to the other copies of its output (sound_share.cpp), true whenever it sounds: SoundShareFrame at every
// frame's end, whatever loop drew it (the title's, a floor's, a pause's, a movie's: testhooks CoopSeamFrameEnd); SoundShareLoads as a
// linked copy's load starts and ends (link's: no frame renders its sound meanwhile); SoundShareModeOver between two modes (a town, a
// floor, the title), where the old one's sound is over: the word of the place, and of a session that ended in it, goes with it; a linked
// load's copy stays its player's (split WordAtModeEnd).
void SoundShareFrame();
void SoundShareLoads(bool loading);
void SoundShareModeOver();
// What this copy's last frame drew of the trade's boxes, for the rows' numbers.
struct TradeShown {
    long     frames = 0;        // frames that drew a box
    bool     waiting = false;   // the last HUD frame drew the asker's waiting box
    bool     question = false;  // ... the asked's question
    int      choice = -1;       // the question's pointer (0 yes, 1 no)
    float    x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f; // the box drawn (w 0: none)
    char     text[160]{};      // (two profile names and two heroes' at most)
    long     refused_sounds = 0; // refusal sounds this copy played
    long     banners = 0;        // banners this copy showed
    int      banner_chr = -1;
};
const TradeShown &TradeBoxesShown();
// A test's choice of that player (a row that needs another seated player's view on a one-view copy); nothing: the rule above.
void SetViewChoice(std::optional<PlayerNo> player);
// Around a put of another copy's state (state\snapshot.hpp): this copy's view statics are taken out of the globals before it and
// put back in after, so they stay its own (its cameras are in its own rows and go back in at their next pass).
void KeepOwnView();
void OwnViewBack();
// A member of the place seated on this PC.
bool SeatedMember(PlayerNo player);
// Around a player's pass over its own view: In puts the player's image of the camera object and its view statics in, Out
// takes what the pass left; OfView puts the view's back after the passes. Nothing for no player or no camera. Between passes
// the view statics hold the view's values, and what code outside a pass writes there is the view's (In takes it first).
void CameraIn(std::optional<PlayerNo> player, CCameraControl *camera);
void OwnAngleBack(std::optional<PlayerNo> player, CCameraControl *camera); // (the angle the block turned it to, kept as its own)
void CameraOut(std::optional<PlayerNo> player, CCameraControl *camera);
void CameraOfView(CCameraControl *camera);
// Around every step pass of the player's (players SetPassStatics, given at ViewStart): In puts its view statics in, Out takes
// them and puts the view's back.
void ViewStaticsIn(PlayerNo player);
void ViewStaticsOut(PlayerNo player);
// The player's own camera behind its body at once, on the copy that seats it (players CameraBehind, given with them).
void ViewCameraBehind(PlayerNo player, const float *pos, float yaw);
// The town's control camera (its active camera when it is one), or nullptr.
CCameraControl *TownControlCamera(CScene *scene);


// Whether any player but this one is joined: alone, nothing of ours is drawn, and the map's arrow and the lock-on stay the game's
// (party_rows.cpp).
bool NotAlone(PlayerNo view);

// Who has locked on to what (lock_on.cpp; mockup lock-on): the corners this copy's last HUD drew, by the player they are of.
struct LockOnShown {
    std::optional<PlayerNo> view; // whose screen it was; nothing: that HUD drew no lock-on (hidden, the plain game)
    struct Of {
        int             monster = -1; // the scene slot it is locked on to; -1: not locked on, or nothing drawn for it
        int             step = 0;     // how many players' corners are inside its own
        ui::LockCorners corners;
    };
    Of of[kMaxPlayers];
};
const LockOnShown &LockOnsShown();
void               LockOnsBegin(); // (the HUD's draw begins: hud.cpp)

// The party rows (party_rows.cpp; mockup 5): what this copy's last frame drew of them, in the HUD's own places, for the rows'
// numbers (anything drawn is checked by numbers logged per frame). A row: the player it is of, its boxes (w 0: not drawn),
// whether it showed a life row or a place, and what it said.
struct PartyBox {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
struct PartyRowShown {
    bool     drawn = false;
    PartyBox face, ring, name, life, place;
    int      face_chr = -1;     // the game's character whose face it is
    int      hp = 0, hp_max = 0;
    char     name_text[PlayerUserData::kProfileBytes + 1]{}; // (a profile's name, or "Player <n>"; a notice's words in its place)
    char     place_text[64]{};
    unsigned ailments = 0;      // the ailments whose icons it showed (the game's CHARA_STATUS bits), and the box round them all
    PartyBox ailments_at;
    PartyBox hits, ball;               // its Spheda count and the ball before it
    int      hits_used = 0, hits_par = 0, ball_color = -1; // (-1: no ball drawn)
    bool     ball_sheet = false;       // the ball is Spheda's own
};
struct PartyShown {
    long          asked = 0;                // frames the game's HUD asked for the rows (drawn or none to draw)
    long          frames = 0;               // frames that drew at least one row
    long          arrow_frames = 0;         // frames that drew the floor map's arrows
    std::optional<PlayerNo> view;           // whose screen the last one was
    PartyRowShown rows[kMaxPlayers];        // by player row
    bool          arrow[kMaxPlayers]{};     // whose arrows the last map draw showed
};
const PartyShown &PartyRowsShown();
// Each frame's end (every loop's, the title's too): the party rows' pictures, a piece as its files are read (ui_native.hpp PicturesStep).
void PartyPicturesFrame();
// A split screen's pane (pane_words.cpp): the boxes its window shows when this game stands still or is gone, drawn ahead where the rows are drawn
// (Draw) and given to the window at the frame's end (Frame: CoopSeamFrameEnd; while a frame is recorded nothing can be read).
void PaneWordsDraw();
void PaneWordsFrame();
// A test's word for where a player is (the apart branch: one copy holds every player in one place): the kind of place and
// its map, or nothing: where the players module says.
void SetPartyPlaceChoice(PlayerNo player, std::optional<PlayerPlace> place);

// The Co-op page of PC SETTINGS (settings_page.cpp; mockup 7): what this copy's last frame of the open page drew of ours, in
// the page's own units (the port's layout, 512 by 480 before its view's scale), for the rows' numbers.
inline constexpr int kSettingsTabs = 7;  // the port's six and Co-op
inline constexpr int kSettingsRowsMost = 8; // the port's kVisibleRows
struct SettingsBox {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
struct SettingsShown {
    long        frames = 0;                    // frames that drew the open page
    bool        coop = false;                  // the last one showed the Co-op page
    int         lit = -1;                      // its lit tab (0 Display ... 6 Co-op)
    int         tabs = 0;                      // tabs co-op drew (0: the port's own six)
    int         tab_size = 0;                  // their words' size
    SettingsBox tab[kSettingsTabs];
    char        tab_words[kSettingsTabs][12]{};
    int         row = -1;                      // the selected row of the page shown
    int         rows = 0;                      // its rows
    int         dims = 0;                      // rows drawn dimmed
    SettingsBox dim[kSettingsRowsMost];
    char        number[16]{};                  // the page count's words ("7 / 7")
    char        help[128]{};                   // the selected row's help (its lines parted by '/')
    char        values[64]{};                  // the Co-op rows' values as shown ("Off,Off,Normal")
    long        refused = 0;                   // refusal sounds the page played
    int         game_row = -1, game_first = -1; // the port's own Game page row and first row, as its state holds them now
};
const SettingsShown &SettingsPageShown();
// This copy's own co-op settings (co-op's own file, coop_settings.json beside the port's config.json; LOCAL: the step never
// reads it). Read at the first ask; Set has it written beside the game (small_files.hpp; a write that fails is said, the value holds for this run).
const CoopSettings &OwnCoopSettings();
void                SetOwnCoopSettings(const CoopSettings &settings);
// The copy's start (ViewStart): its own file's values are the ones in force until a leader's change (TakeCoopSettings).
void CoopSettingsStart();
// This copy's own options outside a save (own_options.cpp; DCO2-NEW-coop-s7-own-options-kept): its player's map size key pressed on
// a floor, kept in co-op's own file (coop_options.json). Its Options page's changes come by CoopSeamOptionsPageClosed.
void KeepMapSize(int size);

// This copy's window (window_copies.cpp; DCO2-NEW-coop-s7-window-mode). It opens as copy `number` of those started from one folder
// (CoopSeamWindowOpening; a row's copy says it is a later one): from the second on, its display choices are its own.
void WindowOpensAs(int number);
// Whether its player has closed the window, asked where the port's own look (PumpHost, once a tick) does not run: the link's wait. The window is kept
// alive by it, and what was pressed stays for the port's next look. The game thread's alone.
bool WindowCloses();
// Whether the window was told to close at any time (its button, Alt and F4, the PC's shutdown, a split screen's window gone): as the process ends, its
// player quit; else the game ends by an error of its own. Any thread's.
bool WindowClosed();
// Once a frame (CoopSeamFramePad): the window to its place after a press changed it, and aside as another copy starts.
void WindowFrame();
// Once a world frame, a held one too (everyone here in a menu: a player alone on the Multiplayer page is): this pane's word of the moment and the lobby in
// play, whose page is up at just such frames.
void WindowMomentFrame();
// Everyone of the group here goes into a story scene now, by that player's door or way out: those players, a bit each (s11-way-in-across). Told by link, on
// every copy alike; a split screen's window shows one view from here on (players scene_word.hpp).
void WayInBegins(PlayerNo goer, std::uint32_t players);

// The title's Multiplayer rows (title_rows.cpp; mockup 6 frames 01-04): what this copy's last title frames drew, in the
// title's own places (640 by 480), for the rows' numbers: the level, our cursor, each plate's box and words ("(game)": a game
// row's own cell), and the message window's box and words (w 0: none).
enum class TitleLevel { kTop, kMultiplayer, kJoin, kFriends }; // (kFriends: Join > Steam's list)
inline constexpr int kTitleRowsMost = 5;
struct TitleShown {
    long        frames = 0;
    TitleLevel  level = TitleLevel::kTop;
    int         row = 0;
    int         rows = 0;
    SettingsBox plate[kTitleRowsMost];
    char        words[kTitleRowsMost][64]{};
    bool        dim[kTitleRowsMost]{};
    SettingsBox window;
    char        window_words[160]{};
    int         entry = 0; // the name entry the title opened and has not had back: 0 none, 1 address, 2 code, 3 profile
    char        entry_start[64]{}; // the text it opened with (Join's: the last typed or kept, lobby LastTyped)
};
const TitleShown &TitleRowsShown();
// The opening cards (boot_cards.cpp, s7-skip-cards): the frames the Sony text first and last asked for a press at (-1: not
// yet), the frame a skip was pressed at this boot (-1: none yet), and whether the title's copyright step has taken it (the
// Level-5 movie not shown).
struct BootCardsShown {
    int  first_frame = -1;
    int  last_frame = -1;
    int  pressed_frame = -1;
    bool taken = false;
};
BootCardsShown BootCards();
// A test's word for what is typed on Join's name entry screen: the screen starts with it, as it starts with a returning
// player's last text, and is answered OK and Yes as a player answers it (its own typing reads a keyboard's text alone, which
// an input script does not give; its OK refuses an empty name); nothing: what the screen gave.
void SetJoinTypedChoice(std::optional<std::string> text);
// ... and for a new profile's name (mockup 6 frame 07b).
void SetProfileTypedChoice(std::optional<std::string> text);

// The lobby, on the game's Select Costume screen (lobby_screen.cpp; mockup 6 frames 05-08). The title's rows ask for it
// (LobbyScreenNext: the title chooses New Game, whose screen opens as the lobby: LobbyScreenOpened from the title's menu seam);
// LobbyNameWanted: the lobby's New profile asked a name (once). What its last frame drew, in the screen's places (640 by
// 480), for the rows' numbers: this player's own card's tabs and bars (while the Connection panel is open its rows'
// tabs and bars), its words, the hero dimmed, each seat's card and words ("<name> <hero>
// <state>"), the place plate's line, the window's box and words, the model's place.
// A player's card: the hero that stands in it (-1: none), its model drawn, that another seat has it (darkened), its player ready.
struct SlotShown {
    SettingsBox box, name; // (name: its card's, as it is drawn)
    int         hero = -1;
    bool        model = false, held = false, locked = false;
    int         boxes = 0, on = -1; // its hero's boxes (none: its player sits elsewhere), the one its player is on; the piece named there
    char        piece[48]{};
    SettingsBox piece_box;
};
struct LobbyShown {
    long        frames = 0;
    int         row = 0;
    const char *title = "";         // the title drawn (ui_native LobbyTitle)
    SettingsBox title_box;
    SettingsBox tab[3];
    int         tab_lettering = -1; // the texels of a word in the tabs' plate (ui_native CostumeTabLettering)
    SettingsBox bar[2];
    char        words[2][48]{};
    SettingsBox layout_tab, layout_bar; // the Layout row, a split screen's players' (nothing drawn: no row)
    char        layout[24]{};
    bool        hero_dim = false;
    int         choices = 0; // the Profile row's choices: the profiles another seat does not hold, and New profile
    SettingsBox seat[kMaxPlayers]; // its card, while somebody is in it
    SlotShown   slot[kMaxPlayers];
    char        seat_words[kMaxPlayers][96]{};
    SettingsBox state[kMaxPlayers]; // the state's word in the seat's card
    SettingsBox plate_box;
    char        plate[96]{};
    SettingsBox header_box;         // the host's second line: the keys, or its port while the panel is open
    char        header[96]{};
    bool        panel = false;      // the Connection panel is open (its tabs, bars and words are the rows')
    SettingsBox window;
    char        window_words[160]{};
    int         mode = -1, phase = -1, wait = -1; // the screen's own: mode (0 takes keys), load phase (4 loaded), load wait
};
void              LobbyScreenNext();
bool              LobbyScreenWanted();
// Host Continue (title_rows.cpp; DC1 coop_lobby.hpp:5-7: the save is picked first, then the lobby): the save the game's own
// load screen loaded for the host's lobby is held (ContinueLoaded); the lobby's Start ends the screen as the load screen
// ended, MENU_END_LOAD with the load's result given back (ContinueBegin: the title's own start of a loaded save).
bool              ContinueLoaded();
void              ContinueBegin();
void              LobbyScreenOpened();
bool              LobbyNameWanted();
// The friend's code entry of the host's lobby and page in play (mockup 9): a page of the menu at its end, the text it was answered with
// (false: not its entry).
int               MenuPageTurn(int result, mgCMemory *menu, mgCMemory *page);
bool              FriendCodeEntered(const char *text);
// A code on the name entry screen (name_code.cpp): the entry opened, as a code's or not (or over); its text put in a code's form after a key
// step; a test's clipboard (a PC has one clipboard: a row's copies leave the player's alone).
void              CodeEntryOpened(bool code);
void              CodeEntryForm(CNameRegiMenu *menu);
struct CodeEntryNow {
    bool        open = false, takes = false, asks = false; // takes: its keys are taken; asks: its question is up
    std::string text;
    int         caret = 0;
};
CodeEntryNow      CodeEntryShown();
void              SetClipboardChoice(std::optional<std::string> text);
bool              LobbyScreenOpen();  // it takes keys
bool              LobbyScreenDraws(); // ... or fades out: the picture is the lobby's until its screen is over
void              WindowLobbyFrame(); // once a frame: the lobby in play of this copy's split window, asked for, opened, its held players' presses
bool              MultiplayerPageOpen(); // the game menu's Lobby page is up, its friend's code entry too (a host's Steam runs while it is)
void              LobbyScreenDraw();
int               LobbyScreenKey(CMenuCostumeSel *screen, short *load_phase); // (the key seam's own part)
const LobbyShown &LobbyScreenShown();
// The game menu's Lobby and Quit Game rows (lobby_screen.cpp; mockup 6 frame 09, answer (b); mockups/1228 1): their three seams' own parts, and what
// the menu's last frame drew: the one the cursor is on, whether Lobby opens (a begun room), the words' boxes, the bottom row's place, the question.
struct MenuRowShown {
    long        frames = 0;
    int         on = 0; // 0 none, 1 Lobby, 2 Quit Game
    bool        lit = false;
    int         help = 0; // the help line it put: 30 (the game's "???", dim), 1 (Lobby's words, lit), 2 (Quit Game's), 0 (the game's own)
    char        help_window[96]{}; // the menu's help window as the last frame left it (ui_native MenuHelpNow)
    SettingsBox word, quit, line; // Lobby, Quit Game, the line under it
    SettingsBox bottom;
    SettingsBox question;
    int         choice = -1; // the question's pointer (0 Yes, 1 No; -1: it is not up)
    SettingsBox refusal;     // the game's message that nobody can leave now (w 0: it is not up)
};
void                MenuRowKey(CMenuInter *inter, int *select_key, int *push, mgCMemory *page_stack);
void                MenuRowPlace(CMenuInter *inter);
void                MenuRowDraw(CMenuInter *inter);
void                MenuPagesEnded(); // the game's menu ended, however it ended: its lobby page and rows end with it
bool                TakeQuitAsked();  // once: this copy's player answered Quit Game's question Yes, and its menu has ended (link quits)
const MenuRowShown &MenuRowShownNow();
long                LobbyInGameCircles(); // the Circles the page opened from the game menu took
void                LobbyCostumeLast(int &mode, int &phase, int &chara, bool &lobby); // the Select Costume screen at its last draw (-1: none yet); lobby: the lobby drew it
// The plates seam's own part (ui_native.cpp holds the game's batch around it): the rows of the level, our cursor's place, and
// *row_num set to 0; a title of another row count (the hard disk row's) is left to the game.
void TitleRowsPlates(int x, int *row_num, int select, float menu_alpha, int omake_enabled, float *cursor_goal_y);
// The town frame's own parts after the link's seam (menu.cpp; s9-georama-parts-menu), for link's slow frame line (link_frame_parts.ipp):
// to the pad's end (control: the last frame's end, its pictures and the clock's wait, the next frame's begin, then the players' control,
// as mainloop.cpp runs them), the game's step (step), what runs before the draw (menus), the draw (draw). Each mark
// adds the time since the last; GameFramePartsBegin, at the seam's end, zeroes them.
enum class GameFramePart : int { kControl, kStep, kMenus, kDraw, kCount };
inline constexpr const char *kGameFramePartNames[] = {"control", "step", "menus", "draw"};
void          GameFramePartsBegin();
void          GameFramePartMark(GameFramePart part);
const double *GameFramePartsMs(); // kCount of them, in ms
// A copy that skips the title (link local_players.cpp): the game's own language change, which the title's choice makes; and a turn of the
// clock while it waits before its first loop (its window's events, its end).
void PlayInLanguage(int language);
void PumpAtBoot();

} // namespace coop
