state: the registry, the checksum, the state set; includes core, wire and the game through its game_api.hpp (plan.md 8.1).

## The checksum's named parts (checksum.hpp)
A module registers a per-player part (AddPlayerPart: a name and a visit of the player's fields, values only, never an address);
it registers at the copy's start: a part that comes after the link has counted them (PartsCounted) is refused, and a row's copy ends by it.
PlayerPartSums gives "<part> p<n>" for players 1 to kMaxPlayers, and PlayerFieldSums one player's fields each with its own sum,
so a part that differs between two copies names the player and then the field (B1 "summed means carried", B6). Selftest:
debug\build\selftest\state-selftest.cpp (build-selftest "state checksum"). The players module registers "swap": each
player's swap-set fields of kind value (after coop-s6-cuts lands with the kind).

## The step's time (step_time.hpp; s7-av-frames)
Linked, the step's time is the world's frames: each frame the world steps, and each frame of an event movie inside one, runs
its ticks here (the game's VSync routine, one tick of the mixer), never the platform clock or the sound device. Its sound goes
to view's SoundOut (this copy's device, output only). Seams: CoopSeamStepAudio (EzBgmStep), CoopSeamMovieStart and
CoopSeamMovieClock (movie.cpp); the event movie's frame seam is link's. Row test_link_voice_floor.

## The world's hold (world_hold.hpp; s7-world-hold)
Linked, every copy decides the world's hold from the same frame's input (players HoldFrame: every member of the place held by
its own menu or pause) and hands it here once a frame the link takes, so it begins and ends at one frame everywhere. A hold
with a member in its pause runs the pause's world acts at its frames (the play-time count off, the sound sequences and the
voice streams paused, an event's and each Ridepod's, and back at its end); a hold of menus alone holds the step only, as the game's own menu. Summed in the
part "hold". Rows test_link_hold_* (test_link.py).

## The anchor (anchor.hpp; s8-join)
A world as an area begins, for a copy to take (the one way in) and for the test hooks' saved moments (no second loader): the
game's own save document (taken at its autosave writer by CoopSeamAnchorTakes and CoopSeamAnchorDocument, recipe 1110: no file written, no save read), the world's
random state, the mode and its argument, DebugFlag, the play-time count and the port's play-time credit (told by
CoopSeamPlayTimeCredit, recipe 1112), the pad object's state, and a co-op part its maker adds (the link's Roster rows). MakeAnchor makes one; TakeAnchorMode loads its document by the game's own loader (a file in this copy's saves folder,
removed after) and gives the mode; TakeAnchorArea sets its random state, pads and scene block at the area's start (the main
scene's music keep flags and map numbers, the leader's before its LoopInit: s7-continue-music); the spot a loaded town autosave keeps goes with the mode
(told by CoopSeamKeptSpot; a state carries it too, snapregions.txt: s7-autosave-spot, row test_lobby_continue_kept_spot); AnchorBytes is its wire form, packed
(SnapshotPack, s8-pack-anchor); AnchorUnpack (a thread of its own) and AnchorFromBytes read it back through the checked reader.
It refuses a dungeon, floor or town the game does not have before anything of it is taken (CheckArea; anchor-bytes-selftest.cpp: s8-anchor-area-checked). Rows test_link_join_floor, test_lobby_start_worlds_equal
and every saved moment.
## What the step sees as live (step_live.hpp; s7-villager)
The game asks CObject::CheckDraw both in its draw and in its step (a character's step, the scene's step of it, the town walk's
bump into it, the walk's event check). Its answer reads the camera (far and near distances, the fade the draw steps from the
camera's distance), and each copy has its own. In the world's step (outside every own scope of rand_streams.hpp) the game's
own CheckDraw runs with the object's camera terms out: every copy steps every object alike; each copy's draw asks the game's.
Seams CoopSeamStepDraw and CoopSeamStepLive (object.cpp, recipe 1130). Row test_link_villager_town.
A script's fade-out (set_character_visible with a fade: _SET_CHARA_SHOW) is the world's and stays a step input: the step keeps
its own alpha of it (CoopSeamScriptFade, recipe 1131), stepped once a frame after the character's step by the game's FarClip
with no camera term (CoopSeamCharaStepped, recipe 1132), as the draw steps it on main; summed in the part "fades". Row
test_link_script_fade_town.
## The screen's fade (world_parts.cpp, part "screen"; s7-own-fade)
The scene's fade (MainScene.fade, the game's one screen fade) is the world's: its step reads it (the town's door events wait on
its end, editevent.cpp; a town request's quick change reads its cross-fade) and steps it, so what the step reads and what
moves it are summed: mode, end, alpha, while it runs its speed and cross flag (and a cross-fade's kind), and the scripts' blur.
Its colour and cross-fade rate are not: no anchor carries them and no area start resets them all, and only the draw reads them.
A player's own menu fades and steps a fade of its own, swapped into the scene's inside the player's own part (view
own_effects.cpp BeginOwnFade), and a seated player's fixed camera change cross-fades its own, left running outside a menu
until it ends (view camera.cpp CoopSeamFixCameraFade). Rows test_link_own_page_fade_town and test_link_own_menu_fade_floor;
test_link_own_camera_fade_town.

