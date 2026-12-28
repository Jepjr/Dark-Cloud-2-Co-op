// players_row.cpp: two pads in one copy, for the players rows (plan.md stage 6 exit; debug\test\tests\test_players.py). Jep,
// 2026-12-08. Until the lobby (stage 7) seats players, DC2_LOCAL_PLAYERS=<n> seats players 1 to n on this PC's pads 1 to n at the
// copy's start; their bodies load at each place's start; each joins the place (its passes start; player 1 first, as the game's
// own body) at the moment's tick on a copy loading a saved moment (so the moment's replay is the plain game's), else 60 frames
// into the place; with DC2_LOCAL_JOIN=place at the place's first frame (the replay then runs through co-op's passes). Row lines go to
// DC2_ROW_LOG: "row: player <n> joined hero=<chr>", every 10th frame after "row: player <n> tick=<t> at x y z status=<s>
// prog=<p> motion=<m>" (t: the row's tick on a moment, else the frame; m: the FNV-1a hash of the body's motion name, a swing's
// motion is one the body never showed walking or standing),
// and with DC2_SWAP_CHECK=1 every 60th "row: swap checks=.. faults=.. pure=.. pure_faults=.. roles=.. fields=.. first=..".
// The world rows (debug\test\tests\test_world.py; stage 6 tasks 6-7): a player's line ends " hp=<h> money=<m>"; on a floor every
// 10th tick each live monster says "row: monster <i> tick=<t> at x z target=<n> dist=<d>,<d>,..." (n: the player it goes after,
// 0 none; a distance per player row, -1 with no body). A row's own setup, by row tick: DC2_ROW_PLACE="<tick>:<player>:<dist>;..."
// stands the player <dist> from the row's monster (the live one nearest the first player placed) on the line toward where
// the player stood ("row: placed player <n> tick=<t> dist=<d> monster=<i>"); DC2_ROW_DROP="<tick>:<player>:<amount>" drops a
// coin of that amount where the player stands, by the game's own CPullItem::SetItem ("row: dropped money=<a> at player <n>").
// DC2_ROW_DEBUG_OFF="<tick>": from that tick the retail debug mode's flag (DebugFlag) is 0, as in a player's game: a moment reached by
// the debug menu keeps it on, and the game's defeat then gives life back on the spot (dungeon.luau run_defeat_sequence's debug
// branch) ("row: debug off tick=<t>").
// DC2_ROW_HP="<tick>:<player>:<rate>" sets the player's hero's life to that rate of its most by the game's own SetHpRate, with
// its actor in ("row: life player <n> tick=<t> hp=<h>"): 0 is its fall (test_downs.py), above 0 what a powder gives back.
// DC2_ROW_HP_ONCE=1: one whose player is not here at its tick is let go, not kept until that player is back (test_boss_return.py).
// DC2_ROW_HP_WAY: the same from that tick on, at the first frame an item is on its way between two bags (test_revive_afar.py).
// DC2_ROW_HIT="<tick>:<player>:<kind>": one of the game's own attacks, 20 strong, at the player's body for 3 ticks (1 a middling one, 2 one that
// ignores a block, 3 one that ignores it and throws, 0 none, only the lines); from 5 ticks before it to 40 after, each tick
// "row: guard <n> tick=<t> prog=<p> flag=<g> life=<l> shield=<shields of light up in the floor, whoever's> reels=<1 its stagger motion, 2 its throw, 0 neither>
// pose=<1 in its model's own block motion> strikes=<effects its own strikes made> fx=<every form's effects> form=<those its own form made>".
// DC2_ROW_GROWN="<tick>:<player>:0": the weapon in the hero's hand gets the attack and attributes the first weapon it builds up into asks, on every
// copy (no saved moment holds one the game lets build up): "row: grown player <n> tick=<t> item=<i> into=<i>".
// DC2_ROW_FORM_EFFECT="<tick>:<player>:<monster>": a Himarra's goo is made in flight over the player, as another
// form's shot ("row: form effect tick=<t> ...").
// DC2_ROW_FORM_LIFE="<tick>:<player>:<rate>": the same for its monster form's badge ("row: form life player <n> tick=<t> badge=<b> hp=<h>").
// With DC2_ROW_HP, each time the game's loop changes, "row: loop tick=<t> loop=<PortLoopNo>" (LOOP_DUNGEON, LOOP_EDIT: a town, LOOP_MENU: the title).
// The own fade row (test_link.py; s7-own-fade): each tick a player's own menu is open on its copy, "row: own fade <n> tick=<t>
// world=<mode>/<end> own=<mode|none> moved=<n>" (the scene's fade, the world's, and the player's own: effectlist.hpp FadeMode,
// -1 out, 0 none, 1 in; none: its own fade has not begun; moved: the parts since its menu opened that faded or stepped its
// own, as a page's FadeIn(1) and its step, begun and ended in one frame).
// The menu rows (test_menu.py): "row: menu <n> tick=<t>" and "row: pause <n> tick=<t>" while the player's own is open here,
// every 10th tick, and "row: menu <n> shut tick=<t> reload=<0|1>" on the tick it shuts (whether its close asks the world to
// reload the hero's model: the close's etc flag, PlayerOwnRow.fishing.reload); each tick it is open, "row: menu storage <n>
// tick=<t> own=<1|0|-1> chr=<c>": the menu's arguments hold the storage of its player's body (1), another's (0), none to
// compare (-1), and c the hero they show (MenuArg.active_chara_no, MenuMainInit's: the player's own is its "row: form" chr);
// in a town "row: clock tick=<t> time=<h>" (the scene's time), on a floor "row: map tick=<t> size=<n>" (the save's map size).
// The menu work rows (test_link.py; s7-menu-workbuf): with DC2_ROW_MENU_WORK=1, each tick this copy's own menu is open, "row:
// menu work <n> tick=<t> own=<0|1> apart=<0|1> world=<w> manual=<m>" (its stack a block of its own; outside the place's read
// buffer; the world's frames beside it that changed its bytes; the manual's movie topics it started, view OwnMenuWorkNow) and "row: menu bodies <n> tick=<t> kept=<k> of=<m>" (of
// the m bodies of the place whose storage is known, k hold the quadwords their storage held on the tick the menu opened).
// With it too, every tick on every copy, "row: music tick=<t> load=<l> play=<p> pause=<0|1> movie=<0|1>" (s7-own-menu-music):
// the world's music as the step holds it (the main scene's music: its loaded pack and its song; on a floor the battle-music
// pause bit) and whether this copy's mixer plays a movie's sound (its movie port's stream, MovieStartAudio), then " vol=<v>
// heard=<s> played=<p>" (s7-sound-owner: the scene's music volume, the world's; the scale this copy plays the music at, view
// HeardMusicScale; the volume its mixer plays the music's port at, 256 whole, view PlayedMusicVolume) and " bank=<v>" (the volume this
// copy's own sound bank has the music's first song at, 0: the bank is not to be read): MusicLine. With it,
// each tick after a player's passes played menu sounds, "row: pass sound <n> tick=<t> played=<p> left=<l> se=<last>" (how
// many this copy played and left out, view PassSoundsOf).
// The menu pace rows (test_menu_pace.py): each press a world step took, "row: took <n> tick=<t> w=<steps> down=<hex>".
// The outside pad row (test_players.py): "row: pad outside tick=<t> holder=<n> port=<b> own=<b> seat=<b>" (hex buttons: the
// game's first pad port at the frame's end, the holder's PlayerInput, the holder's seat's own read) while a player holds.
// The bag rows (debug\test\tests\test_userdata.py; stage 6 task 9): every 10th tick each joined player says "row: bag <n>
// tick=<t> gilda=<g> places=<k> count=<c> profile=<name>" (c: how many of item DC2_ROW_ITEM its board holds) and, with
// DC2_ROW_ITEM, "row: active <n> tick=<t> chr=<c> item=<i> num=<k>" (its hero's first active-item place); DC2_ROW_DROP_ITEM=
// "<tick>:<player>:<item>" drops that item where the player stands ("row: dropped item=<i> at player <n>"); DC2_ROW_SAVE=<tick>
// writes the game's own save document to this copy's saves (SaveSlotWriteAutosave: "row: saved tick=<t> ok=<0|1>") and
// DC2_ROW_LOAD=<tick> loads it back into the running game (CMemoryCardManager::LoadFromMc: "row: loaded tick=<t> ok=<0|1>").
// The save rows (s6-bags-save): DC2_ROW_SAVES="<tick>:<kind>:0;..." runs the game's own save routines, kind 1 the running
// game's document to the autosave (as DC2_ROW_SAVE), 2 the same while the autosave's file is held open (the game's write
// fails), 3 SaveSlotRecordFloorEntry (the floor's entry is taken), 4 the floor autosave (SaveSlotWriteAutosave(LOOP_DUNGEON)),
// 5 CMemoryCardManager::SaveToMc as a new save (its third number, when not 0: on that copy alone), 6 the same with the free slot taken by another save while the loop scans
// (through the game's own SaveSlotSetImportHook: "row: slot taken file=<name>", after it "row: taken bags=<same|changed>"),
// 7 a hard link to the autosave's bags file, 8 that link read and removed ("row: bags link counter=<c> size=<n>"), 9 that link
// put back as the autosave's bags file, as a crash between the save's rename and its bags file's leaves it: the save the
// newer, its bags file the save before's ("row: bags put back counter=<c> size=<n>"; s7-join-edges), 10 the autosave's bags file cut
// two bytes short ("row: bags cut counter=<c> size=<n>"), 11 that file made one of before the world's key items had a list, with
// DC2_ROW_OLD_BAG="<item>:<n>;..." in its first bag besides ("row: bags older counter=<c> size=<n>"), 12 nothing saved: "row: image
// item=<DC2_ROW_ITEM> count=<n> worn=<w>": how many the autosave holds, on its board and both heroes, w of them on a hero, 13 nothing saved:
// Monica joins the story's party, as its script does it (a player who plays her is lent nobody then; s9-key-items). Each save
// says "row: saved tick=<t> ok=<0|1> kind=<k> file=<name> counter=<c> size=<n>" (the bags file beside it: its counter and
// size, -1 with none), then "row: save took us=<n> kind=<k>", the game's thread's time in it. DC2_ROW_LOAD_MENU=1 makes DC2_ROW_LOAD load the last SaveToMc save, not the autosave. Kinds 14 to 20 are the
// aquarium's (players_lines.ipp AquariumAct; s10-aquarium-setting), 21 and 26 the bags file made one of 4 or 5 (players_bags.ipp BagsBefore; s10-items-away); 22 to 24 are at the world's frame, not the copy's tick, so linked copies do
// them alike (s10-items-pages): 22 the autosave as soon as an item is on its way between two players, 23 the same and it is loaded at once,
// 24 the autosave loaded, 25 the autosave written again but its bags file the one from before (7, 1 and 9 in one). And DC2_ROW_AQUARIUMS=1 says "row: aquariums tick=<t> own= shared=
// p<n>=" every 10th tick.
// DC2_ROW_PROFILES="<tick>:<name1>,<name2>,..." names the seats' profiles again at that tick, as a lobby's Start names them
// (players NameProfiles; "row: profiles named tick=<t> <names>"). A player back by DC2_ROW_RETURN says its bag line while it
// has no body too (its body comes at that frame's end, or after the scene that plays: players LoadJoinersBody).
// The HUD rows (debug\test\tests\test_hud.py; stage 6 task 8): DC2_VIEW_PLAYER=<n> makes player n the one this copy draws
// (view\view.hpp SetViewChoice; this copy's own setting); every 10th tick the view says "row: hud <n> tick=<t> hero=<chr>
// hp=<h>/<max> draws=<d> notice="<line>"" (what the game's HUD block showed, as the globals held it while it ran; d: HUD
// draws so far); on a floor every 10th tick "row: map tick=<t> revealed=<cells>" (the floor map's revealed cells).
// The photo row (debug\test\tests\test_photo.py): DC2_ROW_ACTIVE_ITEM="<tick>:<player>:<item>" puts that item in the
// player's hero's active place (the game's own CopyGameData; "row: active item=<i> for player <n> tick=<t>");
// DC2_ROW_VIEW="<tick>:<player>:0" makes that player the one this copy draws from that tick ("row: view <n> tick=<t>");
// every tick a player's camera item is up "row: photo <n> tick=<t> mode=<m> shutter=<c> shown=<c> pictures=<k>" (the
// game's TakePhotoMode, ShutterAnmCnt and ShowTakePhotoCnt as the player holds them; k: the album's places in use), and
// every 10th tick "row: view guard runs=<r> faults=<f> first=<field>" (players.hpp ViewWrites).
// The roster rows (debug\test\tests\test_roster.py): DC2_LOCAL_ORDER="2,1" is the order the seated players come in (the
// Roster's TakeIn, each taking the game's hero if it is free, else the first free one; unset: by number);
// DC2_LOCAL_PLAYERS_COPY="<copy>:<n>" seats n players on the copy whose row log is in folder <copy> (a row whose copies
// differ in who plays); DC2_ROW_LEAVE="<tick>:<player>:<said it quit 0|1>" is the Roster's Leave for the player at that row
// tick ("row: left <n> tick=<t> refusal=<r>") and DC2_ROW_RETURN="<tick>:<player>:0" its TakeIn again, on its old seat
// ("row: returned <n> tick=<t> refusal=<r>"). Every 10th tick each player not out says "row: roster <n> tick=<t>
// state=<in|gone> quit=<0|1> hero=<chr> member=<0|1>", each gone player "row: held <n> tick=<t> left=<what its records still
// hold, or ->", and each player in "row: sum <n> tick=<t> <part>=<hex> ..." (the checksum's per-player parts).
// DC2_ROW_FIELDS=1: every 100th tick each player in also says "row: fields <n> tick=<t> [<field>]=<hex> ..." (the part "swap"
// field by field: the field two copies differ in).
// The party rows (debug\test\tests\test_party_rows.py; mockup 5): every 10th tick, for each row the last frame drew, "row:
// party view=<v> player=<n> tick=<t> frames=<f> face=<chr>@x,y,w,h name="<text>"@x,y,w,h life=<hp>/<max>@x,y,w,h
// place="<text>"@x,y,w,h" (boxes in the HUD's own places; w 0: not drawn) and on a floor "row: arrows view=<v> tick=<t>
// frames=<f> players=<n,n,..>" (whose arrows the map showed); with no row to draw "row: party-none tick=<t> asked=<n>" (the
// game's HUD asked for the rows n frames). DC2_ROW_PARTY_PLACE="<player>:<town|dungeon>:<map>;..." is the
// test's word for where a player is (view\view.hpp SetPartyPlaceChoice: one copy holds every player in one place).
// The exit rows (debug\\test\\tests\\test_exit.py; plan.md stage 6 Tests): a monster's line ends " life=<l>/<max>"; every 10th
// tick each joined player says "row: form <n> tick=<t> chr=<c>" (the character the game shows it as: its own active_chr_no);
// DC2_ROW_FACE="<tick>:<player>:0;..." turns the player to the row's monster ("row: faced player <n> tick=<t> monster=<i>");
// DC2_ROW_RIDEPOD="<tick>:<player>:0" (1: it gets in as it first plays on a floor) gives the player the Ridepod by the game's own pickup of its core (GetItemNotOver: the four
// first parts fitted, the Ridepod in the party), its energy full if it has none, and ends the retail debug mode the floor's
// moment was made in (there R3 is the debug menu's key, in a player's game the Ridepod's): "row: ridepod given tick=<t>
// party=<hex> energy=<e> parts=<arm>,<body>,<pack>,<leg>". The change itself is the row's R3 on the player's pad, by the
// game's own routines.
// DC2_ROW_RIDEPOD_VOICE=<percent> beside it fits the voice unit the shop sells (SetVoiceUnit) and leaves the Ridepod that much of its
// energy; then, each time one changes, "row: robovoice <n> tick=<t> frame=<f> status=<s> no=<line>" for each player in: its voice as the
// game has it (ROBO_VOICE_STATUS: 0 off, 4 playing, 5 waiting), f the link's next frame.
// The transform row (test_link.py; s7-own-transform): DC2_ROW_BADGE="<tick>:<player>:<badge>" gives the player Monica's
// monster transformation with that badge, as the game's gcMONSTER tag does (config_loaders.cpp AddMonsters: the form joins the
// party, the Badge Box in the player's own bag by the game's pickup, the badge enabled by the game's CMonsterBox::EnableChange)
// with the form's change allowed (EnableCharaChange) and every badge's life full (the game's AllCure): "row: badge given
// tick=<t> badge=<b> monster=<m> party=<hex>". The form line says the player's own monster number too (its monster_id as the
// player holds it): "row: form <n> tick=<t> chr=<c> monster=<m>". DC2_ROW_BADGE_CHOSEN=1: that form is the one the player last
// chose, given in a town too.
// The class change row (test_link.py; s7-own-badge-class): DC2_ROW_BADGE_CLASS="<class>:<level>:<item>" makes that badge's
// class the form of its row at that class, as the game's gcMONSTER tag sets a badge's class (config_loaders.cpp AddMonsters'
// three lines), and its level that level, as the Monster Transform page's debug key grows it (the absorb gauge filled, the
// game's LevelUp, once a level); each tenth tick it says the badge and the player's bag: "row: badge <n> tick=<t> class=<c>
// monster=<m> level=<l> drops=<d> item=<i>" (d: the bag's monster drops, the class change's reward; i: the item's count).
// The options rows (debug\test\tests\test_options.py; s7-options): DC2_ROW_EYE_REVERSE="<tick>:<player>:<0|1>" sets
// the player's own eye_reverse (players PlayerOptions: what its seat's own options menu sets; "row: own eye_reverse <n>
// tick=<t> value=<v>"); DC2_ROW_COPY_OPTIONS="<copy>:<tick>:<fast_time>:<message_speed>" writes them into that copy's save, as a
// joiner's own save holds them, with no menu of the leader's ("row: copy options tick=<t> fast=<f> message=<m>"), and every copy
// says each tick "row: save tick=<t> so=<h>" (its save's bytes but its options, each player's own, and the photos' image
// pointers, as moment.cpp's s= leaves them out: two copies' saves compared though their own options differ). Every 10th
// tick "row: options tick=<t> fast=<f> message=<m> eye=<e>" (the save's options between passes), and a player in its
// first-person view says "row: eye <n> tick=<t> pitch=<a>" (its viewAngleV__2 on a floor, its eye tilt in a town).
// The event taker rows (test_players.py; s8-event-taker): DC2_ROW_PLACE_CHEST="<tick>:<player>:0" stands the player by the
// floor's unopened chest farthest from every live monster ("row: chest <i> at <x> <z> clear=<d>" for each looked at,
// then "row: placed player <n> at chest <i> tick=<t> clear=<d>"; "row: placed nobody (no chest clear of monsters)");
// DC2_ROW_PLACE_TALK="<tick>:<player>:0" stands it by the town's first villager whose talk area is its own spot ("row: placed
// player <n> at villager slot=<s> tick=<t> range=<r>"; "row: placed nobody (no villager to talk to)"); value -1: by the first such one of the outer part of Palm Brinks in map slot 1.
// The one-copy fault rows (test_one_copy.py): DC2_ROW_PLACE_EXIT="<tick>:<player>:0" stands the player at the floor's exit door
// (value 1: its key in already; value 2: not in, whatever it was, as on a floor whose gate nobody opened; in a town the value is an exit's event, m01's 510, and the player stands on its point, 510.06 60 nearer the middle;
// ("row: placed player <n> at exit part=<i> at <x> <y> <z> flag=<f> tick=<t>"), "row: event menu tick=<t> open=<0|1>" ("words=<n>": the message the save screen shows) as an event's
// menu there opens and is over; DC2_ROW_PLACE_TALK="<tick>:<player>:<distance>" stands it that far from the first villager who
// poses for a photo, facing it, and every tick each posing villager says "row: pose tick=<t> slot=<s> step=<e> faces=<angle>".
// The key items' rows (test_key_items.py): DC2_ROW_FILL="<tick>:<player>:<k>" fills the player's board but k places, below 0: frees so many ("row: filled player
// <n> tick=<t>"); DC2_ROW_FIND="<tick>:<player>:<item>" gives it the item by the game's own GetItem ("row: found player <n> item=<i>
// tick=<t> fit=<how many went into the board's own places>"); with either, "row: keys <n> tick=<t> holds=<c> over=<o>" as how many of DC2_ROW_ITEM a board holds changes (o: in the
// overflow places). DC2_ROW_FIND_ON_WAY="<flier>:<player>:<item>" gives it while an item the flier's own menu moves is on its way to a
// place of the flier's board; DC2_ROW_FIND_ON_ACTS, the same form: just before the flier's menu's acts run that name a bag's place that menu saw free; DC2_ROW_FLIGHT="<frame>:<player>:<item>" leaves the item on its way to the player's first free place, as a menu ended from outside
// does (test_items_pages.py), item 0: it lands; DC2_ROW_FIND_ON_LEAVE="0:<player>:<item>" in the step a way out is asked. DC2_ROW_KEY_LIST=1: once "row: key item <i> kind=<k> most=<m> stack=<s> discard=<the page lets it be thrown
// away> has=<how many the world has> name=<n>" an item, and "row: key world tick=<t> list=<item>:<n>,... <player>=<item>:<n>,..." as it changes.
// The fishing rod in any hero's hands (test_fishing_rod.py): DC2_ROW_ROD="<tick>:<player>:<item>" gives the player the item as DC2_ROW_FIND does,
// in the bag's place after its Fishing Rod (a second setup's after the first's); DC2_ROW_FISH_END="<steps>" ends a fishing that has run so many of
// the world's steps by the game's own way out; "row: rod <n> tick=<t> melee=<Max's>,<Monica's> bait=<item>x<n> bag=<place>:<item>x<n>,..." as it changes.
// DC2_ROW_ROD_POINTS="<tick>:<player>:<points>" (test_rod_points.py) gives the player's Fishing Rod, on or in its bag, so many points by the game's own
// AddFusionPoint, as a catch does; "row: rodpoints <n> tick=<t> rods=<b<place> or m<hero>>:<points>/<its five parameters>;..." as they change.
// DC2_ROW_SPECTRUM="<tick>:<player>:<place>" and DC2_ROW_WORKS=1 (test_menu_writes.py): players_works.ipp.
// The Georama house (s9-part-house): DC2_ROW_HOUSE="<tick>:<player>:<villager or 0>" puts a villagers' house into a Georama town
// and the player at its door, on every copy: "row: house id=<part's id> part=<slot> at <x> <z> door=<x> <y> <z> target=<map>
// player <n> tick=<t>"; "row: house nowhere (<why>)".
// The own editor (test_georama_own.py; s9-georama-own): DC2_ROW_EDITOR="<tick>:<player>:0;<tick>:<player>:<held>" at the first stands the player
// where a Georama town has room for a house's part ("row: editor room=<0|1> part=<id> at=<x>,<z> player <n> tick=<t>"), at the second gives
// its open editor the parts menu's answer for that part, <held> of it held ("row: editor answer part=<id> left=<n> player <n> tick=<t>"); and
// with <held> below 0 that part alone is held, so many of it, and no answer is given: the row opens the menu ("row: editor holds part=<id> left=<n> ...");
// with <held> 0.5 the town has trees put down till one more meets a request, and that tree is the part ("row: editor near part=<id, 0 none> ..."), said from there on
// as it changes: "row: editor requests met=<those met, or none> event=<the place's event that runs, 0 none> tick=<t>" (test_georama_builder_quits);
// "row: editor builds=<0|1 a player> town=<the town's loop mode> stand=<n> held=<n> at=<x>,<y>,<z>/... tick=<t>" as it changes.
// DC2_ROW_TOWN_PARTS=1 (test_town_again.py): "row: town parts town=<n> stand=<parts there> twice=<those on another's place> record=<the save's> tick=<t>",
// and before the first "row: town memory arena=<address>", the town mode's own memory.
// DC2_ROW_TOWNSFOLK="<tick>:1:0" (s9-georama-walkers-hands): "row: townsfolk town=<Georama town> most=<who ever stand there at once> walkers=<of them
// with a walk in their route> tick=<t>", a line a town, as the game's own schedule has them at every progress, by day and night.
// The support character rows (test_support.py): DC2_ROW_SUPPORT, DC2_ROW_GAUGE, DC2_ROW_WEAR, DC2_ROW_NPC_HOURS, DC2_ROW_LEVEL: players_support.ipp.
// The blink row (test_faces.py): DC2_ROW_EYES=1: players_lines.ipp EyeLines.
// The fisher's row (test_fishing_body.py): DC2_ROW_FISH="<tick>:<player>:0", DC2_ROW_FISH_SHOTS=1, DC2_ROW_FISH_HELD=<player>,
// DC2_ROW_FISH_SECOND=<player>: players_fish.ipp.
// The story door rows (test_story_doors.py; s9-story-doors): DC2_ROW_STORY="<tick>:<flag>:<value>;..." sets the save's story flags by the
// game's own call (a script's set_save_flag), on every copy: "row: story flag=<f> value=<v> was=<w> tick=<t>"; and says each tick "row: story
// tick=<t> map=<m> event=<n> <flag>=<v> ... fade=<the screen's cover> music=<its share> hidden=<characters not shown>". DC2_ROW_DOOR=
// "<tick>:<player>:<map number>" stands the player at the place's own door to that map ("row: door target=<name> map=<no> at <x> <y> <z>
// event=<n> player <n> tick=<t>"; "row: door nowhere ...", after one "row: door seen ..." line for each door there is). DC2_ROW_DOOR_TAKEN=1:
// from there the link counts everyone here as taken in, as in a session, so a town loaded again after the door seats them (s10-part-given).
// The ending rows (test_ending.py; s10-ending): DC2_ROW_ENDING: players_ending.ipp EndingLines.
// DC2_ROW_CLOCK="<tick>:1:<hour>" sets the world's clock (the save's hour), on every copy: "row: clock set=<hour> tick=<t>" (s10-time-of-day).
// DC2_ROW_EVENT="<tick>:<player>:<event>" has the player set off that event of the town's script, as a talk or a spot does: the game's
// own CScene::RunEvent in its own pass, on every copy ("row: event asked=<n> player <n> tick=<t>"); DC2_ROW_SCRIPT="<map name>" first
// loads that map's script into the place the player is in (the game's own LoadScript): its events stand in for the town's;
// DC2_ROW_SCRIPT_FROM="<tick>": for the events set from that tick on alone. In a town and on a floor alike;
// on a floor it waits until no event runs. DC2_ROW_EVENT_ASIDE=1: each waits until a menu's Spectrumise has set an item aside.
// DC2_ROW_FIND_ASIDE=1: so does each of DC2_ROW_FIND. DC2_ROW_FILL_ALL=1: DC2_ROW_FILL's fish take the places beyond the bag's own too.
// "row: menu holds <n> hand=<item> way=<item> aside=<item> tick=<t>" (test_menu_ended_hand.py): what the player's own menu has off its bag, when it changes.
// DC2_ROW_ACT_ROOM=<n>: a player's own row holds n acts of its menu at most (test_own_sort.py).
// DC2_ROW_BAG="<tick>:<player>:<place>:<item>*<n>,..." (test_own_sort.py): the bag emptied, then those piles ("row: bag put player <n> tick=<t>").
// DC2_ROW_BAG_ORDER=<n> (test_bag_full_sort.py): "row: bag order <n> frame=<f> first=<the first 8 places' items> all=<a sum of every place's>", when it changes.
// Player 0: nobody's, as a scene a place or a boss's end starts by itself (asked outside every pass, where player 1 is).
// DC2_ROW_AHEAD="<map name> ..." asks every event of those maps' scripts ahead at tick 30 ("row: ahead script=<map> event=<n>
// persons=<bits> us=<n>", a scene of a hero's or 5 ms and over; "row: ahead over script=<map> events=<n> most_us=<n>").
// DC2_ROW_FLOOR_MAP="<tick>:<player>:<floor>" (test_floors_apart.py) closes that player's floor map on that floor (0: the town) on every
// copy's step, as the act its menu's close sends (view menu.cpp CoopSeamMenuMove): "row: floor map player <n> floor=<f> tick=<t>".
// DC2_ROW_SEAL="<tick>:<player>:<seal>" (test_sealed_floor.py; s10-sealed-floors): each floor loaded from that tick on is sealed (1: for Max, 2: for
// Monica), as its table's own number has it, read by the game as it starts the floor; Monica is in the party
// and the player gets a Seal-Breaking Scroll, in its bag's first place, the frame after the first such load. "row: seal tick=<t> status=<s> field=<0|1>" when it changes.
// DC2_ROW_CALLS_ANEW="<tick>:<player>:0" (test_limited_floor.py) that player's calls to other places start from number 1 again, as when it left
// the session and is back (players story_call.hpp ResetPlayer): "row: calls anew player=<n> tick=<t>".
// DC2_ROW_KEEPER_GONE=1 (test_limited_floor.py) the player who said swap to a floor's call leaves the session on this copy in the frame its yes is
// taken, before the trade it agreed to is asked, as when its Leave is heard with its word: "row: keeper gone player=<n> tick=<t>".
// DC2_ROW_GOER_GONE=1 (test_limited_floor.py) the player whose pick is held leaves the session on this copy, and 10 frames later its first call after it is
// back is heard, numbered as the one it left: "row: goer gone player=<n> tick=<t>", "row: goer back player=<n> tick=<t> call=<number> asks=<0|1>".
// DC2_ROW_CALLER_GONE="<asks|said>+<n>" (test_limited_floor.py) the player in another place who calls one of this copy's players to a floor is named gone on
// this copy n frames after its call is heard (asks) or answered (said), as when its game crashed there (roster.hpp Leave::elsewhere): "row: caller
// gone player=<n> tick=<t> refusal=<0: taken>".
// DC2_ROW_FLOOR_ID="<tick>:<dungeon from 0>:<floor>" sets the floor the save last stood on in that dungeon, on every copy: a save jumped
// into one dungeon has the same floor number in all ("row: floor of dungeon <d> is <f> tick=<t>").
// DC2_ROW_FLOORS_ASKED=1 (test_floors_apart.py; s9-floors-land) asks every floor of every dungeon at tick 30, twice, with the save's story
// flags as they are and all set (then every opening is asked to its end), and puts the save back: "row: floors asked dungeon=<n> set=<0|1>
// floors=<n> first_us=<all the first asks> most_us=<the longest one> again_us=<all the second asks> kept=<n>".
// Every 10th tick of a row with one of them: "row: story tick=<t> map=<name> event=<n> <flag>=<v>...".
// The read queue row (test_link.py; s7-own-menu-reads): DC2_ROW_PLACE_LOAD="<steps>:<player>:<0|1|2>" (2: on ground that sub map 14 alone has) stands the player on the town's
// load point of a sub map it has not loaded, where its walk streams that sub map ("row: placed player <n> at load sub=<s>
// tick=<t> now=<n>"), after the world's step <steps> since the row's start (a count the same on every copy: beside an own menu
// a copy's ticks run at the menu's pace), every 10th tick "row: sub map tick=<t> now=<n>" (the scene's sub map), and at each
// change of the town's background map load "row: sub map load step=<s> world=<steps since the row's start> tick=<t> file=<1: the scene holds a file of it>"
// (CScene::bg_load_step: the next step plus one, 0 when none loads), and each tick "row: body <n> tick=<t> at x y z". 1: on the player's own copy alone, 0: on every copy.
// The outer parts of Palm Brinks (test_part_each.py; s10-part-each): DC2_ROW_PART_WALK, DC2_ROW_PART_SHOTS (players_parts.ipp).
// The fixed camera row (test_link.py; s7-own-camera-fade): each tick a player's own fade runs outside a menu on this copy (a
// camera's cross-fade, view own_effects.cpp), "row: own fade left <n> tick=<t> world=<mode>/<end> own=<mode> alpha=<a>
// drawn=<d>" (d: the frames it was drawn over this copy's screen, DrawLeftFade).
// The random circle row (test_link.py; s7-event-12294): DC2_ROW_PLACE_CIRCLE="<tick>:<player>:0" stands the player on the
// floor's first random circle, one put by the game's own SetCircle where the player stands when the floor has none (on every
// copy, at the tick): "row: placed player <n> at circle <i> tick=<t> made=<0|1>"; "row: placed nobody (no circle)".
// The script fade row (test_link.py; s7-villager): DC2_ROW_FADE_TALK="<tick>:<player>:<speed>" fades that villager out at the
// tick by the game's own script command (set_character_visible(slot, 0, 1, speed): _SET_CHARA_SHOW from the event script's
// table, the town's event scene being its main scene), on every copy: "row: faded villager slot=<s> tick=<t> ok=<0|1>".
// Every tick the place has an event taker, or an event's loop ran since the last line, "row: event tick=<t> taker=<n> sub=<n>
// loops=<l> as=<n> slot=<n> once=<n>" (0: nobody; as: the player whose values the loop's last tick ran with; slot: the player whose
// body the scene's player slot named there; once: the most runs of one once routine in its taker's pass this frame, at most 1).
// The quick loadout row (test_players.py; s8-floor-keys): DC2_ROW_LOADOUT="<tick>:<player>:<item>" puts that item in the
// player's own bag by the game's own pickup (GetItemNotOver) on every copy and, on each copy that seats it, has the player's
// seat ask the panel's top slot with that item in it (PlayerOwnRow.loadout, as its panel would; over a link the asking copy's input carries it): "row:
// loadout asked <n> tick=<t> item=<i>". With it or DC2_ROW_DROP_ITEM, every 10th tick each joined player says "row: weapon
// <n> tick=<t> chr=<c> item=<i>" (the melee weapon its hero's own record holds).
// The hero loan rows (test_players.py; s8-hero-loan): DC2_ROW_LOAN=1 makes every 10th tick say "row: loan tick=<t> lent=<bits>
// party=<bits> change=<bits> monica=<sum> monica_equip=<item>,..." (the persons lent, the story's party_member and
// chara_change, an FNV-1a sum of Monica's own record as the game's record holds it, the item numbers of its five equip slots);
// "row: loaded" also says the loaded party and Monica's record's sum.
// The camera-placed effects row (test_link.py; s7-step-devread): DC2_ROW_SHOT="<tick>:<player>:<kind>" on every copy at the
// tick, at the player's body: kind 1 a grenade, 2 a laser shot (the game's own launcher slots, RocketLauncher / LaserGun, as
// actscript.cpp's ShotGrenadGun / ShotLaserGun set them, fired straight down from 40 above: their Step bursts on the floor
// and places its effect script 20 toward the camera), 3 the guard effect with its script (GuardEffectSet(scene, point, 1)),
// 4 the hit effect (HitEffectSet(scene, point, 0)), 5 nothing fired: the row's monster (DC2_ROW_PLACE's) has one life left, so the next hit
// is its death by the game's own way: "row: shot kind=<k> player=<n> tick=<t> base=<0|1>" (base: the effect
// script's base is loaded on the floor, so the effect is made) and " camera=x,y,z" (the active camera's eye there, this copy's).
// Each later tick to 40 on "row: shot effects tick=<t> n=<k>"
// (the world's effect list's length).
// With DC2_LOCAL_PLAYERS unset nothing here does anything.
#include "coop/testhooks/players_row.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/link/leave_release.hpp"
#include "coop/link/link.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/chase.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/ending_captions.hpp"
#include "coop/players/fish_body.hpp"
#include "coop/players/form_guard.hpp"
#include "coop/players/form_shot.hpp"
#include "coop/players/hero_effects.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/rod.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/monster_near.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/shop_acts.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/players/story_place.hpp"
#include "coop/players/support.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/trade.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/state_carry.hpp"
#include "coop/state/step_time.hpp"
#include "coop/sync-items/things.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/view/view.hpp"
#include "coop/sync-story/story_ready.hpp"

