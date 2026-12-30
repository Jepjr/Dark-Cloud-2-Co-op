// event_slot.hpp: a player's own event (s10-own-event; debug\notes\own-event.md; the owner, 2026-12-23: a chest, a talk, a shop or a menu of
// one player's holds nobody else). Internal to players and view; the link asks SilentEventAct alone. Jep, 2026-12-23.
// The game has one event: one script, one camera for it, one window, one mode of the floor. An own event has a slot by its player's row: what
// one running event has of its own. The game's start, loop and end run once a tick in that player's pass with the slot's values in the
// globals; between them the globals are the place's, whose mode stays the field's, so the floor's own frame runs for everyone. It is
// shot.hpp's way for a Spheda shot, made for any event of a floor's; no rule of the game is here.
// A town's talk is the same (landing 2): its slot has the scene's fade and windows too. What it cannot have beside others, it asks as the
// place's event (EventToPlace).
// Two parts of a slot: its loop values (the mode, the cameras, the pause bits, the status bar), in for every pass of its player, for the
// player's own step reads them; and the whole (its script's program, sequences, handles, characters), in for the event's tick and for a
// draw alone.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "coop/core/player_types.hpp"

struct SaveDocument;
struct SYSTEM_SCRIPT_INFO;
class mgCCamera;
class mgCMemory;
class ClsMes;
namespace dc2::io {
struct FileReadState;
}