## The scripts read ahead (script_files.hpp; s9-return-body)
A thread reads every script under map\ and lib\ from disk once, so the game's thread opens none of them in play: whether a story scene
waits behind a way out is asked in the frame players part, on the copy that stays too (DC1's DCO-246, DataReadPrefetch). Only bytes are
read there; the load into the script machine is the port's own, on the game's thread. Not read yet: the game reads it, and the log says
which. Seam CoopSeamScriptRead. Row test_jump_apart_gate_town.

## The state as bytes (s8-raw-copy; DC1's snapshot_state.cpp)
The world taken as raw memory and put on another copy of the same exe. No pointer is rewritten: the exe's base is fixed and every
arena block is mapped at a pinned place (`arena_pin`), so an address means the same on both copies; a block elsewhere refuses the put.
- **In the set** (`snapshot`): the game's globals by the link map (`debug\build\snapregions.py`, its left-out list `snapregions.txt`), ours
  marked SHARED or PER_ACTOR, every arena whose owner lies in the set, and one pinned block (`state_heap`) with what the port keeps on
  the process's heap: the script VM, the monsters, the map, the scene's characters, the swap set's values.
- **Each copy's own in it** (`own_words`): pointers into files a copy loaded (texture pixels, message tables, the sound bank, the room
  presets). The taker keeps its own, found by walking their objects, and only where its thing is the same; another is refused by name.
- **A picture this copy lacks** (pictures-by-name; DC1 made its pictures again from the state's table): the set names each picture's file (a picture
  document, or the model that brings it) and its entry there, and one that is not in the giver's slot here is made there by the port's own enter, or moved from the slot it has here, in the put's
  frame, after the last check (`picture_moves` says which leave and which enter, `pictures_put` does it). Decoded ahead on a thread. A picture of
  no file that this copy has nowhere (a photo) is still refused by name.
- **A menu's own** (s8-menu-return): in no state, as DC1's menu globals. `own_textures` hands an own part (view own_part.cpp) the texture
  pool's free slots from the far end and puts the world's free order back after it, so the world's textures take the same slots on every
  copy, a menu open or not; the take writes the pool without them (`PoolWithoutOwn`, the live pool untouched). The menu's and the pause's
  globals are left out in `snapregions.txt`. Rows test_link_return_state_menu_floor and _town. The HUD's fill of its
  hero's icons runs in the same scope (view ui_native.cpp StatusIcons; row test_link_return_state_spheda_floor).
- **Beside it, as values**: the register of which allocation is live, which every script's liveness check asks (`arena_leases`), and
  each town's Georama layout, vectors on the process's heap (`town_layouts`). A loaded record of the giver's is matched to this copy's own
  by arena, place, number and type; one no handle of the set names is left out; a character's parts record (which arenas its parts came
  from, made anew at each change) has its list sent, and this copy's newest stands for it. A record made in play (an effect's copy of a
  body: its visual's and frame's clone records, its frame graph, its ResourceState; a map part put down in play: the list of its pieces; seam `CoopSeamValueStored`, s8-one-way-in) goes as
  its fields, each place and number checked against the giver's rows, and is made again; its model is this copy's own record's of the
  body it was copied from. A refusal made only of such records holds nothing: the arriver asks on, at the leader's pace.
