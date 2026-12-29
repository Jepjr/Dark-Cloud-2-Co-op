sync-world: the shared world's record between groups apart (s9-world-words; plan.md stage 9); core, state, players, game_api.hpp.
A chest opened while players are apart is open for everyone, and the finder keeps what was in it. DC1's answer: coop_worlds.cpp
(its Progress and enum What). The link carries the words (link\link_words.ipp); this module finds them and puts them in.
- core\world_word.hpp: the list. One line a kind, with its rule:
  - on or off, the newest: story flags, map flags (a chest), floor marks. Both ways, as DC1's: the scripts clear story flags too.
  - on: a town's hints (requests and conditions told), costumes.
  - the newest: story counters and a request taken on (the scripts set both up and down), never "the greatest". Of a frame both sides of a cut may have: only where the value is
    still what it was (kCounterStill, kQuestStill; s9-drop-kept). Also a townsperson's number and status, a rod's bait (said whole), and a
    town's conditions met and culture (the game works both out again at the town's next load).
  - the furthest: the world's clock, day and hour in one (s10-time-of-day): said each quarter of an hour, so at every change of the time of day; it waits in the table (WordsHad::clock) while a scene runs (SettleClock).
  - the greatest: the story's point, a floor's visits, its Spheda, a request fulfilled, a scoop, a town begun, a fish's best size and weight,
    special items bought. The least: a floor's best time.
  - so many more: a floor's kills and the monster book's (both groups' count), photos taken, fish caught; more or fewer: medals; fewer: a
    townsperson's points spent (s9-items-plain: the plain fields, record.hpp Plain).
  - who is in the story's party, and which hero the scenes let be changed to (s9-joined-hero-kept): the newest, both ways, as the story flags, so a scene's flag
    and its party agree. Said after the heroes' numbers of the same look (Changed::after); put in by the script commands' own routines, and the loan of a hero whose
    player is elsewhere ends or begins with the word (players loan.hpp PartyHeard). A hero taken out stays its player's, lent. The forms' change bits are the place's.
  - an id had: ideas, inventions and photo subjects (packed lists: a place in them means nothing to another group).
  - a floor's own, put only on the same build of the same floor (floor.cpp, s9-drop-kept; DC1 kWhatFloorKeep, kWhatGate): its chests opened, its
    gates, the cells its small map shows, what its Map and Magic Crystal show (DC1 has no word for its two). Not its monsters (each group's own, as DC1's), nor a floor's own key and the chest that held one.
  - what a friend took of a place that stands loaded here (town_things.cpp, town-seen-same): a town's opened chest goes with its map flag, by the game's own
    DeleteTrBox; the three things that lie about for one visit (the handy stick, the repair tool, the memo) have a word of their own, kPickup.
  - its one owner's value: a player's gilda and bag, its hero's numbers, weapons and clothes; the Ridepod with Max's player, the
    monster badges with Monica's. A bag goes by its places, not by item: one copy alone writes a bag while its player is away.
  - another mod's values that last the session (kModWorldCell, kModOwnCell; state mod_door.hpp), four bytes a word: the world's as its last change left it,
    a player's own from the copy that player plays on (row test_mod_door_apart_town).
- tell.cpp: Changes. The record compared after each step with what it was (Shadow, the link's own from a parting on), so no
  place of the game's that writes it has to be known. The heroes' numbers twice a second, all else each frame.
- words.cpp: PutWords, on every copy of the hearing group at one frame; twice is once, and none before the
  one before it (g_had, core words_had.hpp: SHARED, summed, in the anchor; this group's own finds are in it too, s9-words-kept). A
  value out of its range, or an item the game has not, is refused and logged.
- Which villagers a group in a town has loaded, the day's or the night's (kind "villagers", s10-time-of-day): said before the place; who comes
  there loads the same ones (src\link CoopSeamVillagerTime, recipe 1840), whatever the hour is by then.
- The floor a player stands on and its build (kind "floor stood on", s9-same-floor): said after the place, put into the player's away row.
- Photos and the aquarium's fish are sync-items' things with an id (photos.cpp, fish.cpp).
- The fishing contest (contest.cpp): a fish entered is entered in every group's list, once; the list emptied by a result, the contest closed by its player and the
  rank are said. What the calendar begins and closes is each group's own clock's. Not carried: `tour.count`, the fish race's (closed in a session).
- Key items are players' one list (key_items.hpp): found and spent are said by the item and its id, like a thing's; the Treasure Chest Keys and the Crunchy Bread by how many. Georama parts and towns are sync-items'.
- Rows: debug\test\tests\test_world_words.py.
