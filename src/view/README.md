view: each copy's own camera, HUD rows, menus, lobby; core, players, game_api.hpp; draws only through ui_native (plan.md 8.3).

sound_out.cpp: this copy's sound in linked play (s7-av-frames): its device plays what the step's ticks rendered (state
step_time.hpp) from a ring; output only, nothing of it reaches the step.

notices.cpp: the words about the others and the session (s7-leave-release, s8-notices; DC1's notices, mockup 8): one at a time.
A player's stands in its party row in the place of its name (party_rows.cpp asks RowNoticeOf), a line of no row's at the foot of
the screen in the game's small message (ui SmallMessage), above the game's own. kNoticeMs (6 s) on screen, the last second fading;
the clock stands while the rows are hidden (mgPortFrameCount: only a frame right after a drawn one counts) or this copy's menu is
open; the waiting word while it is said (a new word first). Draw-only: nothing of the step reads it.

ui_native.cpp, at its end (s7-slow-catchup): a copy behind its group (PacedBehind: a join's replay, a load's, a held copy's) takes its
frames undrawn, DC1's NetplayCatchingUp at its presentation: CoopSeamFrameList takes the frame's display list before the game renders
it (nothing rendered, nothing shown), its texture and mesh updates applied. A list that makes a picture to keep which the next one does
not make again (an item's 3D icon, an eye's ground, a fade's old screen) is rendered a frame late, unshown.

lobby_screen.cpp: a card for each player there (mockups lobby-cards, lobby-status; DC1's coop_lobby_draw.ipp, coop_lobby_models), with the hero its player is on
(the room's LobbySeat::hover, or its pick once ready). ui_native HeroModels*: the screen loads Maximilian, then the same load runs once more
for each further hero, into bodies and memory of ours (seam CoopSeamMenuCharaMemory, recipe 2653) and the next texture block, so a card
changes hero with no load.

connection.cpp: the host's Connection panel (mockup 9) in the lobby and on the game menu's Lobby page: its address, hidden until
shown, Steam's row, the port's line, and the friend's code from Select to the words about it. lobby_screen.cpp draws it and turns the
menu to the entry and back (seam CoopSeamMenuPageEnd).

pane_words.cpp: the two boxes the split screen's window shows in this copy's pane when this game cannot ("Waiting for <name>'s game...", "<name>'s game has stopped."):
drawn ahead by ui_native BoxPicture* on pictures nobody sees, read between frames, put into split's ring.

name_code.cpp: a join code on the game's name entry screen, the friend's and Join > Code's: Ctrl+V, and the text kept in a code's form
(seam CoopSeamNameTyping).

own_options.cpp: this copy's own options outside a save (s7-own-options-kept; DC1's config.json): coop_options.json beside
coop_settings.json holds each option its player ever changed, written at the change (the Options page's close, the map's size
key) and read as the title makes its options, which its Options page, a New Game and a join start from; Continue has its
save's. Never a value the session or a save brought.

window_copies.cpp: this copy's window (s7-window-mode): what a press on PC SETTINGS' Display page asks of it (window_rule.hpp: Windowed
always has a size, since the port's 0 x 0 is fullscreen), its place beside the others' on one PC, and a second copy's own three
display fields (coop_windows.json beside config.json; DC1's PrepareFolder without its folder). copy_number.cpp: which of the
copies started from one folder this is.
A split screen's pane has its window's display settings, any pane's change everyone's (split's display_set).
It also says, once a frame, whose pane it is and the moment its player is in (split\moment): the window shows a scene of everyone's once.

ui_native.cpp also has Start and Select as large as the other buttons where the port shows a controller's own symbols (recipes 2651, 2652).
accents.cpp: an accented letter on an English copy (discs-names), whose font page has none: the font's own lookups give each a number of its
own (seams CoopSeamFont*, recipe 2140), drawn as itself by the port's outline letters, as the plain letter by the bitmap.

sound_share.cpp: which copy plays each sound when several play into one output, a split screen's panes or two copies on one device
(s11-split-sound; DC1's DCO-335): the game read for split's sound_board. The table: debug\notes\split-sound.md.
title_rows.cpp's Steam level and connection.cpp's Steam row (s7-steam-join; mockup 9 frames 01 to 06, 10 to 12): the friends hosting, three
to a page, and the host's Steam on or off, both read from lobby steam.hpp.