- **A place loaded alike under other numbers** (`arena_turns.ipp`, s10-floor-word-late; a town only where the comer's load counted from the giver's own record,
  s14-town-mode-memory: the town mode's own memory is begun by no way from town to town; any other town loads again instead): two who load one build of a floor before either hears of the
  other count its arenas each from their own history. Where every allocation and record of an arena is the giver's in start, bytes, kind
  and type, and as many, this copy takes the giver's numbers in one step before the giver's world goes in: in the register, in the loaded
  things' handles (walked by their kinds, `CoopValueFields` Turning), in what the port keeps outside the state (`turn_*.ipp`, recipes
  2190 to 2192, and the sound ports' banks; the file cache is ended) and in the records held. Any other difference is refused as before, and
  said. In a row with DC2_ROW_TURNS_LOOK=1 the log counts handles left in the exe's own words: 0, or the list there lacks a place. That look sees no heap, no
  handle that has a record's number alone, and none that lies across a page's edge. Row test_come_along_at_once_floor.
- **A body the giver loaded since** (`GiverArenas`, s8-weapon-away): how far its arenas' numbers are ahead of this copy's after the same
  load, so that a second load gives the giver's. Its pictures may lie in other slots: they are moved in the put's frame, as any (`pictures_put`).
- **Taken in under 10 ms** (`snapshot_prep`, s8-desync-repair; DC1's jointake and coop-prepguard): first two threads beside the game read
  the arenas' pages, start Windows' write watch on them (`image` MapAt, WrittenPages) and test them; the take then tests only those not
  zero there or written since. Their reads hold the arenas' map guard, which Kazarov's arena.cpp holds alone while a block's pages are
  away (CoopSeamArenaAway, K1593). Row test_snapshot_prep_race_floor.
- **By pages** (`snapshot_pages`, s8-page-diff; DC1's coop-pagediff): a set's page list (a hash a page, one of the whole), the pages a taker
  lacks against a set of its own, those pages' bytes, and the giver's set built again from them byte for byte, else refused.
  SnapshotSince and SnapshotAfter: the same against a set both copies have, in one piece (coop-door-ahead). Game-free:
  debug\build\selftest\pages-selftest.cpp.
- **Put** (`snapshot_bytes`): everything is checked before a block is made or a byte written, against the set as it will be: a block's place
  follows from its owner (`arena_pin` PinPlaceFor), and its owner must lie in the state. A set refused leaves this copy as it was. Rows
  test_snapshot.py.
- **Read on the thread that unpacks it** (`SetReadOf`, s9-comer-put-frame): all of a set's bytes that asks nothing of the taker's: its regions, the
  register's rows, and the words that can lead to a loaded thing (`reached` StateWords). Whatever the taker's own register then asks, for the bodies' load
  or the put, is searched for in those words, so nothing is read twice and no answer can grow old. The put's frame gives up the clock's wait before it
  (view PaceFree) and says its parts: "the put's <ms> of this frame by its parts".
- **This copy's memory looked through before the put** (`SnapshotPutPrepare`, return-put-frame; DC1's SnapshotApplyPrepare): on threads while the set is unpacked; a page zero
  then and not written since stays as it is where the set has none. The leases' check hands its answer to the same frame's put (`LeasesPlan`).
- **For a copy that comes back** (`state_carry`, s8-state-offer): `PlaceNow` names the floor, or the town with its house
  or sub map and the scene under way, a copy stands in with its files loaded (0: the floor list, a mode being left, and in a town the
  game's one Georama editor, though not a player's own, a world's menu, fishing, a map being read: the log says which, and the return goes by the anchor); `TakeState` and `PutState` between two frames, the taker's own
  options kept, the pad block carried beside (the pad object owns heap memory). The link carries the rest (`src\link\link_state.ipp`).
  A peer's sizes are bounded before anything is made of them: a block 256 MB, the blocks 2 GB, the set 512 MB.

## Another mod's own state (mod_door.hpp, the one public header; mod_values.hpp, for our lists; debug\notes\mod-door.md)
A mod names a variable (its own, or memory lent to it), the world's or each player's, of a place or the session, before the first place. No list of its own:
per player it is a line after the swap set's table (players swap_set.cpp), its sum a part "mod <name>", its bytes a region of the state set (AddRegions)
and a piece of the anchor's part (players ModValuesCarried), its reset two whole lines of the record registry. A mod's act is the command kMod. At most 16
values, and a session opens only while all parts fit the one message that says a frame's (session kPartsMost, 145; link AddLinkParts). With anything registered
the part "mods" is the sum of all that is (mods::Listed), and the anchor and the state carry that text: another copy's is refused with the mod's name.
A kSession value of a player apart comes from the copy that player plays on, the world's is the newest change (sync-world kModOwnCell, kModWorldCell). Selftest mod-selftest.cpp (build-selftest "mod door"), its mod mod\a-mod.cpp.