namespace {

constexpr int kJoinAfterFrames = 60; // a copy with no moment: frames into the place before the seated players join
constexpr int kEvery = 10;           // a position line every 10th frame
constexpr int kSwapEvery = 60;       // a swap line every 60th
// The game's own bar (dng_main.cpp's near): a chest opens nothing while the first monster's target is within this.
constexpr float kChestNear = 200.0f;

// LOCAL, lifetime: process. The test's local players and its log.
struct LocalRow {
    bool        configured = false;
    int         seated = 0;          // players 1..seated play from this PC's pads
    std::FILE  *log = stderr;
    coop::Place place = coop::Place::kNone;
    long long   place_frame = 0;     // the frame the place was first seen
    bool        joined[coop::kMaxPlayers]{};
    bool        menu_open[coop::kMaxPlayers]{}; // each player's own menu as the last tick found it ("row: menu <n> shut")
    bool        menu_work = false;   // DC2_ROW_MENU_WORK
    int         bodies_at_open[coop::kMaxPlayers]{}; // each body's storage's used quadwords when this copy's own menu opened (-1: none)
    bool        swap_check = false;
    bool        join_at_place = false; // DC2_LOCAL_JOIN=place
    struct Setup {
        long long tick = 0;
        int       player = 0; // its number
        float     value = 0.0f;
        bool      done = false;
        int       wait = -1; // RowWaitRead's: no tick till its line came (kWaiting)
    };
    static constexpr long long kWaiting = 1LL << 60;
    std::vector<Setup> places; // DC2_ROW_PLACE
    std::vector<Setup> drops;  // DC2_ROW_DROP
    std::vector<Setup> lives;  // DC2_ROW_HP (value: the hero's life as a rate of its most)
    std::vector<Setup> grown; // DC2_ROW_GROWN
    std::vector<Setup> hits; // DC2_ROW_HIT (value: the hit's kind)
    std::vector<Setup> form_effects; // DC2_ROW_FORM_EFFECT (value: the monster's number)
    std::vector<Setup> way_lives;  // DC2_ROW_HP_WAY (as DC2_ROW_HP, once an item is on its way between two bags)
    std::vector<Setup> form_lives; // DC2_ROW_FORM_LIFE (value: the badge's life as a rate of its most)
    std::vector<Setup> items;  // DC2_ROW_DROP_ITEM
    std::vector<Setup> actives; // DC2_ROW_ACTIVE_ITEM
    std::vector<Setup> views;   // DC2_ROW_VIEW
    std::vector<Setup> eyes;    // DC2_ROW_EYE_REVERSE (value: the player's own eye_reverse option, as its seat's menu sets it)
    bool               save_sums = false; // DC2_ROW_COPY_OPTIONS given, on every copy: "row: save" each tick
    std::vector<Setup> copy_options; // DC2_ROW_COPY_OPTIONS (player: fast_time, value: message_speed): this copy's save's own
    int                item = 0;   // DC2_ROW_ITEM: the item the bag lines count
    std::pair<int, int> item_all{-1, -1}; // ... in all bags and on its way, as last said
    long long          save_tick = -1, load_tick = -1; // DC2_ROW_SAVE, DC2_ROW_LOAD
    std::vector<Setup>    saves;             // DC2_ROW_SAVES (player: the kind)
    bool                  load_menu = false; // DC2_ROW_LOAD_MENU
    bool                  loan = false;      // DC2_ROW_LOAN=1
    std::filesystem::path menu_save;         // the last SaveToMc save
    int                   taken_scans = 0;   // kind 6: the game's scans since the row armed the import hook
    std::filesystem::path taken_name;        // kind 6: the name the row takes during the second
    int                monster = -1; // the row's monster (the first placement picks it)
    bool               fields = false; // DC2_ROW_FIELDS=1
    std::vector<Setup> leaves;  // DC2_ROW_LEAVE
    std::vector<Setup> returns; // DC2_ROW_RETURN
    bool               back[coop::kMaxPlayers]{}; // DC2_ROW_RETURN: the player came back (its bag line said with no body)
    long long          profiles_tick = -1; // DC2_ROW_PROFILES: the tick the seats are named again, and their names
    std::string        profiles;
    std::vector<Setup> faces;   // DC2_ROW_FACE
    std::vector<Setup> chests;  // DC2_ROW_PLACE_CHEST
    int                chest = -1; // ... the chest it last stood a player by
    int                chest_of[TREASURE_BOX_MAX]{}; // ... and which player each was given to (0: nobody)
    std::vector<Setup> talks;   // DC2_ROW_PLACE_TALK (value over 0: facing one who poses for a photo, that far from it)
    std::vector<Setup> exits;   // DC2_ROW_PLACE_EXIT
    std::vector<Setup> fills;   // DC2_ROW_FILL (value: the places left free)
    std::vector<Setup> finds;   // DC2_ROW_FIND (value: the item)
    std::vector<Setup> rods;    // DC2_ROW_ROD (value: the item)
    std::vector<Setup> rod_points;   // DC2_ROW_ROD_POINTS (value: the points)
    std::vector<Setup> spectrums;    // DC2_ROW_SPECTRUM (value: the place in the bag)
    std::string        works_said[coop::kMaxPlayers + 1], works_page_said; // "row: works" last said, 0 a copy that plays alone
    std::string        rod_points_said[coop::kMaxPlayers]; // each player's "row: rodpoints" last said
    long long          fish_end = 0;   // DC2_ROW_FISH_END (the world's steps a fishing runs; 0: none is ended)
    long long          fish_from = -1; // the world's steps as the fishing that runs began (-1: none runs)
    std::string        rods_said[coop::kMaxPlayers]; // each player's "row: rod" last said
    std::vector<Setup> leave_finds; // DC2_ROW_FIND_ON_LEAVE (tick: not read)
    std::vector<Setup> flights;   // DC2_ROW_FLIGHT (value: the item, 0: what is on its way lands)
    std::vector<Setup> act_finds; // DC2_ROW_FIND_ON_ACTS (tick: the number of the player whose acts they are)
    std::vector<Setup> way_finds; // DC2_ROW_FIND_ON_WAY (tick: the number of the player whose item is on its way)
    bool               key_list = false, key_list_said = false; // DC2_ROW_KEY_LIST, and whether its items are said
    std::string        key_world_said; // "row: key world" last said
    std::string        keys_said[coop::kMaxPlayers]; // each player's "row: keys" last said
    bool               event_menu = false; // the floor's event menu was open at the last line
    int                event_menu_words = -1; // the message its window showed then
    std::chrono::steady_clock::time_point save_began; // DC2_ROW_SAVES' act of this tick
    bool               town_menu = false;  // ... the town's (a house's floor list): "row: town menu tick=<t> open=<0|1>"
    std::vector<Setup> houses;  // DC2_ROW_HOUSE (value: the villager who lives in it, 0 none)
    std::vector<Setup> editors; // DC2_ROW_EDITOR (value: of the second, how many of the part are held)
    int                editor_part = 0; // ... the part, and what was last said
    std::string        editor_said;
    bool               editor_requests = false; // ... the town's requests and its event said too, and what was last said
    std::string        editor_told;
    std::vector<Setup> townsfolk; // DC2_ROW_TOWNSFOLK (value: none)
    const CList<mgCTexAnimeData> *eyes_said[coop::kMaxPlayers][MG_TEX_ANIME_GROUP_MAX]{}; // DC2_ROW_EYES: the record last said of each player's groups
    std::vector<Setup> fishers;   // DC2_ROW_FISH (value: none; its first plays, the others only ask to fish at their tick, value 1: end the fishing that runs)
    std::string        hands_said; // ... and the hands the town's draw drew (SayHands)
    std::string        parts_said; // DC2_ROW_TOWN_PARTS: what was last said, and when
    long long          parts_tick = -1;
    std::vector<Setup> doors;   // DC2_ROW_DOOR (value: the map number the door leads to)
    std::vector<Setup> events;  // DC2_ROW_EVENT (value: the event's number)
    bool               event_aside = false; // DC2_ROW_EVENT_ASIDE
    bool               find_aside = false; // DC2_ROW_FIND_ASIDE
    std::string        menu_holds[coop::kMaxPlayers]; // "row: menu holds", as last said
    bool               bag_put = false; // DC2_ROW_BAG, done
    bool               quick_put = false; // DC2_ROW_QUICK, done
    bool               work_put = false;  // DC2_ROW_WORK, done
    int                had_steps = 0;     // DC2_ROW_HAD: in, then out
    std::string        monica_line;       // the last "row: monica" line
    int                bag_order = 0;  // DC2_ROW_BAG_ORDER
    std::string        bag_order_said; // "row: bag order", as last said
    std::vector<Setup> floor_ids;  // DC2_ROW_FLOOR_ID (player: the dungeon, from 0; value: its floor)
    std::vector<Setup> seals;      // DC2_ROW_SEAL (value: the seal)
    std::vector<Setup> calls_anew; // DC2_ROW_CALLS_ANEW (value: none)
    bool               keeper_gone = false; // DC2_ROW_KEEPER_GONE
    bool               goer_gone = false;   // DC2_ROW_GOER_GONE
    int                caller_gone = -1;    // DC2_ROW_CALLER_GONE: its frames still to go (-1: no such row, or done)
    bool               caller_said = false; // ... from the answer on
    std::optional<coop::PlayerNo> goer_back; // ... whose call is heard again, at goer_back_at, and its word
    long long          goer_back_at = 0;
    std::uint32_t      goer_word = 0;
    std::string        seal_said;  // "row: seal" last said
    bool               seal_scroll = false; // the floor is sealed, its player's scroll not given yet (GiveScroll)
    std::vector<Setup> floor_maps; // DC2_ROW_FLOOR_MAP (value: the floor picked, 0 the town)
    std::vector<Setup> story;   // DC2_ROW_STORY (player: the save flag, value: what it holds)
    std::vector<Setup> clocks;  // DC2_ROW_CLOCK (value: the hour)
    std::vector<Setup> chasers; // DC2_ROW_CHASE (value: how far before the bomb): players_chase.ipp
    std::vector<Setup> loads;   // DC2_ROW_PLACE_LOAD (tick: the world's steps since the row's start)
    long long          steps_from = -1; // the world's steps at the row's start (its tick 0, or the place's first frame)
    int                load_step = 0;   // the town's background map load's step last said (CScene::bg_load_step)
    std::vector<Setup> circles; // DC2_ROW_PLACE_CIRCLE
    std::vector<Setup> fades;   // DC2_ROW_FADE_TALK (value: the fade's speed)
    long               event_loops = 0; // the event loops already said
    long long          debug_off = -1;  // DC2_ROW_DEBUG_OFF: from this tick the retail debug flag is off, as in a player's game
    int                loop_said = -1;  // DC2_ROW_HP: the game's loop last said ("row: loop")
    long long          drama = -1;      // DC2_ROW_DRAMA: from this tick, the first event a taker runs is a drama's (its skip offered)
    int                ending = 0;      // DC2_ROW_ENDING: how many times as fast a linked event movie runs (0: no ending row)
    std::string        ending_said;     // the last "row: ending" line's words
    std::string           ending_scene;
    std::string           ending_still;
    int                   ending_hand = 0; // the item this copy's player's menu had in its hand
    int                skip_state = 0;  // the event's skip state last said
    std::vector<Setup> shots;   // DC2_ROW_SHOT (value: the kind)
    std::vector<Setup> sphedas; // DC2_ROW_SPHEDA (the floor's clear, then the shot, value: the club; players_spheda.ipp)
    bool               spheda_ready = false; // its course is up and its players placed
    bool               spheda_cleared = false; // this copy stood on the floor as it was cleared
    std::string        spheda_course;          // the last "row: spheda course" line's words
    long long          shot_from = 0, shot_lines = -1; // the ticks "row: shot effects" is said for
    std::vector<Setup> rides;   // DC2_ROW_RIDEPOD
    bool               robo_voice = false;                 // DC2_ROW_RIDEPOD_VOICE: the voices are said
    std::string        robo_voice_said[coop::kMaxPlayers]; // ... each player's last line
    std::vector<Setup> badges;  // DC2_ROW_BADGE (value: the badge's number)
    int                badge_class = -1; // DC2_ROW_BADGE_CLASS: the badge's class (-1: as given), its level, the item counted
    int                badge_level = 0;
    int                badge_item = 0;
    std::vector<Setup> loadouts; // DC2_ROW_LOADOUT (value: the item)
    std::vector<Setup> supports;  // DC2_ROW_SUPPORT (value: the townsperson): players_support.ipp
    std::vector<Setup> gauges;    // DC2_ROW_GAUGE (value: the pick's points)
    std::vector<Setup> wears;     // DC2_ROW_WEAR (value: the durability taken)
    std::vector<Setup> npc_hours; // DC2_ROW_NPC_HOURS (value: the hours)
    std::vector<Setup> levels;    // DC2_ROW_LEVEL (value: none)
    std::vector<Setup> gears;     // DC2_ROW_GEAR (value: what is moved): players_gear.ipp
    std::string        gear_said; // "row: gear" last said
    std::string        support_said[coop::kMaxPlayers]; // each player's "row: support" last said
    int                order[coop::kMaxPlayers]{}; // DC2_LOCAL_ORDER: the numbers of the seated players, in the order they come in
    unsigned long      took_steps = 0;                // the world's steps at the last frame's end
    coop::PlayerInput  took[coop::kMaxPlayers];       // each player's tick input at the last frame's end: the next step takes it
};
LocalRow g_row;

#include "coop/testhooks/players_moments.ipp"
#include "coop/testhooks/players_near.ipp"
#include "coop/testhooks/players_parts.ipp"
#include "coop/testhooks/players_draw_walker.ipp"
#include "coop/testhooks/players_bodies_drawn.ipp"
#include "coop/testhooks/players_effects.ipp"
#include "coop/testhooks/players_keys.ipp"
#include "coop/testhooks/players_fish.ipp"
#include "coop/testhooks/players_chase.ipp"
#include "coop/testhooks/players_support.ipp"
#include "coop/testhooks/players_gear.ipp"

#include "coop/testhooks/players_works.ipp"
#include "coop/testhooks/players_bags.ipp"
#include "coop/testhooks/players_lines.ipp"

} // namespace

