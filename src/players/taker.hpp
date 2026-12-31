// taker.hpp: who an event or a sub game of the place is for, its taker (design-principles A5: the taker travels with its event;
// plan.md stage 6 task 7, moved to stage 8). Internal to players. Jep, 2026-12-09.
// The game asks "which player" of an event through "the player" globals (scene slot 0, MainChara__2, player_chara, the pads,
// BattleParamater, active_chr_no: 35 GetCharacter(0) sites, and the scripts' get_player_character_slot, which answers
// EventScene->player_chara). The swap set points those at the passing player, so an event answers its taker when the game's
// own routines of the event (its start, its loop, the sub game's loop) run in the taker's pass: nothing of a rule changes and no
// site is edited. The taker is born where a member's own pass asks the event (its press: a talk, a chest, a door, Spheda's ball,
// the menu that starts a sub game, its death) and used up when the event is over.
#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "coop/core/player_types.hpp"

class CScene;
class CSphida;

namespace coop {

// The place's three things a taker carries: its one event (the event script: a talk, a chest, Spheda's shot, a death), its one
// sub game (fishing), and the town's own event (the game's CEditEvent: a door, a chest, a book), which a press's event begins
// and which goes on after that one is over (s9-part-house: a door walked player 1's body, whoever pressed).
enum class Taken : unsigned char { kEvent, kSubGame, kTownEvent };

// The one answer to "who is this event's player" (A5): the member whose own pass asked it, from that pass until it is over.
// Nothing: an event the place started itself (a floor's entry, a monster's, a script's own), or one whose taker left; it runs
// with the holder's values in the globals, as the game runs it.
std::optional<TakerNo> TakerOf(Taken what);

// passes.cpp, around each member's step pass and own pass: what the place has asked before the pass, and after it the taker
// of what the pass asked (the first asker keeps it).
struct Asked {
    bool event = false;
    bool sub_game = false;
};
Asked AskedNow();
void  NoteAsked(PlayerNo player, const Asked &before);
// A floor's own event asked as that player's, as the floor's checks ask one in its pass (the next field step starts it, its taker
// that player): s9-come-along's floor list (DNG_EVENT_FLOOR_START) for who goes along.
void  AskFloorEvent(PlayerNo player, int event_no);
// Nobody is seated on this copy, or the globals hold nobody's values: the game's own lines run.
bool  PlainGame();
// Spheda's step for each member but the one the globals hold, as before a shot was its player's own.
int   SphidaStepBeside(CSphida *sphida);

// The event that just ended on a jump to another place (EventLoop's answer): the player whose event it was, once; nothing when it was
// nobody's, when it is a story scene, or when it wrote a save flag: those take everyone (leave.hpp JumpAsked).
std::optional<PlayerNo> TakeJumper();
// The event that just ended by opening the Georama mode: the player whose it was, once (nothing: nobody's).
std::optional<PlayerNo> TakeEditor();
// Whether the place's event that just ended was everyone's: a floor's own (one of a player's has its slot: event_slot.hpp), or in a town a story
// scene or one nobody set off (taken: it had a taker).
bool SceneIsEveryones(bool taken);
// Of the place's event that runs, for a split screen's window (scene_word.hpp). EventIsScene: its script says so, asked as it
// began or as it runs (event_asked.hpp), or it is a floor's opening with a scene of the story's (FloorArrives).
// EventGoesOn: its script is over and the next one of it is asked and not begun.
bool EventIsScene();
bool EventSkipped(); // it is being ended by the skip button: faded out, its sound closed (event.cpp:325)
// The place's event lacks its hero, who could not be loaded or left: no wait for a motion of its script may go on (scene_fails.hpp).
bool SceneHasNoHero();
// A player leaves the place, its body still here (bodies.cpp LeaveBody): the event that runs as that one ends for who is left.
void SceneLosesBody(PlayerNo player);
// Whether a scene is shown that has its heroes in it by itself, and this player's body is not the one it runs as: it is not drawn, its player watches (Jep,
// 12-28). A story scene puts one hero's motions on "the player" and loads the other if it shows that one, or hides "the player" and loads both.
bool AsideInScene(PlayerNo player);
bool EventGoesOn();
// The scene's characters as they were when that event began, shown or hidden: put back where its script left one otherwise (who stays).
void ShowAsBefore();
// A town's own talk (event_slot.hpp) with the place's one event: as it begins; around its tick; its event is the place's from here, its player's
// the taker (EventToPlace); its jump (the link's CoopSeamEventJump, before it is decided who goes): the place's from here, as any jump.
void TalkBegins(PlayerNo player);
// After a town's pass that may ask an event, in it: a talk or a save it asked is its player's own from here, or nothing when whoever it is with speaks to another.
void TalkAsked(std::optional<PlayerNo> player);
// A town's pass that looks at that player's press, by itself: what another's press of this tick asked stands aside meanwhile.
void PressAlone(std::optional<PlayerNo> player, CScene &scene, const std::function<void()> &press);
// Inside it, after the player's own walk: a door that player pressed while another's door ran, asked again while the player still stands at it.
void AskKeptDoor(PlayerNo player, CScene &scene);
// A door that asks everyone first (a story scene behind it) is answered by everyone: nobody's press waits behind it.
void ForgetDoorPresses();
void TalkTickBegins();
void TalkTickEnds(PlayerNo player);
void TalkToPlace(PlayerNo player);
// Whose talk's voice the game's script channel is now (stream_channels.hpp: each player's own talk speaks on its own), nobody's: the place's.
std::optional<PlayerNo> TalkVoiceNow();
// Whether an own talk has a voice line open: no state carries where a line is, so who comes in then waits for its end, some seconds.
bool TalkSpeaks();
void TalkJumps(int request);
// The place's script is another since the last ask: the own talks, which ran in the one before, end (outside every pass).
void TalksOfOldScriptEnd();

// The save screen an event's menu opened over a link (a save point's menu, the floor list's Save; DCO2-NEW-coop-s10-own-save; DC1 DCO-292: a
// save screen is its opener's own). The game opens it on every copy, where its music, its fade and the save's map fields are the world's,
// but only its player's copy steps it: its list, its choice and its file are that PC's own. Its player's leaving it is that player's act
// (kSaved), and from that tick every copy runs the game's own close.
enum class SaveScreenStep : unsigned char {
    kNone,    // none open
    kOpen,    // open: its player's copy steps it, the others wait
    kLeft,    // its player left it: every copy closes it at its next step
    kClosing, // the game's own closing frames run on every copy
};
struct SaveScreen {
    std::optional<PlayerNo> player;
    SaveScreenStep          step = SaveScreenStep::kNone;
};
// The player an event's menu runs as at this moment, whose pad steps it and whose bag the game's record holds: the passing player's (the
// event's taker), else the holder's, as the game runs an event nobody took (a floor list come into from a town, a scene's own save). The
// same on every copy. Nothing: nobody holds the globals.
std::optional<PlayerNo> EventMenuPlayer();
// Another copy's state is in here (the link): what the event's menu was answered with, before its script has read it, into this copy's own MenuArg.
void PutEventAnswer();
// Whether the event that runs, no story scene, had a taker who left the place under it.
bool EventTakerLeft();
const SaveScreen &SaveScreenNow();
void SaveScreenTo(SaveScreenStep step, std::optional<PlayerNo> player = std::nullopt); // (the step's: the seams that run on every copy alike)
void LeaveSaveScreen(PlayerNo player);                                                 // (kSaved)
void ResetSaveScreen(PlayerNo player);

// The place's event waits for one player's presses: who that is, and who answers in that one's place while its copy is not heard (place_lead.hpp
// AnswersFor; DC1 DCO-873, a press for whoever is gone, "so retail's own script ends it"). Asked once a frame as its inputs go in (pads.cpp);
// counts: a new frame, not one put in again. Nothing: no such event, or its player answers.
struct EventAnswer {
    PlayerNo owner;
    PlayerNo by;
};
std::optional<EventAnswer> EventAnsweredFor(bool counts);

// The script of the scene that runs, everyone's, asks for files in the background (event_loads.hpp EventReadsUnderWay); its start asks none yet.
void NoteSceneFileAsked();
bool SceneFilesAsked();

// The record registry's line (start.cpp) and the checksum's part (TakerStart).
void ResetEventTakers(PlayerNo player);
// A house's window (town_box.ipp) hands its player's way in to the town, whose event the door is, as if just asked and begun at it; and what it asks of
// the town at its end is asked by its player. Each in that one's pass.
void HouseEntered(PlayerNo player);
void TownAsksFor(PlayerNo player);
// Asked in each step of the town, before it starts the event asked for (EditStep): whether that is a story scene that a player set off where they walk (a spot,
// a door's own script), with everyone of the session's game here, and no talk. An ask that is made again in the very next step is none: its scene did not start.
// keeps: a friend may still come; without it nothing is asked of the script. The same on every copy.
bool SpotSceneAsked(bool keeps);
// ... put off to the next step (leave.hpp HoldEventAsked): the town is in its event's mode till then, so nobody walks, asks or opens a menu in between.
bool HoldSpotScene();
// The next step's, before the scene starts: the walk's mode again, as the game has it where a spot's event starts.
void SpotSceneGoes();
// The event just asked for is not started for now: another copy is to start that scene, and this one's players come in to it (link SceneGoers). They stand in the
// walk's mode meanwhile, as one who comes into a running scene does. Nothing: none is asked for.
struct AskedEvent {
    int                        event_no = -1;
    std::vector<unsigned char> with; // what it was asked with (the game's CSceneEventData)
};
std::optional<AskedEvent> PutSceneOff();
// ... asked for again after all, between two steps, and held for one step as a spot's (HoldSpotScene). False: not in the town's walk, or something of the place's own runs.
bool AskAgain(const AskedEvent &event);
void TakerStart();

} // namespace coop
