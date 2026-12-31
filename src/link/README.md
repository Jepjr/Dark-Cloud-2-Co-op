link: the session on the game's frame; includes core, seam, wire, transport, session, state, players, view; no game header of
its own (plan.md 8.1 R5, R6: it reaches the game only through the modules that do).
- link.hpp: this copy's link to its session (plan.md stage 7 task 4, K10): its transport::Endpoint (the one sender) and its
  group's session::Lockstep, opened by Open(Start) and held until Close; the seam CoopSeamFramePads (MainLoop, after the main
  frame's GamePad__2.UpDate(), recipe 1055) runs one world frame of the lockstep: the frame the step just ran summed in the
  checksum's named parts (state PartNames, PartSums, and the link's own "rate", the world's frame rate), this copy's players'
  inputs for the frame `delay` ahead (players' tick rows as the read made them), the wait for every member's input, then the
  frame into every player's tick row and the holder's pad port (players PutFrameInputs). A loop that ran only this copy's own
  menu (view TakeMenuOnlyFrame) is no frame: the waiting frame goes in again. The input delay is the session's setting
  (Start::delay; its start session::kDefaultDelay, 2 frames, over M8's worst menu frame on the test PC), said when the link opens.
- Close is the one way a copy leaves (s7-leave): its Leave first (session Lockstep::Leave; a load's rest word taken back
  first), then the bounded flush (its frames held; its words answered, waited for 1 s at most, kTestEndAnswersMs at a row's end), then
  the end. The link owns the one session Ctl beside its Endpoint. A row's end calls it; every std::exit of a linked copy (a closed window, the
  run's last frame) reaches it by the exit handler its first Open sets, which runs before the game's teardown handlers (main
  sets those earlier). Its Leave says DC1's why (session LeaveWhy): a player who quits, by a closed window (view
  WindowClosed), by Quit (the step of the menu's Quit Game row, which waits for its mockup) or by the game's own way to its title,
  says ended when it is the host, the session's first player (QuitWhy; Jep, 12-28: the game is the host's save), else left. The host's game
  that ends by an error says ended too; a row's end says left.
- The host's copy gone with no word (session Lockstep::HostGone; Jep, 12-28): each other copy, wherever it stands, shows "The host's connection was
  lost." and ends as at the host's quit (HeardHostLost): once the system says that copy is closed, else after 30 s of silence (120 s in
  a load). Another player lost ends nothing.
- The leave step (s7-leave-release, leave_release.cpp; DC1 ReleaseGoneMember): as the member table takes an out of a player
  another copy plays, ReleaseOut runs the Roster's leave for it (the game's own leave: body, seat, pad, menu, HUD, camera),
  its hero free when it quit (left, ended) and kept for its return when it dropped or gave up; a catch-up's or a going-on
  out releases nothing (still the session's player). Its party row says "Left Game" (view notices.hpp); SayJoined, a player with the group
  again: "Joined Area", on the leader's copy the arriver's row, on the arriver's the leader's. WaitingWord, each frame:
  "Waiting..." in the row of each held member whose copy, or this copy's silent leader when apart, is heard from by nothing for
  kWaitingWordMs (session waited_for.hpp). An ended out of the session's first player ends the session here: "The host quit: the session has ended.",
  the link closed at the next frame seam, and once the word has been seen the mode ends (CoopSeamModeLeave) and the next is
  the title (CoopSeamModeNext, state TitleMode). The way there is SessionForget (DC1's name, DCO-798): the one place that puts
  a session's state back as at this copy's boot, called as the mode ends for the title and as a join gives up; a player's own
  menu still open then is ended by the game's own exit first (view EndOwnMenuWithMode). A returner takes its kept hero first.
- The one way in (s8-join): the session's first player's copy leads, open as a group of its own players, each taken into the
  Roster with its lobby pick and seated on this PC's pads. A copy that arrives (Start::all_in false, not the leader's) asks its
  offer from its open (session Arrival), says its players at rest from its commanded frame (its LoadWord, on the reader thread),
  takes the anchor at its next mode change (CoopSeamModeNext, recipe 1111; at boot the join row's CoopSeamStart) with the
  state module's one loader, its Roster from the anchor's rows, and starts its lockstep at the anchor's frame at its area's
  start (AreaStart), replaying the leader's frames to live behind PaceBehind. The leader makes an offer for each ask with its
  next input and an anchor at each area start while a player of the session is not in or an offer is open (AreaStart,
  state MakeAnchor). The Roster follows every In applied with a pick (every copy); the players the link took in join a place
  at its load's end, before its first step (CoopSeamLoadEnd), and after any step that left them able to. The lobby's Start
  is this join at New Game (lobby_talk.cpp). Rows test_lobby_start_worlds_equal, test_link_join_floor.
  The link rows' all-in start (Start::all_in: every player in at frame 0, the test hooks seating them) is
  the second way in, kept for the rows that start both copies at one moment: named. Its copies meet before frame 0 (session
  StartTogether, called by Open, which returns once they have: row test_link_start_slow_floor); an arriver's first delay is the same rule's while it replays (session InputDelay::Apart).
- A replayed frame (s9-replay-door; Replays, link_tick.ipp): below its lockstep's own_from a copy steps the group's log, and its
  own player there is the group's, as on every other copy then (DC1 netplay_api.ipp NetplayStarLeaverOut). Nothing it did then is
  done here again: its door stays the group's, its menu and trade box do not open, no word is told or said in. Whatever asks
  "is it this copy's own player" of a step's event asks Replays too (the step itself: PlayerOwnRow PlaysNow). Row
  test_replay_door.
- The copies' logs (s7-partner-log, log_link.hpp; DC1 coop_partnerlog): LogLinkFrame each main frame's pad read, linked, arriving
  or apart, LogLinkClose in Close once the leave is said: off the Endpoint at once, whatever file a slow disk is making (its
  thread lives to the process's end and is joined there alone, as DC1's). The log is lobby SessionLogFile, the folder that log's (state
  SaveFolder when the game keeps none). One object a process: a game that
  links again goes on in the same run and file. Row test_logs_partner_file_slow_floor (DC2_LOG_ROW=make:<c>:<ms>).
- Every static is LOCAL with lifetime link or process; nothing here is summed (what the frames carry is, as the step reads it).
- Guards: the rows test_link_floor, test_link_shaped_floor,
  test_link_desync_named_floor, test_link_leave_floor, test_link_leave_slow_floor,
  test_link_silent_death_floor, test_link_blip_floor,
  test_link_blip_hold_floor, test_link_drop_rejoin_floor,
  test_link_leave_release_floor, test_link_host_quit_floor, test_link_waiting_word_floor,
  started by the test hook src\testhooks\link_row.cpp (DC2_LINK_ROW);
  modlint, seamlint, playerlint, statelint; the game-free part is session-selftest.cpp's.
- The Hello (s7-hello): Open puts this copy's Hello (lobby OwnHello) on its Endpoint, which answers every ask on its reader
  thread and keeps nothing of the asker; filled again the frame a step setting in force changes (HelloFrame), or its scripts are read (no Hello and no answer before). hello_ask.hpp: the joiner's side, an Endpoint of its own asking one host every
  kAskEvery frames (session Greeting), the verdict logged ("hello: refused <axis>: <reason>") and handed to the lobby module by its
  reason codes. Rows test_hello.py (the hook src	esthooks\hello_row.cpp, DC2_HELLO_ROW).
- The door to a friend on another network (s7-internet-door, outside_door.hpp; DC1 NetplayLobbyListen, NatOwnCode,
  NetplayLobbyFriendCode): the host's Endpoint asks STUN and its router (UPnP) as it opens, and its code holds the internet address
  once there is one; its friend's code (lobby internet.hpp) is punched at once and every 250 ms until the link is up: in the
  lobby, and in play while no other copy is in the session (DoorPlayFrame, the pad seam's frame), where it can be given too. A
  joiner by a code asks STUN for its own code, and asks the home network too when the host's code is this PC's own internet address.
  punch_log.hpp: the story in the log. Rows test_internet_strict_host, test_internet_strict_host_playing.
- The return (s7-drop-hold): a copy apart from its session's first player (cut off, or that player dropped here) asks its
  leader's copy for an offer at once (RejoinAsk: an Arrival, its word set from the head) and plays on alone; once the offer
  is whole its mode ends (CoopSeamModeLeave, the developer menu's exit in MainLoop) and at the mode change (CoopSeamModeNext,
  Return) its old frames stop, the session's records start again (its seats, links and options kept) and it takes the offer
  as an arriver does (TakeOffer, AreaStart). The leader offers a returning copy only an anchor it has (kept while a member is
  held, and kAnchorKeptFrames after its group is whole); with none, the ask waits for its next area start (B, not an anchor
  at every area start: that would cost the area's load). A test's cable (CutForTest) for the drop row.
- The world's words (link_words.ipp, s9-world-words, s9-words-kept): while a player is apart from this copy's group by a parting, every
  copy of the group finds what changes in the shared record (sync-world), under the same numbers on the same frame, and keeps it
  (session KeptWords). The leader's copy tells it to each player apart on the control words' channel (kWorldWords); a copy of the
  hearing group puts it into its input (kWorld), so every copy of that group has it in on one frame, and they say so (kWorldHad). It is
  let go once every player apart said that. The list, the table of what is in and the last look's place go to an arriver (RowsBytes,
  BesideState), and the list stays over a return (MovedWords). A door parts the words on its own step (DoorWords). A look the record is written or split after counts the last step's key items first
  (LookWordsLast). A return waits
  until its words are heard (WordsAnswered; what is not in yet goes along); WorldAllTold(player) asks the same for a meeting or a
  door. A copy cut off is parted in place and tells its own from the first frame its group lacks (link_cut.ipp, s9-drop-kept: FirstCut,
  its first frame cut off, when the last step's late looks are still of everyone together; rows test_drop_kept_town and
  test_drop_kept_floor). Every copy keeps its looks as far back as a hold can last, whoever it holds itself (session kept_looks.hpp):
  a copy that comes back takes the parting's frame again and numbers alike (s14-return-looks; row test_drop_kept_list_long).
  One cut off past the gone rule is named gone there, and parts in place all the same once it is heard again and says it was cut (session Lockstep::PartsAfter):
  while somebody is named gone every look is kept, up to kDroppedMost (s14-named-gone; row test_drop_kept_named_gone).
  With three seats or more nothing is named again for it: the group says how its counts stood at the first frame that copy lacks (TellCut, ThingSay::kStood), and its
  words of that epoch wait for that (core WordsHad::closed; rejoin-numbers). With two: TellKeptFrom.
  Nobody is offered a state while an out or an In of its own is decided and not taken (MakeOffers, Lockstep::Serves). Row test_world_words_hearer_gone_town.
  A town's buildings and the parts held go the same way, each by its id (sync-items; FindThings, NumberThings): in once they are in the
  shared table, where they wait while an event, the Georama mode or a house has the town in hand.
- A town's door is its opener's alone (s9-part-house; link_seams.ipp CoopSeamTownDoorTaken): every copy knows the opener on the
  same step (players DoorGoer). The opener's copy parts (session Lockstep::Part) and loads; on the rest the event is over and the
  opener's body steps out of the place, kept (players StepOut). Row
  test_part_house_town; a row of a load that everyone takes: DC2_ROW_DOORS_FOR_ALL.
- One copy's players (s14-link-copy-of, `copies.hpp`, game-free): `CopyOf` asks the session's `Ctl::CopyOf`, given what the start knows (`Start::copies`: a row's
  copies of two seats; the lobby's have one, nothing said). `Peer::reaches` says whom a link row reaches, never who plays on one copy: a lobby joiner's one row
  has every other copy behind it. `SidesOf` says who goes through a door, alike on every copy. Selftest case three-door; netlint copy_by_link.
- Together again (s9-meet, `link_meet.ipp`): every arrival by a door has a number, given on the door's own step (DoorNumbers; session
  arrivals.hpp), and one world word (kWhere) says a player's number, its exact place with the door behind it, and who leads its group
  there (StandsNow). Who asks whom is the session's one rule (who_serves.hpp; MeetingWith): at one place, who was first goes on playing and serves; the other
  group asks that one's leader's copy alone, for its state (RejoinAsk), and takes nobody in meanwhile (OfferingPlayer). A copy cut off is parted in place and takes a
  new arrival, so it meets as any group apart does (s9-drop-kept, row test_drop_kept_follow_town). A meeting ends where the one asked is gone,
  went on or no longer leads (MeetingFrame); the arriver's own door waits once it is taken in (DoorWaits), never for a silent copy. A copy
  that goes by a door while another comes to it parts all the same, its offers made anew. Row test_part_house_meet_town.
- One floor for who picks it (s9-same-floor, `link_floor.ipp`; DC1 CoopWorldsPeerFloorRand, AgreedFloorRand): while anybody is apart, the
  world's random stream is set just before a floor's plan is rolled (CoopSeamFloorBuild): to the build of a player who stands there, else to
  a number every copy makes alike from the last parting of all (WordsHad parted), the floor and its visits. The build is the place's way
  door, so one build is one place and the meeting above does the rest. Rows test_same_floor_follow, test_same_floor_at_once.
- The return by the state as it is now (s8-state-offer, `link_state.ipp`): a copy apart that stands on the floor its leader's copy
  stands on is offered the world before the leader's next frame, whatever any anchor's age. The leader's thread is held for the copy
  of the bytes alone (20 to 35 ms); the pack and the unpack run on threads of their own (StateJob). The taker puts it where it stands:
  its own menu ended, its view and options kept, its old group over, its lockstep from that frame (StartAtHead, an arriver's too). The
  leader's own menu stays open through the take (s8-menu-return: only the frame a floor menu opens in is waited for). A body that changed meanwhile (weapon,
  clothes, hero) is loaded first as the leader's copy has it (s8-weapon-away: players LoadBodiesAsGiver, BodiesLoading here). Refused
  (it says why), the copy asks on where it stands: three states at once, then one when the leader's copy has loaded something since, 5 s
  apart at least (StateMayFit), and an anchor at the leader's next area start. A copy cut off again before its return was over refused
  nothing, and its ask says so (session LetGo; test_link_return_state_talk_flicker_town). Rows test_link_return_state_floor,
  test_link_return_state_bodies_floor, test_link_return_state_weapon_floor.
- A friend who comes late (s8-drop-in, `link_newcomer.ipp`; DC1 netplay_join.cpp:44 JoinLoadTown): the lobby's room seats it in play
  (TakeArriver, its seat's earlier copy's row used again), that copy's input says so to the group (session SeatedCommand, newcomers.hpp:
  whoever leads takes it in, and the next one should that leader go), an out "parted" that names its hero and its profile brings it into the session elsewhere on one
  frame on every copy, and that frame's save document (state MakeTownAnchor) goes to it with the town it starts in (players JoinTown: the
  host's own, a dungeon's way-out town, from its floor list too; none guessed). Its copy starts there as a group apart, no frame replayed, and meets whoever stands
  there (link_meet.ipp). The save says where the host's group stands and carries the load record of who stands first in that town, so the
  friend's town counts its arenas as theirs did (TownRows, TownRecord; s14-friend-meets-host; row
  test_second_session_friend_meets_host_who_loaded_more). An open seat keeps no anchor and no log. Rows test_lobby_drop_in_town, test_link_join_late_floor.
  While a friend comes in, each frame of the copy's over 36 ms (the game's pace is 33.3) says its parts ("row: link join frame", `link_frame_parts.ipp`); while anyone builds in the town, the same as "row: link build frame", with the town frame's control (the frame's end and the clock's wait in it), step, menus and draw (view.hpp GameFramePart).
