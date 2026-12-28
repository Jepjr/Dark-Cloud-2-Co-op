// story_call.hpp: a story scene's question to the players in other places (s9-story-apart; DC1 coop_worlds.cpp:11730 Refuse, its
// kWhatDoorCall and kWhatDoorAnswer between copies apart, W:17535 the start told). Jep, 2026-12-17.
// A group whose story scene asks everyone (sync-story story_ready.hpp) asks those in other places too: its starter's call goes to the
// other groups as the starter's own word, and each player there answers it with a word of its own. The words go as the players' own among
// the world's (core world_word.hpp kStory), in the hero trade's way (trade.hpp WordOf, PutWord): a player's said words are its group's,
// set in the step on every copy alike; heard ones are put in on every copy of the hearing group on one tick. Players holds them because
// sync-world carries them and may not reach sync-story; sync-story alone writes and reads them.
// SHARED, lifetime: session (sync-story's record line resets it; its bytes go with the story question's, summed and carried).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"

namespace coop::story_call {

// Where a starter's call stands. kOver: it asks no more (all answered, or come; or the starter's next question, here, has its number). kTaken: a
// floor's call, over by its "go there too": its goer goes in and awaits who said so (seal.cpp; any other end is kOver, and nobody comes for it).
enum class CallState : std::uint8_t { kNone, kAsks, kOver, kTaken, kCount };
// A call's subject: a story scene (none), or a floor only one hero may enter, asked of the player who plays that hero (players seal.hpp; DC1
// coop_worlds.cpp:14357 ForceRefuseApart, DCO-96, DCO-97).
struct Call {
    std::uint32_t         number = 0; // the starter's question number (0: none): one numbering for its calls and its group's questions
    CallState             state = CallState::kNone;
    std::optional<HeroId> floor_hero;
    std::uint32_t         floor = 0; // ... and which: its record's place in the save plus one (PlayerAway::floor)
};
// An answer: no, yes; a floor's call has two more (DC1 CallAnswered's 2, 4, 5): swap, busy (asked in a menu, a talk or a scene), lapsed (a
// yes whose way there was given up).
enum class Answer : std::uint8_t { kNo, kYes, kSwap, kBusy, kLapsed, kCount };

// The words of a player: 0 its call; 1 and up its answer to that row's player's call.
constexpr int kWords = 1 + kMaxPlayers;

// Said by the player's own group (in its step, every copy alike). Nothing is said for or to a player who is not in the session: its words went with
// it (ResetPlayer), and one written after that would stand before its first call when it is back, numbered from 1.
void SayCall(PlayerNo starter, Call call);
void SayAnswer(PlayerNo player, PlayerNo starter, std::uint32_t number, bool yes);
void SayAnswer(PlayerNo player, PlayerNo starter, std::uint32_t number, Answer answer);

// The number of the starter's next question, its group's or a call: one more than its own last word's. A player's words go with it
// from group to group (heard by every group, carried to an arriver), so its numbers grow and never come round again: an old answer
// never matches a new question (ids, not slots).
std::uint32_t NextNumber(PlayerNo starter);

// A player of the session in another place than this one; any such.
bool Apart(PlayerNo player);
bool AnyApart();
// What a starter asked for, kept while its call asks, so it begins by itself once who said yes is there (DC1 coop_worlds.cpp:13535
// CoopWorldsStoryGatherDue, :19363 DoorYes: "it starts by itself"; nobody asks it again). kNone: the call alone, its starter asks again.
struct Start {
    enum class Kind : std::uint8_t {
        kNone,
        kDoor,  // a town's or a house's door: DoorName, 1 where it leads out
        kWay,   // a menu's way out: its result, its WayPrice
        kEvent, // an event of the place: its number, the row of the question answered in it (-1: none)
        kCount
    };
    Kind          kind = Kind::kNone;
    std::int32_t  number[4] = {};
    std::uint32_t at = 0; // the place it was asked in (players leave.hpp PlaceHere)
};
// A story scene to come by the starter's door, way, jump or talk while players of the session are in other places is refused, as DC1
// (coop_worlds.cpp:11730 Refuse, :14312 PickRefuseApart, :14333 GatherRefuseApart, :11974 its Georama event): it does not go, and
// nobody's scene starts. Each player apart is called (the starter's call asks; one still asking is not asked again) and is shown in its
// row on the starter's screen as needed ("Needed for a Story Scene", once a scene and again after 4 s: key). In the step, every copy
// alike. true: refused, and start (the last one asked for) is what begins once they came. false as well for a start that begins now
// (Begins) with nobody apart but who said no to its call: they stay out of it.
bool RefusedApart(PlayerNo starter, int key, const Start &start);
// Once a step on every copy of the group, at: the place it stands in (0: between two): a call of a starter here is over once each player apart
// said no to it, or gave its way up; who said yes is on its way (WayTo) and is waited for by the call alone: nobody here stops. With a yes that came,
// what was asked for is due. A starter who stands in another place than it asked in drops it, call and all (DC1 :23018, :13558). Back: who
// gave its way up, of the calls that ended now.
struct NotCome {
    PlayerNo starter, player;
};
std::vector<NotCome> CallsOver(std::uint32_t at);
// The start that is due; and one that begins now (Begins), until RefusedApart let it through or BeginsOver.
std::optional<Start> DueOf(PlayerNo starter);
std::optional<Start> BeginningOf(PlayerNo starter);
void                 Begins(PlayerNo starter);
void                 BeginsOver(PlayerNo starter);
// The calls that ended elsewhere before who they asked here had come: dropped by their starter ("cancelled the invite", DC1 :18914). Once.
std::vector<NotCome> TakeCancelled();
void                 ResetCancelled(PlayerNo player); // (its line in players' record registry: start.cpp)
// The starter that player is on its way to: a yes to a story call that still asks is the way there, kept by nothing else, so whichever group the player
// is in goes on with it. Two or more who said yes to each other: the lowest stays and the others come. Nothing: none, or it is with the starter.
std::optional<PlayerNo> WayTo(PlayerNo player);

// A player's call, its own group's or heard; and a player's answer to a starter's call of that number: nothing, none said.
Call                CallOf(PlayerNo starter);
std::optional<bool> AnswerOf(PlayerNo player, PlayerNo starter, std::uint32_t number);
std::optional<Answer> AnswerCodeOf(PlayerNo player, PlayerNo starter, std::uint32_t number);

// The starter's call while it asks this place's players: a starter in another place, and in the session. One named gone there keeps its words
// (roster.hpp Leave::elsewhere: its numbers go on) and asks nobody, nor can it be answered (SayAnswer); should it be the session's again and
// still ask on its own copy, its call asks again here under the same number.
std::optional<Call> AsksFromAway(PlayerNo starter);

// The words to the other groups, as the look finds them (sync-world tell.cpp); a heard one put in (words.cpp).
std::uint32_t WordOf(PlayerNo player, int index);
bool          WordFits(int index, std::uint32_t word);
void          PutWord(PlayerNo player, int index, std::uint32_t word);

// A story scene held because the player who plays its hero is elsewhere (taker.cpp StoryHeld: a talk or a spot; leave.cpp CoopSeamEventFlag:
// a floor's opening): "Needed for a Story Scene" in that player's row (mockup 4b, decision 145; DC1 W:18746), on the screen of who set
// it off, or of everyone in the place (none: a floor's opening). scene: the event's number, or a floor's save flag as -1 - flag. Said once
// a scene, again when asked 4 s after its last ask (DC1 W:19578). In the step, every copy alike; the link takes them after it.
// SHARED, lifetime: tick (TakeNeeds empties it after each step).
struct Need {
    PlayerNo                hero;
    std::optional<PlayerNo> setter;
    bool                    waits = false; // no scene held: hero's way out is being answered, so setter's was refused ("Waiting for You")
};
// A way out refused because goer's is being answered (leave.cpp LeaveByMenu): told to the refused player, in goer's row.
void              NoteWaits(PlayerNo goer, PlayerNo refused);
void              NoteNeed(int scene, unsigned persons, std::optional<PlayerNo> setter);
std::vector<Need> TakeNeeds();
void              ResetNeeds(); // (its line in players' whole-record registry: start.cpp)

void                       Reset();
void                       ResetPlayer(PlayerNo player); // (its line in players' record registry: start.cpp)
constexpr std::size_t      kBytes = 2 * kMaxPlayers * kWords * 4 + kMaxPlayers * 8 * 4;
std::vector<unsigned char> Bytes();
bool                       Take(std::span<const unsigned char> bytes, bool put = true); // false: malformed, nothing taken (put false: only whether they are)

} // namespace coop::story_call
