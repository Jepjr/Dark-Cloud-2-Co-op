// leave.hpp: one player's way out of a place while the others play on (s9-floors-apart; design-principles G1, G2). Jep, 2026-12-16.
// DC1's answer: coop_worlds.cpp CoopWorldsTakeExitDecide, CoopWorldsGatePicker (who takes a way out goes alone, with its own floor
// list), CoopWorldsStorySceneLeaves (a story scene that moves the party takes everyone).
// DC2's ways out all ask their taker first: an event's question ("leave?": a gate's, a town's edge's, a train's), whose first answer
// leads away, or the player's own menu (the world map, the floor map's way to town, the escape item, the support character's return).
//   A question (kQuestion): the press that answers it is held for one step on every copy (CoopSeamEventButton). Between two steps the
//     link parts the players (link_leave.ipp), and on the next one the goer's copy reads the press, the others' the cancel button: the
//     game's own script takes the goer away there and closes the event here, by its own "no".
//   A menu (kMenu): its close says the act kLeave; every copy's step asks here, and the goer's copy then runs the game's own lines of
//     that close (CoopSeamDngLeave, CoopSeamTownLeave). The others run nothing. It is said at the menu's YES, as its fade begins, and gone by as
//     the menu shuts (way_ahead.hpp).
// A question whose "yes" is a story scene now (its save flag not set yet) is asked of nobody: everyone goes, as the game has it.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "coop/core/join_wait.hpp"
#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/story_place.hpp"
#include "coop/players/way_ahead.hpp"
#include "coop/players/way_price.hpp"

