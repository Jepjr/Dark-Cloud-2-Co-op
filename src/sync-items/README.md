sync-items: things with an id never given twice, between groups apart (s9-items-by-id, s9-photos-apart; plan.md stage 9); core, players, game_api.hpp.
A building one group puts down stands once in every group's town, and one taken up is gone from all. DC1's answer: coop_items.cpp.
Today: a Georama town's parts, its river, the parts held, the album's pictures and the aquarium's fish. The link tells and is told (link\link_words.ipp).
- table.hpp: the table (g_things: SHARED, summed, in the anchor and the state set). Entry i of a town is part i of the game's record.
- things.cpp: LookThings. A town is looked at when the game saved it or a part held moved, and each frame while it is built and nobody is apart. A part that is the same keeps its
  id through the game's packing; one left and a new one of the same part are one moved; the rest are gone or new. What a town has alike
  in every group (its first parts, put as it loads) is named by what it is; what a player puts is the next of a chain that each group
  runs on its own once it parts. Cut off with the Georama mode open, what it did by then is in both worlds: looked at there, told to nobody
  (ThingsCut; row test_drop_kept_georama). The table's bytes, and what is kept beside the save (players beside_save.hpp).
- town.cpp: PutThing, on every copy of a hearing group at one frame: it waits in the table, and is in for the words from then on.
  SettleTown, at each frame's end: what waits goes into the record together, then the town is loaded again if the group stands in it.
  - The parts held are a sum: each id counts once what it took and what it gave back, also after it is gone. Below none it is owed.
    What is owed takes out the highest id put down apart (DC1 PutTown's stock), else the next of that part got pays it.
  - Changed or moved in both: the one changed more often, then the higher bytes. Gone wins. A villager in two houses: the lower id keeps it.
  - A part whose base is not here yet waits; one whose base went or stands elsewhere than as it was told goes back to the parts held.
  - What still waits once everyone is together is let go, its part held again; a town's own event (a door's) holds the town as the mode does.
  - The one too many is of what was put down in this parting, never what stood before it (FollowThings).
  - Both on one spot: the higher id goes back, asked of the game's own CheckEditParts once the town is loaded (OneASpot), and taken
    up by the game's own RemoveEditParts.
- photos.cpp: the album's pictures. A thing larger than a command's 40 bytes is told as a head (what it is, its size and sum) and its parts,
  in order, in a stream beside the plain words' (core words_had.hpp LargeEpoch), so no word waits behind it; the table puts it together, the
  same on every copy at each frame, and it is in once the last part is and the sum fits.
  - The album's 30 places are the game's: what is told past them waits in the table and is kept beside a save (SavePictures).
  - A player's own pictures in its own group (s9-photos-together) come in its input, by the same head and parts, and go to its step
    (players pictures.cpp RunPictures), never through the streams between groups; with no place free they wait as another group's do.
  - Nothing goes in or out for another group while a player of this one has a menu open: the menu keeps a place in hand (InHands).
- fish.cpp: the aquarium's fish (s9-aquarium-apart; decision 55, shared by the host's setting, the default), the same way: a head and three
  parts. A fish is never named by its bytes (its clock moves them): a place keeps its id while the same kind lies in it; one gone from a
  place and found in another moved. What an act changed counts (rev), the clock's never. Changed in two groups: more often, then the higher
  bytes; gone wins. Into its place (a higher id there makes room: DC1 PutTown), else its tank's first free; none, or the breeding tank's
  sex taken: it waits, kept beside a save. FishPlaceSet is its one write of a tank; the menus' acts run the
  game's own lines (players fish_acts.cpp; s9-aquarium-acts) and say here which fish changed, moved or left (FishChanged, FishMoved, FishLeft).
- row.cpp: a test row's acts and lines, never called in play (the pictures' are at the end of photos.cpp).
- Not followed, said in the log: the parts of a town past 512, river cells past 16384.
- Rows: debug\test\tests\test_items_by_id.py; the twins ids-off (a place for an id: NextId) and moves-anew (a moved part is another: LookParts), photos-untold, photos-together-untold, aquarium-untold, aquarium-acts-unnamed.
