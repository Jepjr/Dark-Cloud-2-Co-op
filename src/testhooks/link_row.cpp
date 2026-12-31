// link_row.cpp: the link rows' session (debug\test\tests\test_link.py; plan.md stage 7 task 4). Jep, 2026-12-09. Test hook only:
// with DC2_LINK_ROW unset nothing here runs, and a player's session starts by the lobby's Hello (stage 7), never by this.
//   DC2_LINK_ROW=<n>        the row's first n copies on one PC (a copy past them plays alone, unlinked), one player each (DC2_LINK_SEATS: more): copy c plays player c (players_row.cpp seats it on its
//                           copy's pad, row_seats.hpp PadOf; every copy has the row's players in, in one order). One frame before the moment's tick each copy,
//                           once every other copy of the row on this PC has made its moment too (the meet, below), opens the session's link on the port it took at its start (the first free of its copy's range,
//                           transport PortsOfCopy(c), loopback; said in port.txt beside its row log, RowPortSay: two row pairs
//                           on one PC each take their own), the other copies' ports (read from theirs) its peers, player 1 the
//                           group's first; the lockstep runs from the next pad read;
//                           the save's play-time count on from the row's first tick, as a save's load turns it on; n=1: one copy
//                           alone, its link open with no peer and itself the session (a copy's own frame gaps with no other
//                           copy to wait for: s7-cross-pc's single-copy run)
//   The meet (harness-start-together): each copy makes its saved moment alone, so one could open seconds after another and be
//                           held from the first frame. A copy says its moment is made (met.txt beside its row log, players_row
//                           RowMetSay) and waits, no game frame run meanwhile, until every other copy has; one that never comes
//                           within kMeetMs ends the row INFRA ("row:
//                           link met never copy=<that one> waited_ms= by=<c>", exit kNeverMet, dcq.game). A join row does not
//                           meet: its arriver waits at its boot for go.txt, which the row writes once copy 1 is open. Line:
//                           "row: link met copy=<c> waited_ms=<w>"
//   DC2_ROW_GAP_SAY=<ms>    a frame gap is said past this many ms (50: a row that names the worst one of a stretch asks for less)
//   DC2_ROW_STACKS=1        ... and with it "row: stack <addresses>", each millisecond of its step past the tenth (stack_samples.hpp)
//   DC2_ROW_ALONE=1         (no DC2_LINK_ROW) one copy of the plain game, no session and no link: its frame gaps' lines alone
//   DC2_ROW_PACED=1         from the row's tick 0 the copy runs on the real-time clock, as a player's game (headless runs flat out):
//                           its frame gaps are a player's
//   DC2_ROW_HEROES="<number> ..." each player's character, player 1's first, as the lobby's picks give them (0 Max, 1 Monica): without it
//                           player 1 plays the moment's own (s9-floors-land)
//   DC2_ROW_WORLD_MAP="<f>:<p>:<map number or name>[:<floor>[:<copy>]] ..." player p's world map closes on that map (with a floor: on that floor of the dungeon
//                           of that number, from 0) at the group's frame f on every copy it stands on, as the act its menu's close sends (view menu.cpp CoopSeamMenuMove), in a replay of that frame
//                           again: "row: link world map player=<p> map=<map> frame=<f>" (s9-floors-land); with a copy: on that copy alone and once, no replay again, as a player leaves who is cut off or in another group (s14-cut-look)
//   DC2_ROW_DOORS_FOR_ALL=1 a town's door takes everyone, as one with a story scene behind it does (test_four_players.py: a copy with two players cannot part and meet)
//   DC2_ROW_QUIT=<c>:<t>    copy c ends at the row's tick t with its word (std::exit: its exit handlers, the link's Leave first,
//                           said as left, whoever plays there; s7-leave); <c>:offer: at the first frame after its link made an offer (s7-join-edges); <c>:f<n>:
//                           at the group's frame n, the same moment on every copy whatever its own tick (s8-notices); <c>:said+<n>: n ticks after a
//                           player of copy c first answered a floor's call (test_limited_floor.py), so its word is out before it goes
//   DC2_ROW_DIE=<c>:<t>     copy c dies at the row's tick t with no word (std::_Exit: no exit handler, no Leave; its exit code 0,
//                           so the harness takes it for no crash): only the silence rule names it gone; <c>:said+<n>: as DC2_ROW_QUIT's
//   DC2_ROW_EXIT_SLOW=<c>:<ms> copy c's teardown held <ms> at its process's end (an exit handler set before the link's, so it runs
//                           after the link's Leave: a slow teardown)
//   DC2_ROW_LINK_SHAPE=<loss>:<ms>:<jitter> a bad link both ways from the open on: <loss> datagrams of a hundred dropped, each <ms> late
//                           and up to <jitter> ms more, so they pass each other (link::Start; the overnight and measure rows)
//   DC2_ROW_LINE=<lost of a thousand>:<ms>:<jitter>:<kbit a second> an internet line both ways from the open on, a far link (link::LineForTest, as testplay's word
//                           line); a measurement over it goes through debug/test/measure/far_line.py, which refuses a run that was not on it
//   DC2_ROW_CABLE=<c>:<t>:<ms>[,<c>:<t>:<ms>...] copy c's cable out <ms> once, at its row tick t once it is with its group:
//                           (<ms> with "o" after it: its sends alone; with "b": while it comes back, its return's state put and its
//                           arrival not over yet)
//                           nothing it sends leaves and nothing comes in, both ways, probe answers too (link::CutForTest;
//                           s7-drop-hold); up to four, each in its turn once the copy came back from the one before (a
//                           copy that comes back three times)
//   DC2_ROW_LAST=<c>:<t>:<ms>:<map>:<bit>:<key> the last step before a cut (s9-drop-kept): at copy c's row tick t its sends alone are lost; in
//                           the first step with no next frame of its group's here its player opens map <map>'s chest <bit>, finds key item <key> and
//                           puts on a weapon from its bag (given at frame 130), and its cable is out <ms> from then: "row: last acts copy=
//                           frame="; every copy "row: last frame= chest= key=<how many each holds> new=<on, or how many in player c's bag> old="
//   DC2_ROW_SHIP=<rest>[:<what>:<n>:<m>] the ship battle fought on both decks (test_ship_battle.py): link_ship.ipp
//   DC2_ROW_FLOOR_KEPT=<c>:<from> copy c's cable out (DC2_ROW_CABLE) on a floor after frame <from>: each side's player opens a chest of its own
//                           as it knows of the cut, copy c's the star gate too, and sees a cell of the map and finds the floor's Map: "row: floor acts copy= frame=";
//                           every copy "row: floor frame= open=<c's><the other's> has=<the first's item, each player's>,<the second's> gate= seen= map="
//   DC2_ROW_FLAG_BACK=<c>   copy c's own world changes at every third frame while it is on its way back (story flags no script has):
//                           "row: flags set=<so many> frame=", and on every copy "row: flags here=<those its world has> frame="
//   DC2_ROW_ALBUM=<p>:<f>:<place> together (s9-photos-together): the album emptied at frame 60 and given pictures 0 to 2 at 100; from
//                           frame f player p's own menu, open on its copy, throws the picture in the place away: "row: album out asked
//                           player= frame="; every copy "row: album frame=<f> used= new= has= sum= wait= coming=" (as ":photos") as it changes
//   DC2_ROW_INVENT="<f>:<what>:<a>[:<b>:<c>] ..." together (s10-inventions; link_invent.ipp): at frame f, on every copy, photo:<idea> puts a
//                           photo of the idea in the album, made:<item> has it invented, give:<p>:<item>:<n> gives player p n of it,
//                           worn:<hero>:<item> puts one of it in the hero's first active place ("row: invent worn frame=<f>
//                           <item>x<n>/<item>x<n>", Max's and Monica's, as it changes),
//                           fill:<p>:<item> fills player p's free places with it; askidea:<p>:<idea>,.. askinvent:<p>:<item>,<card>
//                           askmake:<p>:<item>,<n>,<material>x<all of it>,.. asks the page's act on player p's copy, with no page,
//                           fish:<item>:0 puts the fish in the first tank, askfeed:<p>:<food> feeds the first one there; "row: invent waits
//                           frame=<f> <whose own menu here waits for an act of its, or ->" as it changes,
//                           watch:<item> counts it: "row: invent world frame=<f> ideas= made= level= photos= new= pack= rod= costumes=
//                           item<i>=<each player's>" as it changes, "row: invent page frame=<f> shut" or what this copy's own open page
//                           is at, and once "row: recipe <item> kind= most= stack= ideas= of=<item>x<n>,... name=" for each of the disc's
//   DC2_LINK_RETURNS=1      without DC2_LINK_JOIN: every copy in at the moment's tick, its player's body in the place, and a copy
//                           apart still comes back by its leader's offer (link::Start::returns; s8-state-offer)
//   DC2_LINK_JOIN=<c>       the one way in (s8-join): copy c (not 1) arrives by its leader's offer, from its boot: it loads no
//                           moment of its own; once go.txt is in its folder (the row writes it) it opens its link, waits for the
//                           offer whole and takes its anchor's mode (link::TakeOffer), and its row ticks count from the anchor's
//                           area start. Every other copy opens at its moment's area start (LinkJoinLeadAtArea), not at the
//                           moment's tick, as a group of its own players, so its anchor is that area's: copy 1 leads. Its replay
//                           to the moment's tick runs linked (the row says its differences: DC2_MOMENT_SAY_DIFFERS=1).
//                           Lines: "row: link join waiting copy=<c>", "row: link join took copy=<c> mode= ms=<its offer whole,
//                           from its open> asks=<n> again=<n>" (or "row: link join failed";
//                           a join given up first says "row: link join given up copy=<c> ms=<from its open> why=<left|silent>"),
//                           "row: link offer tick=<t> made=<n> from=<the offer's anchor frame, -1: to come>", "row: link anchor tick=<t> anchors=<n>", "row: link arrived
//                           tick=<t> from=<F> pads_from=<P>", "row: link arrival over tick=<t>"
// Lines (DC2_ROW_LOG): "row: link open copy=<c> port=<p> delay=<frames> on=<loopback|network> debug=<0|1> port2=<open|locked>"
// (or "row: link failed <why>"), each frame summed
// "row: link tick=<t> frame=<f> total=<sum>", every 100th tick "row: link counts tick=<t> checked= differ= waits= resent=
// refused=", once "row: link desync frame=<f> part=<name> mine= theirs= from=<player>", and
// "row: link refreshed frame=<f> at=<c>" each time the save's clock of the world's last refresh (UserDataRefresh, a menu's)
// changes, and once at the start, and "row: link clock frame=<f> on=<0|1>" each time the world's play-time count
// (GetPlayTimeCountFlag) starts or stops, and once at the start, and "row: link hold frame=<f> on=<0|1>" each time the world's
// hold (players.hpp WorldHeld: the frame's, decided from its inputs) begins or ends, and once at the start. A linked copy ends once it has taken the frame DC2_ROW_TICKS names (LinkRowEnds), not at its own frame count.
// The copy's end closes the link (LinkRowEnd: link::Close, its last frames and totals held by the group and the group's by
// it first), then says "row: link closed tick=<t> ran=<last frame summed> checked= differ= waits= resent= refused= wait_ms_max=
// held=<0|1>": the counts after that flush, every frame it ran compared.
// The input delay (s7-input-delay, session/delay.hpp): "row: link delay=<d> was=<d> frame=<f> rtt=<ms> trip=<t|none>
// counted=<t|none>" each time this copy's own changes (the frame its next input is for: f + d), and "row: link press player=<p>
// read=<R> frame=<F> frames=<F-R> ms=<ms>" for each own press (a button down that was not on the frame before) as the step
// takes its frame: read at frame R for frame F, from its read to its frame's take (the lockstep's told).
// A player's own menu's acts (s7-own-menu-acts): "row: link acts frame=<f> player=<p> run=<n>" each time the count of the
// player's acts every copy's step has run changes (PlayerUserData::acts_run), the frame the next step runs; "row: link acts
// world frame=<f> player=<p> won=<n>" each time the world's result differed from the player's menu's view here and stood.
// A script's fade-out (s7-villager): "row: fade tick=<t> slot=<s> draw=<a> step=<a|none>" each frame one runs (FadeLines).
// Loads (s7-loads): "row: link load tick=<t> loads=<n> load_ms=<ms> words=<w>" when
// they change, "row: link behind tick=<t>" and "row: link with tick=<t>" (a catch-up), each frame end's wall gap past 50 ms on
// a copy not in its own load (this copy's own loads' milliseconds left out: a load is a load in single player too) "row: link gap
// ms=<g> tick=<t> work_ms=<the game's thread at work in it, the rest a wait> kernel_ms=<in the kernel, in steps of 16> all_ms=<every thread of the copy>
// faults=<page faults> lines_ms=<this frame's row lines> wall=<ms, one clock for both copies>" (with
// DC2_ROW_GAP_SAY also where the game's thread stood in it, each place's ms: gap_waits.hpp StoodLine), each frame's wait on the link of 10 ms or more (its stand for the others' inputs, apart from its own work)
// "row: link wait ms=<w> tick=<t>", and at the close "row: link gap worst=<ms> tick=<t>" and (s7-pacing) "row: link gap after
// start worst=<ms> tick=<t> from=<tick>" (from tick 2 x the delay setting + 1: past the first frame that needs the others' inputs
// and the frames that take their first frames' inputs), and for each of the first 10 ticks (s7-link-start) "row: link first
// tick=<t> gap_ms=<its frame end's gap, -1: none before it> wait_ms=<of it on the link> lines_ms=<of it this frame's row lines
// written before the gap's stamp>"; the lockstep's start "row: link start delay=<its first> leads=<0|1> trip_ms=<the way there
// and back it followed, -1: none, or not the leader> held_ms=<the leader's frame 0 held> met_ms=<from its open>"; for a load's length as M7's bar has it, "row: link
// control=<0|1> tick=<t> ms=<wall>" as the field's control changes, "row: link rest tick=<t> ms=<wall>" as its load's word starts
// (its players at rest by it) and "row: link own tick=<t> ms=<wall>" as it ends (its own input counting again).
// Leaving (s7-leave): "row: link quit copy=<c> tick=<t>", "row: link die copy=<c> tick=<t>", "row: link exit slow copy=<c> ms=<ms>"
// as the hold starts; the lockstep's verdicts as it makes them, a copy in its wait too (link::SetTold): "row: link leave said
// frame=<last> next=<n>", "row: link leave heard player=<p> last=<frame its out rides> next=<n> after_out=<0|1>", "row: link silent
// player=<p> ms=<silent> gone=<0|1> next=<n> [out=<frame> why=<left|dropped>]", "row: link gone heard player=<p> out=<f> from=<p>",
// "row: link cut next=<n> from=<f>"; and as the member table takes a player's out, "row: link gone player=<p> why=<left|dropped>
// frame=<the frame it was taken at> tick=<t> out=<its out's why>".
// Words and the session's end (s7-leave-release), linked or not: "row: link notice copy=<c> tick=<t> drawn=1 waiting=<0|1>
// player=<whose row|0 the line> face=<the row's character|-1> life=<its life row's width> box=<x,y,w,h> text=<words>" each time
// the word on screen changes and "... drawn=0 shown_ms=<on screen so far> fade=<as last drawn> was=<words>" as it goes or is hidden (view NoticesShown: what the HUD drew), "row: link ending
// copy=<c> tick=<t> stage=<0 none|1 its link to close|2 its title due|3 at its title>" as it changes, "row: link title copy=<c>
// tick=<t>" once the game runs its title after an end.
// Pace (s7-pacing): "row: link moved tick=<t> moves=<n>" each
// time the copy's frames are found starting before the group's inputs came (its frame clock moved to them: session pace.hpp).
// A silent member (s7-drop-hold): "row: link cable out copy=<c> tick=<t> ms=<ms> frame=<f>"; the lockstep's hold as made (link::SetTold): "row: link
// silence hold player=<p> from=<H> next=<n> silence_ms=<the silence time> quiet_ms= waited_ms= talking=<0|1>", "row: link silence
// held here player= from= next= through= carried=", "row: link silence answered player= from= next=", "row: link silence release
// player= from= at=<R> next= frames=", "row: link silence released here player= at= next=", "row: link silence past player= from=
// next=" (a held copy that played past its hold: cut off), "row: link gone void player= from= apart= next=", "row: link in again
// player= frame= pads_from="; and the link's return: "row: link rejoin asks player= next= cut=<0|1>", "row: link rejoin out
// player= next=" (the leader's: its member out before its In), "row: link rejoin takes next= ms=" (its mode change, its old
// frames stopped), then the arrival's lines again ("row: link arrived ...", "row: link arrival over ...").
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/stands.hpp"
#include "coop/core/zone.hpp"
#include "coop/link/leave_release.hpp"
#include "coop/link/link.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/event_loads.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/session/offer.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/state/script_files.hpp"
#include "coop/state/state_carry.hpp"
#include "coop/state/step_live.hpp"
#include "coop/state/step_time.hpp"
#include "coop/sync-items/things.hpp"
#include "coop/sync-world/words.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/testhooks/gap_waits.hpp"
#include "coop/testhooks/stack_samples.hpp"
#include "coop/testhooks/sleep_probe.hpp"
#include "coop/transport/socket.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/view.hpp"

