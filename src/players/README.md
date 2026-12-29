players: the player table and the per-pass pointing of the game's globals; core, state, game_api.hpp (plan.md 8.1).

## The player table (player_table.hpp), one row per player 1 to kMaxPlayers, co-op's own (no game global grows)
Split by mark and lifetime (design-principles B1: one struct per lifetime, set to {} at its start). Read through SessionRow,
FloorRow, TickRow, OwnRow, OwnFloorRow, LocalPlayerOf. Who is in the session and which hero each plays is the Roster
(roster.hpp): rows out, in or gone, changed only by its commands TakeIn, Leave, SetCharacter and Trade. Every static that holds something
of a player has a line in the record registry (records.hpp; start.cpp lists players' lines, view\start.cpp view's): the
registry runs each lifetime's start (the pad read: a tick; a place's start; a session's start) and the leave step. A static
that is nobody's in particular but lives for a place or a session has a whole line there (WholeRecord). statelint stops the
build for a floor, zone or session static with no line, for a per-player tick static with none, and for a line with no reset:
a copy's next session then starts as at its boot (link SessionForget). The swap set is one fixed table (swap_set.cpp kTable).

| Field | Row (mark, lifetime) | What it is for | Filled by |
|---|---|---|---|
| `user` | PlayerSessionRow | PlayerUserData: the player's bag (the game's item board and gilda) under its profile (K7); the swap set's value of `used_data` and `money` for the player; saved beside the save (bags.hpp) | the Roster's TakeIn (an empty bag), the first hand-over (the game's own bag), a loaded save |
| `body` | PlayerFloorRow (SHARED, floor) | BodySlot: the slot of the place's character table the body is in; nothing in another place | stage 6 tasks 3-4 |
| `pad` | PlayerTickRow (SHARED, tick) | PlayerInput: what the step reads of the player's pad this tick (buttons and sticks now and before, the camera yaw) | stage 6 task 5 (pads.cpp) |
| `seat` | PlayerOwnRow (LOCAL, session) | the pad on this PC a player of this copy plays from (makes it a LocalPlayer) | stage 6 task 5; the lobby |
| `replayed` | PlayerOwnRow (LOCAL, session) | the player's frame is the group's log, from before this copy came in: with `seat`, PlaysNow | pads.cpp PutFrameInputs, SetLockstepInputs |
| `hud`, `menu` | PlayerOwnRow | PlayerHud, PlayerMenu: the player's HUD and menu state, this copy's own (B2) | stage 6 task 8 (mockups 3 and 5 first) |
| `shot` | PlayerOwnRow | the shot this copy's draw made for the player, until its next pad read | photo.cpp (the view pass) |
| `pictures` | PlayerOwnRow | its shot and its changes of the album on their way into its input (every copy keeps them in pictures.cpp until its step) | photo.cpp, view own_part.cpp |
| `camera` | PlayerOwnFloorRow (LOCAL, floor) | PlayerCamera: the player's camera in the place (B2) | stage 6 task 8 |

The placeholders (PlayerCamera, PlayerHud, PlayerMenu) are named types with no fields
yet; the task that fills one adds its fields there. hero_game.cpp checks HeroId's numbers (USER_CHARA) and BodySlot's count
(CScene::chara) against the game's headers. Selftest: debug\build\selftest\players-selftest.cpp (build-selftest "player types").

mod_numbers.hpp: the numbers a mod may change for everybody or for one player (A4: `RulesOf(player)`, PlayerRules), each a factor on the game's own in
thousandths, held by the mod door and read by one seam beside the game's literal (debug\notes\mod-door.md, "Named numbers").

key_items.hpp: the world's key items, one list laid onto every player's board (s9-key-items): what the boards gained and lost since the last step goes into it first in each step; whatever else writes a board says keys::Moved first. What a player paid for a thing the world has one of is noted there too (Made), and given back where another group's stands (s10-unique-made-apart).
before_fight.hpp: everyone fell in a boss's fight: the story's flags, its party and the story's items used up there are as before the fight, so the boss stands there again (s10-boss-again-after-defeat; core story_kept.hpp). The fight is the game's own bar on leaving a floor.
ridepod_voice.hpp: the voice of the Ridepod a player rides is that player's: its record (the swap set's VoiceUnit), its stream, its stops
(s12-ridepod-voice-own); what a copy hears of a friend's is view's (own_sound.cpp).
beside_save.hpp: what a module above players keeps beside a save in a file of co-op's own, with the bags' commit (s9-items-by-id: sync-items' buildings put down apart).
kept_file.hpp: a file of ours beside a save, read, and made room for: one that is there and was not read is put aside ("<file>.unread"), and one of another save too ("<file>.other"), before a save goes there, never written over (s14-save-put-aside). All the files of one save go in together with it, or none (Together; s8-save-whole).
mod_saved.hpp: what another mod keeps with the save, the world's and each player's, in a file of its own beside it, `<save>.coop-mods`; each player's goes with its bag (bags.cpp). file_reader.hpp: the checked reader of that file and the bags'.

## A script's own jump (leave.hpp JumpAsked; s9-jump-apart)
A time gate, or a door with a script of its own, asks nothing: its event's tick ends on "another place" (EventLoop's answer). The link
looks at that answer first (CoopSeamEventJump): the event's player goes alone, and for who stays the event is over (`JumpStays`).
Everyone goes when the event is nobody's, changed a save flag or is a story scene, or when one is to come there (`JumpToStory`).

