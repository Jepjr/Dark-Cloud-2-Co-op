// leave_release.hpp: a player who leaves or drops is gone from every world, with a word on screen (s7-leave-release; DC1
// netplay_hold.cpp ReleaseGoneMember and MembersCommandApply, DCO-516, 518, 768, 879; its notices DCO-877 R5, 884, 886, 887;
// its Quit Game's end of the session, DCO-142). Jep, 2026-12-14.
// The one leave step on the game's side (B3): an out the member table took on a frame (every copy alike, at the frame's take,
// before its step: link FollowApplied) runs the Roster's leave (players roster.hpp Leave: records LeaveStep, its body, swap
// copies, seat, menu ... let go) by the out's why: a quit (left, ended) frees its hero, a drop or a give-up keeps it for its
// return (DCO-516); a return's out before its In (catch-up) and a going on (parted: a copy that went on alone, its Return)
// release nothing: the player is still the session's. A copy's own player's out is its own leave, skipped, on a live frame
// only: below its own_from (the log's past, a copy that comes back replaying it) it is taken as every copy took it. Its word,
// on a live frame: "Left Game" in its party row; the session's first player's ended: "The host quit: the session has ended", and the
// session ends on this copy (its link closed at the next frame, then its title, once the word was seen: CoopSeamModeLeave,
// CoopSeamModeNext, as the return's way out of a mode); a copy apart from that player that hears its ended Leave ends the
// same way (DC1 netplay_hold.cpp: the host quit while apart). A copy's own Quit Game (Quit) ends its session the same way,
// with no word on its own screen; the host's closed window says ended too (link.cpp CloseAtExit). The waiting word: "Waiting..." in the row of each member held
// for its silence (by this copy, or by its leader's word: behind the host by its own datagrams, session Ctl::StatusTo), or the leader of a copy apart from it, heard of by nothing for kWaitingWordMs (DC1's
// 1 s), gone once heard. Words through view notices.hpp.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"
#include "coop/session/command.hpp"
#include "coop/session/lockstep.hpp"

struct INIT_LOOP_ARG; // (the game's mode argument: coop_seam.hpp's)

namespace coop::link {

inline constexpr long long kWaitingWordMs = 1000;

// The out the member table took on `frame` for a player another copy plays (or this copy's own, replayed): the leave step.
// `ended`: a live frame's out of the session's first player, its why ended: the session ends here. True for a gone out (left,
// ended, dropped, gave up): its word is due on a live frame (SayGone).
bool ReleaseOut(const session::OutCommand &out, session::Tick frame, bool ended);
// The word for a gone out ReleaseOut took on a live frame.
void SayGone(const session::OutCommand &out, bool ended);
// The word for a player with the group again, a join's or a return's alike (DC1's): on the leader's copy the arriver's, on the
// arriver's own the leader's.
void SayJoined(PlayerNo player);
// A player went to another place, or is back from it (DC1's words; mockup 8, "once players can be apart").
void SayArea(PlayerNo player, bool entered);
// Each frame of a copy apart from its session's first player (`apart`): that player's Leave heard saying ended ends the
// session here, with its word.
void HeardEnded(const session::Lockstep &lockstep, std::optional<PlayerNo> apart);
// Each frame of a linked copy that is not the host's: the host's copy given up for gone (session Lockstep::HostGone) ends the session here as its
// quit does, with the lost line's word: nobody waits for its return, nobody plays on in its game (Jep, 12-28).
void HeardHostLost(session::Lockstep &lockstep, PlayerNo host);
// Each frame of a linked copy: the waiting word from the lockstep (its holds, and its leader when this copy is apart: `apart`).
void WaitingWord(const session::Lockstep &lockstep, std::optional<PlayerNo> apart);
// The session ends on this copy (its own Quit Game, or its first player's ended taken): its title next, once no word stands.
void EndSession(const char *why);
// The game's two endings (s10-ending, debug\notes\ending.md D; DC1 netplay_loads.ipp NetplayEndingReached, DCO-292, DCO-320): the session is
// over for every player, and each sees the ending and saves on its own PC. EndingPlays: this step plays that ending's movie (every copy of
// the group, alike): its link closes at the frame's end, and from there its own player's pad and bag alone run the scene (EndingAlone), to the
// game's own title. HeardEnding: a copy in another place hears it and goes to the same ending by a mode change of its own.
enum class EndingScene : unsigned char { kNone, kFirst, kLast };
// A game started for a seat of another copy's PC closes there instead, as a closed window ends it (split local_play.hpp EndingPlaysHere).
void        EndingPlays(const session::Lockstep &lockstep, std::optional<PlayerNo> first, EndingScene scene); // (first: the session's)
// What this copy's Leave says as its process ends: left; or the ending it closes for, when the first player stands elsewhere and must hear of it.
session::LeaveWhy LeaveAtExit();
void        HeardEnding(const session::Lockstep &lockstep, std::optional<PlayerNo> first);
EndingScene EndingDue();                            // (with SessionCloseDue: the ending the link closes for)
void        EndingAlone(const wire::PlayerSet &own); // its link closed: every other player let go
EndingScene EndingSentTo();                         // the ending this copy was taken to from another place, while it plays there
bool        EndingRuns();                           // the session ends or has ended here, its title not come yet (an ending's scene plays, or a quit)
bool        EndingSaves();                          // the last ending's exit, for a player taken there: its save menu opens first (state ending_save.hpp)
bool        EndingSaveAsked();                      // ... it is asked for and not up yet
// An ended taken and the link still open: the link closes at the next frame's start (after the frame that freed the player).
bool SessionCloseDue();
void SessionClosed();
// The seams' part: an area's mode ends for the title (CoopSeamModeLeave), and the next mode is the title (CoopSeamModeNext).
bool TitleDue(int mode);
bool TakeTitle(int *loop_no, INIT_LOOP_ARG *arg);
// The one way from a session to the title (DC1 netplay_hold.cpp SessionForget, DCO-798), its link closed before it (TakeTitle;
// a join given up: GiveUpJoin): everything this copy holds of its session starts again as at its boot (every line of the record
// registry, players records.hpp: a static of a place's or a session's lifetime with no line stops the build), and the next mode
// is the title. The next session, its own or another's, finds nothing of this one.
void SessionForget(int *loop_no, INIT_LOOP_ARG *arg);
// The copy's start, after view's: state's lines of the record registry (state, beneath players, cannot name it).
void RecordsStart();
// Where the end stands, for a row's lines: 0 none, 1 the link to close, 2 the title due (or the way to an ending), 3 at the title (since the
// last end), 4 in its ending, its session over.
int EndingStage();

} // namespace coop::link
