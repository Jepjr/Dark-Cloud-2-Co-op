// lockstep.hpp: one group's lockstep on the game's frame (plan.md K10, stage 7 task 4; design-principles B1, B3, B6, C1-C3).
// Jep, 2026-12-09. The unit is the world's frame (K10: two clock ticks, 30 a second; a frame the link says the world ran, so a
// menu running at its own pace beside the world never counts as one). The rules, one for every player:
//   - an own player's input read before the frame Next() is that player's input for Next() + delay, the same on every copy;
//     the delay is this copy's own and follows its longest trip (delay.hpp, DC1 DCO-345, 346, 432: each message says how long
//     every player's messages took to its copy, each copy's delay is the longest told of its own, within the round trip's half
//     and a frame), from the session's setting at the start (kDefaultDelay); a growth's frame passed over is given the input
//     before it, a shrink's read goes with the next frame;
//   - a frame is taken only with the input of every member whose own input counts at it (Members: in, from pads_from); every
//     other player gets a pad at rest (no button, sticks at rest, its last angle and option), and before the member table's first
//     tick nobody's input counts: the first `delay` frames are every copy's at rest;
//   - "the buttons before" of a frame are the player's input on the frame before (every copy has it), never a seat's own read;
//   - a sender's commands for a tick ride with its input for that tick, and Take applies them to the member table in the one
//     order (members.hpp), so every copy's table is the same at every tick;
//   - each copy sums the frame it ran in named parts (Ran: the parts' names are the build's, the same on every copy) and tells
//     its group each frame's total. A total that differs from this copy's own is answered by asking that copy "say your parts
//     for frames a-b" (kPartsAsk); its answer (kPartsSay) names the first part and frame that differ. The leader weighs the
//     totals and takes the copy that differs out to catch up by the one way in, alone (B6; lockstep_verdict.ipp);
//   - a copy in a load (s7-loads) gives its players' input by its own word, at rest, for every frame its group may take before
//     it is with the group again (Load: LoadWord, said by its Endpoint's reader thread): no copy waits for another's load. Out
//     of the load it takes the frames the group took meanwhile at once (Behind: the arriver's replay to live, B3), its players
//     still at rest by the word; with the group, the word ends and its own input counts again from the frame after its last
//     word (RestThrough). Every frame is summed and compared as any.
//   - a copy that leaves (its Quit, its window closed, its run's end: the link's Close, s7-leave) says so before it tears
//     anything down: each of its players' input for its next frame T carries that player's own out (kOut, left), so every copy
//     applies it at T and no copy waits for its frames after T; then its Leave word (kLeave) with T, taken whenever it comes,
//     after its drop too (DC1 DCO-952: a late Leave dropped as a word of a link that was down left the others waiting); the
//     Leave and its outs carry why (LeaveWhy, s7-leave-release: left, ended, gave up, went on), a copy cut off still hears
//     the Leave of a player it started with (DC1 DCO-142: the host's quit reaches a copy apart);
//   - a member whose frame is missing and whose link has heard nothing is asked, backing off (kQuietMs), and named gone never
//     from silence alone (DC1's coop-falsedrop and DCO-877: a slow PC, a long load or a frozen process must not drop anyone):
//     only when it answers none of five questions and its link says it is closed (link_watch.hpp: no one at its port)
//     or nothing at all came from it for settings().unheard_gone_ms (DC1's 30 s), or held past
//     kHoldMost frames: by the group's leader alone (B4: one copy decides); its out rides the leader's next frame F, and the
//     silent player's frames are the leader's word to F (at rest after the last one held: kGone), sent to its own copy too,
//     which is cut off by it. Its Leave heard first, it is named left, not dropped (a close word wins over the silence rule).
//     A gone word or a frame's out naming a player of the copy that plays the group's leader is void (that copy decides: the
//     copy apart comes back to it, link; s7-join-edges: the leader at the time, B4, not the session's first player), and its
//     sender's players are named gone there;
//   - the silence hold (s7-drop-hold, DC1's): a member whose frame is missing past its link's silence time is held at rest by
//     the leader's copy and the others play on (SilenceTime below); a copy whose leader's copy is silent past it goes apart in
//     place (DC1 DCO-877): its players a group of their own, nobody named gone; its way back the one way in (link).
// The wire: one kFrame message a frame and again while waiting (C1: through the Endpoint, the one sender), each carrying every
// frame of this copy's players its group may lack (from the oldest one a copy has not said it holds, at most kWindow), so a lost
// or late datagram is mended by the next; every byte read back through the checked reader (C3), every count and number in range.
// An object, not globals: the link holds the one (src\link). Game-free: built alone by debug\build\selftest\session-selftest.cpp.
// DC1's lockstep (netplay.cpp, reuse.md: new in its shape): pads per frame with an input delay, members by command, the
// checksum's named parts and its first differing frame. Not taken: NetplayTick's 1,001 lines of modes, its swapped peer.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/session/command.hpp"
#include "coop/session/ctl.hpp"
#include "coop/session/cut_frames.hpp"
#include "coop/session/delay.hpp"
#include "coop/session/frame_sweep.hpp"
#include "coop/session/link_watch.hpp"
#include "coop/session/members.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::transport {
class Endpoint;
struct Received;
struct LinkStatus;
}