int coop::testhooks::ThisCopy() {
    const char *log = std::getenv("DC2_ROW_LOG");
    if (log == nullptr) {
        return 0;
    }
    std::string folder(log);
    folder = folder.substr(0, folder.find_last_of("/\\"));
    folder = folder.substr(folder.find_last_of("/\\") + 1);
    return std::atoi(folder.c_str());
}

namespace {
// The folder of copy c's row log (<run>\<c>\row.log): copy 0 this copy's own. Empty with no row log.
std::filesystem::path RowFolder(int copy) {
    const char *log = std::getenv("DC2_ROW_LOG");
    if (log == nullptr || *log == 0) {
        return {};
    }
    const std::filesystem::path own = std::filesystem::path(log).parent_path();
    return copy == 0 ? own : own.parent_path() / std::to_string(copy);
}
} // namespace

void coop::testhooks::RowPortSay(int port) {
    const std::filesystem::path folder = RowFolder(0);
    if (folder.empty()) {
        return;
    }
    std::error_code error;
    { // (written aside and moved in whole: a reader never sees half a number)
        std::ofstream out(folder / "port.txt.new", std::ios::trunc);
        out << port << "\n";
    }
    std::filesystem::rename(folder / "port.txt.new", folder / "port.txt", error);
}

void coop::testhooks::RowStoodAtChest(int chest) {
    g_row.chest = chest;
}