A question's answer is a way out when the script, run ahead with that answer, asks for another place (`AnswerLeadsOut`, way_answer.hpp); any other is its player's alone.

## A story scene and its hero (story_place.hpp)
`StorySceneToCome(place)`: would the arrival event of a place start a story scene? `StorySceneFor(event)`: which heroes is a town
event's scene made for, and is it the story's? A scene that saves no flag but holds one hero's motions alone (a time gate while the
story's party is Max alone) is that hero's too; the jump it ends on is still who set it off's (`EventTakers::asker`). Both run the game's own event ahead of time in a script instance of their own: reads of the save are the
game's, every other command does nothing, and what the event would change is noted. No list of places or events is kept. A door to a
place whose scene is still to come takes everyone (link CoopSeamTownDoorTaken); a scene set off in a town is its hero's, or held while
that hero's player is elsewhere (taker.cpp StoryHeld). A floor's arrival is its dungeon's event 1010, followed to the town's map where
the floor is one; its answers are kept while the save's flags stay (`AskFloorsAhead`: one floor a frame, asked by the link before any
"yes"), and its opening runs as its hero's, whether or not a player took the event (taker.cpp `FloorArrives`).
event_asked.hpp: whether an event is a scene everyone here watches, by what its script does: the one answer of the split window, the takers and the way ahead.
scene_fails.hpp: a scene whose hero could not be loaded ends for everyone in it, and each player's own hero is loaded again until it is there.
scene_flags.hpp: the save flags a cut talk had turned for the scene it was about to go on in.
scene_cast.hpp: a scene that puts a hero's story motions on "the player" has its cast in it: no other player's body is drawn beside it (`AsideInScene`), however it began.
script_host.hpp: the script instance of ours both run in, and the last ending's captions (ending_captions.hpp: the boss's own script, up to its movie).
seal.hpp: a floor sealed for one hero, with more players (s10-sealed-floors): who stands on it as whom, and the Seal-Breaking Scroll as an act every copy runs.

## Walking in on a floor (entrance.hpp; s10-arrive-together)
A floor with no story scene to come opens with its dungeon's entrance, one event that moves one body: the first in the order Max, Monica
(`Begins`, from taker.cpp `FloorArrives`). `Step`, before the bodies' own step, records that body and lets each other member play its way
later (`Follow`), then walk to a free spot (`StepLast`). `WalksOn` holds its pad (pads.cpp) and its control (view camera.cpp
`ControlWaits`) until then. Trail and walks are SHARED, of plain values, so the state a copy is given carries them.
scene_word.cpp: the scene everyone of the group here is in, as a split screen's window is told of it (view window_copies.cpp says it): the story's, or one shown by
a camera of its own. No floor's walk-in or list, save point, door, Georama, or a player's own chest or talk.
Before it the way in (view `WayInBegins`, told by link as everyone here goes): from the last yes through the load until the scene begins, or nothing of the way goes on.