namespace coop::session {

class DesyncFiles;

// One player's input for one frame as it travels: what the step reads of the player's pad (players' PlayerInput: its
// buttons, its sticks, the angle its left stick is turned by, its own eye_reverse option, the eye and look-at point of the
// camera its copy shows the place by, which the scripts' camera reads answer, its eye view's reads of its PC: keyboard
// movement, mouse look and look stick, players' PlayerEyeView), what it said of a hero trade
// (players' PlayerTradeInput), the villager who poses for its camera item (PlayerInput.pose) and what holds it (players'
// PlayerHeld: its own menu, pause or question up on the copy that plays it,
// from which every copy decides the world's hold at the same frame). Values only; the link converts it to and from the
// player table's.
struct FrameInput {
    std::uint32_t buttons = 0;
    std::uint8_t  stick[4] = {0x80, 0x80, 0x80, 0x80}; // lx, ly, rx, ry; 0x80 at rest
    float         yaw = 0.0f;
    std::int8_t   eye_reverse = 0;
    float         eye_pos[3] = {};
    float         eye_ref[3] = {};
    float         walk[2] = {0.0f, 0.0f};         // keyboard movement x, y: -1 to 1
    float         look[2] = {0.0f, 0.0f};         // mouse look yaw, pitch in radians since the frame before: within kMaxLook
    std::uint8_t  look_stick[2] = {0x80, 0x80};   // the look stick's left x, y; 0x80 at rest
    std::uint8_t  trade = 0; // players' TradeSay, below kTradeSays
    std::int16_t  trade_chr = -1;
    std::uint8_t  held = 0;  // kHeldMenu | kHeldPause | kHeldAsked
    std::int8_t   pose = -1; // a scene slot below kPoseSlots, -1 none
    friend bool operator==(const FrameInput &, const FrameInput &) = default;
};
inline constexpr int          kTradeSays = 5;  // players' TradeSay count (the link checks the two agree)
inline constexpr int          kPoseSlots = 64; // the scene's slots a villager stands in (players checks it)
inline constexpr float        kMaxLook = 64.0f; // a frame's mouse look past ten turns is no mouse's: the reader refuses it
inline constexpr std::uint8_t kHeldMenu = 1;   // the player's own menu is open on its copy
inline constexpr std::uint8_t kHeldPause = 2;  // the player's own pause is up on its copy
inline constexpr std::uint8_t kHeldAsked = 4;  // a question of the player's own is up on its copy, asked or asking
inline constexpr std::uint8_t kHeldAll = kHeldMenu | kHeldPause | kHeldAsked, kHeldAway = 8; // (away: at rest by a word, a hold or an out as the others play on: its hero is safe)
// The same input with no button, the sticks at rest, nothing said and nothing holding it: what a player whose input does not
// count is given (a member not counting yet never holds the world: a join never stops it). Its kHeldAway is set, by every rest.
FrameInput AtRest(const FrameInput &last);

// The session's setting: the delay at a lockstep's start and its least until another copy tells a trip of this copy's messages
// (delay.hpp; DC1's least delay). 66 ms: over M8's worst menu frame on the test PC (59.9 ms, m8-menus report.md:124).
inline constexpr int kDefaultDelay = 2;
inline constexpr int kMaxDelay = 30;
inline constexpr int kWindow = 30; // an own player's frames in one message at most
// Frames of inputs, totals and parts kept (a ring): how far a copy may be behind its group and still catch up by replaying (a
// load longer than the group's by about 34 s at 30 frames a second: past it the group waits for the copy, said; stage 8's state
// set is the way past it). The bound the load's word keeps (LoadWord's cap).
inline constexpr int kKept = 1024;
inline constexpr int kAskFrames = 8; // "say your parts for frames a-b": b - a below this
inline constexpr Tick kVerdictFrames = 30; // a frame's sums not all in are judged by the ones heard a second on (DC1 kChecksumTicks, 60 of 60)
inline constexpr long long kLoadGoneMs = 120000; // a game that stands in a load for longer hangs (DC1's kLoadWaitMs, DCO-336: a load and a hang alike)
inline constexpr long long kUnheardGoneMs = 30000; // the gone rule's "nothing at all heard" (below: the silence rule)

struct LockstepSettings {
    wire::PlayerSet          own;     // the players this copy plays (its seats)
    wire::PlayerSet          session; // every player of the session, this copy's too: the frame messages go to the rest
    int                      delay = kDefaultDelay; // the session's setting: the delay at the start (delay.hpp follows the trips)
    std::vector<std::string> parts;   // the checksum's part names, in order: the build's, the same on every copy
    // Where the lockstep's verdicts on a leaving or silent member go as they are made (core log_line.hpp LogTold: the link's, a
    // row's log or else the game's): said from inside a wait too, where nothing else of the copy runs. Nothing: the game's log.
    std::function<void(const std::string &)> told;
    // The frame the lockstep starts at and each player's input on the frame before it (an arriver's: the leader's offer, B3;
    // a session's start: 0, every player at rest).
    Tick       start = 0;
    FrameInput before[kMaxPlayers] = {};
    // What Pump reads that is no lockstep message (the offer's ask and pieces, offer.hpp; a gone word from outside its group): handed on as it comes, in its order.
    std::function<void(const transport::Received &)> offer;
    // ... and another group's world's words, or its word that ours are in (kWorldWords, kWorldHad; s9-world-words): from a player apart, so before the group's own filter.
    std::function<void(const transport::Received &)> words;
    std::function<void(const transport::Received &)> lobby; // ... and a friend's lobby say in a game under way, from no player yet (s8-drop-in)
    std::function<void()> waiting; // called in Wait each time it sends again (kResendMs): an arriver asks for the log's frames
    // An arriver's: the frame its own players' input counts from (its In's pads_from). Below it their frames are the leader's
    // log's (Put): a copy that comes back played in the group before (s7-drop-hold). -1: from `start`.
    Tick own_from = -1;
    long long unheard_gone_ms = kUnheardGoneMs; // the gone rule's "nothing at all heard" (a test's shorter one: the selftest's, inside its watch)
    long long load_gone_ms = kLoadGoneMs; // ... and a game's that stands in a load (Silent)
    std::function<double()> frame_ms; // the world's frame now in ms, asked each frame (delay.hpp); nothing: 30 a second
    CutFrames cut; // an arriver's: whom it was cut from as it came here (CutGoesOn)
    wire::PlayerSet with; // ... and the group it comes to, as its offer was made (OfferHead::in_now)
    wire::PlayerSet parted; // a friend's start in a place of its own (s8-drop-in): the players it is apart from, out as parted
    // Where a desync's files go (desync_files.hpp; the link's, which outlives a lockstep): handed what this copy knows as it
    // names the first part and frame that differ. Nothing: none written.
    DesyncFiles *desync_files = nullptr;
    // Whether a copy that differs is named to catch up (lockstep_verdict.ipp): only where its leader offers a way back. The link's
    // rows started with every copy in and no offers have none: a desync is named there and every copy plays on.
    bool repairs = true;
};
// The start's (StartTogether; DC1's): the wait for the others' first inputs makes no hold for this long (DC1 FirstWaitMs); a
// round trip is the least of a copy's last few (DC1 HelloTripTake: its Hellos went for seconds before a link, so a few were
// there; here a few are waited for), one past kStartTripMostMs is none.
inline constexpr long long kFirstWaitMs = 60000;
inline constexpr long long kStartTripMostMs = 10000;
inline constexpr int       kStartTripsKept = 6;
inline constexpr int       kStartTripsLeast = 3;
// A frame's input on the wire, through the writer and the checked reader alone (the frame message's, the offer's log).
void                    WriteFrameInput(wire::Writer &w, const FrameInput &input);
FrameInput              ReadFrameInput(wire::Reader &r);
std::size_t             FrameInputBytes();

// The silence rule (C6, s7-leave; s7-drop-hold: DC1's check-in, coop-falsedrop): a member's link that heard nothing (no
// datagram, no probe's answer) for kQuietMs while its frame is missing is asked five times over 9.5 s (link_watch.hpp, the one rule);
// it is gone only when none was answered and its link says it is closed (the system's word that no one is at its port),
// or nothing at all came from it for kUnheardGoneMs (UDP cannot tell: DC1's kCheckUnknownSilentMs). A copy never heard from is never named gone by it (it has not arrived: the
// link's start).
inline constexpr long long kUnansweredMs = 100; // ... and one outside the group that talks and has not answered this copy, for that long (AskQuiet): till it has, neither asks the other

// The silence hold (s7-drop-hold; DC1's, its git e8a3b2c77 netplay_hold.cpp, reuse.md): a member whose frame is missing is held,
// not waited for, once its link has heard nothing for its silence time within this copy's wait, or the wait ran kHoldAfterMs
// while its link talks (its game thread stands, its reader answers): the one stand of the copy that stays, at most kHoldAfterMs
// (DC1's 750 ms, the 50 ms bar's one exception). The group's leader's copy alone holds (B4: one copy decides). A copy whose
// leader's copy is silent past its silence time within its wait goes apart in place and plays on (DC1 DCO-877, the same rule
// and time for every copy): its players a group of their own, nobody named gone, its way back the one way in (link); its quiet
// counts within its wait, so a stall of its own (its reader's backlog unread) is never its leader's silence. A copy whose game thread alone
// stands (a save, a menu's pictures, a slow frame) is not silent: its reader thread says it lives (Endpoint::BeatTo, s14-busy-beat). It is waited for,
// kStandMostMs at most (s12-long-stops): then its member's copy is held, and its leader's left by the time its game last said a
// word, in a load as in any stop: its friends play on and it comes back by the one way in (town-meets). From `from`, the
// first frame of the member's the leader lacks, its input is at rest (AtRest of its last) in every copy's step: the leader's
// silence word (kSilenceHold) says so with every frame message, through the frame the leader's own input reaches, and the gone
// rule goes on beside play. Its copy, back (a frozen process: its own clock stood too), hears the word: if it took no frame from
// `from` on, it plays the held frames as the group did (its own at rest by the word: it takes no own input while held) and
// answers; once it is within kHoldCloseFrames of the group (Near; DC1's kHoldCloseTicks) and its own first input would be in time at
// the pace it catches up (InTime, pace.hpp CatchUpPace; s7-slow-catchup) the leader names its release, the frame
// its own input counts from again (next + delay + 1 + kHoldLead, DC1's lead), and from there the leader's lockstep waits for that
// copy's input as for any member's (s7-hold-release: released only once with the group, With, a held copy had to outrun a group
// that never waits for it: two copies flat out, as the link rows run, or a copy no faster than its group's clock, were never
// released and its player's presses counted for nothing), said with every message until that copy's own frame after it comes (DC1 DCO-334: the record sent
// until the held copy holds it all; a lost release never leaves it waiting; one that comes late finds that copy's own inputs
// since taken under the hold, so its frames there are at rest). Its link silent past the silence time, or its copy taking no frame
// for kHoldAfterMs (one that still takes them comes: waited for), the release is taken back:
// the same hold goes on (a copy that played past the release is cut off). A copy that took a frame past
// `from` (its frames for it lost on the way) cannot play the group's: it is cut off and comes back by the one way in (link);
// one held past kHoldMost frames (the ring it would replay from) is named gone; a held copy's own hold ends when it is cut
// off or takes its holder's out (its own input counts again; a leader that leaves holds it through its out, its holds grown to
// its own input's frame each message). The silence time: kSilenceTimes the longest gap its link's datagrams came apart in the last 5 to 10 s, within
// kSilenceFloorMs and kHoldAfterMs; kHoldAfterMs in its first kSilenceLearnMs, or with no round trip
// measured yet; and never under that link's round trip (delay.hpp RoundTrip) with kStaleFloorMs and SilenceAllow over it (DC1
// SilenceHoldMs; s7-hold-lift), within kHoldAfterMs. kStaleFloorMs is DC1's 60 ms as frames: 3.6 of its
// ticks (60 a second), so 120 ms of our 30; at 60 the waking copy's guard below sets itself off by its own short stand.
inline constexpr long long kSilenceFloorMs = 150;
inline constexpr long long kHoldAfterMs = 750;
// ... and one taken in that gave no frame yet, at its first own frame (DC1 kJoinerHoldMs, netplay_internal.hpp:192, 20): it is not here to be waited for, and held it plays what
// it lacks as it comes. Where another member could have used a frame of the comer's already, that one's silence time (ComerHoldMs): DC1's pads all go by its host, ours to
// each copy, so that member may have played on with the very frame this copy lacks, and at 20 ms it had to catch up too (selftest verdict-sides by seeds).
inline constexpr long long kComerHoldMs = 20;
// How long a copy is waited for whose game stands while its program says it lives (DC1 kBusyHoldMs, netplay_internal.hpp:197: more than twice its
// longest real load), a leader's and a member's alike; and from when on a game that says nothing counts as one that stands, not as one whose frames come late (DC1 kBusyAfterMs).
inline constexpr long long kStandMostMs = 15000;
inline constexpr long long kStandsMs = 200;
inline constexpr long long kSilenceLearnMs = 3000;
inline constexpr long long kSilenceTimes = 3;
inline constexpr long long kStaleFloorMs = 120;
// The waking copy's guard (s7-hold-lift; DC1 coop-holdwake, DCO-792, HostHave and HoldWordDue). A copy that stood just past the
// silence time (a hitch, a frozen process, a broken link) is back before the word of its hold is: that word is still on its way. It
// has the leader's inputs for the hold's first frames already, took them with its own input, and could not play the hold: cut off. So
// each frame message of the leader says up to which frame it has every player's input, whom it holds, and the silence time it
// holds each by; a copy that has not heard that frame grow for the silence time, less what it may have seen later than its leader
// (SilenceAllow; within kStaleFloorMs and kHaveStaleMs), takes no frame past it until its leader has an input given since, or the
// hold's word comes. A load is no such gap, this copy's (RestThrough) or the leader's (its rest words): it holds nobody meanwhile.
inline constexpr long long kHaveStaleMs = 400; // (kHoldAfterMs less the way there and back)
long long                  SilenceAllow(const transport::LinkStatus &status);
// DC1's pair (netplay_hold.cpp kHoldCloseTicks, kHoldLeadTicks): a held copy up to kHoldCloseFrames behind, its frames taken at
// once, reaches the release before the leader does on the clock only at about 3 times the group's pace (kHoldCloseFrames +
// kHoldLead + 1 frames while the leader takes delay + 1 + kHoldLead). DC1's host waited for one that did not: named by the distance
// alone, a copy at twice the pace makes the leader wait 250 ms at its release, at 1.3 times 660 (s7-slow-catchup). So the distance is
// the soonest a release is named, the copy's own pace when (InTime); a near copy that comes no nearer for kHoldNoNearer frames, or
// still gains at kHoldMost, is released where it is, its group waiting once, for the frames it lacks at its own pace: the release is
// taken back only once its copy took no frame for kHoldAfterMs (or its link is silent), never while it still comes. But only one
// its group would wait kHoldLongestMs for at most, by its pace: a slower one stays held, nobody standing for it, and is named gone
// past kHoldMost, as one never near is.
inline constexpr Tick      kHoldCloseFrames = 30;
inline constexpr int       kHoldLead = 10;
// Ours are DC1's counts, not its times, 500 and 167 ms: 15 and 5 of our frames (s7-hold-lift, measured: a copy slower than the group
// never comes within 15 and stays out, and a lead of 5 is worse for the leader past 45 ms each way).
inline constexpr Tick      kHoldNoNearer = 45; // (a second and a half without one frame gained: at 1.03 times the group's pace it gains one)
inline constexpr Tick      kHoldMost = kKept - 64;
// The longest one stand the group makes for a copy that comes no nearer, as predicted: twice kHoldAfterMs. Those who play must not
// stand long for one slow PC: with no limit a copy at 67 ms a frame cost them 3.4 s at once, and then its own pace.
inline constexpr long long kHoldLongestMs = 1500;
long long                  SilenceTime(const transport::LinkStatus &status, double round_trip_ms, long long now);

// What this copy knows of one player's leaving (s7-leave): its Leave heard, the frame its out rides as this copy took or decided
// it, and the silence the rule judged. Values only, this copy's own (LOCAL): the member table holds who is in.
struct Departure {
    Tick      leave = -1;     // its copy's Leave word: the frame its own out rides (-1: none heard)
    LeaveWhy  leave_why = LeaveWhy::kLeft; // ... and what it said (with leave >= 0)
    Tick      leave_lacks = -1; // ... and, gone on, the first of the group's frames its copy lacks (LeaveWord::lacks)
    Tick      out = -1;       // the frame its out rides, as this copy decided it or heard the decider's word (-1: none)
    Tick      taken = -1;     // the frame the member table took its out at on this copy (it steps without it from the next)
    OutWhy    why = OutWhy::kCount; // ... the why it was taken with (kCount: none taken)
    bool      decided = false; // this copy decided it (the silence rule here)
    Tick      lacks = -1;      // ... the first frame of the player's it had not (GoneWord::lacks)
    Tick      counted = 0;     // ... and from which its input counted by its last In (past the frame it lacks: put out before it stood here, PartsAfter)
    bool      left = false;    // named left (said it quits: its own Leave, left or ended), not dropped
    bool      restarted = false; // out of this copy's group, and its copy heard under a new session since: the one that went is gone
    long long silent_ms = 0;  // how long its copy had been silent when the rule judged it (0: never judged)
};

// One frame for the step.
struct Due {
    Tick frame = 0;
    struct Player {
        bool       counted = false; // a member whose own input counts at the frame
        FrameInput input;           // its input (counted), else AtRest of its last
        FrameInput before;          // what it was given on the frame before (at rest before its first)
    };
    Player                 players[kMaxPlayers];
    std::optional<Applied> applied; // the frame's commands as the member table took them (nothing before its first tick)
};

// The first part and frame found differing, as the other copy said its parts.
struct Desync {
    Tick          frame = 0;
    std::string   part;
    std::uint64_t mine = 0;
    std::uint64_t theirs = 0;
    PlayerNo      from; // the player whose copy said them
};

// Whether a third player may be told what one cut off asks for later: every find has its name from the start then (kept_words.hpp ForMore). By the session's
// seats, the same on every copy, never by a count of who is in.
inline bool MoreThanTwo(wire::PlayerSet session) {
    int many = 0;
    for (PlayerNo player : AllPlayers()) {
        many += session.Has(player) ? 1 : 0;
    }
    return many > 2;
}

struct FrameMessage;
class Lockstep {
public:
    // A group's lockstep from frame 0, the member table as the group's start gave it. `ctl`: the link's channel (ctl.hpp), by
    // which its events go and everything that came is read.
    Lockstep(transport::Endpoint &endpoint, Ctl &ctl, Members members, LockstepSettings settings);
    Lockstep(const Lockstep &) = delete;
    Lockstep &operator=(const Lockstep &) = delete;