#include <SDL3/SDL_events.h>

namespace {

// The meet's bound, past the runner's HANG watch (dcq.game HANG_S, 60 s with no byte from any copy): a copy that died or hangs
// silent stays the runner's CRASH or HANG; this ends only the wait for one that writes on and never comes.
constexpr long long kMeetMs = 90000;
constexpr int       kNeverMet = 5; // the copy's exit code then (moment.cpp's are 3 and 4)
constexpr int       kTwoApart = 6; // ... and of a copy with two players that would meet a group (link_frame.ipp)
constexpr long long kFirstTicks = 10; // the ticks whose gaps are said each (s7-link-start)

// LOCAL, lifetime: process. The row's own bookkeeping: what it read of its environment and what it said last.
struct LinkRow {
    bool        configured = false;
    int         copies = 0; // DC2_LINK_ROW
    bool        opened = false;
    bool        ticks_owed = false; // the frame it opened in has its ticks still to come (LinkRowFrameOver)
    bool        desync_said = false;
    long long   frame_said = -1;
    std::uint64_t total_said = 0; // (with frame_said: a frame played again after a state was put has a line of its own)
    bool        paced = false;      // DC2_ROW_PACED
    bool        alone = false;      // DC2_ROW_ALONE
    long long   gap_say = 50;       // DC2_ROW_GAP_SAY
    long long   moves_said = 0;
    bool        started = false;    // the row's tick 0 reached
    long long   gap_from_ms = -1;   // the last frame end's wall clock (-1: none, or in this copy's own load)
    long long   gap_load_ms = 0;    // ... and this copy's loads' milliseconds then
    coop::testhooks::WorkDone gap_work;  // ... and what the process had done by then
    coop::testhooks::Stood gap_stood;   // ... and where this thread had stood (DC2_ROW_GAP_SAY)
    bool        gap_stands = false;     // ... to be started
    long long   wait_ms_seen = 0;   // the lockstep's waits summed at the last frame end
    long long   frame_end_ms = 0;   // the wall clock as this frame's end began, before any row line of it (LinkRowFrameEnds)
    long long   gap_worst = 0;
    long long   gap_worst_tick = -1;
    long long   gap_after_from = 1;  // the first tick after the link's start (2 x its delay + 1: below) ... and the worst frame gap
    long long   gap_after = 0;       // from it (s7-pacing)
    long long   gap_after_tick = -1;
    long long   loads_said = 0;
    long long   load_ms_said = 0;
    bool        behind_said = false;
    int         control_said = -1;  // the player's control of the field, as the game has it (-1: not said yet)
    bool        resting_said = false;
    long long   refreshed = -1;
    std::uint32_t acts_said[coop::kMaxPlayers] = {}; // each player's acts run, as last said
    bool          body_said[coop::kMaxPlayers] = {}; // each player's body in the place, as last said
    int         world_won_said[coop::kMaxPlayers] = {}; // each player's menu's view overruled by the world, as last said
    int         clock = -1;
    bool        clock_on = false;
    long long   clock_rejoins = 0;  // the returns the count was turned on again for (a return takes the anchor's, off)
    int         hold = -1;
    int         quit_copy = 0;      // DC2_ROW_QUIT
    long long   quit_tick = -1;
    long long   quit_said = -1;     // ... its ticks after the answer (said+<n>)
    bool        quit_at_frame = false; // ... its tick the group's frame (f<frame>)
    std::string notice_said;        // the word on screen as last said (empty: none)
    double      notice_ms = 0;      // the word last drawn: how long it had been on screen, and its fade
    float       notice_fade = 0;
    long        notice_frames = 0;  // the view's count of frames it drew a word in, as last read
    int         ending_said = 0;
    bool        title_said = false;
    bool        quit_at_offer = false; // ... <c>:offer
    std::set<std::string> world_map_taken; // ... its ways of one copy alone that were taken
    long long   world_map_next = -1; // DC2_ROW_WORLD_MAP: the group's next frame at the last look
    int         die_copy = 0;       // DC2_ROW_DIE
    long long   die_tick = -1;
    long long   die_said = -1;      // ... its ticks after the answer (said+<n>)
    int         exit_slow_copy = 0; // DC2_ROW_EXIT_SLOW
    long long   exit_slow_ms = 0;
    int         shape_loss = 0, shape_ms = 0, shape_jitter = 0; // DC2_ROW_LINK_SHAPE
    struct Cable {
        int       copy = 0;
        long long tick = -1;
        long long ms = 0;
        bool      sends_only = false;
        bool      coming_back = false; // goes between its return's state put and its arrival over, not while it is with its group
        int       wait = -1;           // RowWaitRead's: no tick till its line came (kWaiting)
    };
    static constexpr long long kWaiting = 1LL << 60; // no tick yet
    Cable       cables[4];          // DC2_ROW_CABLE, in their order
    int         cables_done = 0;
    std::string things_said;
    long long   album_next = -1; // DC2_ROW_ALBUM: the group's frame last looked at
    int         join_copy = 0;      // DC2_LINK_JOIN
    std::string options_said;       // the save's options as last said
    long long   offers_said = 0;
    long long   anchors_said = 0;
    bool        arrived_said = false;
    bool        arriving_said = false;
    int         gone_said[coop::kMaxPlayers] = {}; // (1 said gone, 2 said left)
    std::FILE  *log = stderr;
    // This copy's Endpoint on one PC, open from its start (Configure) so its port is said before any copy links; the link takes it
    std::unique_ptr<coop::transport::Endpoint> endpoint;
    std::string endpoint_why; // ... or why it did not open
};
LinkRow g_link_row;

#include "coop/testhooks/link_setup.ipp"

} // namespace

void coop::testhooks::LinkRowFrameEnds() {
    g_link_row.frame_end_ms = WallMs();
}

bool coop::testhooks::LinkRow() {
    Configure();
    return g_link_row.copies > 0 && coop::testhooks::ThisCopy() <= g_link_row.copies; // (a copy past the row's copies plays alone, unlinked)
}

#include "coop/testhooks/link_notes.ipp"

#include "coop/testhooks/link_frame.ipp"

#include "coop/testhooks/link_fields.ipp"

#include "coop/testhooks/link_join.ipp"