- A return after a long cut (s10-return-other-floor, `link_town.ipp`; Jep, 12-26): cut off past the gone rule and heard again, a copy whose old group left its floor sends its player to the
  dungeon's town by the floor map's own way; with that group on the floor still they meet there. Judged once a cut (row test_drop_kept_other_floor).
- A place loaded again (s14-friend-meets-host, `link_again.ipp`, state load_again.hpp; DC1 netplay_catchup.cpp:1705 LeaveForState): a copy whose own load counts are why a state was refused loads its
  town once more by the giver's record, by its player's act (kAgain, players AgainWaits, AgainWay), alone, when nothing of its player's or its group's is on, and asks again; once for as long as that record says the same of the town, then it asks on (town-meets).
  Its player stands where it stood. A floor, and Sindain while it burns, hold. Row test_second_session_common_start_after_unlike_loads.
- The state by pages (s8-page-diff, coop-near-pages, `link_pages.ipp`; DC1 PageDiffLink, PageStep), over every link: the
  leader offers the list of its state's pages; the copy that comes back takes a state of its own where it stands and says which pages it
  lacks; those alone go, and the set built from them is put as a whole one is. The offer after a refused one sends the
  whole set. Over a far link (an address on no home network) the asks are paced by its queue (session AskPace::Follow), so the group's frame messages never wait behind the
  pieces. Row test_link_join_slow_floor; DC2_ROW_RATE is the slow uplink.
- The state asked for at the door's press (coop-door-ahead, `link_ahead.ipp`), over a far link: the copy that serves where the door leads gives its state as it is
  then, by its pages, while the door plays; both keep it, 20 s at most, and the offer at the arrival is what changed since. If it is late, let go or refused, the
  offer goes by its pages. Fast: session-selftest offer-ahead, pages-selftest.
- Not here yet: resync and merge (the one way in's later cases), a leader gone mid-offer (its arriver waits), shots over the link (a blob, stage 8), the game's other pad readers (an event's, a load's) mid-step, a load
  in lockstep (a load takes each copy its own time), an own menu's pace beside the world (s6-menu-pace).
- steam_link.hpp (s7-steam-join): once a frame, what this copy's player wants of Steam to transport's door, what came of it to the lobby, and the
  codes Steam friends sent a host to the punch (outside_door.hpp DoorSteamCodes: 250 ms apart, a minute since last heard, in the lobby and in play).