    Tick Next() const { // the frame the step runs next
        return next_;
    }
    int delay() const { // this copy's input delay now (delay.hpp): its own players' input is for Next() + delay()
        return delay_.Now();
    }
    const Members &members() const {
        return members_;
    }
    // Which stay in a group this copy's words are of: the frame its first player's input counts from there, by its In or its own group's start. Two groups
    // of one session number their frames alike, so a frame's number does not say whose it is: a copy that comes back says its old group's frames still
    // when the group it comes to has taken its In, and each copy there took other ones of them for its new ones (verdict, two against two, 12-28).
    Tick Stay() const;
    const LockstepSettings &settings() const {
        return settings_;
    }

    // An own player's input read before the frame Next(): its input for Next() + delay, with its commands for that tick. A frame
    // its load's word gave already (RestThrough) is not given again: the input is dropped, and commands with it said.
    void Input(PlayerNo player, const FrameInput &input, const std::vector<Command> &commands = {});
    // Whether Input takes an own player's input before the frame Next(): not for a frame its load's word gave already, nor while
    // its leader's silence word holds it (until its release). A caller keeps its asks for the first frame taken, or gives them to Later.
    bool Takes(PlayerNo player) const;
    void Later(PlayerNo player, const std::vector<Command> &commands); // one frame's commands, to go in their order with its first frames taken
    std::size_t CommandRoom() const; // the bytes one frame's commands may take on this copy (what is over it waits for the player's next frames)
    // A frame another copy gave as its group took it (the leader's log, read by an arriver: offer.hpp), for a player not this
    // copy's own, or its own below settings().own_from: kept as a frame message's would be, within the frames ahead this copy holds (false: outside them, or a
    // different input or commands for a frame held already, said).
    bool Put(Tick frame, PlayerNo player, const FrameInput &input, const std::vector<Command> &commands);
    // Whether this copy holds a player's input for a frame (its Ready asks it of each counted member).
    bool Holds(Tick frame, PlayerNo player) const {
        return Held(frame, player) != nullptr;
    }
    // The newest next a player's copy said (where its group stands by that copy's word), or nothing: never heard.
    std::optional<Tick> HeardNext(PlayerNo copy) const;
    // A copy whose own frame messages pace this copy's takes again: its newest next at least this copy's next less its delay and
    // one (the steady lag: frame N is taken with the input its sender sent at its next N - its delay, as its newest message
    // said it). An arriver replaying behind its word is not (s8-join: an offer's end; `next - delay` was never reached, and the
    // offer never ended).
    bool With(PlayerNo copy) const;
    // A copy whose newest next is within kHoldCloseFrames of this copy's next: a held copy near enough for its release (DC1's
    // kHoldCloseTicks), its frames taken at once to it; With alone needs a catch-up that outruns the group.
    bool Near(PlayerNo copy) const;
    // An own player's last frame given, and its input there (at rest before its first): where a load's word starts.
    Tick       OwnLast(PlayerNo player) const;
    FrameInput OwnLastInput(PlayerNo player) const;
    // A load's word taken back (s7-loads): the own player at rest from its last frame given through `through`, as its word said
    // them to the group; its own input counts again from the frame after.
    void RestThrough(PlayerNo player, Tick through, const FrameInput &input);
    // How many frames the farthest copy of the group is past this one, by what it last said (0: none), and an arriver's own In's
    // frame past it at least (its replay of the group's past, whoever was in there); Behind: past it by more
    // than the delay: this copy is catching up (its frames are here to take at once, B3's replay to live). Never the step's.
    // A copy whose player its leader's silence word holds catches up further (LateThere), and on through its release until its
    // own input counts again (RestsHere; DC1's held copy replays, at no clock's pace, to the release's tick, NetplayHeldReplaying):
    // named while it is Near, its release ends nothing. Stopped the delay behind at the naming,
    // its first own inputs came a frame and a half late for the group, which waits for them from the release on.
    Tick Lead() const;
    bool Behind() const;
    // Whether an own input given at the frame just taken would come late for a copy elsewhere in the group (s7-slow-catchup): a
    // held copy's catch-up goes on until it would not, so the first one that counts does not either. Level with the newest frame
    // the group said is up to two frames and the link behind the group's own frame.
    bool LateThere() const;
    // The same of a load's or an arrival's replay (Load::Behind): it goes on past level while its first own input would come late:
    // by where a copy is now (CatchUpPace::FrameBy), or as that copy's input for its next frame, given by it, is not here, so it
    // stands for it. No further than that copy's frames go (its next and its delay, by its newest message): there it is as near as
    // the link lets it come, or that copy stands in a load of its own.
    bool LateStill() const;
    bool AwayNow(PlayerNo copy, double frame_ms) const; // it said its players at rest since its last frame message, and that is some frames old
    // The longest round trip to a copy of the group, in frames begun (nothing: none measured): how far a load's word must reach (rest_word.hpp).
    std::optional<int> TripFrames() const;
    // The same to every copy of the session, for one that comes to a group (offer.hpp ArrivalWord). Nothing where one of them has none yet.
    std::optional<int> TripFramesToAll() const;
    double FrameMs() const { // the world's frame now
        return settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    }
    void TripMeasured(PlayerNo copy, int frames); // ... by this copy's word, while no message of its own has made it (delay.hpp FirstTrip)
    bool HeldHere() const;  // an own player its leader's silence word holds (not released yet)
    bool RestsHere() const; // ... or released, the frame that gives its first own input not taken yet
    // This copy's frame message to the group: its players' frames the group may lack, what it holds, its last totals.
    void Send();
    // Everything that came, read through the checked reader.
    void Pump();
    // This copy's game stands between two places, no frame waited for: what came, and those outside its group asked whether they hear it, as Wait does.
    void Stand();
    // Whether every counted member's input for Next() is here.
    bool Ready() const;
    // The start with every player of the session in at frame 0, called once before any frame (s7-link-start; DC1's Handshake,
    // DCO-905, 954): this copy and every copy elsewhere say their start words every kResendMs until each is heard and the leader's
    // copy has kStartTripsLeast round trips of each; it starts the link at the delay the trips want (delay.hpp StartDelay,
    // StartPath) and says it, every copy takes it before its frame 0, and the leader holds its own frame 0 half its slowest trip,
    // so every copy's comes at about one moment and no first frame waits for an input still on its way. Before, each copy started
    // as it opened, at the setting: the one that opened first stood in its first frames for the other's first inputs. Returns
    // once the copies met (no end while a copy was never heard: it has not arrived), or the copies elsewhere are gone.
    void StartTogether();
    // Until Ready: pumping, and sending again every kResendMs (a lost datagram); a long wait is said (1, 2, 4 ... 32 s). The
    // milliseconds it waited (0: every input was here when asked), for the copy's pace (pace.hpp ClockPhase).
    long long Wait();
    // The frame Next() for the step, its commands applied to the member table; Next() moves on. Only when Ready.
    Due Take();
    // A shrink to come (delay.hpp RoomMove): how far this copy's frame clock moves later at its next frame's start (ms; 0 not at
    // all); and the copy's clock moved later (the pace rule's move or room's: Moved, by its caller, the link): its rooms measured
    // again from there.
    long long RoomMove();
    void      Moved();
    // The frame the step just ran (frame < Next()): its parts' sums, in settings().parts' order. Kept for "say your parts",
    // its total told with the next messages, and compared with each total another copy told for it.
    void Ran(Tick frame, const std::vector<std::uint64_t> &sums);
    // The total of a frame this copy ran, while kept.
    std::optional<std::uint64_t> TotalOf(Tick frame) const;
    // Before this copy ends, after its last frame's Ran: its frames sent again every kResendMs until every other copy of the
    // session says it holds all of them (the last ones may be lost, and no later frame mends them) and this copy has heard
    // each other copy's totals through the last frame it ran (so every frame it ran is compared: a copy ahead of another by up
    // to the delay would end before the other's last frames were summed), at most `ms`. Held, its last word: one more message
    // (said three times, as nothing answers it), so a copy waiting on this one's acks has them (all lost, that copy waits out
    // its own `ms`, its frames compared all the same). Whether all were held. And its words on the channel (its Leave) answered,
    // within it: waited for at most `answers_ms` (kAnswersMs: DC1's CtlFlush), not by a copy whose players left themselves, nor
    // one never heard or heard by nothing for the gone rule's time.
    // (The group holds this copy's totals when it holds its frames: every frame message with its last inputs came after its
    // last Ran, and carries the totals.)
    bool Flush(long long ms, long long answers_ms = kAnswersMs);
    // This copy's players leave the session (s7-leave), before anything of the copy is torn down: each one's input for its next
    // frame (at rest), carrying its own out (its why's: OutOfLeave), and the Leave word with the why, said once on the channel
    // (Flush waits for its answer). Ended only from the copy that plays the session's first player (another's is said as left).
    // The frame its outs ride.
    std::optional<Tick> Leave(LeaveWhy why = LeaveWhy::kLeft);
    // This copy's players go to another place, inside the step of a frame (s9-part-house; DC1 coop_worlds.cpp SplitTo): their own
    // parted outs ride this copy's next input (Leave, went on), so every other copy takes them at one frame and no silence is
    // judged; at once this copy is a group of its own players from the next frame, one like any other (s9-meet: not cut off, so it
    // leads, and serves a player that comes to it): the players it left are out here as parted. Its way back is the one way in.
    void Part();
    // The same Leave, and nobody waited for (Part; a return's old group): its last frames are the reader thread's to say again to each
    // copy that lacks them, in a load and after this lockstep's end too (lockstep_goodbye.ipp). False: no Leave said (Leave).
    bool GoOn();
    bool Parted() const { // (a group of its own by its own going, until it takes another's player in; never cut off by it)
        return parted_;
    }
    // What this copy knows of a player's leaving, and whether this copy was named gone itself (cut off: a group of its own).
    const Departure &DepartureOf(PlayerNo player) const {
        return departed_[player.row()];
    }
    // Whether its copy said it quits, taken out here yet or not (a copy that arrived took no out of one that went before it came), or
    // died in another place and was started again: the copy that went is gone as one that quit is (JudgeRestarts).
    bool Quit(PlayerNo player) const {
        const Departure &gone = departed_[player.row()];
        return gone.left || gone.restarted || (gone.leave >= 0 && SaidQuit(OutOfLeave(gone.leave_why)));
    }
    // A player taken in that will not come (s9-meet-leave): it went on to another place before its offer reached it (`why` parted, the
    // link's to say), or its copy said it quits before its In was taken (known here). The leader's copy takes it out again as soon as it
    // is in, unless its own Leave does; a wait for its frame ends there. `why` dropped: its copy is over, by its player's own new one (link ArriverAgain).
    void NotComing(PlayerNo player, OutWhy why) {
        not_coming_[player.row()] = why;
    }
    bool IsNotComing(PlayerNo player) const { // (until it is out again; one that quit, until a new copy of it is heard)
        return not_coming_[player.row()].has_value();
    }
    // Two questions (cut_frames.hpp): whether it is cut off and a group of its own players alone; and whether the group it was cut from is still another
    // than its own, whoever it met since: that one's word of it still counts.
    bool CutOff() const { return cut_.off; }
    bool CutFrom() const { return cut_.off || cut_.company; }
    // Whom a cut copy met since, and does not ask to take it back (link AskedOf).
    wire::PlayerSet Company() const;
    using CutFrames = session::CutFrames; // (cut_frames.hpp)
    const CutFrames &CutAt() const { return cut_; }
    bool Lost(PlayerNo player) const, NobodyServes() const, Silent(PlayerNo player) const; void HeardLeaves(wire::PlayerSet leaving); // one of the group this copy was cut off from, gone from here (CutLost); no copy is left that could take it in; nothing heard of its copy past the gone rule; they said they leave
    // Whether the host's copy is given up for gone, asked by link once a frame: the session is over then (the game is the host's save; Jep, 12-28).
    // DC1 parted its friends and let them play on (netplay_link.cpp SilentHostGoneNotice, DCO-877). By the gone rule wherever the two stand: its game
    // began anew, the system says its copy is closed, or it is silent past the rule's time (Silent: 30 s, 120 s in a load).
    bool HostGone(PlayerNo host);
    // The one question of a player who is away, on any copy: is it still to come back? Not once its copy said it quits, nor once the
    // gone rule named it (the waiting word asks it: link leave_release.cpp WaitingWord; an out by its two halves: LeftElsewhere).
    bool ComesBack(PlayerNo player) const {
        return !Quit(player) && !Lost(player);
    }
    // What this copy's group changed through this frame was told a player apart, or is not known here (it arrived since): PartsAfter (the link's to say).
    void ToldThrough(Tick frame) {
        told_through_ = std::max(told_through_, frame);
    }
    // An ask of a player's to come back is here (AskedBack): whether it may be offered now, nothing decided of it left to take (link MakeOffers).
    bool Serves(PlayerNo player);
    // This copy, the leader, is in the minority of its group's sums: its own out is on its way (it offers nothing more).
    bool LeadsOut() const { return lead_out_; }
    void DeafForTest(Tick from) { deaf_from_ = from; } // (a row's: the others' inputs for `from` and some 30 frames on never come, lockstep_send.ipp OnFrame)
    // A member held for its silence, by this copy or by its leader's word (its own player, or another copy's): the first frame at rest, or
    // nothing (not held, or released).
    std::optional<Tick> SilenceHeld(PlayerNo player) const;
    // How long a player's copy has been heard of by nothing on its link, now (the words a copy shows of a silent player:
    // s7-leave-release); nothing when no link routes it or nothing ever came on it.
    std::optional<long long> QuietMs(PlayerNo player) const;
    // Whether this copy and a player's, in no group together, hear each other as far as this one knows: that one is not silent, and answered a probe within
    // the gone rule's time (AskQuiet asks each such copy, a talking one too). A cable may be out one way alone: then the two are no use to each other (who_serves.hpp).
    bool Sees(PlayerNo player) const;
    // A member's copy asks to come back by the one way in (the link's offers heard it: it is apart, its frames will not come):
    // its missing frames are held at once, no silence time stood (DC1: the host's hold of a copy heard from apart ends as apart).
    void AskedBack(PlayerNo player);

