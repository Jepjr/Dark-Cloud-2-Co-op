// link.hpp: a copy's link to its session, on the game's frame (plan.md stage 7 task 4, K10; design-principles B1, B3, C1).
// Jep, 2026-12-09. The one place the game-free session (src\session: the lockstep, the member table) meets the game: this
// copy's Endpoint and its group's Lockstep, held here, and the seam CoopSeamFramePads, which runs the lockstep once a world
// frame at the main frame's pad read:
//   - the frame the step just ran is summed in the checksum's named parts (state\checksum.hpp PartNames, PartSums, with the
//     link's own "rate": the world's frame rate as it runs) and told to the group;
//   - each player this copy plays gives its input as the read made it (players' tick row: its seat's pad, at rest while its
//     own menu, pause or trade question holds the seat) for the frame `delay` ahead;
//   - the next frame waits for every member's input, then goes into every player's tick row in place of this copy's read
//     (players PutFrameInputs), so the step reads the same pads on every copy;
//   - a loop that ran only this copy's own menu (view TakeMenuOnlyFrame: the world did not step in it) is no frame: the frame
//     not stepped yet goes in again, unchanged;
//   - each frame taken decides the world's hold at it from every member's held state its inputs carry (players HoldFrame): a
//     held frame is a frame like any other (sent, waited for, summed, its ticks run) in which the world's step is left out.
// The input delay starts at the session's setting (Start::delay; its start is session::kDefaultDelay, M8's) or the round trip's
// half and a frame when that is more, said when it opens, and follows each copy's longest trip from there (session/delay.hpp;
// Now::delay: this copy's now).
// Who comes in, and when, is the member table's (commands with the inputs). The one way in (s8-join; design-principles B3, B4,
// B5; session\offer.hpp): the copy that plays the session's lowest player leads a group of its own players from its open, each
// taken into the Roster as its pick and seated on this PC's pads; every other copy arrives. An arriver asks its leader for an
// offer as it opens; the leader makes it on its next frame (the In, with the player's pick, rides the leader's input at once)
// and serves it from its reader thread: the anchor it made at its last area start while a player of the session was not in
// (state\anchor.hpp), else the next one, and every frame it took from there. The arriver's reader thread says its player at
// rest from its commanded frame (session LoadWord), so the group never waits for it; it waits for the whole anchor at its next
// mode change (TakeOffer: the lobby's joiner at its title's New Game) or at its boot (a row's start), takes the anchor's mode,
// the Roster's rows and its area's random state and pads at that area's start (AreaStart), then its lockstep runs from the
// anchor's frame, replaying the leader's log at once (view PaceBehind) to live, and its own input counts from the frame after
// its word's last. On every copy the Roster follows each In applied with a pick, and the players the link took in join the
// place (players JoinPlace) on the first frame after a step that can take them. The link rows' start (Start::all_in: every
// seated player in at frame 0, the test hooks seating and joining them) is the second way in, named for the next spec: its
// copies meet before that frame and start at one first delay (session StartTogether, s7-link-start), so its Open returns once
// every copy of the session has opened. Nothing here is a test's: a row starts a session through its test hook (src\testhooks), a player through the lobby.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/session/lockstep.hpp"
#include "coop/transport/socket.hpp"
#include "coop/wire/datagram.hpp"

struct INIT_LOOP_ARG; // (the game's mode argument: coop_seam.hpp's)

