// players.hpp: the players module's face to the rest of co-op (tests, later the session): who plays in this copy, who is in
// the place, and each one's body. Jep, 2026-12-08. The passes themselves are the seams (coop_seam.hpp, passes.cpp).
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <iterator>
#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/apart.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/stood_at.hpp"
#include "coop/players/event_loads.hpp"
#include "coop/players/place_lead.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/trade.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/mod_values.hpp"

class CActionChara;
class CFishAquarium;
class mgCCamera;
struct CSceneEventData;
struct MENU_INIT_ARG;
struct USER_PICTURE_INFO;

namespace coop::state {
class GiverArenas; // (own_words.hpp)
}

namespace coop {

// The place the copy's players are in: a dungeon floor or a town (design-principles G: one place for every player of one copy
// until groups split, stage 8).
enum class Place : unsigned char { kNone, kDungeon, kTown };

// The copy's start, before anything else of players runs: the record registry's lines of players (records.hpp), in their
// one order, and the checksum's parts. Who is in the session and each one's hero: the Roster (roster.hpp), by its commands.
void PlayersStart();
// A session's start in a copy that had one (link's return, s7-drop-hold): the Roster's rows and every player's records
// (roster::StartSession, which a copy's boot calls alone), then no place, with the swap set unbound and nobody holding the
// globals, as a process has at its start (a field bound in an earlier session of this copy kept its binding, and a fresh static
// its value from then, which no other copy has: the session's first place unbinds what was bound before it and binds again).
void StartPlayersSession();
// Whose the game's globals are and the body they name, as an anchor carries them; and an arriver's take of them, before its first place starts.
lead::Globals GlobalsNow();
void          TakeGlobals(const lead::Globals &globals);
// Every player's values as an anchor carries them: swap::ValuesCarried, then each one's battle view. Take: at the arriver's area start, the moment
// the giver made the anchor; false: they are not this copy's (a line of another size), and none is taken.
std::vector<unsigned char> PlayersValuesCarried();
bool                       PlayersValuesFit(const unsigned char *data, std::size_t size);
bool                       TakePlayersValues(const unsigned char *data, std::size_t size);
// The place ends (its mode's next init empties the scene): which bodies' scene entries lie in the scene now, for the line that counts them
// as they are let go (bodies.cpp EndEntries).
void EntriesSeen();
// A player taken in while a place goes on has no body in it: it gets one, as the place's start gives the others theirs (DC1
// coop_town.cpp:950 LoadBodyInto: one routine, any player, any time): a free room, the game's own load, and on a floor its
// effects and its sound bank. Asked once a frame, at its end, with every copy at the same frame. Nothing while a scene plays
// (no body comes into one): it comes at the scene's end. No room here, or a load that fails: said once, and it comes with the
// next place. wanted: the room to take if nobody has it, the one the giver of a world named (-1: none named: the game's own storage for the
// player whose it was, else its number's). True: it loaded one.
bool LoadJoinersBody(PlayerNo player, std::optional<int> wanted = std::nullopt);
// The step's, after the players' asks: one player's body whose record says other clothes or weapons than it was loaded from is loaded anew, on
// every copy at that step, once its hero stands (worn.ipp). MenuBodyByStep: so no menu loads the world's body; false: the plain game.
void WearRecords();
bool MenuBodyByStep();
// On a floor the weapon is out of the player's hand before its fishing starts, in its pass, as the game's menu does it at its close: once it fishes,
// WearRecords leaves its body alone (worn.ipp). WeaponInHand: a weapon's model is there now (a row's read).
void HandForRod(PlayerNo player);
bool WeaponInHand(PlayerNo player);
// Where the floor's script has the weapons put away (DNG_PAUSE_WEAPON_DRAW: Balance Valley, the sixth dungeon's rooms), the game's own look at the player's:
// hidden. The game looks as a menu closes, after any load of a body; here a body is loaded by the step, and stands with them shown (worn.ipp).
void HandsAsPlaceHas(PlayerNo player);
// Whether the floor has them put away; and, from the event's tick (taker.cpp), the look for everyone else as its script changed that since `was`: the script puts
// away, or shows again, the weapons of its own player alone (`own`), as the game has one.
bool WeaponsAway();
void HandsFollowScript(bool was, std::optional<PlayerNo> own);
// WeaponShown: whether its weapon (0) or its second one (1) is drawn (a row's read).
bool WeaponShown(PlayerNo player, int which);
// Who waits outside this place, a rod being out: decided here for every player, once a frame, at its end, before any body loads (comes_in.hpp).
void ComersLook();
// A body that went while its place goes on (its player quit, was named gone, changed hero or place: every way ends in the body's record
// reset, bodies.cpp ResetBody) leaves nothing loaded: asked once a frame, at its end, before a joiner's body loads. What stayed was in
// the world this copy gives, for nobody, and no copy could take that world in (s14-gone-body-room; DC1's DCO-804: one place forgets who is gone).
void GoneBodiesOut();
// A player in (the Roster's) becomes a member of the place and its passes start. Its body loads at the place's start, or, for
// a player who came while the place went on, before this (LoadJoinersBody): that one stands in a free spot by the resident. The
// first member is the game's own body's player (the one in who plays the game's active person); another's body stands beside
// the resident; a member that is the resident now (Resident: lower, its person not lent) leads (swap::Handover). False when the player has no body here, is a member
// already, or the place has no member and it is not the game body's player.
bool JoinPlace(PlayerNo player);
// Where it stands as it comes in by its next JoinPlace, by its In (none: at the door, or beside who is here), on every copy on one frame.
std::optional<StoodAt> StandsAt(PlayerNo player); // (where its body here stands now; none: no body)
void StandsWhere(PlayerNo player, const std::optional<StoodAt> &stood);
// The hero the game's own user data names now (its active character): what the game loads its own body as.
HeroId GameHeroNow();

Place CurrentPlace();
// The place's resident: its lowest member whose person is not lent (players whose SHARED floor row holds a body in this place
// at this tick; loan.hpp: a lent person is not the story's), else its lowest, whose values the game's own globals hold between
// passes. Nothing with no member (single player: the plain game).
// The role's type compares with no player and no other role (player_types.hpp): ask the named questions below.
std::optional<ResidentNo> Resident();
std::optional<PlayerNo>   ResidentPlayer(); // the same, as a player to run something for
bool                      IsResident(PlayerNo player);
// Whether the place has a resident and the game's globals hold its values: the passes' one precondition (a place whose
// resident changed with no hand-over runs as the plain game and is counted, roles_faults).
bool ResidentHolds();
// The world holds while every member of the place is in a pause, a menu or a question, in any mix (plan.md K6 and b1, as DC1: "the world
// only pauses when everyone is paused"). A member's pause, menu and question are its own copy's (PlayerMenu, PlayerOwnRow.asked, LOCAL); what holds it reaches every
// copy with its input (PlayerHeld, in the tick row).
// EveryMemberHeld: unlinked, whether a member's pause or menu as it begins or goes on holds the world as the game's own pause
// or menu, on this copy (the member alone in the place, counted as in it). Linked, never: no copy holds the world for a member.
// False for an asker not in the place.
// HoldFrame: linked, once a frame the link takes (after its inputs are in the tick rows, before its step), on every copy: the
// world's hold at the frame, from every member's held state as the frame carries it (state\world_hold.hpp: held while every
// member of the place is held, the pause's world acts while one of them is paused), so it begins and ends at one frame on
// every copy; a held frame's own asks (a menu's refresh) run then, in each asker's pass.
// WorldHeld: whether the frame the step runs next is held (view leaves the world's frame out).
bool EveryMemberHeld(PlayerNo asker);
void HoldFrame();
bool WorldHeld();
// SummedFields: every field the step sums (the checksum's parts, state\checksum.hpp AllFieldSums), each with its own sum: for
// view's own-write guard (a player's own part must change none of them). Reads only.
using SummedField = state::PartField;
std::vector<SummedField> SummedFields();
// The player's body in the place, or nullptr.
CActionChara *BodyOf(PlayerNo player);
bool          BodyShown(PlayerNo player); // its scene entry is shown (a script hides "the player" by it)
// Whether the place has ground at the feet of who stands there, or a little below.
bool GroundAt(const float *at);
// Every body here (each player's, each monster's): its pointers into its model (the entry frames a hit or an item is looked for at,
// the deforming frames) that lead outside the frame tree its pose writes, and its motion sets no pose finds (a registration
// another process stamped: character_motion.cpp Lookup). One line, and one per such body; each: one per body. The number of such bodies.
int BodyTreesSay(const char *when, bool each);
// The member whose alias the scene slot is (a monster's target_no, a collision prim's owner between passes), or nothing.
std::optional<PlayerNo> PlayerAtSlot(int scene_slot);
// A member's hit points and money as the game holds them for it (the rows' lines), or nothing for a player not in the place.
struct PlayerVitals {
    int hp = 0;
    int hp_max = 0;
    int money = 0;
    unsigned ailments = 0; // what ails its hero, the game's CHARA_STATUS bits (none on a ridepod or in a monster's form, as its board shows none)
};
std::optional<PlayerVitals> VitalsOf(PlayerNo player);
// A joined player's bag (plan.md stage 6 task 9; bags.hpp): its gilda, the places of its item board in use, and how many of
// one item (item_no; 0: none asked) its board holds. The game's own record for the player whose bag is in it, else the
// player's record. Nothing for a player not joined.
struct PlayerBag {
    int         gilda = 0;
    int         places = 0;
    int         count = 0;
    std::string profile; // the profile it is saved under
};
std::optional<PlayerBag> BagOf(PlayerNo player, int item_no);
// A player's bag where it lives now: the game's own record while the player's is in it, else the player's record (a player out
// by a drop or a parting keeps its bag there). Its board (PlayerUserData::kPlaces places of kPlaceBytes) and its gilda, to read
// and write between steps (sync-world: the finder's bag told from another group). Nothing for a player with no bag.
struct LiveBag {
    unsigned char *board = nullptr;
    int           *gilda = nullptr;
};
std::optional<LiveBag> LiveBagOf(PlayerNo player);
// The lobby's profiles (s7-lobby; bags.hpp): the profile each seat plays (row p - 1: player p), by its name ("": none named,
// the player's number is its name), and whether it is new: a new profile's bag starts empty (DC1: "a new profile starts with
// an empty bag"), never a bag saved under its name. Named at the lobby's Start, before anyone joins the session, alike on every
// copy (each holds the room the host decided); a player takes its named profile when it joins.
struct ProfileChoice {
    std::string name;
    bool        fresh = false;
};
void NameProfiles(const std::array<ProfileChoice, kMaxPlayers> &choices);
// One who comes into the game under way, its profile named by its In (or the out that brings it in) on one frame on every copy, before it
// is in. Nobody else's bag is dealt anew. No name: as every copy has it.
void NameProfile(PlayerNo player, const std::string &name);
// The session's end (link Close): the names the lobby's Start gave are forgotten, every player "Player <n>" again and a later
// game not begun by a lobby joins under none of them (DC1 ProfileBagsSeatsClear, DCO-715). The bags are not touched.
void ForgetProfiles();
// The name every co-op text shows for a player (DC1 NetplayShownName, DCO-367, DCO-376): the profile its seat plays, as
// NameProfiles named it, alike on every copy; "Player <n>" for a player with none named, as the lobby says an unnamed seat.
std::string ShownName(PlayerNo player);
// Every profile's bag the world keeps, as an anchor carries it (bags.hpp; DC1 ProfileBagsJoinBag): each seat's bag state and
// profile, then the bags as a save's file holds them. An arriver takes them back once its Roster has its rows (link TakeRows),
// so every seat's bag and every bag kept for a profile is the leader's; CarriedBagsFit says whether the bytes are this
// build's whole (checked before anything is taken).
std::vector<unsigned char> BagsCarried();
bool                       CarriedBagsFit(const unsigned char *data, std::size_t size);
void                       TakeCarriedBags(const unsigned char *data, std::size_t size);
// Other mods' own values (state mod_door.hpp; swap_set.cpp). ModDoorShut: no mod registers from here (the first place's start, or the
// link's open before it counts its parts; once). ModValuesCarried: what is registered and the values that outlive a place, for an arriver's anchor (empty: none);
// ModValuesFit whether the bytes are of the same mods (else the log says which is not); TakeModValues puts the world's in now, each player's at the arriver's place's start.
namespace swap {
void                       ModDoorShut();
std::vector<unsigned char> ModValuesCarried();
bool                       ModValuesFit(const unsigned char *data, std::size_t size);
void                       TakeModValues(const unsigned char *data, std::size_t size);
// The game's own per-player values that outlive a place (swap_set.cpp's table; not the bag's) and the party picks as an anchor carries them: those the
// giver's routines have begun, or that it was given itself, and whose the globals hold. TakeValues (false: not taken): the set becomes the giver's; a line whose
// routine has not run on this copy yet is summed as given and starts there from that (DCO2-NEW-coop-s10-list-desync; DC1's g_step, coop_actor.cpp:161).
std::vector<unsigned char> ValuesCarried();
bool                       ValuesFit(const unsigned char *data, std::size_t size);
bool                       TakeValues(const unsigned char *data, std::size_t size);
// Those that outlive a place as the words between groups apart say them (sync-world kModWorldCell, kModOwnCell), cells of four bytes: the
// world's (no player), or the player's own. As many on every copy with the same mods; none with no mod.
std::vector<unsigned char> ModCells(std::optional<PlayerNo> player);
// Those of them that are not as `was` (an earlier ModCells); a player's own that are not at their start.
struct ModCellSaid {
    int           cell = 0;
    std::uint32_t value = 0;
};
std::vector<ModCellSaid>   ModCellsUnlike(std::optional<PlayerNo> player, const std::vector<unsigned char> &was);
std::vector<ModCellSaid>   ModCellsWhole(PlayerNo player);
bool                       ModCellFits(bool own, int cell, std::uint32_t value);
// state: the player as this group has it (core apart.hpp): one that quit has no values any more.
void                       PutModCell(std::optional<PlayerNo> player, int cell, std::uint32_t value, Apart state);
// The player's values of every mod back at their start: it quit, was let go, or its row is another person's now.
void                       ModValuesOver(PlayerNo player);
} // namespace swap
// The aquarium (decision 161; DC1 coop_fishing_shared: the setting picks which aquarium you see, switching loses nothing): shared, one
// for everyone, the world's; or not, each player's own, kept with its profile's bag (bags.cpp), in the game's record while its values
// are, as its bag is. PickAquarium puts the one the setting in force says in the record, between passes (the world step's start, after
// the settings heard; a load; an anchor taken). SharedAquarium: where the shared one is now (the record's, or beside it); nullptr with
// no save. CopyOwnAquarium: the player's own as it is now, between passes (false: no bag). AquariumOwnInGame: the record holds a player's
// own now.
void           PickAquarium();
CFishAquarium *SharedAquarium();
bool           CopyOwnAquarium(PlayerNo player, CFishAquarium &into);
bool           AquariumOwnInGame();
// Where a joined player is: the kind of place and its map as the game numbers it (the number the game's menu names the
// place by). Every joined player is in the copy's one place until groups part them (design-principles G, stage 8); nothing
// for a player not joined or with no place yet.
struct PlayerPlace {
    Place kind = Place::kNone;
    int   map_no = -1; // a town's by its one name (core town_map.hpp)
    int   part = 0;    // ... and in Palm Brinks the part read over it (11 to 14; 0: none): what the menu names, no other place
    int   Named() const {
        return part != 0 ? part : map_no;
    }
    friend constexpr bool operator==(const PlayerPlace &a, const PlayerPlace &b) {
        return a.kind == b.kind && a.map_no == b.map_no;
    }
};
std::optional<PlayerPlace> WhereIs(PlayerNo player);
bool                       WorldInField(); // the world is in its field: no scene plays, no event runs, taken by a player or by nobody
// ... as one number (0: none), and back: a player apart is where its copy's words say (PlayerAway; s9-part-house).
std::uint32_t              PlaceWord(const std::optional<PlayerPlace> &place);
std::optional<PlayerPlace> PlaceOfWord(std::uint32_t word);
// ... and the key of a town's place a load goes to, as WhereIs and DoorBehind will name it there (s9-town-record): map_no the map (-1:
// the town's main map), interior_no the house (-1: outdoors; a house lies behind the door its members arrived by: Arrives, at its step).
PlaceKey TownKeyAhead(int map_no, int interior_no);
// Whether a place is a house of that town outdoors: its key names the town's own map, but in Palm Brinks, whose houses are maps of their own.
// Which of its parts a house was entered from no key says: it is a house of each. All of them are one main map with a part's own over it
// (world/editloop.cpp:2284 EditMapJump), so the main map's numbers are the same map's whichever part it is.
bool HouseOfTown(const PlaceKey &house, const PlaceKey &town);

// A town's door walked through by one player (s9-part-house; DC1 coop_worlds.cpp CoopWorldsTakeInterior, SplitTo).
// DoorGoer: the player the town's event now takes through a door (its result enters a house or leaves one), else nothing.
// DoorStays: the result the ones who stay take instead: the event is over, nothing loads.
// DoorTo: the door that result leads through, as a name of the building behind it (where the building stands: its slot moves on a
// load); 0: outdoors. Arrives: a member goes through it: its arrival's number and that door, kept while it is in and while apart.
// DoorBehind: the door this copy's place lies behind, of its members (0: outdoors).
// StepOut: a member leaves the place, its body kept where it stood: no pass, draw or prim of it until it joins again (JoinPlace:
// beside the door, as the game's own way out puts a player). Nothing for a player not in the place.
std::optional<PlayerNo> DoorGoer(int event_result);
int                     DoorStays();
std::uint32_t           DoorTo(int event_result);
std::uint32_t           DoorName(const CSceneEventData &event); // (... of the door that event is at)
std::uint32_t           DoorBehind();
// Whether the town's door that player opened now, its event still running, leads to where another stands, by that one's own word (coop-door-ahead).
bool                    DoorLeadsTo(PlayerNo player, PlayerNo there);
void                    Arrives(PlayerNo player, std::uint32_t number, std::uint32_t door);
// OnFloor: a member stands on a floor just built (PlayerAway::floor, build): its build is the way behind it, so all who stand on one build
// of a floor stand in one place, whichever way each came.
void                    OnFloor(PlayerNo player, std::uint32_t floor, std::uint32_t build);
// FloorWay: what DoorBehind answers on that build of a floor. A cut takes the floor out of its own players' rows (Arrives) and leaves them this.
std::uint32_t           FloorWay(std::uint32_t floor, std::uint32_t build);
// keeps_where: its copy's words of where it stands came first; in_place: parted by a cut, it stands on in this place
void                    StepOut(PlayerNo player, bool keeps_where = false, bool in_place = false);
// A way out that is no house's door (a gate, a town's edge, the world map) gives, for the door, this and its arrival's number until a
// floor is built (OnFloor): what DoorBehind answers on a floor; in a town it is no door.
inline constexpr std::uint32_t kWayBehind = 0x80000000u;

// The hero trade's run (trade.hpp). MayChangeHero: the game's own answer (CUserDataManager::CheckQuickChange) asked with the
// player's actor in (its own pass, or inside it when asked there). HeroChange: the game's own change as the place's loop hands it: its request block's change lines, its menu-open block, the menu's key
// routine (non-zero: done) and its menu-close block (closures: the town's take the menu's loop mode and the loop's locals).
// RunDueTrade: with the place's world in its field, each pending own change
// (trade::Changes: the game's change for that player, the Roster following a lone player's other person), then a due trade
// (the Roster's command for both and the game's change for each of the two, the lower first), each with its actor and its
// body's storage in; the players whose bodies changed, in that order (none: nothing ran).
bool MayChangeHero(PlayerNo player, HeroId to);
struct HeroChange {
    std::function<void(int chr)> request; // the request block's own change lines for the hero (the menu's kind, mode, ...)
    std::function<void()> open;
    std::function<int()>  key;
    std::function<void()> close;
};
// A change waits while its player is in a talk or a chest of its own, or builds (free.hpp HoldsChange), and a trade while either of the two is:
// it runs after. ChangeRunsNow: one that waits for neither is there.
std::vector<PlayerNo> RunDueTrade(const HeroChange &game);
// The person of those a scene is made for (party bits) whom nobody in the session plays; nothing: somebody plays one of them, here or elsewhere, or it
// is nobody's in particular. SceneHeroIn: that hero in the player's body until the scene is over (scene_hero.ipp); outside every pass; false:
// it could not be loaded, and the scene is to end (scene_fails.hpp). SceneSwitchFailed: the same of a switch the scene's own script made in this tick.
std::optional<HeroId> NobodysHero(unsigned persons);
bool                  SceneHeroIn(PlayerNo player, HeroId hero);
bool                  SceneSwitchFailed();
// Whether a scene is over whose script put another hero into a player's body: RunDueTrade gives each their own back (scene_hero.ipp).
bool HeroBackDue();
// A row's line of what the player's body is made of where it lies: its hero, room and texture block, the block's pictures, its weapon and memory,
// and the pictures its models are drawn with (how many of them lie in another block than the body's).
std::string BodyMade(PlayerNo player);
// This copy's own menu while another player's hero change runs (menu_aside.ipp; s7-menu-beside-change), the view's part, handed in at its start
// (players includes no view). out: before each change, its player named: what is open here is shut if it is that player's, else put by; the memory
// of the menu put by, null: none was open. in: after the change, always.
struct OpenMenuPart {
    const mgCMemory *(*out)(PlayerNo changer) = nullptr;
    void (*in)() = nullptr;
};
void SetOpenMenu(const OpenMenuPart &menu);
void MenuOpens();         // this copy's own menu opens next (before its arguments are its own): how another menu is to find the globals
bool MenuMayStandAside(); // whether the open menu can be put by: the exe's list of the menu's globals is there, and blocks for the change's pictures
// The lobby's models: while one loads, the texture blocks of the others standing there, whose pictures have the same names (a hero in its old clothes and in
// its new ones): no look by name finds one of them. Empty: none.
void HideModelBlocks(std::vector<int> blocks);
bool ModelBlockHidden(int block);
bool AnotherBodysBlock(int block); // the block has another body's pictures than the one that loads now, or whose player's pass runs
bool MenuAsideHides(int block); // a texture block of the menu put by: no look by a picture's name finds it
inline constexpr int kMenuBlocks = 16; // the texture blocks of one menu (dng_main.cpp, editloop.cpp: tex_block_num)
int ChangeBlocks();       // the first of the blocks past the place's table where a hero change beside a menu has its pictures; 0: none here
bool                  ChangeRunsNow();
// Before the game's MenuMainInit, with the menu's player's pass begun: the menu's arguments take the storage of that player's
// body (its character buffer, part workspaces and texture block; the game's own for the game's own body), so a hero change
// in the menu loads into the body it changes.
void MenuBodyStorage(MENU_INIT_ARG *arg);
// The storage MenuBodyStorage gives a menu of the player's (the game's own for the game's own body, as the place's first menu
// open handed it): nothing with no body here, or for the game's body before that open. The rows' check of a menu's storage.
struct MenuStorage {
    mgCMemory *buffer = nullptr;
    mgCMemory *stacks = nullptr;
    int        texb = -1;
};
std::optional<MenuStorage> BodyMenuStorage(PlayerNo player);
// Where the member's body lies (the game's own body's as its place start loaded it, before any menu).
std::optional<MenuStorage> BodyStorage(PlayerNo player);
// A return's state (body_as_giver.ipp). BodiesWorn: what each player's body loads from, for the copy that takes the state.
// BodiesAsGiver: there, before the put, the bodies that are not as the giver's has them. LoadBodiesAsGiver: those loaded as the
// giver's copy did, with the loop's own hero change (where RunDueTrade runs; not outside the field: they stay due). Each lies then in the
// room the giver has it in, its player in the place there or not, and wears what the giver says, whether the state goes in after it or not.
// One load a call, each in a frame of its own (two whole bodies are two frames' work), but for those that change rooms: such a one stands as the other's
// hero, or as nothing, until it is loaded. This copy plays on in its own world between them, each body whole.
// A body the giver has and this copy has not (its place began before that player came: s14-host-alone-body) is loaded next, one a call.
// `comers`: this copy's own players, who come into the giver's group by that state.
// BodiesMidPlace: which were loaded while the place went on; where such a body stands as it comes in again is read from it on every copy.
std::size_t BodiesWornBytes();
// A body is being built over several steps (body_build.ipp): no state is taken here meanwhile. Some steps, 4 for the parts and at most steps::kWaits.
bool BodyBuilds();
std::vector<unsigned char> BodiesWorn();
bool BodiesWornWellFormed(const unsigned char *worn); // that many bytes: false, with a line, where a room or the fishing is none there is: asked before BodiesWornFit reads them
bool BodiesWornFit(const unsigned char *worn); // that many bytes: false, with a line, where a body wears an item the game does not have: no state of that giver goes in
std::array<bool, kMaxPlayers> BodiesMidPlace();
struct BodiesToLoad {
    std::vector<unsigned char>                worn;
    std::shared_ptr<const state::GiverArenas> arenas;
    std::vector<EventLoad>                    events; // what the giver's own events have loaded (event_loads.hpp)
    bool                                      due[kMaxPlayers] = {};
    bool                                      fishing = false; // the giver's fishings are due here, or the end of this copy's own (fishing_as_giver.ipp)
    int                                       fishings = 0;    // ... how many of them are loaded, one a call
    std::shared_ptr<void>                     held;            // ... held till the put: let go with this
    std::array<bool, kMaxPlayers>             mid_place{};     // the giver's BodiesMidPlace
    std::vector<PlayerNo>                     comers;          // this copy's own players
    bool                                      rooms = false;   // a body here lies in another room than it will there, or the game's own is another's
    bool                                      brought = false; // a body that was not here came for it
    std::vector<std::string>                  models;          // the files the due ones load from, asked of the reader (ReadBodiesAhead)
    std::shared_ptr<void>                     tries;           // how far their loads have come (body_as_giver.ipp Tries); none: not begun, or all done
    bool Any() const {
        return tries || rooms || fishing || !events.empty() || std::any_of(std::begin(due), std::end(due), [](bool one) { return one; });
    }
};
BodiesToLoad BodiesAsGiver(const unsigned char *worn, const std::array<bool, kMaxPlayers> &mid_place, std::vector<EventLoad> events,
                           std::shared_ptr<const state::GiverArenas> arenas, std::vector<PlayerNo> comers);
bool LoadBodiesAsGiver(BodiesToLoad &bodies, const HeroChange &game); // true: this call loaded something
// The files of those bodies read on the reader's thread, and whether it is done with them.
void ReadBodiesAhead(BodiesToLoad &bodies);
bool BodiesRead(const BodiesToLoad &bodies);
// The state they were loaded for is in or let go: what each player wears is its body's again (worn.ipp WearRecords).
void BodiesForStateOver();
// The giver's song, where it is another than this copy's or was loaded anew since (music_as_giver.ipp): last of them, once none is due.
// True: something was loaded or stopped (what is summed of it is the giver's from here).
bool MusicAsGiver(const BodiesToLoad &bodies);
// Whether the fishing that runs is one another copy can load as it stands (state_carry.hpp SetFishingServed); whether one was loaded here for a
// state not put yet, which nothing of the game may see run (taker.cpp CoopSeamSubGameAside); and each world step's look whether it is still for one.
bool FishingServed();
// That player's fishing as it stands (a row's read): whether it runs and is loaded, its mode (FISHING_CHARA_MODE_*), its fish, bait and rod (-1: none).
struct FishingSeen {
    bool runs = false, ready = false;
    int  mode = 0, fish = -1, bait = -1, rod = -1;
};
FishingSeen FishingSeenOf(PlayerNo player);
bool FishingHeld();
void HeldFishingStep();
void OnFishingHeldForTest(void (*act)()); // a row's act in the frame one is held, before that frame's step
// What of the place here no body's load makes as the giver's, so its state can not go in (GiverArenas::TurnsUnlike). None: empty.
std::string PlaceUnlike(const BodiesToLoad &bodies);
// The game body's storage as this copy's first menu of the place found it in MenuArg (none: no menu yet), and back after another copy's
// state is put: MenuArg is each copy's own (snapregions.txt), so what it was found to hold is too.
std::optional<MenuStorage> GameMenuStorage();
void KeepGameMenuStorage(const std::optional<MenuStorage> &kept);
// The game's character the member's body was last loaded as (the game's load, the game's change), or -1 with no body here.
int BodyChrOf(PlayerNo player);

// A copy's pass over its own things (a camera): the block once for each member of the place the caller picks, lowest first,
// as the three cuts run theirs: the place's first player in the game's own globals with its pad in, each other with its actor
// exchanged in and out. The block is handed its player; with no member it runs once with nothing (the plain game).
void EachMemberPass(const std::function<void(std::optional<PlayerNo>)> &block, const std::function<bool(PlayerNo)> &only, bool world_step = true);
// The same for a draw of what each member has over or on its body: no step, and only a draw's lines are exchanged.
// Inside a view pass its member's block runs as it is, and each other's as BesideViewPass.
void EachMemberDraw(const std::function<void(std::optional<PlayerNo>)> &block, const std::function<bool(PlayerNo)> &only);
// A pass of one member that the game's own code sits inside between two seam calls (a menu's routine): Begin puts the member
// in as EachMemberPass does and says whether it did (false: not a member, or a pass runs already); End takes it out.
bool BeginOwnPass(PlayerNo player);
void EndOwnPass();
// Around a part of a player's own that one copy runs alone, its menu's (view BeginOwnPart): the textures it enters take no slot of
// the world's (state own_textures.hpp). They nest. Not in BeginOwnPass: every copy runs a hero change and an event's routines in that pass.
void BeginOwnTextures();
void EndOwnTextures();
// The exchange of a player's view statics (view\camera.cpp ViewStaticsIn, ViewStaticsOut), given by view at its start
// (players includes no view): every step pass of a player, the cuts' (EachPlayer) and an own pass (BeginOwnPass), runs with
// the player's own view statics in and the view's back after, as its camera passes do, so the game's routines it runs for the
// player (a hit's ResetEyeView, the town's photo end, a door's camera step) write the player's view, never the drawn one's
// (DCO2-NEW-coop-s7-menuarg-view; steplint class viewpass). A draw pass keeps the view's: it draws for this copy's view.
struct PassStatics {
    void (*in)(PlayerNo) = nullptr;
    void (*out)(PlayerNo) = nullptr;
    void (*behind)(PlayerNo, const float *, float) = nullptr; // (CameraBehind)
};
void SetPassStatics(PassStatics exchange);
// A seated player's own camera behind its body at once, between passes (a floor's entrance is over for it: entrance.cpp).
void CameraBehind(PlayerNo player, const float *pos, float yaw);
// A VIEW pass: a copy's draw of one member's own things (its HUD). Between Enter and Leave the game's globals hold that
// member's whole actor, as its step passes hold it (its hero, battle record, body, notices), the camera left as the frame
// has it, and the pass is under the write guard (ViewWrites): what it drew changes nothing the step computes.
// Enter: false inside a pass, with no member (the plain game) or for a player not in the place (then no Leave).
bool MemberViewEnter(PlayerNo player);
void MemberViewLeave(PlayerNo player);
// The player whose view pass runs now, or nothing.
std::optional<PlayerNo> ViewPassPlayer();
// Inside a copy's draw (in the view pass of the member it shows, or in none): the block as a view pass of another member here, its
// whole copy in and under a write guard of its own; the view pass's member is in again after. False: not run (inside a step pass,
// the plain game, a player not here, or the view pass's own member).
bool BesideViewPass(PlayerNo player, const std::function<void(PlayerNo)> &block);
// Inside the view pass of a builder: a draw of the town's bodies, as a walker's screen runs it (each body in its own draw pass, that view pass's
// member out meanwhile), with only the players of `shown` (by row) in it. Not run inside a step pass, or with no view pass.
void BodiesInView(const bool (&shown)[kMaxPlayers], const std::function<void()> &draw);
// The write guard of code run for a copy's view (design-principles B1, B2; s6-review R2): while one lives the code may read
// the players' values and may write only view statics. At its end every value field of the swap set (the summed ones) and
// the party bits are put back as they were at its start, and a field found changed is counted and named: the rows hold the
// count at 0. A camera block inside a player's pass is under one too.
class ViewWrites {
public:
    ViewWrites();
    ~ViewWrites();
    ViewWrites(const ViewWrites &) = delete;
    ViewWrites &operator=(const ViewWrites &) = delete;

private:
    int                        fields_;
    std::vector<unsigned char> before_;
};
// LOCAL, lifetime: process. The guard's counts, this copy's own: guarded runs, runs that wrote a value field, the first field.
struct ViewGuardStats {
    long        runs = 0;
    long        faults = 0;
    const char *first = "";
};
ViewGuardStats GetViewGuardStats();
// The camera item as the player holds it (the game's TakePhotoMode, ShutterAnmCnt and ShowTakePhotoCnt in its values), or
// nothing for a player not in the place.
struct PlayerPhoto {
    int mode = 0;
    int shutter = 0;
    int shown = 0;
};
std::optional<PlayerPhoto> PhotoOf(PlayerNo player);
// At a pad read: the shot this copy made for the player it seats goes to the step with the pad (photo.cpp): its record for the store, and
// the picture for the album. Over a link both go in the player's input instead (PlayerPictures).
void HandShot(PlayerNo player);
// Unlinked, at a pad read: its own changes of the album to the step's kept ones, as many as these hold.
void HandPictures(PlayerNo player, PlayerPictures &own);
// The player's own as every copy has them on one frame (sync-items PutOwnPicture, from the frame's input), kept until the step runs them.
PlayerShotWord &KeptShot(PlayerNo player); // (the store takes it; dropped by the step where the player stands in no store)
bool KeepPicture(PlayerNo player, const PictureAsk &ask, const PlayerShot *picture); // false: no room
// The step's run of the kept ones, in the player's pass (RunWorldAsks), by the game's own routines (Copy_USER_PICTURE_INFO,
// DeletePhotoData, PictureSeiton).
bool PicturesAsked(PlayerNo player);
// Each picture kept so that no step has run yet (none runs while the player's place is held), in their order.
void EachKeptPicture(PlayerNo player, void (*each)(const PlayerShot &picture, void *with), void *with);
void RunPictures(PlayerNo player);
// What a picture is (its record but its "new" mark, and its pixels), and where in the album it lies (no first; -1: it is not there).
std::uint64_t PictureWhole(const USER_PICTURE_INFO &picture);
int           PicturePlace(int no, std::uint64_t whole);
bool          AlbumHasRoom();
// The album's records take the addresses of their pixels, as the game's inventions page gives them at its opening (CInventUserData::ResetAddress).
// A load leaves them empty, and what the page writes in the world is put back at its part's end, so a player's own menu asks this before each part.
void BindAlbum();
// In the step's run of PictureSeiton: the game's key for it takes the sort's own (this copy's menu's is put back after). False: no such run.
bool PictureSortKey(signed char &key);
// The lockstep's frame for the step (src\link; plan.md stage 7 task 4): each given player's input as every copy of its group
// has it for the frame, put into its tick row in place of what this copy's read made of a seat (a player another copy plays
// has no seat here), and the holder's into the game's first pad port (as the read puts it). After the frame's pad read,
// before its step. A player not given keeps its row as the read left it.
// A player's own asks of the world (design-principles A3, B2; plan.md a11): what its own parts on this copy asked since they
// were last handed to a tick (its menu's refreshes of the world, its menu's close's hero set active again, its quick-loadout
// panel's slot, its trade box's word), each
// run by every copy's step in the player's pass on the tick it is handed to. The pad read hands them to the tick's row while
// the tick rows are this copy's own; while they are the lockstep's (SetLockstepInputs: a link is open) the lockstep takes them
// with the player's input for its frame (link.cpp TakeOwnAsks) and every copy gets every player's with the frame (PutFrameInputs). So
// an ask made on a frame of a menu alone (no frame of the link's) waits for the next frame's input, never lost. A tick hands
// them to the step's kept asks (KeepAsks), where they wait for the step that takes each, never lost either.
struct PlayerAsks {
    static constexpr int kMaxRefreshes = 4; // a part's refreshes handed to one tick at most (its open and its 25th frame: two)
    static constexpr int kActiveHeroes = 4; // the heroes a status is kept for (the game's USER_CHARA_NUM: asks.cpp checks it)
    int              refresh = 0;
    int              active = -1; // the hero its menu's close set active again (the game's SetActiveChrNo), -1 none
    bool             skip = false; // its pause's event skip (the game's SkipEventStart)
    bool             eye_end = false; // its menu's close's end of its eye view (the game's ResetEyeView: view camera.cpp)
    PlayerLoadout    loadout;
    PlayerTradeInput trade;
    PlayerActs       acts; // its own menu's acts on its items, in the order made (acts.cpp)
    PlayerFishing    fishing; // its own menu's close's fishing (asks.cpp: the closes' own pieces)
    PlayerShowns     shown;   // its copy's words on the windows said to it (text_windows.cpp)
    mods::SaidActs   mods;     // other mods' acts it did here (state mod_door.hpp), in their order
    PlayerSettings   settings; // its own page's or menu's change of a session setting, the leader's (session_settings.cpp)
};
// The message windows the step reads (text_windows.cpp; DCO2-NEW-coop-s7-pal-lang): a player's copy's words on its windows, from
// its own row to a tick's asks (as many as the tick holds room for, the rest at the next: HandShown); a tick's words kept with
// the player's kept asks (KeepShown, from KeepAsks: by the window's serial, its last word in place of one not heard yet, none
// after its end), and a player's kept words heard by the step (HearShown, from RunWorldAsks, first: every copy on one step,
// before any pass reads a window).
void HandShown(PlayerShowns &from, PlayerShowns &to);
void KeepShown(PlayerShowns &kept, const PlayerShowns &words);
void HearShown(PlayerNo player, const PlayerShowns &shown);
// The windows a row reads (testhooks): each window of this copy the step reads by its sayer's words, its serial, its sayer, what
// the step reads (0 revealing, 1 at a page's end, 2 read to its end), and this copy's own window: its state (the game's CLSMES_*),
// page, pages, characters and its text's mark (FNV-1a of its laid-out characters' codes: two languages' texts differ in it).
// TextLanguage: this copy's language (the game's LanguageCode).
struct TextWindowNow {
    std::uint32_t serial = 0;
    int           sayer = 0;
    int           said = 0;
    int           own = 0;
    int           page = 0;
    int           pages = 0;
    int           chars = 0;
    std::uint32_t text = 0;
};
std::vector<TextWindowNow> TextWindowsNow();
std::vector<TextWindowNow> TextWindowsOf(PlayerNo player); // (those of the player's own talk in a town, which are in its slot: event_slot.cpp)
int                        TextLanguage();
// The record registry's lines (a place's start): the windows' words, their objects' serials and this copy's side to {}. The copy's start: their checksum part.
void ResetTextWindows();
void WindowsHandedOn(PlayerNo from); // (their event is another's now, HandEventOn: the windows said to them are nobody's, so who answers says them)
void TextWindowsToPlace(PlayerNo player); // the windows of that player's own event are the place's from here (event_slot.hpp EventToPlace)
void ForgetTextWords(); // (another copy's state is in: what this copy said of its windows was said to the world it left)
void TextWindowsStart();
void SetLockstepInputs(bool on); // (pads.cpp; the link's open and close. The link takes the asks: link.cpp TakeOwnAsks)
bool LockstepInputsOn();
// The link's work at each game frame's start (CoopSeamFrameStart, before its step; nullptr: none): a move of its frame clock
// there is the move alone, none of the frame's work in it (link.cpp Rephase's room for a shrink, s7-input-delay). (pads.cpp)
void SetFrameStartHook(void (*hook)());
// The step's kept asks (asks.cpp; DCO2-NEW-coop-s7-trade-asker; DC1's DCO-336: a command kept until it is applied): each
// tick's asks of a player (its frame's input, or unlinked its read) are added to what the player asked that no step has taken
// yet, and each waits there for the step that runs it, so a frame whose step runs no taker (an event's frames, the world's
// menu, a load; for the slot, a frame of no field) loses none. In the order made: refreshes added (at most kMaxRefreshes),
// acts appended (at most kMost: one more dropped, said), a hero, a slot or a fishing in place of one not run yet; a skip or an
// eye end once; a window's word by its serial (KeepShown). SHARED, carried, not summed (input until its step runs it, as the tick row); a leaving
// player's go with it.
void          KeepAsks(PlayerNo player, const PlayerAsks &asks);
// The town's fishing started as a menu's close starts it, in the player's pass, which is the caller's (a state's: fishing_as_giver.ipp).
void          StartFishing(PlayerNo player, int rod, int bait);
bool          LoadoutKept(PlayerNo player);
PlayerLoadout TakeLoadout(PlayerNo player); // (the quick loadout's slot: view\menu.cpp CoopSeamPlayerLoadoutKey)
bool          TakeEyeEnd(PlayerNo player);  // (its close's eye end: view\camera.cpp, in the player's key pass)
void          ResetKeptAsks(PlayerNo player);
// Each member's kept asks (KeepAsks) that run at the world's step (its menu's refreshes: the game's UserDataRefresh; its
// menu's close: the game's SetActiveChrNo; its pause's event skip: the game's SkipEventStart), in
// the member's pass, as the world's frame takes the tick's input (passes.cpp: its first step pass). The quick loadout's slot
// is the port's request block's, in the member's pass (view\menu.cpp CoopSeamPlayerLoadoutKey).
// step false: at a held frame (HoldFrame), its passes are no world step (WorldSteps counts none).
void RunWorldAsks(bool step = true);
// A player's own menu's acts on its items (acts.cpp; plan.md a11; DCO2-NEW-coop-s7-own-menu-acts).
// What a row does before a player's acts run, in its pass, on every copy (DC2_ROW_FIND_ON_ACTS).
void OnActsForTest(void (*act)(PlayerNo player, const PlayerActs &acts));
// The place the game's menu names by an address, on the copy that draws the menu (the menu's hand is a place), or nothing (an
// address no act names: a copy the menu keeps for itself); and a use's target (the game's ITEM_USE_TARGET type and object).
std::optional<ActPlace> MenuPlaceOf(const void *address);
std::optional<ActPlace> MenuTargetOf(int type, const void *target);
// A build-up's place in the weapon's own list of build-ups (the game's CheckBuildUp), the new weapon named by its number, or
// nothing (DCO2-NEW-coop-s7-own-menu-rest: the act names it by place, its byte holds no item number).
std::optional<int> MenuBuildUpOf(const void *weapon, int item_no);
// The player's form in this place as its own pick would name it (Monica's monster: the Monster Transform page's act, kForm; Max's
// Ridepod: the quick change's ask), none on foot. The copy that gives a state holds an arriver's body as its person's, so the arriver's
// copy says the pick again once it is in (link_state.ipp FormsBack).
struct KeptForm {
    HeroId    form;
    PlayerAct act; // (a monster's)
};
std::optional<KeptForm> KeptFormOf(PlayerNo player);
// Every copy's step: the member's acts the tick's row holds, each the game's own routine in its pass (asks.cpp).
void RunActs(PlayerNo player, const PlayerActs &acts);
// A press's acts (player_table.hpp ActSeen): whether one begins a press, how many acts from `from` on are one press's, and the bag's place an
// act takes from (nullptr: none, or no place of the bag).
bool            BeginsPress(const PlayerAct &act);
int             PressLength(const PlayerActs &acts, int from);
const ActPlace *ActTakesFrom(const PlayerAct &act);
// MenuSeiton's top (view own_part.cpp CoopSeamBagSort): the kind a sort's act starts from goes in the game's own, and the world's back after it.
void SortStarts(short *first);
// What the player's own menu has off its bag (in its hand, on its way between two places, set aside by Spectrumise) back in it, outside any pass: where the
// session ends under that menu (link leave_release.cpp; s10-ending-hand), for a save (loan.cpp) and before its seat's bag is another's (bags.cpp).
void MenuItemsHome(PlayerNo player);
// The player parts from the players here (StepOut): what its menu has off its bag is in the bag for them from now on, as the words to them say (MenusAsHome).
void MenuParts(PlayerNo player);
// The player goes by a way out, on every copy of its group in that step, its own too: what its menu has off a bag with no place for it goes from that hand to the
// items that wait for its profile (bags.cpp), so no two groups have it. Nothing, where the bag has a place: that is home on every side.
void MenuGoes(PlayerNo player);
// While one of these lives, the record is as it is with what every player's menu has off its bag at home, and at its end all is as it was: for a look at what
// changed (sync-world tell.cpp) and a save's image (loan.cpp). Nothing in between may change a bag for good.
class MenusAsHome {
public:
    MenusAsHome();
    ~MenusAsHome();
    MenusAsHome(const MenusAsHome &) = delete;
    MenusAsHome &operator=(const MenusAsHome &) = delete;

private:
    struct Was;
    std::unique_ptr<Was> was_; // (none: no menu had anything off its bag)
};
// The step's: whether a player whose menu is not open has something off its bag still (a menu something else ended puts nothing back), and that sent home,
// in the player's pass, after its acts (asks.cpp).
bool MenuLeft(PlayerNo player);
// Whether something would be off its bag still with all sent home: the bag is full to its last place.
bool MenuNoRoom(PlayerNo player);
void MenuLeftHome(PlayerNo player);
// A class change's act (kClass) says what it owes the player, the page's two tables' entries for the badge: the reward's (0 to 9) and the last class's item's
// number (1 to 255), in the act's quantity beside the pick's place in the page's list (0 to 15) and in its c. Nothing: a number out of its range.
std::optional<PlayerAct> ClassAct(const ActPlace &of, const ActPlace &seen, int pick, int entry, int item_no);
// The place ends for everyone in it, and with it their menus: what they had on its way to a place lands now, before the next place loads each body from what its
// hero wears (a hero whose hat, clothes or shoes are still on their way is loaded with no body: charasetup.cpp SetupMainUnit). At the load's start, on every copy
// (bodies.cpp). What a hand holds goes home in the next place's first step (MenuLeftHome).
void FlightsLandHere();
// Nothing in its hand, on its way or set aside: its world is gone (a load).
void MenuForget(PlayerNo player);
// What is off its bag still, taken out of the record: for a seat whose bag had no place for it (bags.cpp Give).
using HeldPlace = decltype(PlayerUserData::hand);
std::vector<HeldPlace> MenuTakeLeft(PlayerNo player);
// Whether its menu is open with an item in its hand: the place that item came from is empty, and only that menu knows which it is.
bool MenuHolds(PlayerNo player);
// Whether an item its menu set on its way lands in that place of its board: the landing writes over what is there (acts.cpp Land), so nothing else goes in.
bool FlightLandsAt(PlayerNo player, int place);
// The acts on the aquarium's fish (fish_acts.cpp; s9-aquarium-acts). A fish is named by its id in the table everyone's aquarium has
// (sync-items fish.cpp), whose part this is, handed in at the copy's start (link RecordsStart: players includes none of sync-items), a
// fish given as its place in the save: where the fish with an id lies now (nullptr: gone, or no place), the id of the fish in a place (0: none
// the table has), and what an act did to it: changed where it lies, gone for good (taker: the number of the player whose bag has it now, 0:
// nobody's), moved to another place. time: whether this player's menu is the one its tank's time runs in.
struct FishTable {
    void *(*find)(std::uint64_t id) = nullptr;
    std::uint64_t (*id_of)(const void *place) = nullptr;
    void (*changed)(const void *place) = nullptr;
    void (*left)(const void *place, int taker) = nullptr;
    void (*moved)(const void *from, const void *to) = nullptr;
    bool (*time)(const void *place, int player) = nullptr;
};
void             SetFishTable(const FishTable &table);
const FishTable &TheFishTable();
FishNote         FishNoteOf(const PlayerAct &act);
std::uint32_t    MenuDice(); // the state of the generator a menu's routine draws from now (inside its scope: its copy's own), for a note's dice
PlayerAct        FishAct(ActKind kind, const FishNote &note, int quantity = 0);
PlayerAct        FishNameAct(std::uint64_t id, const char *name);
void             RunFishAct(PlayerNo player, const PlayerAct &act, void *item);
// The inventions page's acts (invent_acts.cpp; s10-inventions).
PlayerAct IdeasAct(const IdeasNote &note);
PlayerAct InventAct(int card, int item_no);
PlayerAct MakeAct(const MakeNote &note);
void      RunInventAct(PlayerNo player, const PlayerAct &act);
bool ActsWait(PlayerNo player, std::optional<ActKind> kind = std::nullopt); // some of its menu's acts (of that kind) run in this step (the kept asks')
// Whether a step runs an act now (its sounds are the menu's that made it, on its copy: view's seams keep them quiet).
bool RunningAct();
// The hand's bytes as a copy may take them (no item, or an item of the game's tables): the anchor's check (link TakeRows).
bool HandFits(const unsigned char *bytes);
struct FrameInputs {
    bool             given[kMaxPlayers] = {};
    PlayerInput      pad[kMaxPlayers];
    PlayerTradeInput trade[kMaxPlayers];
    PlayerAsks       asks[kMaxPlayers]; // (trade: in trade[], as the frame's input carries it)
    PlayerHeld       held[kMaxPlayers];
    bool             replayed[kMaxPlayers] = {}; // an own player's frame from before this copy came (back) in (PlaysNow)
    bool             again = false; // the frame put in again (a loop of a menu alone ran no step): its trade words are kept already
};
// A frame's inputs into the tick rows; its trade words to the trade, kept until its step decides them (trade.hpp Heard).
void PutFrameInputs(const FrameInputs &inputs);
// Whether a pass runs now, and the player it runs for (nothing: none runs, or the plain game's one pass).
bool                    InPass();
std::optional<PlayerNo> PassingPlayer();
// Whether the player is in its first-person view (a floor's DngStatus.eye_view, a town's view mode EDIT_VIEW_MODE_EYE, as
// the player holds it).
bool InEyeView(PlayerNo player);
// Whether a window of the player's own is up on this copy (its menu or pause, a box or question of ours, its standing trade ask): its pad
// is the window's, and the step's is at rest (pads.cpp). What reads this PC's input past the pad asks here too (the quick-loadout panel).
bool OwnWindowUp(PlayerNo player, const PlayerOwnRow &own);
// View, each frame: whether this copy's player is under the lobby across its split window: then its game reads a pad at rest, and its new presses
// (kInput bits) are given back, for that lobby. And a press the game reads as its player's, held till it is 0: the window's lobby opens by the menu's own button.
int  PadsAreAway(bool away);
void PutPress(int buttons);
// The player's first-person pitch (a floor's viewAngleV__2, a town's eye tilt, as the player holds it) while it is in that
// view, else nothing.
std::optional<float> EyePitch(PlayerNo player);
// The body the game's globals name now (the passing player's in its pass), or nullptr outside a dungeon.
CActionChara *PassBody();
// The world's steps: one for each tick whose input the world's step took (its first step pass after the tick's pad read), the
// same on every copy. TickStepped: whether the world has stepped since the last tick's read; TickRead: a tick's read (pads.cpp).
unsigned long WorldSteps();
// CONST. How many of them a second has: the world's frame is two clock ticks (K10; session lockstep.hpp). A time counted in steps is
// written with it, never as 60 (discs-names: a word came again after 8 s, not 4).
inline constexpr unsigned long kWorldStepsASecond = 30;
// The world's steps since the place started (StartPlaceSteps: as its fields are dropped, bodies.cpp): the same number on every
// copy in the place, where WorldSteps counts from each process's own start. What the step keeps and sums reads this one.
unsigned long PlaceSteps();
void          StartPlaceSteps();
bool          TickStepped();
void          TickRead();
// A held frame ran on this copy beside its own menu (view\menu.cpp): the next pad read starts a tick, as on every copy (open_tick.hpp; pads.cpp).
void          HeldFrameRan();
// The record registry's line (passes.cpp g_statics; a session's start): the game's statics made co-op's, as at a boot.
void ResetActorStatics();
// The angle of the camera object the place's step turns sticks by, as it is now (nothing: no such camera), and the object.
std::optional<float> DrawnCameraYaw();
const void *StepCameraObject();
// A camera's eye and the point it looks at, as a player's input carries them (PlayerInput.eye).
PlayerEye EyeOf(const mgCCamera &camera);

// The swap round trip's counts (DC2_SWAP_CHECK=1 turns the checks on: the players_swap_round_trip row). A pass check: every
// field of the swap set holds the same bytes before another player's pass and after it (the resident's values come back);
// a pure check: every field goes in and out with nothing run between, and both sides come back bit-equal. roles_faults (always
// counted): step passes at which the resident was not the player whose values the globals hold (a change with no hand-over).
// LOCAL, lifetime: process. This copy's test's own counts; nothing of the step reads them.
struct SwapStats {
    long swaps = 0;
    long checks = 0;
    long faults = 0;
    long pure = 0;
    long pure_faults = 0;
    long roles_faults = 0;
    int  fields = 0;
    int  unlisted = 0;            // field names handed in that the swap set's table has no line for (0)
    const char *first_fault = ""; // the first field found changed
};
SwapStats GetSwapStats();

// The event's taker (taker.hpp), for the rows: the taker of the place's event and sub game now (nothing: none, or the holder's),
// and what the last tick of an event's loop read as "the player": the player whose values were in the globals and the player
// whose body the scene's player slot named (the game's GetCharacter(player_chara), as get_player_character_slot answers);
// and the most runs of one once routine (an event's setup, start or loop, a sub game's loop) in the taker's pass since the
// last call (the rows call it every frame: more than one is a once routine run more than once a tick, steplint's once class).
// LOCAL, lifetime: process. This copy's test's own record; nothing of the step reads it.
struct EventRunStats {
    long loops = 0;
    int  as = 0;        // the player the loop ran as (0: the plain game's, no member)
    int  slot = 0;      // the player whose body the player slot held (0: none of the players')
    int  most_once = 0; // the most runs of one once routine since the last call
};
std::optional<PlayerNo> EventTakerNow();
// Who started the event that runs: who set it off where its scene runs as another player's hero's, else its taker.
std::optional<PlayerNo> EventStarterNow();
std::optional<PlayerNo> SubGameTakerNow();
// Another player's sub game runs here. For inside the player's own pass, where the game itself answers that none runs.
bool AnothersSubGame(PlayerNo player);
// A sub game that has ended is nobody's, wherever the game ended it: in its player's own menu's close, or outside every pass (the town's way out at its
// edge, editloop.cpp GetSquareEvent). Once a step, before the players' asks: whoever starts next is its taker, not who fished last.
void DropSubGameOver();
// Each player's own fishing (s9-fishing-own): in a town with members the sub game is its taker's alone, and the others walk
// beside it. Fishes: the player does now. AsSubGameTaker: a race's block in the taker's pass (the sub game's loop, once a
// tick), the taker used up when the sub game has ended (the plain game, or with no taker: the block as it is).
bool OwnFishing();
bool Fishes(PlayerNo player);
// Any number fish at once (DC1 DCO-02, DCO-22). Fishers: who does here now, lowest first; FirstFisher the lowest; FisherIn the one whose pass or draw runs.
// AsFisher: the block in that one's pass, or in the pass that runs where it is its own; false: it does not fish, nothing ran.
std::vector<PlayerNo>   Fishers();
std::optional<PlayerNo> FirstFisher();
std::optional<PlayerNo> FisherIn();
bool                    AsFisher(PlayerNo player, const std::function<void()> &block);
// Around a copy's draw of the place: the window its player's catch is shown in, its own; and whose the scene's window 1 is now (nothing: the place's).
void                    CatchWindowIn(PlayerNo view);
void                    CatchWindowOut();
// The scene's windows open and close by a step the town (EditStep) and a floor (its draw) give the ones that are in: a fisher's lies in its slot then. StepCatchWindow:
// the fisher's whose pass runs, in a town, once a tick on every copy. StepCatchesBeside: on a floor, after CatchWindowIn: every fisher's this copy's draw does not step.
void                    StepCatchWindow();
void                    StepCatchesBeside();
std::optional<PlayerNo> CatchWindowOwner();
int  AsSubGameTaker(const std::function<int()> &block);
bool ForEachFisher(const std::function<void()> &block); // the block with each fisher's fishing in (a draw's); false: nobody fishes
// The player whose door (chest, book) the town's own event is, from its start until it is over (s9-part-house); nothing with
// none running, or in the plain game. TownEventIdle: the town says none runs.
std::optional<PlayerNo> TownEventTakerNow();

// The player in this place who plays one of those persons (party bits by USER_CHARA), the lowest; none: nobody here does (bodies.cpp).
std::optional<PlayerNo> PlaysHere(unsigned persons);

// The floor picked in the floor list is loaded: its opening scene is its hero's, not whoever took the gate (taker.cpp).
void FloorArrives();
// A floor event's menu's open (view menu.cpp CoopSeamDngMenuInit) in the pass of the player whose event asked it (taker.cpp).
void OpenDngEventMenu(void (*own)());
void                    TownEventIdle();
EventRunStats GetEventRunStats();

} // namespace coop