namespace coop {

struct PlayerAct;
struct PlayerEye;

// Whether events are their players' own here: on a floor with members (not the plain game).
bool OwnEvents();
// The events of a floor that are their player's: each a press or a step of one player's, none of which loads a script or a map
// (own-event.md; debug\build\lint\scriptlint.py reads every floor's scripts at each new pin). Any other number is the floor's, and is logged.
bool IsOwnEvent(int event_no);
// The lesson a monster asks after Max's first blow on it (vanguard.luau), once a save: taker.cpp says whose it is.
inline constexpr int kHitLesson = 2510;

// A guide (levelling up, the Ridepod's wheels, the magic sword, the random stones) that was asked and did not begin, or was called off: it is not seen yet, so the
// game asks it again, of whoever next comes to it. Any other event: nothing.
void GuideNotRead(int event_no);

bool                    HasEvent(PlayerNo player);
bool                    AnyEvent();
// Whether the player's own event on a floor ended since the last look: the press that ended it asks nothing (the game's event ends in a frame of its own,
// with no look for a new one in it).
bool                    TakeEventEnded(PlayerNo player);
bool                    EventJustEnded(PlayerNo player); // what this tick's look found: the ball's step comes after it, on the same press
std::optional<PlayerNo> EventIn(); // whose slot's values the globals hold now
// Whether the player's own event stands and the place's own is not over it: what its script hides, it hides for its player's screen. EventOnScreen: this
// copy's draw shows that event (its slot is in).
bool EventStands(PlayerNo player);
bool EventOnScreen(PlayerNo player);
// Whether the window is one of the place's scene's: an event's words or its question.
bool IsSceneWindow(const ClsMes *mes);
int                     EventNumber(PlayerNo player); // -1: none runs
int                     EventThing(PlayerNo player); // the chest or monster it is about (-1: none, or another kind)
const PlayerEye        &EventEyeBefore(PlayerNo player); // the camera its player had as it began
// Whose event's script runs now (inside its tick): its sounds are that player's copy's alone.
std::optional<PlayerNo> EventScriptOf();
// The camera the player's own event is seen by, on its player's copy (that copy's input's eye); nullptr: none runs, or the floor's camera.
mgCCamera *EventCameraOf(PlayerNo player);
// The script gives an item (CoopSeamScriptItemGiven); the chests of own events whose item is not given yet, a bit each (chest_event.hpp).
void          NoteEventGift();
std::uint32_t EventChests();
// Whether it is one of the scene's places for an event's characters; the one there goes, with its textures (event_loads.cpp).
bool EventCharacter(int slot);
void DropEventCharacter(int slot);

// Whether the player's event can start now; it is asked again by its player's next press if not.
bool EventCanStart(PlayerNo player);
// Whether what the event is about (the chest, the monster, the stone) is another player's already: a press on it asks nothing.
bool EventThingTaken(PlayerNo player, int event_no);
// Its player asked it, in that one's pass: the slot is that player's from here, and its next tick runs the game's setup (an event that does not start
// then is over).
void BeginEvent(PlayerNo player, int event_no);
// The same for an event a routine of the game's starts itself, by RunEvent in its player's pass (Spheda's: shot.hpp): the slot is made and in, and
// the game's RunEvent goes on in it. False: no room. EventBegunInStep: that routine is over; it goes out with the pass.
bool BeginEventInStep(PlayerNo player, int event_no);
void EventBegunInStep(PlayerNo player, int place_camera);
// Whether the talk just asked of the town's scene is with somebody who talks to another player: a press asks nothing then, whatever the talk is.
bool TalkIsWithTaken();
// A town's: the talk, or the save, the player's press asked of the scene (CScene::RunEvent) is that one's own, and nothing is asked of the scene any more. False:
// none was asked, or a talk waits for the others' to end.
bool BeginTalk(PlayerNo player);
// The same for a town's chest or book, or a house's window (its door's Building Info), asked in the player's walk (town_box.ipp); a chest that another
// player opens asks nothing, and a house has room for everyone at its window. Any other door stays the town's, and so does the walk into the house.
bool BeginBox(PlayerNo player);
// A spot of the town that is its player's own (town_spots.ipp), just asked by that player's press or walk: begun, or a press that asks nothing (another
// has it). false: not begun, or no such spot; the ask stands where it is the town's.
bool BeginSpot(PlayerNo player);
// Any other event of the town just asked, whose script comes to a question having done nothing but its player's own (story_place.hpp AsksAlone): a gate's, a town's
// edge's, a train's, a door's. The question is that player's; its answer says whose the rest is (leave.cpp OwnAnswer). Several may read the same one.
bool BeginQuestion(PlayerNo player);
bool AsksInSlot(PlayerNo player); // such an event of the player's runs
// The answer on that line, confirmed while another player's way out was being settled: kept (-1: none any more), and taken in the next step, where its cursor still
// stands there (leave.cpp CoopSeamEventButton). One player's yes is never lost to another's.
void KeepAnswer(PlayerNo player, int line);
bool TakeKeptAnswer(PlayerNo player, int line);
// Whether its script has an effect of its own now, which no state holds: who comes waits for its end, about a second (event_loads.cpp EventReadsUnderWay).
bool EventHasEffect(PlayerNo player);
// Whether the player has a house's window open, the town as it stood kept for its end (georama_own.cpp AnotherEditorOpen).
bool HouseWindowOpen(PlayerNo player);
// Whether a player has a town's chest open: the part it stands on keeps its place (link link_words.ipp, sync-items SettleTown).
bool AnyTownChest();
// Its tick, in its player's pass (view talk.cpp CoopSeamTownTalks). TalkAsksMenu: inside it, the menu its script asks for is its player's own
// (EventMenuNo below), and the talk waits; a shop's keeper is free for the others meanwhile.
void TalkAsksMenu(PlayerNo player);
// What the script of the event that is in asks of its next name entry: kept in its slot. False: no own event is in, so the game's one place is it.
bool KeepEventKeyword(const char *keyword, const char *topic, int code);
void TickTalk(PlayerNo player, void (*start)(int), const std::function<void()> &run);
// A talk that asks for what the place has one of (a menu of the town's loop, characters, another script) is the place's event from there, as it
// stands, in the globals: every copy's, in one step. keeps_fade: the place's own fade stays (its player goes away, the others stay).
void EventToPlace(PlayerNo player, bool keeps_fade);
// Whether a talk that asked for another script waits still: the place has one script, and the others' talks run in it.
bool TalkWaitsForScript(PlayerNo player);
// Whether that player's town talk has changed something the save keeps and is not over. Not in a shop's open page: a shop's talk pays nothing itself,
// what it notes first ("has been here") is whole, and its player may be in it for minutes.
bool TalkIsHalf(PlayerNo player);
// A player (but this one) with such a talk, here or in another place (PlayerAway::half): a save taken now has half of it.
std::optional<PlayerNo> TalkHalfDone(std::optional<PlayerNo> but = std::nullopt);
// Every such talk here but that player's is ended by its script, unseen (CallEventOff): the others lose its last words, not what it gives.
void HalfTalksOff(const char *why, std::optional<PlayerNo> but);
// A save's image was built (bags.cpp CoopSeamSaveImage): whether it has half of such a talk is kept, for a floor's record is written later.
void FloorEntryTaken(const SaveDocument *document);
// Whether the town runs an event of everyone's: the own talks stand still meanwhile, and go on after it.
bool PlaceHoldsTalks();
// Its tick, in its player's pass with that one's screen fade in (run: the game's RunMainEvent).
void TickEvent(PlayerNo player, int (*run)());
// The menu its script asked for (the bag is full, pick an item) is its player's own: on that player's copy alone (view menu.cpp OpenEventMenu),
// beside the floor's frame, and its close is an act every copy's step runs (ActKind::kEventMenu). EventMenuNo: which one the event waits for
// (1 to 99, another for each), 0 none. The script goes on at the answer; item_no: what a use-item menu picked, -1 nothing.
int  EventMenuNo(PlayerNo player);
void PutSaveMarks(PlayerNo player); // in a part of its menu: what its save's script wrote for the file, into the record as the part has it
void PutEventMenu(PlayerNo player); // what it asked for, into the game's menu argument, as this copy opens it
void AnswerEventMenu(PlayerNo player, int menu_no, int item_no);
// It ends where it stands, and what its script had set goes back: its player left, dropped or fell, or an event of everyone's starts.
// A town's talk whose script has changed something the save keeps is ended by that script first, unseen (talk_end.ipp; own-event-cut.md): what it
// took it has paid for. No other: own-event.md has what each kind keeps. but: whose stays.
void CallEventOff(PlayerNo player, const char *why);
void CallEventsOff(const char *why, std::optional<PlayerNo> but = std::nullopt);
// A player whose copy nobody hears holds a chest, a monster or a villager while its event waits for its answer (a stop at a message, a menu). The leader's
// copy says so, as an act of its own player's (the link's EventOfSilent; std::nullopt: no such event, or a floor's that has given its item): every copy runs
// it on one tick, the silent one too as it comes back, and the event's next tick calls it off if it waits then. One still going on by itself goes on.
std::optional<PlayerAct> SilentEventAct(PlayerNo player);
void                     LetSilentGo(const PlayerAct &act);
// Whether a talk is being ended so now: its script reads each message as shown and closed (CoopSeamMesStepView, CoopSeamEventButton), and no sound is made.
bool TalkEnds();
// Whether that event of a floor is a door's: asked by a point of the map (CScene::RunEvent), not by the floor's own look.
bool IsDoor(int event_no);
// How many of the player's events were called off on this floor: with each, the fade it left on its player's screen goes too (view CoopSeamDngFadeStep).
int  EventCuts(PlayerNo player);

// passes.cpp, around each step pass of the player: the loop values in and out.
void EventPassIn(PlayerNo player);
void EventPassOut(PlayerNo player);
// Around the draw of a copy that shows the player: the whole slot in. False: it has none.
bool EventViewIn(PlayerNo player);
void EventViewOut();
// The own events a copy's draw does not show: their cameras and message windows move once a frame there too, as where the draw shows them.
void StepUnseenEvents(std::optional<PlayerNo> seen);
// The effects a script of the other own events made (a monster's magic), in the world for everyone.
void DrawUnseenEventEffects();
// One who comes (event_loads.cpp), with no own event here yet: the work with the scene as the player's event has it, its room's stacks, texture blocks
// and characters in; what the work loads stands in the slot after it. made: such things stand there already. EventRoomAnew, inside the work: the
// room's memory from the start, as the event's start makes it. EventRoomArenas: the room's memory, then its stacks 5 to 8.
void                           WithEventRoom(PlayerNo player, bool made, const std::function<void()> &work);
bool                           EventRoomAnew(PlayerNo player);
std::vector<const mgCMemory *> EventRoomArenas(PlayerNo player);
// The game's one queue of background reads (view own_part.cpp CoopSeamReadQueue): each own event reads through one of its own.
void EventReadQueue(std::shared_ptr<dc2::io::FileReadState> *slots, int count);
void DropEventReads(PlayerNo player);
// The look with that event's queue in the game's slots, whatever is in now; what was there is back after it.
void WithEventReads(PlayerNo player, const std::function<void()> &look);
// What a row reads of a running own event, on this copy: its first texture block; its memory, in quadwords from the floor's stack 4, and that one's
// size; how many of its models' pictures are its own, and how many another event's or gone; the words open (window * 100000 + message, 99999
// for a text the script gave itself, -1 none);
// how many of its windows' message tables are not the place's of this copy.
struct EventSeen {
    int       block = -1;
    long long memory = -1;
    int       size = 0;
    int       own = 0, elsewhere = 0;
    int       words = -1;
    int       tables = 0;
};
std::optional<EventSeen> EventSeenNow(PlayerNo player); // nullopt: none runs
EventSeen                PlaceStackNow(); // the place's own stack 5: its memory and size alone
// An area starts (CoopSeamAreaStart), before it makes its texture table: the blocks past the game's went with the last floor's. A town's table has
// pictures of its own in blocks of those numbers.
void EventAreaStarts();
// DngStep's status bar, once more for each slot's own.
void EventBarsStep(const std::function<void()> &once);
// Once with the scene as it is, and once with each other running slot's characters in it: the floor's step and draw of an event's characters.
void WithEventCharacters(const std::function<void()> &once);


void ResetEventSlot(PlayerNo player); // the registry's lines (start.cpp)
void ResetEventRoom(PlayerNo player);
void ResetEventIn();
void EventSlotStart();

} // namespace coop
