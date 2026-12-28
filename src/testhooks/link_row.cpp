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
//   DC2_LINK_SEATS=<n>      n players a copy (row_seats.hpp, the one function; unset: one): with 2 on two copies, copy 1 plays players 1
//                           and 2 from its pads 1 and 2, copy 2 players 3 and 4 from its own pads 1 and 2; "row: link open" then says
//                           seats=<n>. More copies x n than kMaxPlayers: "row: link failed". "Copy c's player" in the lines below is copy c's
//                           first. Not yet with more than one: DC2_LINK_JOIN and DC2_LINK_LATE_SEAT (a copy that arrives asks for its
//                           lowest player alone) and DC2_ROW_BUILD (its parting holds one player): the ledger of s14-two-seats
//   DC2_LINK_PEER=<c>:<a.b.c.d>[,...] copy c is on another PC at that IPv4 address (s7-cross-pc: the cross-PC measurement,
//                           debug\test\measure\cross_pc_floor.py): this copy sends to it there, not to 127.0.0.1, and its own
//                           socket listens on every address, not loopback alone, each copy on its range's first port (a copy on
//                           another PC reads no port.txt); unset (every row on one PC): loopback, as before
//   DC2_LINK_DELAY=<frames> the input delay setting (the session's; unset: its start, session::kDefaultDelay)
//   DC2_ROW_DESYNC=<c>:<f>  copy c changes the world's random state after taking frame f, before its step: a desync by force,
//                           which the frame's named parts must name
//   DC2_ROW_DESYNC_FILE_MS=<ms> each of a desync's files takes <ms> more to write (link::SlowDesyncFilesForTest: a slow disk's
//                           open; s7-desync-files): the files' lines (session desync_files.hpp) "row: desync files handed frame=<f>
//                           next=<n> ms=<the game thread's part> inline=<0|1>" and "row: desync files written frame=<f> files=<n>
//                           bytes=<0|1> ms= removed= held= walk_us= kept=<frames> folder=<path>" come through the link's told line
//   DC2_ROW_LOAD_SLOW=<c>:<ms> copy c's game thread held <ms> once, in its first load from the row's tick 0 (CoopSeamLoadWork:
//                           a slow disk; s7-loads)
//   The meet (harness-start-together): each copy makes its saved moment alone, so one could open seconds after another and be
//                           held from the first frame (copy 2 opening 826-982 ms after copy 1 turned a landing's rows red). A copy
//                           says its moment is made (met.txt beside its row log, players_row RowMetSay) and waits, no game frame run
//                           meanwhile, until every other copy has; one that never comes within kMeetMs ends the row INFRA ("row:
//                           link met never copy=<that one> waited_ms= by=<c>", exit kNeverMet, dcq.game). By kind of row: a row on
//                           one PC (paced or not) meets; DC2_ROW_OPEN_LATE's delay is counted after the meet; a join row
//                           (DC2_LINK_JOIN, with DC2_LINK_JOIN_LATE too) does not: its arriver waits at its boot for go.txt, which
//                           the row writes once copy 1 is open; a row across PCs (DC2_LINK_PEER) does not (no shared folder); a
//                           copy's second open (DC2_ROW_LEAVE_BACK, DC2_ROW_RESTART) does not. Line: "row: link met copy=<c>
//                           waited_ms=<w>"
//   DC2_ROW_MOMENT_LATE=<c>:<ms> copy c's game thread held <ms> once, at its moment's end, before it says its moment is made: a copy
//                           slow to make its moment, without load; "row: link moment late copy=<c> ms=<ms>"
//   DC2_ROW_MEET=0          no meet: each copy opens at its own moment's end, as before (the meet's twin)
//   DC2_ROW_GAP_SAY=<ms>    a frame gap is said past this many ms (50: a row that names the worst one of a stretch asks for less)
//   DC2_ROW_PACED=1         from the row's tick 0 the copy runs on the real-time clock, as a player's game (headless runs flat out):
//                           its frame gaps are a player's
//   DC2_ROW_OPEN_LATE=<c>:<ms> copy c's game thread held <ms> before it opens its link (s7-pacing): the other copies open first
//                           and stand for its first input, as a copy on another PC that starts later (s7-cross-rerun's the dev PC half)
//   DC2_ROW_HEROES="<number> ..." each player's character, player 1's first, as the lobby's picks give them (0 Max, 1 Monica): without it
//                           player 1 plays the moment's own (s9-floors-land)
//   DC2_ROW_TAKEN=<f>       at the group's frame f everyone in the place is as one the link took in, as in play: for a row that starts all in and
//                           whose copy loads its town by a change of mode (s10-shop-meets)
//   DC2_ROW_WORLD_MAP="<f>:<p>:<map number or name>[:<floor>[:<copy>]] ..." player p's world map closes on that map (with a floor: on that floor of the dungeon
//                           of that number, from 0) at the group's frame f on every copy it stands on, as the act its menu's close sends (view menu.cpp CoopSeamMenuMove), in a replay of that frame
//                           again: "row: link world map player=<p> map=<map> frame=<f>" (s9-floors-land); with a copy: on that copy alone and once, no replay again, as a player leaves who is cut off or in another group (s14-cut-look)
//   DC2_ROW_QUIT=<c>:<t>    copy c ends at the row's tick t as a closed window does (std::exit: its exit handlers, the link's Leave
//                           first; s7-leave); <c>:offer: at the first frame after its link made an offer (s7-join-edges); <c>:f<n>:
//                           at the group's frame n, the same moment on every copy whatever its own tick (s8-notices); <c>:said+<n>: n ticks after a
//                           player of copy c first answered a floor's call (test_limited_floor.py), so its word is out before it goes
//   DC2_ROW_QUIT_LOST=<ms>  what the copy that quits (DC2_ROW_QUIT) sends is lost for <ms> from its quit on, while it hears the
//                           others (link::CutForTest, its sends only): with two copies, the other one deaf to its last words from
//                           the first, at no tick the two could disagree on (s7-ctl-channel); "row: link quit lost copy=<c> ms=<ms>",
//                           and "row: link quit lost giveup copy=<c>" for each word the loss takes that gives an offer up
//   DC2_ROW_QUIT_GAME=<c>:<t> copy c's player quits the game at the row's tick t as its Quit Game will (link::Quit: its Leave
//                           says ended when it plays the session's first player; then its title; s7-leave-release), the copy
//                           running on: the menu row that calls it waits for its mockup
//   DC2_ROW_DIE=<c>:<t>     copy c dies at the row's tick t with no word (std::_Exit: no exit handler, no Leave; its exit code 0,
//                           so the harness takes it for no crash): only the silence rule names it gone; <c>:said+<n>: as DC2_ROW_QUIT's
//   DC2_ROW_EXIT_SLOW=<c>:<ms> copy c's teardown held <ms> at its process's end (an exit handler set before the link's, so it runs
//                           after the link's Leave: a slow teardown)
//   DC2_ROW_STALL=<c>:<t>:<ms>[,<c>:<t>:<ms>...] copy c's game thread held <ms>, at its row tick t once it is with its group (not arriving,
//                           not behind): a PC's hitch, its reader thread still reading and saying that it lives (s7-drop-hold, s14-busy-beat);
//                           <ms> below 0: that much past the silence time its leader last said for it, its reader thread held too (s7-hold-lift)
//   DC2_ROW_CRASH=<c>:<t>:<ms> copy c reports a crash at its row tick t, as the port's Report tells it (CoopSeamCrash), and its game thread stands <ms>, as
//                           behind the crash window; then the process ends (its exit code 0): "row: link crash copy=<c> tick=<t> ms=<ms>"
//   DC2_ROW_WORD_FRAMES=<c>:<n> copy c's loads' words give <n> frames, not 1024: a load of a few seconds is then one past its word (s12-stops-play-on)
//   DC2_ROW_WINDOW_CLOSE=<c>:<ms> copy c's player closes its window (SDL's quit event) once its game has stood <ms> between two of the row's frames, from
//                           tick 0: "row: link window asked copy=<c> stood_ms=<ms>"
//   DC2_ROW_CATCHUP=<c>:<ms> copy c's every frame takes <ms> at least while it is behind its group: a slow PC's catch-up, 33.3 / <ms>
//                           times its group's pace (s7-slow-catchup); at each one's end "row: link catchup slowed copy=<c> tick=<t>
//                           frames=<n> ms=<ms>" (from its first slowed frame's end to its last's)
//   DC2_LINK_SLOW=<ms>      every copy's sends <ms> late from its link's open on: a slow link both ways, the copies' meeting before
//                           frame 0 over it too (link::Start::test_lag_ms; s7-link-start)
//   DC2_ROW_LINK_SHAPE=<loss>:<ms>:<jitter> a bad link both ways from the open on: <loss> datagrams of a hundred dropped, each <ms> late
//                           and up to <jitter> ms more, so they pass each other (link::Start; the overnight and measure rows)
//   DC2_ROW_LAG=<c>:<t>:<ms> copy c's sends <ms> late from its row tick t on, once it is with its group: a slow link one way, its
//                           reads as before (link::LagForTest; s7-input-delay): "row: link lag copy=<c> tick=<t> ms=<ms> frame=<f>"
//   DC2_ROW_RATE=<c>:<t>:<kbit>[:<until>] copy c's uplink <kbit> a second from its row tick t on (till <until>: no bound after), and a far link to it (link::RateForTest;
//                           s8-page-diff): "row: link rate copy=<c> tick=<t> kbit=<kbit>"
//   DC2_ROW_CABLE=<c>:<t>:<ms>[,<c>:<t>:<ms>...] copy c's cable out <ms> once, at its row tick t once it is with its group:
//                           (<ms> with "o" after it: its sends alone; with "b": while it comes back, its return's state put and its
//                           arrival not over yet)
//                           nothing it sends leaves and nothing comes in, both ways, probe answers too (link::CutForTest;
//                           s7-drop-hold); up to four, each in its turn once the copy came back from the one before (a
//                           copy that comes back three times)
//   DC2_ROW_CABLE_FRAMES=<x>:<y> the first cable (DC2_ROW_CABLE, its tick some 20 frames before) goes out as copy c comes to frame <x>, and which inputs are lost is set,
//                           not left to what is on its way: c lacks the others' from <x> on (it parts there), they lack its from <y> on (the silence hold's
//                           first). At most the input delay between them, or a copy stands before its own (link::DeafForTest)
//   DC2_ROW_DOORS_FOR_ALL=1      a town's door takes every player, as a story's jump into a house (s9-part-house)
//   DC2_ROW_PARTED=<c>:<map>:<bit>:<item>[:<spent>[:<both>:<use>[:<after>]]] copy c's cut off (DC2_ROW_CABLE) is a parting in place (s9-drop-kept): at its first frame cut off (or <after> frames on) it opens a chest as its script does
//                           (map <map>'s flag <bit> set, one of item <item> to its player's bag): "row: parted opens copy=<c>
//                           frame=<f>"; every copy says "row: parted chest frame=<f> on=<0|1> has=<how many of the item player
//                           c's bag holds> all=<how many each player in holds> spent=<.. of <spent>, which c uses up then> both=<.. of <both>: the lowest player in finds three at frame 60 ("row: parted stock player=<n> frame=60"), c uses one then, the other copy one at its frame <use>: "row: parted uses copy=<n> frame=<f>">" each time one changes, and once at the start (s9-world-words)
//   DC2_ROW_KEPT=<c>:<map>:<a>:<b>:<both>:<item>:<key a>:<key b>:<counted>:<from> copy c's cable out (DC2_ROW_CABLE) after frame <from>: c, as it
//                           is cut off, opens map <map>'s chests <a> and <both>, the copy it was cut from, as it holds c's player, <b> and
//                           <both>: 2 of <item> to its player, its key item, one of <counted>, 10 (c) or 20 gilda spent: "row: kept acts
//                           copy= frame="; every copy "row: kept frame= chests=<a><b><both> items= keys=<a>,<b> counted= gilda=" (how many
//                           each player in holds, in their order) as it changes; each has 500 gilda from frame <from> (s9-drop-kept)
//   DC2_ROW_LAST=<c>:<t>:<ms>:<map>:<bit>:<key> the last step before a cut (s9-drop-kept): at copy c's row tick t its sends alone are lost; in
//                           the first step with no next frame of its group's here its player opens map <map>'s chest <bit>, finds key item <key> and
//                           puts on a weapon from its bag (given at frame 130), and its cable is out <ms> from then: "row: last acts copy=
//                           frame="; every copy "row: last frame= chest= key=<how many each holds> new=<on, or how many in player c's bag> old="
//   DC2_ROW_OWN_BAGS="<f> <item 1> <item 2> ..." at the group's frame f each player gets one of its own item and 1000 Gilda a player's number:
//                           "row: own bags frame= p1=<profile>:<Gilda>:<of item 1>:<of item 2> p2=..", again as it changes (s10-join-bag-seats)
//   DC2_ROW_OWN_WORN=<p>    player p's hero wears its own of those items from that frame on; the line then ends " wears=<item on> was=<item before>:<how
//                           many of that each player in has, in their order> most=<the durability the item on has at most>" (s10-lent-worn)
//   DC2_ROW_POISON="<f>:<p>:<n>:<g>" at the group's frame f player p's poison count is at n, as one's who came from another floor, and at frame g it is
//                           poisoned, where it stands: "row: poison frame= player= count=" (s10-list-desync)
//   DC2_ROW_VIEWS=1: every player's battle view and its time by name, "row: view frame= player= chr= .. time= band=", as they change (s10-list-desync)
//   DC2_ROW_GROUND="<f>:<p> ..." at the group's frame f player p stands on the Georama town's building ground, on every copy it stands on, in a replay of
//                           that frame again: "row: ground player= frame= map= room=<0|1> at="; then "row: builders frame= open=<0|1> builds=<a digit
//                           a player>" as it changes (s10-join-bag-seats)
//   DC2_ROW_SHIP=<rest>[:<what>:<n>:<m>] the ship battle fought on both decks (test_ship_battle.py): link_ship.ipp
//   DC2_ROW_FLOOR_LIST="<f>:<p> ..." at the group's frame f the floor list opens for player p, on every copy they stand on, in a replay of that frame
//                           again: "row: floor list player= frame= asked=<1, or 0: not in the field then>"; one player a
//                           frame: a floor has one event asked at a time (s10-join-bag-seats)
//   DC2_ROW_ITEMS_WAY=<c>:<ms> copy c's cable out <ms>, from the frame an item is given to a player or a player's ask is answered, before it lands (s10-items-away);
//                           <ms> 0: copy c ends there as a closed window does: "row: items way copy=<c> frame=<f> ms=<ms>"
//   DC2_ROW_FLOOR_KEPT=<c>:<from> copy c's cable out (DC2_ROW_CABLE) on a floor after frame <from>: each side's player opens a chest of its own
//                           as it knows of the cut, copy c's the star gate too, and sees a cell of the map and finds the floor's Map: "row: floor acts copy= frame=";
//                           every copy "row: floor frame= open=<c's><the other's> has=<the first's item, each player's>,<the second's> gate= seen= map="
//   DC2_ROW_CHEST=<c>:<from>:<shown|given|cut>  copy c, cut off past frame <from> (cut: not yet; its cable goes out as the scene marks it opened, for DC2_ROW_CHEST_OUT=<ms>, 5000), stands by the nearest shut chest ("row: chest placed"; the row's presses
//                            open it), its cable back as the scene marks it opened or as its item is given ("row: chest cable back"); says each chest
//   DC2_ROW_CHEST_SAY=1      each floor chest opened, as it changes: "row: chest frame=<f> box=<i> cut=<0|1> state=<s> lid=<0|1> item=<n> has=<a/b> event=<0|1>"
//   DC2_ROW_MODE=<c>:<from>[:<last>] copy c's cable out with the Georama mode open (the row's pads open and end it): at frame <from> three of a part made and
//                           one put, then one made and one put on each side of the cut: "row: mode acts copy= frame= put="; every copy "row:
//                           mode frame= open=<0|1> town<n>=<parts>:<their ids' sum> held=" as it changes; with <last>: one more made at the frame before it, and at it
//                           the town's first such part painted and the town saved, painted again by the side that stays just before its act: "row: mode paints frame= done="
//   DC2_ROW_SIDES_KEPT=<c>:<map>:<from>:<later> copy c's cable out, or c gone by a door: at the group's frame <from> that side marks map <map>'s chest 0 opened, the other chest
//                           1, and at <later> chest 2: "row: sides acts copy= frame= cut="; "row: sides later copy= frame="; every copy "row: sides frame= chests=<0><1><2>"
//   DC2_ROW_LOOKS=<from>:<n> on the copy not cut off, at the group's frame <from>: <n> looks more kept for who is named gone, as a long absence's
//                           (link::LooksForTest): "row: looks added frame="; then "row: world words kept from= said= looks= us= bytes=" as it parts
//   DC2_ROW_WAY_TAKEN=1     each copy, once with its group at a dungeon's floor list, counts its group as come there by a way out taken together,
//                           as two of three do whose third is elsewhere (link::WayTakenForTest): "row: link way taken copy=<c> tick=<t>" (s14-floor-list)
//   DC2_ROW_WORDS_WAIT=<c>  copy c keeps the world's words it hears and gives none to its group (link::WordsWaitForTest: a busy
//                           hearer; s9-words-kept)
//   DC2_ROW_FLOOR_WORD_LATE="<c>:<floor> ..." copy c hears that a player stands on that floor (its number in "row: link floor build") only once its
//                           own player stands there (link::FloorWordsWaitForTest): both build it with neither heard of there (s10-floor-word-late)
//   DC2_ROW_OFFER_AT_READ=<n>  no state is taken for who comes until a player's own event has had n stretches of reads, each over (link::OfferWaitsForTest);
//                           "row: link offer waits next=<f>" once one is asked for; "row: event reads frame=<f> under way=<0|1>" as it changes
//   DC2_ROW_BUILD=<c>:<part>:<n> copy c's cut off (DC2_ROW_CABLE, before frame 160) stands for a parting on every copy
//                           (link::HeldPartsForTest on the copy it was cut from), in a Georama town both stand in: every copy holds <n> of part
//                           <part> from frame 60 on; at frame 175 copy c puts one on the last spot the town has for it and one on the
//                           middle one, the copy it was cut from one on the first and one on the middle, each with a part on top
//                           (sync-items RowBuild: the Georama mode's own putting): "row: built copy= frame= put=<0-2> upper=<its number>"; every copy says "row: things frame=<f>
//                           apart=<0|1> town<n>=<parts>:<their ids' sum>... held=<parts held> upper=<those held of the one on top>" each time they change (s9-items-by-id)
//                           The parting ends on each copy once both groups' words are in, whatever the cable's time (each makes one of
//                           a part, sync-items kRowDone, at frame 178, its last word; link::ReturnWaitsForTest holds copy c till then):
//                           "row: parting over frame=<f> in=2", or at frame 1100 "row: parting never over frame=1100 in=<how many>"
//   DC2_ROW_CULTURE=<f>:<n> at frame f every copy in a Georama town puts parts with culture points down till the town has n, and saves it as the
//                           Georama mode ends (sync-items RowCultureUp): "row: culture up put= town=<points> frame=<f>"; and as it changes "row: culture
//                           at=<town> record=<the save's points> town=<by what stands there> met=<conditions met> frame=<f>" (test_culture_kept.py)
//   DC2_ROW_BUILD=<c>:<part>:<n>:moves the same parting, another scene (sync-items row.cpp RowMove): at frame 100, together, a small
//                           part and two houses (part <part>; 0: the first a villager can live in), a villager in the second; at 175 each group moves the first house
//                           to a spot of its own and destroys 3 of a part 3 are held of; at 176 copy c puts a third house, takes the
//                           small part up, puts a part on top of the house (so it lies before it), moves the villager out and
//                           another into the third; at 177 it makes 2 of the part destroyed: "row: moved act=<0-4> frame=<f> ..." and, each
//                           time it changes, "row: town frame=<f> apart=<0|1> parts= houses= hidden= held= destroyed= living= housed= old=<it stands>/<of its kind>/<held>" (at 100 one
//                           of a part 2 are held of is put down, at 110 its id is made the highest, at 175 each group puts the last one down)
//   DC2_ROW_BUILD=<c>:0:0:plain the same parting, no building (sync-world RowPlain; s9-items-plain): at frame 175 each group
//                           photographs a subject (copy c's 101, the other 102), counts a photo taken and wins medals (5, 7): "row: plain
//                           acts copy= frame= cut=<0|1>"; every copy "row: plain frame=<f> apart=<0|1> subjects=<101><102> photos= medals=" as it changes
//   DC2_ROW_BUILD=<c>:0:0:photos the same parting, no building (sync-items photos.cpp; s9-photos-apart): the album emptied at frame 60 and
//                           given pictures 0 to 19 at 100; at 175 copy c takes ten (20 to 29), the other group six (30 to 35) and throws 0
//                           away; together again, with 30 in the album and five waiting, 1 to 5 are thrown away: "row: photos acts copy= frame=
//                           cut=<0|1>", "row: photos room frame= kept=<of the five, how many a save's bytes give back>"; every copy "row: photos frame=<f> apart=<0|1> used= new= has=<the numbers,
//                           as bits> sum=<every place's pixels, in order> wait=<here, no place free> coming=" as it changes
//   DC2_ROW_BUILD=<c>:0:0:fish the same parting, no building (sync-items fish.cpp; s9-aquarium-apart): the aquarium emptied at frame 60
//                           and fish 0 put in the first tank at 100; at 175 copy c's group fills it: 1 to 5 in the first tank, 6 to 9 in
//                           the second, 10 (male) and 11 (female) in the breeding tank; the other group takes 0 out and puts 12 in the
//                           first: "row: fish acts copy= frame= cut=<0|1>"; every copy "row: fish frame=<f> apart=<0|1> used= has=<the
//                           numbers, as bits> sum=<every place's fish past its clock, in order> wait= coming=" as it changes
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
//   DC2_ROW_AQUARIUM=1      together (s9-aquarium-acts): every copy "row: aquarium frame=<f> used= has= sum= wait= coming= fed=<fish ever fed
//                           or bred>" (as ":fish") as it changes, whatever its players' own menus do to it
//   DC2_ROW_AQUARIUM_OWN=1  together (s10-aquarium-setting): the host's Shared aquarium switched Off, On, Off, On while fish come in
//                           (link_frame.ipp AquariumOwnFrame): every copy "row: aquariums frame=<f> own=<0|1> shared=<numbers as bits>
//                           p<n>=<player n's own>" as it changes
//   DC2_ROW_FREEZE=<c>:<t>:<ms> copy c frozen whole <ms> once, at its row tick t once it and every member's copy are with its
//                           group (a join row's arriver arrived): its game thread
//                           held and its reader thread reading nothing (what comes waits in the system's buffer) and answering
//                           no probe, as a stalled or paging PC's process (link::FreezeForTest; s7-drop-hold)
//   DC2_ROW_SCRIPTS_UNREAD=<c>  copy c's game reads every script from disk itself, the others have them read ahead (state\script_files.hpp)
//   DC2_ROW_SLEEP_PROBE=1   every copy, once at its row tick 100: how long a 1 ms sleep lasts on its game thread and on a thread beside
//                           it, and the system's timer resolution while it runs (sleep_probe.hpp; harness-selftest-clock: does the
//                           game or SDL ask for 1 ms, as the link's 1 ms waits need): "row: link sleep copy=<c> n=50 game_mean_ms=
//                           game_max_ms= thread_mean_ms= thread_max_ms= timer_ms= timer_best_ms= timer_worst_ms="
//   DC2_ROW_STALL_ASK=<c>:<ms> copy c's game thread held <ms> once, as it asks to come back with its cable in again (at the
//                           end of the first frame whose ask went after its last cable's end, its word not yet taken: the
//                           offer's head comes in the hold, as in a load or a hitch; its reader thread reads on; s7-drop-hold)
//   DC2_ROW_CAMERA_TURN=<c>:<t> copy c's dungeon camera turned round from its row tick t on, every frame (DngMainScene's camera
//                           0: its look-at point mirrored through its eye, kept so): one copy's camera pointing elsewhere, as a
//                           player's turned camera (s7-drop-hold-warmup); "row: camera turned copy=<c> tick=<t>" once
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
//   DC2_ROW_LEAVE_BACK=<c>:<t> copy c's link closes at its row tick t once its group is whole, or while it is apart (link::Close: its Leave, as its
//                           player's quit to the title would) and opens again at once as an arriver (Start::arrives), at its
//                           port: it comes back to the session the other copy leads now (s7-join-edges); "row: link leave
//                           back copy=<c> tick=<t>"
//   DC2_ROW_RESTART=<c>:<t> copy c's link ends at its row tick t once its group is whole with no word, as a crashed process's
//                           (link::DropForTest), and opens again at once as it first did, at its port: a restarted copy at one
//                           address (s7-join-edges); "row: link restart copy=<c> tick=<t>". One that went by a door dies there,
//                           alone, and opens again as an arriver (s9-meet)
//   DC2_ROW_OWN_OPTIONS=<c>  copy c (a join row's arriver) turns its own save's options before it asks (each of vibration,
//                           damage numbers, captions, camera direction, first-person view and Time Speed the other way, Message
//                           Speed 2), as
//                           a joiner's own save holds its player's, and More monsters on in its own config.json (the port's
//                           ConfigChange, as its Game page stores it): "row: link own options set copy=<c> <options>". Every copy
//                           says "row: link options frame=<f> <options>" each time they change (and once at the start); <options>
//                           is "vib=<v> message=<m> damage=<d> caption=<c> cam=<r> eye=<e> fast=<t> more=<the More monsters in
//                           force>" (s7-host-settings)
//   DC2_ROW_CLOSE=<c>:<t>   copy c's session closes at its row tick t once its group is whole (link::Close: every orderly end
//                           of a linked copy, as Quit Game will), and its row ends: "row: link close copy=<c> tick=<t>", "row: link
//                           config file more_monsters=<true|false|none>" (its config.json as the port last wrote it, still linked),
//                           then "row: link options closed <options>" (its options once its session ended)
//                           Every linked row: "row: link body player=<n> frame=<f> came=<0|1> hero=<chr> at=<x>,<y>,<z> hud=<hero>:<hp>/<max> monster=<its form's number> faces=<x>,<z>" (the way it faces) as a
//                           player's body comes into the place (came=1), then every 10th frame of the group's (s8-joiner-body)
//   DC2_ROW_FIGHT=1         every frame on a floor what a boss's fight holds: its countdown, music, monsters and script (link_notes.ipp FightLine)
//   DC2_ROW_POSES=1         every 10th frame how each body and monster is posed (link_notes.ipp PoseLine; s9-same-floor)
//   DC2_LINK_JOIN_LATE=1    a join row's other copies open at the moment's tick as the link rows' do, not at its area start
//                           (s7-join-edges): no anchor is kept, so an offer's anchor is to come, at the next mode start
//   DC2_ROW_FLOOR_FIRST=1   a join row's copy 1 has its floor's memory made as before any session (players FloorBeforeSessionForTest;
//                           s10-own-event): its session is open by then, a player's own who opens one on a floor is not
//   DC2_LINK_LATE_SEAT=1    a join row whose copy 1 has no link row for its friend, as a host that started alone (s8-drop-in): from
//                           its row tick 100 the hook seats copy c's first player as the lobby's room does in play (link::TakeArriver, its hero
//                           DC2_ROW_HEROES'), once the world has a town to start it in: "row: link late seat player=2 hero=<chr>
//                           town=<n> frame=<f>" ("row: link late seat waits why=<why>" each time the reason is new)
//   DC2_LINK_FIELDS=<n>     a diagnosis (no row sets it): every summed field of the first n frames from the anchor (an arriver's
//                           own, the leader's newest), "row: link field frame=<f> <part>/<field>=<sum>", the lobby row's too,
//                           and the save image's bytes as save-<f>.bin in the copy's folder
//   DC2_ROW_PART=<part>:<from>:<to> a diagnosis (desync-triage): the world part's fields (checksum.hpp VisitWorldPart: the bytes
//                           its sum reads) at each frame from..to as the copy says the frame's total, one line a field: "row: part
//                           frame=<f> <part> <n>/<field>=<words>" (n counts the part's fields; 32-bit words in hex, a float's
//                           bits as they are); the part "characters" says before each body's fields the scene character's name,
//                           "row: part frame=<f> characters <n>/name=<name>"
// Lines (DC2_ROW_LOG): "row: link open copy=<c> port=<p> delay=<frames> on=<loopback|network> debug=<0|1> port2=<open|locked>"
// (or "row: link failed <why>"), each frame summed
// "row: link tick=<t> frame=<f> total=<sum>", every 100th tick "row: link counts tick=<t> checked= differ= waits= resent=
// refused=", once "row: link desync frame=<f> part=<name> mine= theirs= from=<player>", "row: link planted frame=<f>", and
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
// The world's screen fade on a cue (s7-own-fade): DC2_ROW_SCREEN_FADE=<out>:<in>:<frames> starts the scene's fade out at the
// link's frame <out> and in at <in>, each over <frames> frames (the game's FadeOut and FadeIn on the scene's fade, as a door
// event's), on every copy at the frame just taken (the next step's: in its sum and in none before it), outside every part:
// "row: screen fade frame=<f> to=<out|in>". A stand-in for a world fade beside a player's own menu on a floor, where the
// game's own fades come with events, which close a player's menu first.
// A script's fade-out (s7-villager): "row: fade tick=<t> slot=<s> draw=<a> step=<a|none>" each frame one runs (FadeLines).
// A copy's language and the message windows the step reads (s7-pal-lang): text_row.cpp's lines, in a link row's and a lobby
// row's log alike (LinkLines).
// Loads (s7-loads): "row: load slowed copy=<c> ms=<ms> tick=<t>", "row: link load tick=<t> loads=<n> load_ms=<ms> words=<w>" when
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
// Words and the session's end (s7-leave-release), linked or not: "row: link quit game copy=<c> tick=<t>" (and "row: link quit
// game closed copy=<c> held=<0|1>"), "row: link notice copy=<c> tick=<t> drawn=1 waiting=<0|1>
// player=<whose row|0 the line> face=<the row's character|-1> life=<its life row's width> box=<x,y,w,h> text=<words>" each time
// the word on screen changes and "... drawn=0 shown_ms=<on screen so far> fade=<as last drawn> was=<words>" as it goes or is hidden (view NoticesShown: what the HUD drew), "row: link ending
// copy=<c> tick=<t> stage=<0 none|1 its link to close|2 its title due|3 at its title>" as it changes, "row: link title copy=<c>
// tick=<t>" once the game runs its title after an end.
// Pace (s7-pacing): "row: link open late copy=<c> ms=<ms>" as the hold starts, and "row: link moved tick=<t> moves=<n>" each
// time the copy's frames are found starting before the group's inputs came (its frame clock moved to them: session pace.hpp).
// A silent member (s7-drop-hold): "row: link stall copy=<c> tick=<t> ms=<ms> frame=<f>" and "row: link stall over copy=<c>
// tick=<t>", "row: link cable out copy=<c> tick=<t> ms=<ms> frame=<f>"; the lockstep's hold as made (link::SetTold): "row: link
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
#include "coop/sync-items/things.hpp"
#include "coop/sync-world/words.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/testhooks/gap_waits.hpp"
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
constexpr long long kFirstTicks = 10; // the ticks whose gaps are said each (s7-link-start)