    LockstepCounts               counts() const { return counts_; }
    const std::optional<Desync> &FirstDesync() const { return first_desync_; }

    static constexpr long long kResendMs = 20;
    static constexpr long long kEndedMs = 200; // a copy in its own Flush sends every kResendMs: ten in a row not heard, its process is over
    static constexpr long long kAnswersMs = 1000; // the longest a copy's end waits for its words' answers (DC1's closing game)

private:
    long long NowMs() const; // this copy's clock, its Endpoint's (core\clock.hpp)
    struct Slot {
        Tick                 frame = -1;
        bool                 has = false;
        FrameInput           input;
        std::vector<Command> commands;
        Tick                 stay = -1;  // its copy's own word: the stay it was said in (-1: another's, a log's, a hold's)
        long long            at_ms = -1; // when its frame message came (the reader thread's; -1: not by a message: a rest, a hold)
    };
    struct Kept {
        Tick                       frame = -1;
        std::vector<std::uint64_t> parts;
        std::uint64_t              total = 0;
        bool                       theirs_has[kMaxPlayers] = {};
        std::uint64_t              theirs[kMaxPlayers] = {};
        bool                       compared[kMaxPlayers] = {};
        wire::PlayerSet            said;           // the players of the copies whose total came
        bool                       judged = false; // the leader's verdict of it said
    };
    Slot       &SlotOf(Tick frame, PlayerNo player);
    const Slot *Held(Tick frame, PlayerNo player) const;
    bool        Counted(const std::optional<Group> &group, PlayerNo player, Tick frame) const;
    Tick        HeldThrough(PlayerNo player) const; // the last frame of the player's held with every frame from Next() to it
    Kept       &KeptOf(Tick frame);
    void        Compare(Kept &kept, PlayerNo copy);
    void        Weigh(Tick frame, bool late); // the leader's verdict of a frame's sums (lockstep_verdict.ipp)
    void        CatchUpOut(PlayerNo player, Tick frame);
    void        CatchUpTaken(PlayerNo player, Tick frame, bool taken);
    void        Ask(PlayerNo copy, Tick first);
    void        OnFrame(const wire::Datagram &datagram, long long at_ms);
    void        OnAsk(const wire::Datagram &datagram);
    void        OnSay(const wire::Datagram &datagram);
    void        OnRest(const wire::Datagram &datagram);
    void        OnLeave(const wire::Datagram &datagram);
    void        OnGone(const wire::Datagram &datagram);
    void        Silence(long long now, long long waited_ms); // the silence rule and the silence hold, from a wait
    void        Judge(PlayerNo player, long long ms, long long now); // ask a quiet member's copy; the leader's gone verdict
    std::string Watch(LinkWatch &watch, PlayerNo player, long long quiet_ms, long long now, long long unheard_ms); // the gone rule's verdict (empty: none)
    void        HeardCutOff(const wire::Datagram &datagram);
    void        SayCut(Tick from);
    bool        Decided(PlayerNo player) const;
    void        CutMeets(PlayerNo took, Tick frame), CutGoesOn();
    bool        CutOver() const;
    void        CutLost(), AskQuiet(), HeardAgain(const transport::Received &received);
    void        HeardLacks(Tick frame, PlayerNo from, Tick apart), OwnWorld(Tick from);
    bool        ToldAlready(Tick lacks) const;
    void        PartsAfter(PlayerNo player, Tick lacks); // named gone here, and its copy lives: out as parted after all
    Tick        told_through_ = -1;                      // ToldThrough
    void        GoApart(PlayerNo leader, long long quiet_ms, long long silence_ms); // its leader silent: apart in place
    void        JudgeRestarts(); // a player's copy heard under a new session: its earlier copy gone (s7-join-edges)
    void        JudgeNotComing(); // a player taken in that went on, or quit, before it heard of it: out again (s9-meet-leave)
    void        ComersOut(); // this copy leads and goes: whom it took in and whose copy is not with the group yet goes out with it (s14-who-serves)
    void        EndOwnHolds(const char *why); // a held copy's own hold over: its own input counts again
    void        PartedFrom(wire::PlayerSet there); // a group of its own by its own going, those who were there out as parted (Part; a newcomer's start)
    void        OwnGroup(Tick from); // this copy's players a group of their own from a frame (Cut, Part)
    void        VoidOwnOuts(PlayerNo sender, std::vector<Command> &commands); // the group's leader's copy: another's out of its own
    void        Hold(PlayerNo player, long long quiet_ms, long long waited_ms, long long silence_ms);
    void        KeepHolds(long long now); // the holds beside play: extended, gone judged, released
    void        ExtendHold(PlayerNo player);
    double      WaitFor(PlayerNo player, Tick release, long long now, double its_ms) const; // how long this copy would wait there
    bool        InTime(PlayerNo player, Tick release, long long now) const; // a held copy's first own input here by its release's frame
    void        OnSilence(const wire::Datagram &datagram);
    void        OnStart(const wire::Datagram &datagram, long long at_ms);
    void        SendStart(wire::PlayerSet to);
    double      StartTrip(PlayerNo copy) const; // a copy's round trip in the start, by its first player; under 0 none
    bool        StartGone(PlayerNo player, long long now) const;
    wire::PlayerSet StartAwaits(bool trips, long long now) const;
    bool        FillFrames(FrameMessage &message, wire::PlayerSet to, std::size_t share, Tick on = -1, bool last = false) const, OverOneMessage(PlayerNo copy, const FrameMessage &message) const;
    void        FillOn(FrameMessage &message, wire::PlayerSet alike, PlayerNo copy, std::size_t share);
    void        SendFrames(const FrameMessage &message, wire::PlayerSet to, bool apart);
    Tick        LastIn(PlayerNo player) const; // the frame its input counts from by its newest In, this copy's own not yet taken too
    void        SendSilence(PlayerNo player, bool answer), SendSilenceWord(PlayerNo player, bool answer, Tick from, Tick first, wire::PlayerSet to);
    bool        LeadsHere() const;    // this copy plays the group's leader now (the one that holds)
    bool        SessionFirstHere() const; // this copy plays the session's first player (the host: its ended ends the session)
    bool        SessionFirst(PlayerNo player) const; // the player is the session's first (the lowest it started with)
    std::optional<long long> Quiet(PlayerNo player, long long now) const; // how long a player's link has heard nothing
    // This copy decides the player gone: its out at this copy's next frame (why: nothing: left as its Leave said, else dropped).
    void        Drop(PlayerNo player, long long silent_ms, std::optional<OutWhy> why = std::nullopt, Tick lacks = -1);
    void        SetApart(PlayerNo player, Tick from); // its copy's totals from this frame on are not the group's: none is compared, no mark of one kept
    void        SendGone(PlayerNo player), SendGoneWord(PlayerNo player, wire::PlayerSet to, Tick first);
    void OutsRide(Tick frame), RestGone(PlayerNo player); Tick LentThrough(PlayerNo player) const; // this copy's decisions, on its own frame `frame` at the earliest
    void        SendLeave();
    bool        Answered() const; // this copy's words answered by every copy that still can (Flush)
    void        LeaderGap(long long now); // the leader's word of this copy's inputs stands still too long: an input given since is due
    bool        HoldWordDue(long long now); // ... and Next() lies past that word: not taken yet
    void        LeaderHas(const FrameMessage &message, long long now); // the leader's frame message: its word of this copy's inputs
    void        Cut(const std::string &why, Tick from, std::optional<Tick> lacks = std::nullopt, std::optional<Tick> apart = std::nullopt); // this copy named gone: a group of its own players from `from`
    void        Tell(const std::string &line);
    long long ComerHoldMs(PlayerNo comer, long long now) const; // how long the leader stands for one taken in that gave no frame yet
    wire::PlayerSet InNow() const;                           // the players in the group's step now (the newest table)
    bool            StaysHere(wire::PlayerSet own, Tick stay) const, NotThisStay(wire::PlayerSet own, Tick stay) const; // whether a copy's word is of the stay its players are here by; ... of another
    bool            OfOldStay(const wire::Datagram &datagram); // the one check of a word's head: said in another stay than its copy is in this group by
    bool            Gone(PlayerNo player, Tick frame) const; // past the player's out as this copy took it
    std::optional<PlayerNo> OwnFirst() const; // the lowest player this copy plays: the frames' sender (nothing: it plays none)
    void                    SendTo(wire::Kind kind, wire::PlayerSet to, const wire::Writer &w);
    // The input delay (delay.hpp): whether this copy plays live (its own input given at the frame, with its group: not behind,
    // not held, not cut off); the delay for the next frame's input, at each Take's end; a shrink's read kept for the next frame.
    bool Live() const;
    void AdaptDelay();
    void Carry(PlayerNo player, const FrameInput &read, const std::vector<Command> &commands);
    std::vector<Command> Carried(int row, const std::vector<Command> &commands, const std::vector<Command> &decided); // what a frame says: those that wait first
    void                 SetAside(PlayerNo player, Tick from);                   // its frames' commands, a hold's rest in their place
    // The session's players another copy plays, less those in another place (back as its copy asks to come, AskedBack, or by its In).
    wire::PlayerSet Elsewhere() const {
        return settings_.session.Without(settings_.own).Without(away_);
    }

