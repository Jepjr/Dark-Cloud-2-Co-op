session: lockstep, members, Hello, commands; includes core, wire, transport; no game header (plan.md 8.1 R5).
- command.hpp: session::Command, a player's word every copy of its group applies on one tick: its kind, its length and that
  many bytes, written by wire::Writer and read by wire::Reader alone, whole or not at all (design-principles C1, C3). The
  member kinds: kIn (the one way in, B3), kOut (with why: left, parted, dropped, catching up, ended, gave up), kLead (B4's Lead{to}).
- members.hpp: session::Members, one group's table (who is in its step, who leads, each player's first own tick), changed only
  by Apply of a tick's commands, taken in the one order by TickCommands (sender number, then each sender's own order);
  each command's outcome handed back for the Roster and the rows (B3, B4, B5, G1).
- session.hpp: session::Session, this copy's phase (off, linking, arriving, playing, dropped) with its changes in one table,
  every change said and a refused one said and kept out; arriving is B3's one operation (join, rejoin, resync, merge).
- ctl.hpp (s7-ctl-channel, DC1's netplay_ctl.cpp, DCO-894): session::Ctl, the link's one answered channel: an event (a word that
  happens once: wire::EventKind, and an offer given up) is said to each player by Say alone, numbered, again every 50 ms or 1.5
  round trips until its copy answers, and handed on by Receive in order and once, as a datagram of its own kind; everything that
  came for the copy is read there, an event alone refused. A word is at most kCtlWordMost, never cut. States, an offer's pieces and
  the openers keep their own ways: each Kind's class and why is a line of debug\build\lint\ctl-kinds.txt. Selftest case ctl (twins
  ctl-unanswered, held-leave-waits).
  Ctl::CopyOf (s14-three-led): which players one copy plays, by that copy's own words, the one answer for every rule about a whole copy, src\link's too (link\copies.hpp, s14-link-copy-of). Never by
  a link: a joiner reaches every other copy by the host's (netlint copy_by_link). Selftest cases three-led, three-led-gone, -anew, -out, -restart (twin link-for-copy).
  Ctl::StatusTo, ProbeTo (s14-quiet-behind): how a player's copy is heard, for the silence, gone and cut rules: behind the host too it is that copy's own quiet
  (transport). Selftest cases three-led-silent, -led-leader (twin quiet-by-link).
- kept_looks.hpp (s14-return-looks): KeptLooks, what the last frames' looks at the world found, kept for a cut to come: one bound, as long as a hold can
  last, for every copy; numbered anew where a copy comes back. Selftest case words (twins looks-by-own-hold, look-step-kept).
