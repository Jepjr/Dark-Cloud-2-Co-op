lobby: the join's game side before a session, nothing drawn (s7-hello, 12-09; plan.md 8.1); core, seam, session, game_api.hpp.
Each copy's own (LOCAL reads; not step code: replaylint reads core, state, players, sync-*); link asks and answers through it,
view's lobby window (mockup 6, later) will show what it holds.
- lobby.hpp: OwnHello, this copy's Hello from the game (hello_fill.cpp: its release and build commit, disc region from
  data.json's source_sha256, language, data digest, what counts of the loaded datapacks (hello_packs.ipp, read by a thread of its own; seam CoopSeamDataPack, recipe 1056), the
  math mode (the game's own math library's version, src\fixmath), the six game.* step settings, the scripts the game
  runs by the seam CoopSeamScripts (recipe 2120), read by a thread of its own: no Hello until they are; in a build with MoonFactory the mods it runs, hello_mods.ipp:
  each one's files and settings, its role from a coop.json beside its mod.json); HelloRefused / HelloRefusalShown, the joiner's refusal by its reason
  codes (hello_refusal.cpp), handed by link\hello_ask.cpp.
- log_sink.cpp: every log line of ours (core\log_line.hpp LogLine) into the game's own logger, CT_LOG_INFO main: written
  whole by its ct-log thread to stderr and the session's log file, never by the thread that says it (s7-logq). SessionLogFile
  (room.cpp): that file, the log the other copies' PCs get (link\log_link.cpp).
- card_lost.cpp (s8-card-hang): a lost graphics device says why, in the log and the crash report: the driver's fault record
  where the card keeps one, the card and driver, the memory path, the frames in flight. Seams CoopSeamCard* (recipe K1601).
  Where the card offers the driver's binary record too, it is written as card-fault.bin beside report.txt (16 MiB at most).
  A device refused with the record is made without it, and the log says so.
- stand_watch.cpp (stands-still): a thread of its own that says each second where the game's thread stands once it has ended no frame for one:
  the last mark it passed (core\stands.hpp), how much of the time it worked, and in a test copy its call chain. Nothing in a load.
- internet.hpp (s7-internet-door): the way in for a friend on another network, as a screen reads and sets it: this copy's own code,
  the friend's code a host takes (kept in coop_join.json), where that friend's join stands and DC1's words for each, the two lines about
  the host's port; and the two settings, netplay_upnp and netplay_wan_lookup. view\connection.cpp and the title's Join window
  (view\title_rows.cpp) draw it.
- seat_saves.hpp (s10-own-save-rows): a split screen's pane past the first keeps its profile's saves, in one place for every such seat (DC1's
  DCO-292); named at each lobby's Start, the seat's last before that, read by the game's SaveSlotsRoot (seam CoopSeamSeatSaves, recipe 2082).
- The room in play (s8-drop-in; room.cpp, link\lobby_talk.cpp): once begun, a host's room goes on over the session's link: it seats a friend
  with no screen of the host's own, frees a seat whose copy dropped (its new copy takes it again), and says when the friend waits for a
  scene's end (LobbyRoom waits).
  The profiles file is written by the small files' thread (small_files.hpp), never the game's: a seat in play writes it.
- small_files.hpp (s9-small-files-thread): this copy's own small files (profiles.cpp, join.cpp, seat_saves.cpp), written by one thread of ours and
  never in a frame; the newest text of a file wins, a reader asks Coming first, an exit waits for the rest (netlint file_write).
- Rows: debug\test\tests\test_hello.py (src\testhooks\hello_row.cpp, DC2_HELLO_ROW); the twin hello-copy-own acts in hello_fill.cpp.
- Not here yet: the lobby driving the ask, the session started by the lobby (stage 7, later).
- steam.hpp (s7-steam-join): this copy's Steam as its screens read and set it: the host's Steam row, the friends hosting, the one picked or an
  invite taken; the friend's lobby gives the host's code and the join is an ordinary join by code (join.hpp JoinSteam). Link hands it to
  transport's door and back (steam_link.cpp). Row: debug\test\tests\test_steam_join.py (src\testhooks\steam_row.cpp, DC2_LOBBY_STEAM).