void coop::testhooks::RowMetSay() {
    if (const std::filesystem::path folder = RowFolder(0); !folder.empty()) {
        std::ofstream(folder / "met.txt") << "met\n";
    }
}

bool coop::testhooks::RowMetBy(int copy) {
    const std::filesystem::path folder = RowFolder(copy);
    std::error_code             error;
    return folder.empty() || std::filesystem::exists(folder / "met.txt", error); // (no row log: no row to wait for)
}

void coop::testhooks::RowNote(const char *name, const std::string &text) {
    const std::filesystem::path folder = RowFolder(0);
    if (folder.empty()) {
        return;
    }
    std::error_code error;
    { // (written aside and moved in whole, as the port is)
        std::ofstream out(folder / (std::string(name) + ".new"), std::ios::trunc);
        out << text << "\n";
    }
    std::filesystem::rename(folder / (std::string(name) + ".new"), folder / name, error);
}

std::optional<std::string> coop::testhooks::RowNoteOf(int copy, const char *name) {
    const std::filesystem::path folder = RowFolder(copy);
    std::string text;
    if (folder.empty() || !std::getline(std::ifstream(folder / name), text)) {
        return std::nullopt;
    }
    return text;
}

std::optional<int> coop::testhooks::RowPortOf(int copy) {
    const std::filesystem::path folder = RowFolder(copy);
    int port = 0;
    if (folder.empty() || !(std::ifstream(folder / "port.txt") >> port) || port < 1 || port > 65535) {
        return std::nullopt;
    }
    return port;
}

namespace {
using coop::testhooks::ThisCopy;

#include "coop/testhooks/players_roster.ipp"

#include "coop/testhooks/players_trade.ipp"

#include "coop/testhooks/players_ready.ipp"
#include "coop/testhooks/players_spheda.ipp"
#include "coop/testhooks/players_own_event.ipp"

#include "coop/testhooks/players_menus.ipp"

#include "coop/testhooks/players_lock_on.ipp"
#include "coop/testhooks/players_measure.ipp"
#include "coop/testhooks/players_room.ipp"

} // namespace

#include "coop/testhooks/players_ending.ipp"
#include "coop/testhooks/players_frame.ipp"