- kept_words.hpp (s9-words-kept, DC1's coop_items_tell.cpp g_known): KeptWords, the world's words this copy keeps until each player
  has them in: whom to tell, what to give this copy's group, when to let go, the most it holds; WordsMark, "these are in here"
  (wire kWorldHad). The link drives it; no step reads it. Selftest case words (twin words-forgotten).
- lockstep.hpp: session::Lockstep, one group's lockstep on the world's frame (plan.md K10): an own player's input read before
  frame F is its input for F + delay (a setting, kDefaultDelay 2 frames); a frame is taken only with every counted member's
  input, its commands applied to the member table; each copy's frame sums in named parts, the totals told, a differing total
  answered by "say your parts for frames a-b" and the first part and frame that differ said. One kFrame message a frame (its
  players' frames the group may lack, from the oldest one a copy has not said it holds: a lost datagram is mended by the next; a copy
  so far behind that one message holds no newest frame is sent its own: s14-three-frames, DC1 DCO-355, twin frames-one-for-all; one whose
  round trip is longer than a message's frames gets the newest too, or it played at half pace: s14-far-return, twin far-oldest-only),
  read whole or not at all: a tick further from its `next` than a copy keeps refuses it (DC1 DCO-986),
  kPartsAsk and kPartsSay; every byte read through the checked reader. The link (src\link) holds it and feeds the game.
  Leaving (s7-leave): Leave(why) puts each own player's out on its next frame and says kLeave (LeaveWord, on the channel; Flush
  waits for its answer, kAnswersMs at most; a held player's quit: the leader names it left at once; one that went on, through a door: out as parted
  by the leader's word, from the first of the group's frames its copy lacks, LeaveWord::lacks, or as dropped where those were told another already, ToldAlready: s7-went-on-while-held, DC1 DCO-877; twins went-on-waits, went-on-by-out, went-on-out-again, late-parts-told) before anything
  is torn down, taken whenever it comes (after a drop too: named left). The Leave carries DC1's why (s7-leave-release,
  LeaveWhy; DCO-142, DCO-961: read by its why, never as a plain leave): left, ended (the session's first player quit: the
  session is over; from any other player it is read as left), gave up, went on (no one gone: its out is parted); a copy cut
  off from its session still hears that session's Leave. A quit is said to every player its copy
  started with, cut off too (s7-landing17-reds, twin cut-leave-unsaid); any other why to its group alone. Departure keeps the why and the out's (OutOfLeave). The silence rule (C6) in the wait: a member whose frame
  is missing and whose link hears nothing is probed from kQuietMs, backing off, and named gone at kSilentMs by one copy (the
  lowest player in whose copy is heard): its out on that copy's next frame, its frames to there that copy's kGone (GoneWord).
  A copy whose own players went to another place does too, by its own word (Part, Parted: s9-part-house); one that quits there is
  named left by the group's leader, its out taken with the table as it is. It is a group like any other, its first player's copy leading
  (s9-meet): the players in the other place are out as parted, sent and asked nothing (Elsewhere), until one asks to come (AskedBack) or is
  in. Who was first at a place and whom a copy asks there: arrivals.hpp, with the one taken in that went on before it heard of it (Comings; Lockstep::NotComing: out again at once). Selftest case meet.
  A copy named gone while it lives goes on as a group of its own players (CutOff; CutAt: where, and the first frame its old group lacks), until it is
  taken in again by that group, wherever the two stand, or until nobody is left that could (NobodyServes: a host again; twin outvoted-asks-on; one who gives its ask up quits, HeardLeaves; when the ask ends, AskEnds: not while an offer stands; one offer at a time, Lockstep::Serves). A friend it takes in by the lobby ends the cut as an In does (twin newcomer-cut-on);
  what ends is that it is alone (CutOff). Whom it was cut from (CutFrom, CutAt; cut_frames.hpp) stands on till that group's leader is in its own, or nobody of that group is left outside
  (CutOver): that group's word that it was named gone is still heard, and it then asks to rejoin, as any group that is not the one to serve does (who_serves.hpp, below); a copy
  that came to another as the arriver takes it along (settings cut, CutGoesOn; s14-three-ends, cases three-cut, three-company, twin cut-ends-any-in);
  a player heard playing again after it quit may serve it (HeardAgain; twin back-still-quit).
  Departure says what a copy knows of each.
  Who takes whom in, of the groups of one session that are apart (s14-who-serves, `who_serves.hpp`): one rule for a door, a cut and a restart. Each group says its
  standing (StandingWord: who is in it, its leader, its place, the first arrival there, whether its world was judged wrong, whom it has out and told nothing) straight to every
  copy, kStanding, and with an ask and an offer's head. Of the groups that may be made one (MayMeet: in one place) and hear each other, the least
  serves: a sound world first, then who was there first, then the lower leader; every other asks it. One named gone is told nothing till its cut is known (PartsAfter): while
  that is so its group comes after every one that lacks nothing (and before one of a wrong world), or all the other group did since would be lost (LeftOut). A group with a member this copy does not hear is passed over
 . An offer once here is taken, whatever the standings say meanwhile (AskEnds; twin offered-ask-ended); one refused is said so to its giver
  (kOfferOver).
  The silence hold (s7-drop-hold): the group's leader's copy holds a member whose frame is late once its link is quiet past
  its silence time (SilenceTime: 3 x the longest gap the transport learned in the last 5-10 s, 150 to 750 ms, never under its round trip with room (twin silence-under-trip); 750 in a link's
  first 3 s, or a wait of 750 ms while it talks), at rest from its first missing frame, grown each frame (ExtendHold) and said
  to every copy (kSilenceHold, SilenceWord), which keeps it to show who is waited for, never to act on it (HoldSaid; twin held-word-unkept); gone stays kSilentMs, judged beside play (KeepHolds). A copy whose game thread alone stands (a save, a slow frame) says so by its reader thread (transport Endpoint::BeatTo, named in Send; s14-busy-beat, DC1's beat): a game that stands while its program lives is waited for up to 15 s each time (StandMost, DC1's kBusyHoldMs; s12-long-stops), then held (the leader's: left; one in a load, the leader's, is waited for up to load_gone_ms, twin load-as-hang); a program or network that stops is held or left at the silence time (twins beat-unsaid, beat-as-game). A held copy that took no
  frame past the hold adopts it (its own slots at rest, its commands carried, Behind until with), answers, and once near
  (kHoldCloseFrames, DC1's kHoldCloseTicks; s7-hold-release), and whose own first input would be there by R at the pace it catches
  up (InTime; pace.hpp CatchUpPace, from its words' arrival; s7-slow-catchup, twin release-unpaced), or that was near and came no
  nearer for kHoldNoNearer frames, is released at R = next + delay + 1 + kHoldLead, the leader's lockstep waiting for its input from R
  (once, while that copy still takes frames: taken back only once it stands 750 ms or its link is silent; twin release-wait-capped; one that comes no nearer only
  where that wait is kHoldLongestMs at most by its pace, else it stays held and is out past kHoldMost; twin release-any-wait);
  until its own input counts again (RestsHere; s7-input-delay, twin catch-up-to-release) it goes on catching up while an input it gave
  now would come late there (LateThere: the newest word's frame and age, the round trip, the delay; s7-slow-catchup, twin
  level-by-word), so that input is there in time; one that played past is cut off. Only the leader holds: a copy whose leader is silent
  waits as a held copy up to the gone rule. The hold's word brings the held player's last frames before it to a copy that lacks them
  (lockstep_hold_word.ipp, each copy from the first it lacks: s14-four-hold, twin held-one-for-all;
  twin held-frames-unsaid; without a hold too, once the leader has stood 100 ms for a copy that stands for one); a dropped copy's totals from its hold's first
  frame are not compared, unless it answered and played it (twin dropped-totals-judged), nor on the copies that hear its gone word (GoneWord::apart, twin
  gone-totals-compared), and a mark one of them left is cleared (SetApart, twin dropped-mark-kept); its sum of a frame it was in still votes (DC1). A cut copy says and
  compares no total from its cut on (twin cut-totals-told), or from the first frame its group lacks where it ran past its hold (OwnWorld, twin
  cut-past-totals-told); once it is in again, none of a frame up to its In (twin back-totals-compared); a cut word names the In it follows, one from before the player's last In is void (twin cut-word-unnamed).
  A copy back from a stand takes no frame past the last its leader said it has every input
  for, once that word stands still for the silence time (HoldWordDue; DC1 DCO-792; s7-hold-lift, twin hold-word-unasked): the word
  of its hold may be on its way. A gone word naming the session's first player's own copy is void there.
  The start with every player in at frame 0 (s7-link-start, StartTogether, lockstep_start.ipp; DC1's Handshake, DCO-905, 954): before
  that frame the copies say their start words (kStart, StartWord: a clock and its echoes) until the leader's copy knows the round
  trip of each; it starts the link at the trip's half and a frame (StartDelay; a star: its two slowest summed, StartPath), says
  it, and holds its own frame 0 half the trip, so every copy's comes at one moment. The wait for the others' first inputs makes
  no silence hold (kFirstWaitMs, DC1's). Selftest case start (twins start-unmet, start-trip-unknown, star-start-one-leg,
  start-wait-judged).
  The verdict (s8-desync-repair, lockstep_verdict.ipp; DC1's judge, DCO-899; B6): the leader's copy weighs each copy's total of a
  frame once, when every counted member's is in (or kVerdictFrames later by those heard). The most common is the group's, a tie the
  leader's side; a copy that differs is out by kCatchUp at one frame on every copy, cut off there, and comes back by the link's one
  way in; the others never wait. A leader in the minority puts itself out so (LeadsOut), the lowest left leads; the gone word
  gives a copy out that way's last frames to one that lacks them. Not weighed again before its own input counts (catch_out_); the next
  desync is named anew. Selftest case verdict (two to four copies); rows test_link_desync_repaired_floor, test_link_desync_leader_floor;
  twin desync-plays-on.
- pace.hpp (s7-pacing, header-only): session::ClockPhase, the rule that says this copy's frames start before its group's inputs
  for them come, from the lockstep's waits alone (DC1's coop-rephase: waits on 20 of the last 30 frames, or 8 summing 30 ms); the
  link then moves the copy's frame clock to where they came (view PaceMove, kPhaseMarginMs past them): the waiter alone, later only.
  Selftest case phase (planted waits; the row's twin no-rephase). And CatchUpPace (s7-slow-catchup): the milliseconds a held copy's
  frame takes as it catches up, from its last 16 words' arrival, never faster than it is.
  FrameBy (s7-offer-case-steady): where that copy is by now, by the word that puts it furthest. A load's or an arrival's replay goes on
  past level by it until its first own input would be in time (Lockstep::LateStill, Load::Behind; cases offer, loads, twin load-level-by-word).
- rest_word.hpp (LoadWord, Load: a copy's players at rest by its reader thread's word while its game is in a load or arrives) and frame_sweep.hpp
  (s7-group-stands-far-friend): the word reaches as far as the way to the group and back, measured by what each frame message says it holds; and
  a copy that lacks more frames than one message takes is sent the next ones, not the oldest again. Case far (0 to 100 ms each way: a join, a load,
  the leader's, both at once, a return: nobody there waits 17 ms); rows test_link_join_far_floor,
  test_load_far_house_town_usa.
- An out "parted" may name a hero (s8-drop-in): a friend new in the session, in another place from that frame, never waited for. Its offer is
  by a town (OfferHead town, Offers::MakeTown): bytes alone, no log; its lockstep starts parted from everyone else (settings parted).
- offer.hpp (s8-join, the one way in): a player comes into a group only by one numbered offer from the group's leader's copy.
  Offers (the leader's, served on its Endpoint's reader thread, Duty::kOffer): an offer made when its arriver asks, anchor or
  not (its In rides the leader's next input; an anchorless head binds the next anchor, its arriver asking again), the anchor's
  bytes and every frame the group took since (LoggedFrame), sent as kOfferPiece under a window; Arrival (the arriver's): the
  head, the pieces, the frames, asked again as lost. OfferHead: number, the anchor's frame F, the arriver's commanded frame P
  (its own input from P; at rest by its LoadWord meanwhile), the group at F and its inputs before F. Selftest case offer (ask
  at 200 and at 50, twin join-waits) and the offer pieces' fuzz. A state as it is now (s8-state-offer: MakeState, StateBytes,
  OfferHead::state): the same offer with the world's bytes before frame F in the anchor's place, its head said at once and its
  bytes once packed, the log from F. An ask with no offer names the place its copy stands in (PlaceOf) and the last offer it had
  (Arrival::Over, Refuse): that one is let go and never served or taken again.
  Over a far link (s8-page-diff, OfferHead::by_pages, far; `offer_pages.ipp`): the anchor's place holds the list of the state's pages, the
  arriver says which it needs (kNeed, again till the head says their bytes) and those come as kPages; its asks go by AskPace::Follow, a
  round's no more than stand some 16 ms in the giver's uplink (cases offer and pace, twin asks-unpaced).
- desync_files.hpp (s7-desync-files, DC1's DCO-813 and DCO-843): session::DesyncFiles, the link's: the frame that names a
  desync hands its header, the sums around it, the other copy's sums and the frame's held bytes (a ring of 64 frames the link
  fills from state PartSumsHeld) to a writer thread of its own, which writes desync-p<n>-<frame>.txt and
  desync-bytes-p<n>-<frame>.bin into desync\ beside this copy's log (core LogFolder; else its saves') and keeps this copy's last
  4: the link's first and the newest; other copies' files stay. Joined at the link's close. Reader: debug\test\desync_read.py.
  Selftest case desync (five rounds, four kept, the hand-off under 5 ms with 100 ms writes; twin desync-files-inline).
- partner_log.hpp (s7-partner-log, DC1's DCO-473, 580 and 913): session::CopyLogs, the link's (link\log_link.cpp): this copy's
  own log, the session's file, sent in whole lines to the copy at each link's end, and theirs into partner-log.txt beside
  it, a section a player, the 5 earlier games' kept (partner-log.1.txt the last). Window, pace, resend, probe and keep as
  DC1's. Three threads: the Endpoint's reader thread takes a piece and answers it, the game's frame sends, a thread of its own
  does every file call, and lives to the process's end (a link's close waits for no file). Pieces are taken in order only: a link that passes datagrams by each
  other moves a burst slowly (each kLogResendMs a few). Selftest case logs (two or three copies in a star; a file held in
  its making holds no frame and no close, twin partner-log-inline; the case holds the file and moves the copies' clock itself,
  Settings::making and now_ms, so a busy PC moves no result); row test_logs_partner_file_slow_floor. What another copy sends has a
  most (kLogLineMost, kLogPendingMost, kLogFileMost, kLogRunsMost), as an arriver's frames (offer.hpp kFramesHeldMost) and the words
  heard while no frame is taken (kept_words.hpp kMostHeard) have: selftest case bounds.
- port_check.hpp (s7-internet-door; DC1's PortCheck and RouterLines): whether a friend reaches a host's port, from STUN's answer, the
  router's and what was heard, and DC1's two lines for it. Selftest case port.
- ready.hpp (s9-ready-table; DC1's coop_ready): session::ReadyTable, who was asked to a story scene, what each said and what comes of
  it, for any number of players: everyone's yes starts it, START NOW takes those who said yes, CANCEL or the starter gone starts
  nothing, a player who leaves counts as a no, no question runs out. A value and no static: the step's module that asks it holds one
  (SHARED there), sums and carries it by its bytes (Write, Read). Nothing asks it yet (stage 9 task 6, second half). Selftest case
  ready (twins ready-no-autostart, ready-start-now-all, ready-cancel-starts).
- stands_on.hpp (s10-own-save-cut; DC1's coop_eventslots_ponds.ipp): session::StandsOn, who went while their event still runs here, their body
  in it: cut off or by a way out, and since when. The link holds it, decides by it in the same frames on every copy of the group, and gives it
  to a copy that comes back by a state. AbsentHere: whether a player whose body is here is cut off, by that row or, on a copy cut off, the
  apart record, after two such copies met too (s10-list-nobodys). Selftest case standing (twins stands-uncarried, absent-unrecorded).
- The player types are core's (core\player_types.hpp); the step reads none of the phase (LOCAL).
- Guards: session-selftest.cpp, built by build-selftest.ps1 from core, wire, transport and session alone (the alone-link test)
  at kMaxPlayers 2, 4 and 8, each case with its twin: members (commands-as-heard), commands (wire-unchecked: a fuzz case per
  command kind, checked against CommandKind::kCount), phases (session-any-change), lockstep (frames-as-heard: two copies on
  loopback, clean and shaped), parts (sums-total-only), messages (wire-unchecked: a fuzz case per kind the lockstep reads,
  checked against wire::Kind::kCount), hello (hello-blind, hello-answer-once: each axis alone named, the blob's fuzz, the ask
  and answer on loopback: a refused joiner, then a matching one), leave (leave-unsaid, silence-waits: a Leave taken on its
  frame with no stand, a copy silent one way held, dropped and cut off, a Leave after the drop named left; the leave and gone
  words' fuzz cases in messages), hold (silence-hold-off, silence-hold-at-once: a hitch under the silence time holds nothing,
  one past it held once with one stand at most the silence time, played and released; the silence word's fuzz case in
  messages), ctl; netlint (no raw copy); ctllint (each control word on the channel); playerlint.
- hello.hpp: session::Hello, every axis two copies can differ on (C5: release, build, region, language, data, mods, math, the
  step's settings, the scripts the game runs, the MoonFactory mods it runs: each by name as far as the answer has room), a tagged blob written and read by wire's writer and checked reader alone; Compare gives each difference
  as a reason code (Axis) and plain words, on the joiner's side only; Greeting asks one host (wire kHelloAsk, answered by the
  host's transport on its reader thread, which keeps nothing of the asker: no refused joiner makes a host deaf) and judges its
  answer. The game's values: lobby\hello_fill.cpp (OwnHello). The host judges too (s8-seat-asks-hello; DC1's DCO-793): HelloFit, all that
  refuses a join as one number, is in every lobby say, and lobby_seats.hpp (SayHeard, FitsHost) gives a seat to a copy whose is the
  host's alone; any other is told unfit (UnfitRoom), asks the Hello again and tells its player why. Selftest cases seats (twin
  stranger-seated) and hello (the number never judges otherwise than Compare).
- Not here yet (stage 7's later specs): the lobby's ask and its refusal window (mockup 6), resync and meet (the one way in's
  later cases; a return is the link's, below it the arriver's offer), the link's one Session, a sender of the gave-up and went-on whys (a catch-up's give-up, a copy going on alone: stages 8 and
  9; the Leave reads them already). Open for 3+ copies: a cut-off copy that is not the lowest heard one; a copy holding a silent member's frames past
  the decider's; a copy that is not the leader taking a held frame. A held copy whose own input over the frames it played past
  equals rest still comes back by the join (it could keep its world).
