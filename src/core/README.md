core: the types every module shares; includes nothing of ours (plan.md 8.1).
- max_players.hpp: kMaxPlayers, the one count every player table, loop, menu and wire field is sized by (design-principles A1).
- player_types.hpp: PlayerNo, Seat, PeerIx, LocalPlayer, HeroId and each player's colour (A2: five questions, five types; none
  from an int or from another but by a named function). Its compile test and selftest: debug\build\selftest\build-selftest.ps1
  ("player types") and players-selftest.cpp, at kMaxPlayers 2, 4 and 8.
- world_word.hpp: a world's word, one value of the shared record changed in a group apart: its kinds, each with its rule and
  how many places it has (s9-world-words); session reads it as a command, sync-world puts it in.
  And a world's thing (WorldThing, s9-items-by-id): what is said of a building by its id; sync-items puts it in.
- stream_channels.hpp: whose each of the port's 16 stream channels is: the world's, each player's Ridepod's, an own menu's.
- words_had.hpp: WordsHad, which of them a group has in its record: the last number of each player's stream of an epoch, a new
  epoch with every change of who is in the group, the same on every copy (s9-words-kept). sync-world holds the one instance.
  And the frame everyone last parted at (parted, s9-same-floor): the number two groups share for a floor neither has heard of.
- story_kept.hpp: StoryKept, the story as a group came onto its floor, put back when everyone falls in a boss's fight; players
  before_fight.cpp holds the one instance (s10-boss-again-after-defeat).
- apart.hpp: ApartRecord, who is apart from the group, one state a player (here, parted, dropped, quit, coming); the words
  table holds the one record, changed by its Take alone, called in link's ChangeApart alone (apartlint; s9-apart-record).
- switches.hpp: the test switches (DC2_MUTATE), one table with each twin's row and day (design-principles E2); SwitchOn.
  The link shaping's three (link-loss, link-delay, link-reorder) are read by transport's LinkShapeFromSwitches.
- log_line.hpp: every log line of ours, LogLine (one call; netlint log_write refuses another write to stdout or stderr):
  in the game the game's own logger writes it (lobby\log_sink.cpp), never the thread that says it (s7-logq). A verdict a
  row reads is said with LogTold: in the row's log while a row listens, else in the game's, never in both (netlint row_line).
- stands.hpp: the marks the game's thread leaves as it goes (one store each), read by lobby\stand_watch.cpp for a copy that stands still.
- log_folder.hpp: LogFolder, the folder of the file this copy's stderr goes to (its log), empty when none (DC1's
  PartnerLogOwnFolder): a desync's files (session desync_files.hpp) go beside it.