namespace coop {

// The way out asked in the step just run, not answered yet: its taker. Nothing when none is, or its cursor moved off the answer.
std::optional<PlayerNo> LeaveAsked();
// The link's answer, between two steps. goes: this copy's players go that way (the taker's copy, or everyone's: nobody parts);
// else they stay. alone: no other copy steps this place with this one from here on (way_ahead.hpp).
void LeaveAnswered(bool goes, bool alone);
// Whether that player's menu on this copy still fades after its YES to a way out (view menu.cpp WayFades), given by view as SetFloorLeft's is.
void SetWayFades(bool (*fades)(PlayerNo));
// Whether a menu's way out is gone by in this loop though the world is held by that menu alone (way_ahead.hpp GoesHeld): the loop runs to its way out.
bool WayGoesHeld();
// What this copy's view ends as the floor's loop ends by a way out (its own menu and pause: view menu.cpp EndOwnMenuWithFloor), given by view at
// its start (players includes no view). FloorLeft runs it, between the way out's lines and the loop's exit.
void SetFloorLeft(void (*end)());
void FloorLeft();
// Whether the way out that is asked leads to a place whose story scene is still to come (a menu's pick, an edge's or a gate's question,
// leave.cpp WayOutNow): everyone in the session is asked before anyone goes (sync-story StoryWay; DC1 PickRefuseApart, GatherRefuseApart).
bool LeaveToStory();
// A player goes to a place they were called to (a yes to a story's call or a floor's): the one call for it, for any player and any place (DC1
// netplay_loads.ipp:26 NetplayGoToFloor, :38 NetplayGoToTown). In the step, every copy of its group alike; the link parts them as by any way out, and
// their copy loads the place by the game's own change of place. false: another way out or an event of the place first: ask again.
bool LeaveFor(PlayerNo player, const PlaceAhead &place);
// ... to where another player stands, as they say it themselves, a frame at a time: to their town or floor, then in by their house's door. Nothing
// while they are between two places, while this one is not free to go, or once both are in one place (the meeting is the link's: link_meet.ipp).
void Follow(PlayerNo player, PlayerNo caller);
// Whether the way out asked is LeaveFor's or its place's again: a menu its player opened since ends with the place.
bool LeaveCalled();
// The way out asked, as a name of where it leads: the same for the same way asked again (sync-story: a yes given to it from afar).
std::uint32_t LeaveScene();
// ... and as what a call of its goer keeps (story_call.hpp Start); an event of the place so (row: its question's, -1 none).
story_call::Start LeaveStart(PlayerNo goer);
story_call::Start EventStart(PlayerNo setter, int event_no, int row = -1);
// The place that player stands in here, as a number (0: between two): what a held start was asked in.
std::uint32_t PlaceHere(PlayerNo player);
// What a player asked for while others were apart begins by itself (DC1 coop_worlds.cpp:13535 CoopWorldsStoryGatherDue), in the step on every copy: the
// door's event as its press starts it (the player stands where it is), the menu's way out, or the place's event, whose question is
// answered as before (QuestionPad). false: it is not in this place any more.
bool BeginStart(PlayerNo starter, const story_call::Start &start);
// _GET_PADDOWN's answer (support_talk.cpp CoopSeamTalkPad): the cursor of that question goes to the row answered.
void QuestionPad(int *down);
// A dungeon's floor by its record's place in the save plus one, as a player's word says where it stands (PlayerAway::floor); 0 and nothing: none.
std::uint32_t             FloorRecord(int stage, int floor);
std::optional<PlaceAhead> FloorOfRecord(std::uint32_t record);
// The town this copy's players stand in, loaded again by the game's own change of mode into it (link link_again.ipp), from a house of its too:
// the act its player asks it by, and the place as one ahead. Its player stands after it where it stood, or before that house's door. A floor is
// not loaded again: its load heals the party and takes the floor's keys (its own spec).
struct WayAgain {
    PlayerAct  act;
    PlaceAhead place;
};
// part: the part of Palm Brinks to load it with (10: none; 0: as here).
std::optional<WayAgain> AgainWay(PlayerNo player, int part);
// Palm Brinks is loaded without the part the load asked for, as three others are held there and the scene has slots for no more (four players in four
// parts): where that load puts its player may have ground in that part alone, so it starts at the town's own start, by the way of KeepPlace: on the
// first frame it has the control, before which no body falls. Every other load brings its own part beside theirs (core town_map.hpp RoomsWithOwn).
void StartsAtTownStart();
// The town around that player, as a load names it: in Palm Brinks their own part (10 to 14; 10: the whole). -1: a house beyond a house, not known.
int TownAround(PlayerNo player);
// Why it may not start now, for that player of the goer's copy; none: it may. The same on every copy of the group between two steps: looked at
// before it is asked for, on the act's step, and on the frame the players part (link_leave.ipp).
const char *AgainWaits(PlayerNo player);
// The act's step, on every copy: the way out asked. Nothing where it has to wait, or a story scene would begin there: the link asks again.
void LeaveToLoadAgain(PlayerNo player, int map);
// Whether the way out asked is that one; and given up, on every copy alike, before anyone went.
bool AgainAsked();
void AgainDropped();
// Whether a way out stands asked, answered and not gone yet: its taker is between two places.
bool LeaveUnderWay();
// Whether an event runs here whose player is that one: who went by its question stands in it until it is over (its body is the
// event's "player": link_leave.ipp steps it out after).
bool InItsEvent(PlayerNo player);
// That player is cut off with its body still standing in its event here, and what is open is that event's menu: a screen no one here can close,
// and no state goes in under it (state_carry.cpp PlaceNow), so its player could not come back either. In the next step it closes, choosing
// nothing, and the event is over here by the game's own end (JumpStays), as for who stays when another goes. On its own copy it goes on. A
// scene of the story keeps its menu, its player and its body. Between two steps, on every copy of the group alike.
void LetEventMenuGo(PlayerNo player);
// That player's buttons come no more, and their body stands here in a talk of the place's, or in a scene of the story: it is who is
// here's from the next step (pads.hpp OutsidePlayer: who leads those of the group who are here), its words on the screen too, so it ends by
// their press, as for the group that stays (DC1 DCO-706: a copy keeps its own player's talk alone). A scene of the story keeps its cast: it is
// nobody's, run as before by the holder's values and answered by who is here; one whose player is not the holder stays as it is. A door goes by
// itself and stays its player's. An open menu is LetEventMenuGo's. Between two steps, on every copy of the group alike.
void HandEventOn(PlayerNo player);
// That player's town event (a door: a chest or a book is its opener's own event) goes on here without them, stepped out (StepOut): the lock of their control it
// counted up in their values is given back in this step, in their own pass, for its end comes in another's (DC1 DCO-882: what one who is gone held
// ends in one named step of the leave). Nothing where none runs that is theirs. Between two steps, on every copy of the group alike.
void TownLockGoes(PlayerNo player);
// Whether a dungeon's floor list is open here as an event's menu, a floor's or a town's (event_func.cpp _GOTO_DNG_MAP): the one answer to it. A
// floor is being chosen and nothing else goes on: no key's menu, no scene, and not the world map's list, which is its player's own menu.
bool AtFloorList();
// The town a friend new in the session starts in (s8-drop-in), by its map number: the town the players are in (its houses are its), a
// dungeon's the town its floor map leads back to, from its floor list too (AtFloorList). None now (an event or a scene runs, or a
// map no game starts in), and none is guessed: why the friend waits, asked again later. A story scene ahead in that town is no wait: the
// friend walks the town at once and the scene is held for everyone (leave.cpp HeldAtLoad).
struct TownToJoin {
    int      map = -1;
    JoinWait waits = JoinWait::kNone; // (kNone with a town, and only then)
};
TownToJoin JoinTown();
// The same between the load of a town that a jump or a way within the town's mode led to and the step that starts the event it asked for there
// (editloop.cpp EditMapJump, then CScene::RunEvent): that event is a scene, one a script's jump names or a story scene of the arrival, and nothing of it
// has run or loaded. No town: no such moment, or no friend's game starts here (waits says why).
// spot: it is a spot's (taker.hpp HoldSpotScene), which may be in a house: the house's town then, and the friend goes in by its door (link StartInTown).
// story: its players went to that scene by a way each copy took alone (link SceneGoers): known to be one, and in a house as a spot's.
TownToJoin TownBeforeScene(bool spot, bool story = false);
// A step of the town between such a load and its event, for the state to be taken at: the event asked for by a script's jump, or by a spot (taker.hpp HoldSpotScene), starts a step later. The mark
// is the game's own mode that resumes no script (EVENT_COMMAND_UNK_1), so it is in the state. false: none asked for, or the walk's step: nothing held.
bool HoldEventAsked();
// ... and the ask put back, as that step is over.
void AskHeldEvent();
// In by the door here that leads to the house of that map's name (the test hook's). Empty: it does; else which houses the doors here lead to.
std::string OpenDoorOf(PlayerNo player, std::string_view house);
// The next step's: whether one is held, and held no more.
bool TakeHeldEvent();
// Whether the area about to start (its argument in place, before its LoopInit) opens with a story scene: a friend may come into that one
// by the area's start (link SceneTakes).
bool SceneOpensArea(int loop_no);
// Whether any event of this place runs.
bool EventRuns();
// The same, or a scene nobody took: one asked for, a town's by who has the control (event_run is over as it starts, editloop.cpp:2112), a
// floor in any mode but its field's (its events never set event_run), or a player's own (event_slot.hpp): what it loaded is in use, so one who
// comes to the floor waits for its end, behind its own card (link_state.ipp StateMayFit).
bool SceneRuns();
// The world in its field and no event or scene of everyone's in it (a player's own event may run: event_slot.hpp).
bool PlaceFree();
// A scene everyone sees plays, or the menu it opened is up, by the place's own mode: not a town's door, which is its opener's, nor a player's own
// event, but where that one's values are in (event_slot.hpp EventIn: its own copy's draw).
bool SceneShown();
// What runs is players' own events alone: one who comes needs none of their ends (event_loads.hpp).
bool OwnEventsAlone();
// The world in its field and no scene in it: in a town the loop stays in its walk while an event runs, so WorldInField alone does not say it.
bool FieldAlone();

// A script's own jump (s9-jump-apart; DC1 CoopWorldsTakeExitDecide at a script's _MAP_JUMP): the event's tick just ended on a way to
// another place, not acted on yet. A time gate and a door with a script of its own ask nothing, so their event has run on every copy. Its
// player goes alone; everyone goes (nothing here) when the event is nobody's, is a story scene or wrote a save flag (DC1
// CoopWorldsStorySceneLeaves), or is a floor's own with the floor list in it (its gate's question was answered).
struct Jump {
    PlayerNo      goer;
    std::uint32_t door; // the arrival's name: a house by its map, 0 outdoors again, kWayBehind any other place
};
std::optional<Jump> JumpAsked(int request);
// Whether a story scene is still to come where that jump leads (SD 144): everyone goes.
bool JumpToStory(const Jump &jump, int request);
// Who stays: the event is over here by the game's own end, its picture, its music and the place's characters given back. The answer
// the place's loop acts on then (its event's end: the camera and the control are the player's again).
int JumpStays();

// The step's (acts.cpp kLeave, every copy's): a player's own menu closed on a way out; the three numbers are the menu's result.
// False: another way out is being answered (the player is told: story_call NoteWaits), or it has not the price: nothing is taken.
// price: paid as the way out is taken (LeavePays), never before. shuts: its menu still fades (way_ahead.hpp).
bool LeaveByMenu(PlayerNo player, int loop, int map, int floor, WayPrice price = WayPrice::kNone, bool shuts = false);
// Between two steps, every copy of the group alike. Whether the way out asked can still be paid (a powder given away while everyone was asked:
// it is refused, nothing taken); and its price paid, once, as the link parts that player from the others or everyone goes.
bool LeavePayable();
void LeavePays(PlayerNo goer);
// The defeat of everyone down begins (downs.cpp), in the step: a menu's way out not answered yet ends, unpaid. The defeat has its own.
void LeaveEndsInDefeat();
// Who stays on a floor another player left by its way out is asked to come along (s9-come-along; DC1 coop_worlds.cpp:16230 AskAlong): the
// act that follows it, the player's own as its menu's close would make it, asked between two steps before the link's answer is given
// (LeaveAnswered). The floor map's way (to town): the same one. A gate's: the floor list, as its "yes" opens it (loop LOOP_DUNGEON, the floor
// behind the gate as the dungeon's floor first: CoopSeamDngLeave asks it, DNG_EVENT_FLOOR_START, the game's own floor list event; DC1 NetplayGoToFloor(map, -1)). Nothing in a town
// (SD 140), with a story scene behind it (everyone was asked: the ready box), or for any other way.
std::optional<PlayerAct> AlongAct();
// A player's way from a floor to its dungeon's town, as an act of its own, by the game's own way there (the floor map's); nothing: not now, and why. For one
// who was cut off for long and whose group stands on that floor no more (link link_town.ipp).
std::optional<PlayerAct> TownAct(PlayerNo player, const char **why);
// Whether the running event is a floor's that holds the floor list, the load of the floor picked and its opening.
bool FloorListEvent();
bool FloorInRain(std::uint32_t place); // a floor by its player's word (PlaceWord): its map is the one it has in the rain
bool FloorWayEvent(int event_no); // a floor's event of that number is one: a gate, the list, the walk-in
// Whether the number is an exit gate's of a floor, and whether that gate is locked still: its question and its key are then its player's own. Open, the same
// number is the way on, which everyone is asked along to. (Never Starlight Canyon's, the perch: there the key is the way on, in one run of the script.)
bool IsGate(int event_no);
bool LockedGate(int event_no);
// Between two steps, once a frame: one floor more behind this place's ways out asked for its story scene (story_place.hpp AskFloorsAhead),
// so the "yes" that needs them all asks none.
void AskWaysAhead();
// The number of the event the game starts (taker.cpp, every RunEvent).
void NoteEventNumber(int event_no);
// ... and what was noted last: the event that runs, or ran last on this floor (-1: none yet).
int EventNumberNow();
int  EventNumberNow();
// The record registry's line (start.cpp).
void ResetLeave(PlayerNo player);
void ResetEventNumber();

} // namespace coop