namespace coop::link {

// A link row of this copy: its address, and every player this copy reaches by it. Of the host's copy, and of a row's, that is one copy's players;
// a lobby joiner's one row is the host's, with all the other copies behind it. So it says whom to send where, never who plays on one copy
// (that is CopyOf, link\copies.hpp; netlint copy_by_link; s14-link-copy-of).
struct Peer {
    transport::Address address;
    wire::PlayerSet    reaches;
};

struct Start {
    wire::PlayerSet      own;     // the players this copy plays
    wire::PlayerSet      session; // every player of the session, this copy's too; its lowest is the group's first (B4: the
                                  // lower number leads): the member table's start, its leader
    std::vector<Peer>    peers;
    std::vector<wire::PlayerSet> copies; // the copies known to play more than one player (or one): who plays together, before any word of theirs. A player in
                                         // none: alone on its copy, as every copy of the lobby's is
    transport::PortRange ports;
    bool                 loopback_only = false;
    int                  delay = session::kDefaultDelay;
    // Every player of the session in at frame 0 (the leader's first tick), each copy from its own state: the link rows' start
    // (both copies at one moment, the test hooks seating each player).
    // False: the one way in (above).
    bool all_in = false;
    // With all_in: the first player's copy serves offers all the same, and a copy apart asks to come back (testhooks link_row.cpp
    // DC2_LINK_RETURNS: a return between two copies that began the place together, not one that joined in it).
    bool returns = false;
    // A test's slow link from its open on: everything this copy sends leaves this much later (testhooks link_row.cpp
    // DC2_LINK_SLOW; LagForTest's, from its start: the copies' meeting before frame 0 goes over it). 0: a player's.
    int test_lag_ms = 0;
    // ... and a bad one: datagrams of a hundred dropped, and each late by up to this much more (DC2_ROW_LINK_SHAPE). 0: a player's.
    int test_loss_pct = 0;
    int test_jitter_ms = 0;
    // This copy arrives though it plays the session's first player (s7-join-edges): it comes back to a session another copy
    // leads now (the first player left it, and the group's leader is another's), asking every other copy; its offer whole, its
    // mode ends (CoopSeamModeLeave) and it takes the anchor at the mode change, as a return does.
    bool arrives = false;
    // Each player's pick (none: a free one): the leader's own players' Roster rows and each arriver's In.
    std::optional<Character> heroes[kMaxPlayers];
    // The profile of each who came into the game under way, as this copy's room has it: its In says it (empty: every copy named it at Start).
    std::string names[kMaxPlayers];
    // Of a session a lobby began: its seats nobody had then (nothing: the link rows' start). Who asks from one is seated by that lobby first.
    std::optional<wire::PlayerSet> open;
};

// The session's link opened: this copy's Endpoint, its routes, the lockstep from frame 0 at the next main frame's pad read.
// The first player's copy takes the rest of the session's players in with its first input (each counting from the frame
// after). False, with the reason in why, when the Endpoint cannot open (nothing changed: the game runs on as it was).
bool Open(const Start &start, std::string *why);
// The same on an Endpoint this copy opened already (start.ports and loopback_only unused; the link's shaping set on it): its
// port stays this copy's from its open on, where closing it to open the link's own would let another copy on the PC take it
// between (the lobby's Begin; a row's copies, which tell each other their ports).
bool Open(const Start &start, std::unique_ptr<transport::Endpoint> endpoint, std::string *why);
bool Linked();
// The leader's copy, its game under way (s8-drop-in; DC1 FEATURES.md "Drop in, drop out", netplay_join.cpp:185 LoneHostLoads): a
// friend its room seated and that is ready on `hero` with the profile `name` becomes `player` of the session at `at`: its link row (the next after the
// start's, or that of its seat's earlier copy, gone from the group), its route, its pick. It then arrives by its offer, the host's save
// as it is then and a town to start in (link_newcomer.ipp); false, why said, when this copy serves no offers, the player is in the group
// or plays here, or no row is free.
// `town`: -1, a scene runs that it may come into (SceneTakesFriends).
bool TakeArriver(PlayerNo player, const transport::Address &at, std::optional<Character> hero, const std::string &name, int town, bool back, std::string *why);
// Whether a friend may come into the story scene that runs here, where it is.
bool SceneTakesFriends();
// Whether a player whose Start was said is in the session, or its coming in is said already (its out or In on the way, its offer made).
bool ArriverIn(PlayerNo player);
// Whether a player is in this copy's group, or an offer is made to it: it plays, whatever the lobby holds of it.
bool PlaysOrOffered(PlayerNo player);
// One who was to come and is not in (ArriverIn) comes no more: it left the lobby, its copy is gone, or its game was started anew
// (s14-start-seat). Nothing of it stays: whoever sits there next comes in as the first did.
void ArriverGone(PlayerNo player);
// Whether a player is in this copy's group now; whether a link row is a session's copy's (Start::peers).
bool InGroup(PlayerNo player);
bool HeardLately(PlayerNo player); // the copy that plays this player is heard as any that is there
void ArriverAgain(PlayerNo player); // its player asks the lobby for a seat with a new copy: the one that played is out, as one that dropped
bool SessionLink(PeerIx row);
// This copy's game can be played: with its group in a town or on a floor, no load, arrival or frames of the group's to catch up on (DC1 FirstLoadPump's
// `playing`).
bool InPlay();
// This copy arrives in its session (its link open, its anchor not taken yet).
bool Arriving();
// An arriver's copy: waits for its leader's offer whole (behind the game's own loading card: a mode change's, or the boot's),
// then takes its anchor's mode (state TakeAnchorMode: the game's own loader; *loop_no and the argument the anchor's) and the
// Roster's rows. The one way an arriving copy takes its place: CoopSeamModeNext (the lobby's joiner, its New Game) and a row's
// start (a join at boot) call it. False when this copy is not arriving, or its join ended here:
// The anchor did not load (DC1 DCO-4165): the group told that its player leaves, and the rest as given up, below.
// Given up (s7-join-edges; DC1 coop-joingiveup): its leader's copy said it leaves, or nothing came from the copies it asks for a
// minute while it asked (DC1's first wait): said, the link closed, the join's word for the title's join window (lobby
// JoinGivenUp), and *loop_no the title (state TitleMode); false.
bool TakeOffer(int *loop_no, INIT_LOOP_ARG *arg);
// The last arrival given up on this copy (TakeOffer): "left" (its leader's word), "silent" or "unread" (the anchor), and its milliseconds from the
// open; nothing when none was.
struct GiveUp {
    const char *why = "";
    long long   ms = 0;
};
std::optional<GiveUp> LastGiveUp();
// An area starts (CoopSeamAreaStart, before its LoopInit): the leader's copy makes its anchor while a player of the session is
// not in; an arriver whose offer it took begins its lockstep at the anchor's frame (its random state and pads the anchor's).
void AreaStart(int loop_no);
// The frame is drawn and its wait for the clock is to come (the end of CoopSeamFrameEnd): the body of a player the link took in
// with the frame to step next loads here, in the frame's idle time, so the frame drawn next is not late for it; the player joins
// the place with it once that frame stepped (JoinTaken). Every copy loads it between the same two steps.
void FrameDrawn();

// Where the link stands, for a copy's log and a row's lines.
struct Now {
    bool                            linked = false;
    session::Tick                   next = 0;    // the frame the step runs next
    std::optional<session::Tick>    ran;         // the last frame summed
    std::uint64_t                   total = 0;   // ... its total
    session::LockstepCounts         counts;
    std::optional<session::Desync>  desync;
    int                             delay = 0;
    long long                       hello_answers = 0; // Hello asks this copy's Endpoint answered (s7-hello)
    long long                       hello_unanswered = 0;
    // Loads (s7-loads): whether this copy is in one now, how many it ran and their milliseconds in all (a row's frame gaps
    // leave this copy's own loads out: a load is a load in single player too), the rest words its reader thread said for
    // it, and whether it is behind its group (taking the frames the group took while it loaded).
    bool                            loading = false;
    long long                       loads = 0;
    long long                       load_ms = 0;
    long long                       rest_words = 0;
    bool                            behind = false;
    bool                            resting = false; // its load's word lives: its players at rest by it (the load and its replay)
    // Its pace (s7-pacing): how often its frames were found starting before the group's inputs came (session pace.hpp ClockPhase),
    // each time its frame clock moved to them.
    long long                       moves = 0;
    // Leaving (s7-leave): what this copy knows of each player's leaving (its Leave heard, its out decided or taken, the silence
    // judged), and whether this copy was itself named gone (cut off: a group of its own players).
    session::Departure              departed[kMaxPlayers];
    bool                            cut_off = false;
    bool                            parted = false; // a group of its own by its own going (a door), never cut off
    // The one way in (s8-join): the leader's offers made and anchors, an arriver's offer (its frame, its commanded frame) and
    // whether it is with its group (arriving: from its lockstep's start at the anchor to then; a return's ask before its mode
    // change is no arrival yet: rejoining).
    long long                       offers = 0;
    long long                       anchors = 0;
    session::Tick                   anchor_from = -1; // the leader's newest anchor's frame
    session::Tick                   offer_from = -1;  // the leader's newest offer's anchor frame (-1: its anchor to come)
    bool                            arriving = false;
    session::Tick                   arrived_from = -1;
    session::Tick                   arrived_pads = -1;
    // The return (s7-drop-hold): how many times this copy, apart from its session's first player, asked to come back, and
    // whether it is coming back now (its old lockstep playing on alone until its offer's mode change).
    long long                       rejoins = 0;
    bool                            rejoining = false;
    long long                       asked_ms = -1;  // when its offer's head was last asked for (Endpoint::NowMs; -1: none)
    bool                            worded = false; // its word taken by its game thread (set from its offer's head)
    bool                            next_here = false; // the other members' inputs for frame `next` are here
    bool                            all_with = false; // every member's copy in the group now and with it (none arriving)
    // An arriver's offer whole (s7-join-edges: its pace measured): from its open, and its asks then, of them asked again.
    long long                       join_ms = -1;
    long long                       join_asks = 0;
    long long                       join_again = 0;
};
Now Status();

// The one way a copy leaves its session (s7-leave): its Leave first, before anything is torn down (its players' outs on their
// next frame and its Leave word: session::Lockstep::Leave), then its last frames and totals until the group holds them and
// this copy has the group's totals for every frame it ran (Lockstep::Flush, bounded; a gone copy is not waited for), then the
// link closed. Said, with why. Where it stood after the flush (its counts then: every frame it ran compared), and whether all
// were held. `ending`: the process ends (the game's own state is left as it is: nothing restored).
// Every orderly end of a linked copy comes here: a row's end; the process's end (an exit handler the link's first Open sets,
// so it runs before the game's own teardown handlers, which main set earlier: a closed window, the run's last frame).
// A copy going to its title: Quit (its own Quit Game) and its first player's ended (leave_release.hpp). Every end but the
// process's also ends the room the lobby began and the start's profile names (LobbySessionEnded: s7-lobby-leave, DCO-715).
struct Closed {
    Now  last;
    bool held = false;
};
// `leave`: the why its Leave says (left; ended: Quit). `answers_ms`: the longest it waits for its words' answers (Lockstep::Flush;
// DC1's CtlFlush: a second as a game closes, kTestEndAnswersMs at a test's end, where no player is left to hear them).
inline constexpr long long kTestEndAnswersMs = 200;
Closed Close(const char *why, bool ending = false, session::LeaveWhy leave = session::LeaveWhy::kLeft,
             long long answers_ms = session::Lockstep::kAnswersMs);
// This copy's player quits the game (its Quit Game; s7-leave-release, DC1 coop-quittitle): its Leave says ended when it plays
// the session's first player (the session is over for every player: each other copy shows "The host quit: the session has
// ended" and goes to its title, DCO-142), else left; then the link closes as Close does, and this copy goes to its title
// (leave_release.hpp). The game going to its title by itself calls it (CoopSeamModeNext), and a closed window says the same why
// (CloseAtExit). The game's menu row for it is new UI and waits for its mockup (plan.md 8.3).
Closed Quit();
// A row listens: the lockstep's verdicts on a leaving or silent member, as they are made, and the desync files' lines go to its
// log (its test hook's) and not to the game's (core log_line.hpp LogTold: a line in one file).
void SetTold(std::function<void(const std::string &)> told);
// ... and the frame's pads as CoopSeamFramePads begins, before anything of the link's (testhooks moment.cpp SaveAtPads); null: nobody.
void SetPadsWatch(void (*watch)());
// A test's pulled cable (testhooks link_row.cpp DC2_ROW_CABLE: s7-drop-hold's drop row): this copy's link sends and hears
// nothing for `ms` from now, both ways (transport Endpoint::Cut), or `sends_only` (DC2_ROW_QUIT_LOST: the others deaf to it, it
// hears them), `lost` handed each datagram it takes; no link open: nothing.
void CutForTest(long long ms, bool sends_only = false, std::function<void(const wire::Datagram &)> lost = nullptr);
// ... and which frame each side of it lacks first (DC2_ROW_CABLE_FRAMES): this copy never hears the others' inputs for `from` and some 30 frames on.
void DeafForTest(session::Tick from);
void RainForTest(); // a floor this copy's player comes onto while nobody is elsewhere has its rain, where it can rain (testplay.cpp)
// A test's busy hearer (DC2_ROW_WORDS_WAIT: s9-words-kept): this copy keeps the words it hears and gives none to its group, as one
// whose input is full of them, or late, has not yet: but, in each player's order, those up to its first word that is not where it
// stands, which its group decides a meeting by (s9-hearer-gone; a cut is a parting in place since s9-drop-kept, and its return a meeting).
void WordsWaitForTest(bool on);
// A test's long absence (testhooks link_kept.ipp DC2_ROW_LOOKS): so many looks more kept, each of one change that changes nothing (no kill more).
void LooksForTest(int count);
// A load past what its word can say (DC2_ROW_WORD_FRAMES), in seconds, not 34 of them: this copy's loads' words give this many frames.
void WordFramesForTest(session::Tick frames);
// A row's (DC2_ROW_WAY_TAKEN): this copy's group came to where it stands by a way out taken together, as two of three do whose third is elsewhere.
void WayTakenForTest();
// Two who pick one floor before either can hear of the other there (DC2_ROW_FLOOR_WORD_LATE; s10-floor-word-late): this copy gives its group the
// word that a player stands on one of these floors, and that player's words behind it, only once its own player stands there.
void FloorWordsWaitForTest(std::vector<std::uint32_t> floors);
// The same for the copy that stays (DC2_ROW_BUILD: s9-items-by-id): the player it holds at rest for the cut counts as parted
// from its group, on every copy that steps the group's frames. A short cut is a hold here, never an out; a door's parting is an
// out on both copies (s9-part-house).
void HeldPartsForTest(std::optional<PlayerNo> player);
// ... and its cut copy plays on alone, as while its words are not answered, until the row has seen what it waits for (DC2_ROW_BUILD).
void ReturnWaitsForTest(bool on);
// This copy takes no state for who comes, and says it is busy, until the row has seen what it waits for (DC2_ROW_OFFER_WAITS): when an ask comes is the wall clock's.
void OfferWaitsForTest(bool on);
// A link row's players are seated by the row (players_roster.ipp ComeIn), so the link took none of them in; from here it counts every one
// in the Roster as taken, as in a session: they join a place as its mode has loaded, before its first event's tick, not a tick after it.
void TakenForTest();
// What a row does in the step a way out was asked, before the players part on it (DC2_ROW_FIND_ON_LEAVE), on every copy.
void OnLeaveForTest(void (*act)());
// What a row does as a floor's own load begins, before the game reads what the floor is (DC2_ROW_SEAL), on every copy that loads it.
void OnFloorLoadForTest(void (*act)());
// A town's door takes everyone, as a story's jump into a house does (the rows of a load every player takes).
void DoorsForAllForTest(bool on);
// Whether every word of the world said to this player is answered: its group has it, or will put it in (s9-world-words; for a
// meeting's and a door's question, s9-meet and s9-part-house). True with nothing said, or once the player left the session.
bool WorldAllTold(PlayerNo player);
// A test's frozen copy (testhooks link_row.cpp DC2_ROW_FREEZE): its Endpoint's reader thread reads nothing for `ms` from now
// (transport Endpoint::Freeze); the hook holds the game thread as long. No link open: nothing.
void FreezeForTest(long long ms);
// A test's slow link one way (testhooks link_row.cpp DC2_ROW_LAG: s7-input-delay's row): everything this copy sends leaves `ms`
// later from its next frame on (transport LinkShape), what it reads as before. No link: nothing.
void LagForTest(int ms);
// A test's ordinary internet line for every link this copy opens from now on (testhooks testplay.cpp, its word "line"): everything it
// sends is lost `loss_mille` times in a thousand, leaves `ms` later and up to `jitter_ms` more, at `kbit` a second. With a rate the
// link is a far one (FarLink), so what runs over it is what a friend's internet address gets.
struct TestLine {
    int loss_mille = 0, ms = 0, jitter_ms = 0, kbit = 0;
};
void LineForTest(const TestLine &line);
// A test's slow uplink from now on (testhooks link_row.cpp DC2_ROW_RATE): this copy's sends at `kbit` a second, a far link to it (FarLink).
void RateForTest(int kbit);
// The town this copy stands in is loaded again for another group's building (sync-items SettleTown, handed in at RecordsStart), at its begin and its
// end: a load of its own in this copy's load record, told to whoever may come by it.
void TownReloads(bool begins);
// A test's crash (testhooks link_row.cpp DC2_ROW_RESTART, s7-join-edges): this copy's link ends with no word, as a crashed
// process's does (no give-up, no Leave, no flush), the game's own state as it is; the hook opens it again at once (a restart).
void DropForTest();
// A test's slow disk (testhooks link_row.cpp DC2_ROW_DESYNC_FILE_MS: s7-desync-files): each of a desync's files takes `ms` more to
// write (session DesyncFiles' slow_ms), for the links opened after it.
void SlowDesyncFilesForTest(long long ms);

// A load (s7-loads), told by the seams CoopSeamLoadStart and CoopSeamLoadEnd at the game's load calls: from its start this
// copy's Endpoint reader thread says its players at rest for every frame its group may take (session::LoadWord), so no copy
// waits for this one's load; at its end the word is taken back, this copy's own input counts again from the frame after its
// last word, and it takes the frames the group took meanwhile at once (view PaceBehind while behind). The frame a load starts on
// is the step's, the same on every copy; nothing here times it.

} // namespace coop::link
