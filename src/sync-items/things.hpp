// things.hpp: things with an id never given twice (s9-items-by-id; design-principles B1, G1). Jep, 2026-12-16.
// A building of a Georama town is one thing for everyone, however many groups the players are in: put down by one group, it
// stands in every group's record once; taken up by one, it is gone from all. DC1's answer: coop_items.cpp (an id a thing,
// "here" and "gone for good", found by looking at the lists, the later of two states, the lower id stays).
// DC2 keeps a town as a list whose places are packed again at each save (editdata.cpp CEditMap::SaveData), so a place in it
// means nothing between groups: this table says which id lies in which place, on every copy alike.
// Ids: what both groups have alike (a town's first parts, put by the game as it loads) is named by what it is; what a player puts
// is the next of a chain that each group runs on its own from the moment it parts.
// Found by looking (LookThings, after each step: when a town was saved, a count of parts held moved, or a town being built changed), put in on one tick
// by every copy of a hearing group (PutThing). Nothing here knows the link: it says what to tell, and is told.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/core/world_word.hpp"
#include "coop/players/player_table.hpp"

class CFishAquarium; // (the game's: userdata.hpp)

namespace coop::sync {

// The players of this copy's group, as bits, each frame before anything below: the table begins with the first, and its
// chain of ids parts from another group's as the players do.
void FollowThings(std::uint32_t group);
// Who is apart from this group, as the leader's copy has it: the thing that says so to its group where the table has another (one who
// left for good is apart no more), or nothing. Given in the leader's input: one copy decides, on one frame for all.
std::optional<WorldThing> ApartToSay(std::uint32_t apart);
// What is to be told of the group's things, in its order: the caller's, filled by every copy alike and told by the leader's.
using ThingsSaid = std::vector<WorldThing>;
// What changed since the last look gets its ids.
void LookThings(ThingsSaid &say);

// Whether LookThings has seen every change: not while the Georama mode is open (with somebody apart it keeps its changes until it ends).
bool ThingsLooked();
// Whether something another group told waits to be tried (SettleTown): not what rests on a thing nobody told yet.
bool ThingsSettle();

// This copy is cut off from its group (s9-drop-kept) while the Georama mode is open: what was made, put and taken up by now is in both
// worlds, and the look as the mode ends would find it as this group's alone. Its town and the parts held are looked at here, told to nobody.
void ThingsCut();
// LookThings on a copy that goes to its friends with the mode open: its world ends there, so what was built is told as it stands.
void LookThingsOpen(ThingsSaid &say);

// One of another group's: it waits in the table, on every copy of the group and in an arriver's, and is in from then on. At the end
// of each frame what waits goes into the record together, once no more of it comes and nobody's hands are on the town
// (asked then, of what every copy has alike), and the town this group stands in is made again from the record.
void PutThing(const WorldThing &thing);
// album_in_hands: a player of this group has a menu open, as the frame's input says (the same on every copy of the group): the game's menu
// keeps the album's place it moves a picture to from its question to its answer (inventmn.cpp menu_invent_command_info_move_album_Space_info),
// so no picture of another group goes in or out meanwhile (photos.cpp). chest_open: a player has a chest of the town open (players event_slot.hpp
// AnyTownChest): the part it stands on keeps its place.
void SettleTown(ThingsSaid &say, bool album_in_hands = false, bool chest_open = false);
// Whether the table has room for more to wait: the leader gives things only then. An event, the Georama mode or a house does not hold
// them back (they wait in the table, SettleTown), so the plain words behind them are not held up either.
bool ThingsMayCome();
// ... and for one more picture (photos.cpp): what is told past the album's places waits in the table, never let go.
bool PicturesMayCome();
// ... and for any large thing's parts (a picture's, a fish's): the link gives them only then.
bool LargeMayCome();

// The aquarium's fish (fish.cpp; s9-aquarium-apart; decision 55: shared by the host's setting, the default). What another group told goes into
// a tank through this one function: a fish (an item's 108 bytes, put by the game's own copy of an item) into a place of a tank, or the place emptied
// (fish null). The menus' acts run the game's own lines instead (players fish_acts.cpp).
void FishPlaceSet(int tank, int place, const unsigned char *fish);
// Where the shared aquarium is now (players.hpp SharedAquarium: the game's record's, or beside it while each player's own is in: decision
// 161), handed in at the copy's start (link RecordsStart), as SetTownBuilt is: sync-items includes no players' unit of it. The table, the
// tells and what waits are the shared one's always; the acts name a fish of a player's own by its place (FishFind).
void SetSharedAquarium(CFishAquarium *(*shared)());
// The places of a player's bag as it is now (players LiveBagOf), handed in there too: a fish taken twice goes out of one (fish.cpp GiveBack).
void SetBagBoard(std::span<unsigned char> (*board)(PlayerNo player));
// The aquarium's acts' part of the table (players FishTable, where each is said; s9-aquarium-acts), a fish given as its place in the save.
void         *FishFind(std::uint64_t id);
std::uint64_t FishIdOf(const void *place);
void          FishChanged(const void *place);
void          FishLeft(const void *place, int taker);
bool          FishTimeBy(const void *place, int player);
void          FishMoved(const void *from, const void *to);

// A player's own pictures in its own group (photos.cpp; s9-photos-together; players PlayerPictures), said in its own input: its shot's
// record; a picture its menu took out, by its id, or a sort; and a picture for the album as a large thing's head and parts (menus: its
// menu's, not its shot's). Every copy of the group puts them in on one frame (PutOwnPicture) and hands each to the player's step.
WorldThing SayOwnShot(const PlayerShotWord &shot);
WorldThing SayOwnAsk(const PictureAsk &ask);
void       SayOwnPicture(ThingsSaid &say, PlayerNo player, std::uint64_t serial, bool menus, const PlayerShot &picture);
void       PutOwnPicture(PlayerNo player, const WorldThing &thing);

// The game has loaded a town from its record (the seam CoopSeamTownPartsLoaded): its first parts named; and of two buildings put
// on one spot by groups apart, the lower id stays and the other goes back to the parts held (DC1 coop_items.cpp PutTown).
void ThingsTownLoaded(ThingsSaid &say);

// The table as an arriver's anchor carries it (every copy's the same, so summed: link OwnStaticsPart).
std::vector<unsigned char> ThingsBytes();
bool                       TakeThings(std::span<const unsigned char> bytes, bool put = true); // false: not a table of this build's (put false: only whether it is)
void                       StartThings(); // the table in the registry (the copy's start): a session's end empties it

// A row's: the player's part put on the first spot the town has for it (last: on the last one; same: the middle one, and on top of
// it the first part that rests on it: its number, 0 none), as the Georama mode puts it; and the town's buildings and how many of a
// part are held, as one line.
enum class RowSpot : std::uint8_t { kFirst, kLast, kSame };
struct RowPutting {
    bool put = false;
    int  upper = 0;
};
RowPutting  RowBuild(int part, RowSpot spot);
bool        RowMakes(int part, int made, RowSpot spot); // ... so many made and one put, the mode open still: nothing saved
bool        RowPaints(int part, bool again); // ... the town's first such part painted, and the town saved, as a builder's own step does; again: another colour, whose bytes are lower
void        RowHold(int part, int count);
int         RowHeld(int part);
std::string RowThings(int part);
// Whether anyone builds the town's Georama (players georama_own.hpp AnyoneBuilds), handed in at the copy's start (link RecordsStart):
// sync-items includes no players' unit of it.
void        SetTownBuilt(bool (*built)());
bool        TownBuilt();
// The town stood in is loaded again for another group's building (SettleTown), told at its begin and its end, outside any load of the game's: it
// begins the town's part memory once more, so it is a load of its own in the record a comer counts from (link TownReloads). Handed in as SetTownBuilt.
void        SetTownReloads(void (*reloads)(bool begins));
// test_georama_own.py's: the nearest place (at: in and out) where the town takes the part with room all round, and one can stand; how
// many the parts menu would hand out (the game's UndoPlaceParts reckons the same); those that stand, each with its place, and those held.
bool        RowRoom(int part, float (&at)[4]);
int         RowLeft(int part);
std::string RowStand(int part);
// test_georama_builder_quits's: the town's requests that are met ("none": none), as the mode's end compares them; and trees put down till one more
// meets a request: that tree's part, 0 with none that does.
std::string RowRequests();
int         RowNearRequest();
// test_town_again.py's: the parts that stand in the town played now, how many of them stand where another of the same kind does, and how
// many its record has; empty in no town.
std::string RowParts();
// test_culture_kept.py's: parts with culture points put into the town played now till it has as many points as asked, and the town saved as the
// Georama mode ends (how many were put, and the town's points); and its points in the record, by what stands there, and the conditions met.
std::string RowCultureUp(int wanted);
std::string RowCulture();
// test_items_moved_town's: what is done together, then by two groups apart, in its order (row.cpp says each; cut: by the group of
// the player cut off), as one line; and the town of it as one line: parts, houses, parts not shown, held, and who lives in one.
enum class RowAct : std::uint8_t { kTogether, kMoves, kBuilds, kMakes, kRaises };
inline constexpr int kRowDone = 201;      // ... and one each group makes as its last act: as many held, so many groups' words are in
inline constexpr int kRowDestroyed = 200; // a part no town's list has: held and destroyed alone
int         RowHouse(); // the first part of the town a villager can live in
std::string RowMove(RowAct act, int house, bool cut);
int         RowOld(int house); // a small part put down before the parting, of which each group then uses the last one held
std::string RowTown(int house, int old);
// test_photos_apart_town's: made-up pictures by number (each one's pixels its own), put as a shot is stored; taken out as the menu does;
// whether all have come and `wait` of them stand for want of a place, everyone together; how many of those come back the same from the
// bytes a save keeps; and the album as one line: which numbers it has,
// its sum in order with every pixel, how many wait and how many still come.
void        RowPictures(int from, int count);
void        RowPicturesGone(int from, int count);
bool        RowPicturesWait(int wait);
int         RowPicturesKept();
std::string RowPicturesSaid();
// test_aquarium_apart_town's: a made-up fish by number (the game's own fish item, its name its number) into a tank's first free place, of a
// sex; the fish of that number taken out (-1: every fish); and the aquarium as one line: places used, which numbers, its sum place by place
// (each fish past its clock), how many wait and how many still come.
// record: into the game's record's aquarium (a player's own while not shared, in its pass), else the shared one. RowFishNumbers: the row's
// fish an aquarium holds, as bits of their numbers.
void          RowFish(int number, int tank, int sex, bool record = false);
std::uint64_t RowFishNumbers(const CFishAquarium &aquarium);
void        RowFishGone(int number);
std::string RowFishSaid();

} // namespace coop::sync