// LOCAL, lifetime: process. The row's own bookkeeping: what it read of its environment and what it said last.
struct LinkRow {
    bool        configured = false;
    int         copies = 0; // DC2_LINK_ROW
    int         delay = coop::session::kDefaultDelay;
    std::uint32_t peer[coop::kMaxPlayers] = {}; // DC2_LINK_PEER: copy c's IPv4 at [c - 1] (0: this PC, loopback)
    int         desync_copy = 0;
    long long   desync_frame = -1;
    bool        planted = false;
    bool        opened = false;
    bool        desync_said = false;
    long long   frame_said = -1;
    std::uint64_t total_said = 0; // (with frame_said: a frame played again after a state was put has a line of its own)
    int         slow_copy = 0;      // DC2_ROW_LOAD_SLOW
    long long   slow_ms = 0;
    bool        slowed = false;
    bool        paced = false;      // DC2_ROW_PACED
    long long   gap_say = 50;       // DC2_ROW_GAP_SAY
    int         late_copy = 0;      // DC2_ROW_OPEN_LATE
    long long   late_ms = 0;
    bool        meet = true;        // DC2_ROW_MEET
    int         made_late_copy = 0; // DC2_ROW_MOMENT_LATE
    long long   made_late_ms = 0;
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
    long long   quit_lost_ms = 0;   // DC2_ROW_QUIT_LOST
    long long   quit_tick = -1;
    long long   quit_said = -1;     // ... its ticks after the answer (said+<n>)
    bool        quit_at_frame = false; // ... its tick the group's frame (f<frame>)
    int         quit_game_copy = 0; // DC2_ROW_QUIT_GAME
    long long   quit_game_tick = -1;
    bool        quit_game_done = false;
    std::string notice_said;        // the word on screen as last said (empty: none)
    double      notice_ms = 0;      // the word last drawn: how long it had been on screen, and its fade
    float       notice_fade = 0;
    long        notice_frames = 0;  // the view's count of frames it drew a word in, as last read
    int         ending_said = 0;
    bool        title_said = false;
    bool        quit_at_offer = false; // ... <c>:offer
    bool        join_late = false;  // DC2_LINK_JOIN_LATE
    bool        late_seat = false;  // DC2_LINK_LATE_SEAT
    bool        way_taken = false;  // DC2_ROW_WAY_TAKEN
    bool        seated = false;     // ... its friend seated
    std::string seat_waits;         // ... the reason last said
    std::set<std::string> world_map_taken; // ... its ways of one copy alone that were taken
    long long   world_map_next = -1; // DC2_ROW_WORLD_MAP: the group's next frame at the last look
    int         back_copy = 0;      // DC2_ROW_LEAVE_BACK
    int         close_copy = 0;     // DC2_ROW_CLOSE
    long long   close_tick = -1;
    bool        closed_said = false;
    long long   back_tick = -1;
    int         restart_copy = 0;   // DC2_ROW_RESTART
    long long   restart_tick = -1;
    bool        reopened = false;   // either, done
    bool        arrives = false;    // the next Open's: Start::arrives
    int         port = 0;           // the port its link opened on (either's second open takes it again: its address)
    int         die_copy = 0;       // DC2_ROW_DIE
    long long   die_tick = -1;
    long long   die_said = -1;      // ... its ticks after the answer (said+<n>)
    int         exit_slow_copy = 0; // DC2_ROW_EXIT_SLOW
    long long   exit_slow_ms = 0;
    int         catchup_copy = 0;   // DC2_ROW_CATCHUP
    int         catchup_ms = 0;
    long long   catchup_frames = -1; // the frames slowed in the catch-up now (-1: in none)
    std::chrono::steady_clock::time_point catchup_from{}, catchup_last{}; // its first slowed frame's end, its newest's
    int         slow_link_ms = 0;   // DC2_LINK_SLOW
    int         shape_loss = 0, shape_ms = 0, shape_jitter = 0; // DC2_ROW_LINK_SHAPE
    int         lag_copy = 0;       // DC2_ROW_LAG
    long long   lag_tick = -1;
    int         lag_ms = 0;
    bool        lagged = false;
    int         rate_copy = 0;      // DC2_ROW_RATE
    long long   rate_tick = -1;
    int         rate_kbit = 0;
    long long   rate_until = 0; // (0: for good)
    bool        rated = false;
    struct Cable {
        int       copy = 0;
        long long tick = -1;
        long long ms = 0;
        bool      sends_only = false;
        bool      coming_back = false; // goes between its return's state put and its arrival over, not while it is with its group
        int       wait = -1;           // RowWaitRead's: no tick till its line came (kWaiting)
    };
    static constexpr long long kWaiting = 1LL << 60;
    Cable       cables[4];          // DC2_ROW_CABLE, in their order
    Cable       stalls[4];          // DC2_ROW_STALL, in their order
    int         stalls_done = 0;
    Cable       crash;              // DC2_ROW_CRASH
    bool        crashed = false;
    int         word_copy = 0;      // DC2_ROW_WORD_FRAMES
    long long   word_frames = 0;
    int         window_copy = 0;    // DC2_ROW_WINDOW_CLOSE
    long long   window_ms = 0;
    int         cables_done = 0;
    int         parted_copy = 0;    // DC2_ROW_PARTED
    int         words_wait_copy = 0; // DC2_ROW_WORDS_WAIT
    int         offer_at_read = 0;     // DC2_ROW_OFFER_AT_READ: the stretches left
    bool        event_reads = false;   // ... and whether an own event's files are under way, as last said
    int         parted_map = 0;
    int         parted_bit = 0;
    int         parted_item = 0;
    int         parted_spent = 0; // (0: none)
    int         parted_both = 0;  // (0: none)
    int         parted_use = 0;   // (the other group's frame)
    int         parted_after = 0; // (frames after its first cut off it opens the chest)
    long long   parted_cut = -1;  // (its first frame cut off)
    bool        parted_used = false;
    bool        parted_done = false;
    std::string parted_said;
    int         kept_copy = 0; // DC2_ROW_KEPT
    int         kept_map = 0;
    int         kept_bits[3] = {}; // the cut copy's chest, the other's, and the one both open
    int         kept_item = 0;
    int         kept_keys[2] = {};
    int         kept_counted = 0;
    long long   kept_from = 0; // (no hold before this frame counts: an arrival's)
    bool        kept_done = false;
    std::string kept_said;
    long long   culture_frame = 0; // DC2_ROW_CULTURE
    int         culture_wanted = 0;
    std::string culture_said;
    int         build_copy = 0;     // DC2_ROW_BUILD
    int         build_part = 0;
    int         build_held = 0;
    int         build_upper = 0;
    int         build_old = 0;      // ... its part put down before the parting (sync-items RowOld)
    bool        build_window = false; // ... the parting went on at the last frame
    bool        build_over = false;   // ... its end is said
    bool        build_moves = false; // ... with ":moves"
    bool        build_plain = false; // ... with ":plain"
    bool        build_photos = false; // ... with ":photos"
    bool        build_fish = false;   // ... with ":fish"
    std::string things_said;
    long long   aquarium_next = -1; // DC2_ROW_AQUARIUM: the same
    std::string aquarium_own_said;   // DC2_ROW_AQUARIUM_OWN: the last line
    long long   album_next = -1; // DC2_ROW_ALBUM: the group's frame last looked at
    int         freeze_copy = 0;    // DC2_ROW_FREEZE
    long long   freeze_tick = -1;
    long long   freeze_ms = 0;
    bool        frozen = false;
    int         stall_ask_copy = 0; // DC2_ROW_STALL_ASK
    long long   stall_ask_ms = 0;
    bool        sleep_probe = false; // DC2_ROW_SLEEP_PROBE
    bool        slept = false;
    bool        stalled_ask = false;
    long long   cable_back_ms = -1; // when this copy's last cable is in again (Endpoint::NowMs)
    long long   cable_parts = -1;   // DC2_ROW_CABLE_FRAMES
    long long   cable_holds = -1;
    int         turn_copy = 0;      // DC2_ROW_CAMERA_TURN
    long long   turn_tick = -1;
    bool        turned_said = false;
    float       turned_ref[4] = {}; // the look-at point it set (kept: set again only when the game moved it)
    int         join_copy = 0;      // DC2_LINK_JOIN
    int         own_options = 0;    // DC2_ROW_OWN_OPTIONS
    std::string options_said;       // the save's options as last said
    long long   offers_said = 0;
    int         fields = -1;        // DC2_LINK_FIELDS (-1: not read yet)
    bool        part_read = false;  // DC2_ROW_PART, read
    char        part[32] = {};
    long long   part_from = -1;
    long long   part_to = -1;
    long long   anchors_said = 0;
    bool        arrived_said = false;
    bool        arriving_said = false;
    int         gone_said[coop::kMaxPlayers] = {}; // (1 said gone, 2 said left)
    long long   screen_out = -1;    // DC2_ROW_SCREEN_FADE
    long long   screen_in = -1;
    int         screen_frames = 0;
    bool        screen_out_done = false;
    bool        screen_in_done = false;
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