    transport::Endpoint &endpoint_;
    std::shared_ptr<const bool> here_ = std::make_shared<const bool>(true); // (its beats end with it: Endpoint::BeatTo)
    Ctl                 &ctl_;
    Members              members_;
    LockstepSettings     settings_;
    Tick                 next_ = 0;
    Tick                 own_last_[kMaxPlayers];       // an own player's last frame given (Input), -1 none
    Tick                 acked_[kMaxPlayers][kMaxPlayers]; // [copy's player][own player]: what that copy said it holds
    bool                 rests_[kMaxPlayers] = {};         // the newest word of the player's copy is a rest word's: its game thread is away (or was, a moment ago)
    FrameSweep           sweep_[kMaxPlayers];              // which of its missing frames each player's copy is sent next
    bool                 heard_from_[kMaxPlayers] = {};    // a frame message came from the player's copy
    Tick                 totals_heard_[kMaxPlayers];       // the newest frame whose total the player's copy told, -1 none
    Tick                 heard_next_[kMaxPlayers] = {};    // the newest next the player's copy said: where its group stands
    FrameInput           last_[kMaxPlayers] = {};      // what each player was given on the frame before Next()
    std::vector<Slot>    slots_;                      // [kKept][kMaxPlayers]
    std::vector<Kept>    kept_;                       // [kKept]
    std::vector<Command> decided_;                    // this copy's decisions (a silent member's out) for its next own frame
    Departure            departed_[kMaxPlayers];
    wire::PlayerSet      away_;                       // the players in another place (out as parted, or left by this copy's own going)
    long long            stood_at_[kMaxPlayers] = {}; // when a member's game was last seen to stand as this copy waited for it (0: never)
    LinkWatch            watch_[kMaxPlayers]; // each member's quiet link, asked (Judge)
    LinkWatch            host_watch_;         // ... and the host's, by a copy that asks whether the session goes on (HostGone)
    long long            quiet_asked_ms_[kMaxPlayers] = {}; // the last probe of a player in no group with this copy (AskQuiet)
    long long            host_looked_ms_ = -1, host_asked_ms_ = -1; // HostGone: its last look; from when on this copy asked the host with no stand of its own
    bool                 host_anew_ = false;                        // ... the host's copy was heard under a new session (JudgeRestarts)
    bool                 asked_back_[kMaxPlayers] = {};   // a member's copy asks to come back (AskedBack)
    bool                 silence_said_[kMaxPlayers] = {};
    std::uint32_t        session_of_[kMaxPlayers] = {}; // each player's copy's session as this copy read its datagrams (0: none yet)
    bool                 restarted_[kMaxPlayers] = {};  // ... a new one read, not judged yet (JudgeRestarts)
    std::optional<OutWhy> not_coming_[kMaxPlayers];         // (NotComing)
    wire::PlayerSet      comers_;                     // who was taken in by an offer, with room before its own first frame (kOfferLead): at the common start everybody's counts at once
    wire::PlayerSet      took_in_;                    // whom this copy's own In took in, here (ComersOut)
    Tick                 leaving_ = -1;               // this copy's own Leave: the frame its outs ride (-1: not leaving)
    LeaveWhy             leaving_why_ = LeaveWhy::kLeft; // ... and its why
    wire::PlayerSet      linked_;                     // the session's players at the start: a Leave is heard from them, and a quit's said to them, cut off too
    CutFrames            cut_;
    bool                 parted_ = false;
    std::uint32_t        probe_nonce_ = 0;
    Tick                 ran_last_ = -1;
    Tick                 asked_ = -1;     // the first frame of the last ask
    long long            asked_at_ = 0;   // Next() when it was asked (asked again kKept / 8 frames later, unanswered)
    // The silence hold (above): on the leader's copy a member it holds, on a held copy its own player as the word said.
    struct SilenceHold {
        Tick       from = -1;        // the first frame at rest (-1: none)
        Tick       through = -1;     // the last frame said at rest
        bool       released = false; // through + 1 is the frame its own input counts from again
        bool       answered = false; // the leader's: its copy said it plays the held frames; the held copy's: it does
        FrameInput rest;
        long long  silence_ms = 0;   // the silence time it was held at (the leader's)
        Tick       nearest = kKept;  // the leader's, its copy answered: the fewest frames that copy was behind since it last stood
        Tick       nearer_at = -1;   // ... and the frame here it came that near at
        bool       too_slow = false; // ... and it comes no nearer, its group's wait for it past kHoldLongestMs: judged once, until it comes nearer
    };
    SilenceHold          silence_[kMaxPlayers];
    // The leader's word of a hold of another copy's player (OnSilence): to be known and shown, never acted on (KeepHolds and Send read silence_ alone).
    // Over at its release, its player's out, a frame past its last (the release's word lost), another leader (Take), and a cut or parting (OwnGroup).
    struct HoldSaid {
        Tick                    from = -1, through = -1;
        std::optional<PlayerNo> by;
    };
    HoldSaid             hold_said_[kMaxPlayers];
    CatchUpPace          pace_of_[kMaxPlayers];       // each player's copy's frames, as its words came (pace.hpp: a held one's catch-up)
    struct LeaderWord { // (kHaveStaleMs, above)
        std::optional<PlayerNo> leader;
        Tick                    have = -1;    // the last frame of this copy's inputs the leader said it has
        long long               grew_ms = -1; // ... and when that last grew
        Tick                    need = -1;    // after a gap: the frame it must reach (-1: none)
        long long               stale_ms = kHaveStaleMs; // how long it may stand still
        long long               stands_ms = -1;           // it stands for the hold's word since
        long long               stood_ms = 0, echo_ms = -1; // its last such stand's length, and until when its leader's word of that comes back
    };
    LeaderWord           led_;
    // The start (StartTogether): in it now, over, the first delay once the leader's copy decided it, and of each copy elsewhere,
    // by the player that speaks for it (`by`, of each of its players): its newest clock, when it came, and its last trips.
    struct StartMeet {
        struct Each {
            int           by = -1; // the row of the player its copy's word came from (-1: not heard yet)
            std::uint32_t stamp = 0;
            long long     stamp_at_ms = -1;
            double        trips[kStartTripsKept] = {};
            int           taken = 0;
        };
        bool on = false;
        bool met = false;
        bool decided = false;
        int  delay = 0;
        Each each[kMaxPlayers];
    };
    StartMeet            start_;
    Tick                 first_wait_ = -1;            // the last frame that waits for a first input of the start's (-1: no such start)
    Tick                 released_[kMaxPlayers];      // a held copy's: the last frame of the last hold it played, -1 none
    std::vector<std::vector<Command>> carried_[kMaxPlayers]; // a held copy's own commands its hold overwrote, a frame's each, the oldest first: with its first frames after
    Tick                 apart_from_[kMaxPlayers], in_again_[kMaxPlayers]; // a copy apart: its totals from this frame not compared; in again: nor those to its In's frame
    Tick                 deaf_from_ = -1; // DeafForTest's; -1: none
    std::optional<Desync> first_desync_;
    // The verdict (lockstep_verdict.ipp): each player's copy's sums weighed past this frame only (the most there is: named out to
    // catch up, till it is in again); this copy's own out as a leader in the minority asked; a repaired desync's last frame.
    Tick                  catch_out_[kMaxPlayers];
    bool                  lead_out_ = false;
    Tick                  repaired_ = -1;
    LockstepCounts       counts_;
    // The input delay (delay.hpp): this copy's own, the frame it last grew or shrank at (its next then), the last frame an own
    // player's input gave (Live), each own player's last frame Input itself gave (not a word's: a shrink's frame is its own),
    // whether this copy reads in its wait's later passes (a trip's stall), each own player's read a shrink's frame kept (its new
    // presses, its mouse look, its trade word), its presses in flight (read, for, when: the row's press lines), and when it
    // asked for Next() (its Wait: the room, delay.hpp Early).
    InputDelay           delay_;
    long long            asked_ms_ = -1;
    Tick                 grew_at_ = -1;
    Tick                 shrunk_at_ = -1;
    Tick                 live_at_ = -1;
    Tick                 own_input_last_[kMaxPlayers];
    bool                 waiting_ = false;
    std::uint32_t        carry_buttons_[kMaxPlayers] = {};
    float                carry_look_[kMaxPlayers][2] = {};
    std::uint8_t         carry_trade_[kMaxPlayers] = {};
    std::int16_t         carry_trade_chr_[kMaxPlayers] = {};
    Tick                 carry_read_[kMaxPlayers]; // ... when its first carried press was read (-1: none), and its clock then
    long long            carry_ms_[kMaxPlayers] = {};
    struct Press {
        int       row = -1; // its player's
        Tick      read = -1;
        Tick      frame = -1;
        long long ms = 0;
    };
    static constexpr int kPressRing = 64;
    std::vector<Press>   presses_;
    int                  press_next_ = 0;
};

// The messages' payloads, for the selftest's fuzz cases (each kind's reader refuses what does not fit, whole).
struct FrameMessage {
    wire::PlayerSet own;
    bool            gone_on = false; // its last frames, of a copy that went on: it lacks nothing itself (lockstep_goodbye.ipp)
    Tick            stay = -1; // which stay in a group it is said in (Lockstep::Stay)
    Tick            next = 0;
    Tick            held[kMaxPlayers] = {};
    wire::PlayerSet holding;                     // the leader's: the players it holds for their silence (their `held` is at rest)
    std::uint16_t   silence_ms[kMaxPlayers] = {}; // ... and the silence time it would hold each by (0: none said)
    TripSay         trips; // the input delay's word (delay.hpp): live, its delay, its trips and early frames, its clock and echoes, its quiet
    struct Total {
        Tick          frame;
        std::uint64_t total;
    };
    std::vector<Total> totals;
    struct Frames {
        PlayerNo player;
        Tick     first = 0;
        std::vector<FrameInput>           inputs;
        std::vector<std::vector<Command>> commands;
    };
    std::vector<Frames> players;
};
bool                        WriteFrameMessage(wire::Writer &w, const FrameMessage &message);
std::optional<FrameMessage> ReadFrameMessage(wire::Reader &r);
// A copy's word in the start (StartTogether).
struct StartWord {
    wire::PlayerSet own;             // the sending copy's players
    bool            meeting = false; // its start not over: to be answered
    bool            decided = false; // the leader's copy's: `delay` is the link's first
    std::uint8_t    delay = 0;
    std::uint32_t   stamp = 0;       // its clock as it sent, and of each copy (by the player that speaks for it) the newest it read
    std::array<std::uint32_t, kMaxPlayers> echo = EachPlayer(std::uint32_t{0});
    std::array<std::uint16_t, kMaxPlayers> echo_hold = EachPlayer(kNoEcho); // ... and how long it held it
};
void                     WriteStartWord(wire::Writer &w, const StartWord &word);
std::optional<StartWord> ReadStartWord(wire::Reader &r);
struct PartsAsk {
    Tick first = 0;
    Tick last = 0;
};
void                    WritePartsAsk(wire::Writer &w, const PartsAsk &ask);
std::optional<PartsAsk> ReadPartsAsk(wire::Reader &r);
struct PartsSay {
    Tick                       frame = 0;
    std::vector<std::uint64_t> parts;
};
void                    WritePartsSay(wire::Writer &w, const PartsSay &say);
// A copy in a load: each of its players at rest from `from` through `through` (s7-loads), its own word for those frames.
struct RestWord {
    wire::PlayerSet own; // the sending copy's players
    Tick            stay = -1; // as a frame message's
    struct Rest {
        PlayerNo   player;
        Tick       from = 0;
        Tick       through = 0;
        FrameInput input; // at rest: no button, sticks at rest, its angle and option (AtRest of its last given)
    };
    std::vector<Rest> players;
};
void                    WriteRestWord(wire::Writer &w, const RestWord &word);
std::optional<RestWord> ReadRestWord(wire::Reader &r);
// A copy's Leave (s7-leave): its players leave the session; their own outs ride their input for frame `last`, and every frame of
// theirs through it is in their frame messages.
struct LeaveWord {
    wire::PlayerSet own; // the sending copy's players, every one of them leaving
    Tick            last = 0;
    LeaveWhy        why = LeaveWhy::kLeft;
    Tick            lacks = -1; // went on: the first of the group's frames its copy lacks, `last` at most (else -1)
    Tick            stay = -1;  // as a frame message's
};
void                     WriteLeaveWord(wire::Writer &w, const LeaveWord &word);
std::optional<LeaveWord> ReadLeaveWord(wire::Reader &r);
// The decider's word that a player is gone (s7-leave): its frames as the decider holds them from `first` (the oldest another
// copy may lack), at rest after the last one its copy gave, through `out`, the frame the decider's out of it rides (a word holds
// at most kWindow of them: as many words as its frames take, in order, on the channel).
struct GoneWord {
    PlayerNo                          player;
    Tick                              out = 0;
    Tick                              first = 0;
    Tick                              lacks = -1; // the first frame of its that the decider has not, at rest there (-1: not said; CutAt)
    bool                              parted = false; // out as parted in place (a cut: the two groups meet as any do), not named gone
    bool                              stale = false; // out to catch up: its world was judged wrong (lockstep_verdict.ipp)
    Tick                              apart = -1; // the first frame whose total of its copy is not the group's (-1: not said; Drop)
    std::vector<FrameInput>           inputs;
    std::vector<std::vector<Command>> commands;
    Tick                              stay = -1; // as a frame message's; a cut copy's word (SayCut): the one it was cut from
};
void                    WriteGoneWord(wire::Writer &w, const GoneWord &word);
std::optional<GoneWord> ReadGoneWord(wire::Reader &r);
// The leader's silence hold of a player (lockstep.hpp): at rest from `from` through `through`, released at through + 1 when
// `released`; or its held copy's answer (`answer`): it plays the held frames.
struct SilenceWord {
    PlayerNo   player;
    Tick       from = 0;
    Tick       through = 0;
    bool       released = false;
    bool       answer = false;
    FrameInput rest = AtRest(FrameInput{});
    Tick       first = 0; // the held player's last frames before `from`, from this one on, for a copy that lacks them (none: none does)
    std::vector<FrameInput>           inputs;
    std::vector<std::vector<Command>> commands;
    Tick                              stay = -1; // as a frame message's
};
void                       WriteSilenceWord(wire::Writer &w, const SilenceWord &word);
std::optional<SilenceWord> ReadSilenceWord(wire::Reader &r);
// The answer's parts must be `count` (this build's parts): another build's are refused.
std::optional<PartsSay> ReadPartsSay(wire::Reader &r, std::size_t count);

} // namespace coop::session
