// words.hpp: the world's words between groups apart (s9-world-words; design-principles B1, B2, C1, C4, G1). Jep, 2026-12-16.
// One shared record, stepped by each group on its own while players are apart: what changes in it in one group is said to the
// rest, a word each (core world_word.hpp), and every copy of a hearing group puts it in on one tick (link link_words.ipp:
// its leader's command kWorld). DC1's answer: coop_worlds.cpp's Progress (QueueProgress, ApplyProgress, TakeProgressNow) and
// its enum What, found there by comparing too; DC2's list is its own record's.
// Found by comparing (tell.cpp): a shadow of the record from the moment of parting, compared after each step, so no place of
// the game's that writes the record has to be known, and what is said is the change and never the whole record.
// Each kind's rule is in its line of world_word.hpp: a bit's newest value, the newest, the greatest, so many more, an id had,
// or its one owner's value.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/core/words_had.hpp"
#include "coop/core/world_word.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/story_place.hpp"

namespace coop::sync {

// Puts the words in, on every copy of the group at the same tick, unless they were put in before or one before them was not
// (core words_had.hpp: a word's player, its epoch and its number). A word out of its range is refused and logged, the rest
// go in. player: whose words, and the owner of an owner's. Answers whether they went in now.
bool PutWords(PlayerNo player, std::uint32_t epoch, std::uint32_t number, std::span<const WorldWord> words);

// The furthest clock heard of another group (WordsHad::clock) into the record, once a frame on every copy of the group before its step: it only
// moves the clock on, never back. While a scene runs here, or a script has the clock stand, it waits: a scene keeps its own hour (s10-time-of-day).
void SettleClock();

// The words in the group's record, and the stream its own finds are numbered in: every copy's the same, so summed (link
// OwnStaticsPart) and carried to an arriver (link RowsBytes). Written between two steps, by the link alone.
WordsHad &Had();

// Where each player apart stands and every player's arrival (PlayerAway), as an arriver's anchor carries it: every copy's the same, so summed too.
inline constexpr std::size_t kAwayBytes = static_cast<std::size_t>(kMaxPlayers) * 52; // (13 words a player: AwayBytes)
std::vector<unsigned char>   AwayBytes();
std::vector<unsigned char>   AwayBytes(const PlayerAway (&rows)[kMaxPlayers]);
// ... and where a player in this copy's place stands, as its word says it (Changes) and a friend's town save carries it (link
// link_newcomer.ipp): its row with the map, the floor and its build or the house's door, and the villagers.
PlayerAway                   StandsAs(PlayerNo player);
void                         TakeAway(const unsigned char *bytes); // kAwayBytes of them

// What this copy's group changed since the last ask (tell.cpp). The world's words, for the group's leading copy to say, and
// each player's own, for the copy that plays it: every copy finds them all (the step is the same), each says its own part.
struct Changed {
    std::vector<WorldWord> world;
    std::vector<WorldWord> after; // the world's too, said after each player's own: who is in the story's party (a loan keeps or puts back a hero's numbers there)
    std::vector<WorldWord> own[kMaxPlayers]; // by the owner's row
    bool                   empty() const;
};
// The record as this copy's group had it at the last look: the link's own, from a parting until every player is together again
// (an argument, no global of ours: no step reads it).
struct Shadow;
struct ShadowEnds {
    void operator()(Shadow *shadow) const;
};
using ShadowPtr = std::unique_ptr<Shadow, ShadowEnds>;
// From here, the record as it is (nothing said of what came before); nothing while the game has no save. together: nobody is apart, so what
// is not carried is no loss to say in the log.
ShadowPtr ShadowStart(bool together = false);
// Whether a word says "so many more" (kills, the key items that are counted): put in on top of itself it counts twice. Any other is the
// same put in twice.
bool AddsUp(const WorldWord &word);
// slow: the heroes', the Ridepod's and the badges' numbers too (they change many times a second in a fight; the caller asks
// for them a few times a second), and what is not carried looked at (each said in the log once).
// stands: the exact place this copy stands in (PlayerAway::stands: the caller's, as it knows what a state is put in at).
void Changes(Shadow &shadow, Changed &changed, bool slow, std::uint32_t stands);
// The record as it is now, after words of others were put in (Changes asked just before): none of them is told back.
void ShadowAgain(Shadow &shadow);
// The next look says where this copy's group stands, whatever was said of it (its group changed).
void ShadowSayWhere(Shadow &shadow);
// A player's own values of other mods as they are now, every cell that is not at its start: for a group that may have put them back there.
void OwnModWords(PlayerNo player, Changed &changed);
// Another like it: a look that this copy's group does not take (link LastWords).
ShadowPtr ShadowCopy(const Shadow &shadow);
// Where the last look lies behind the record as it is now (the heroes' numbers, half a second at most), for an arriver: every
// copy of a group finds the same words under the same numbers, so an arriver's next look begins where its group's does.
std::vector<unsigned char> ShadowBehind(const Shadow &shadow);
bool                       ShadowPutBehind(Shadow &shadow, const unsigned char *bytes, std::size_t size); // false: malformed, as it was
bool                       ShadowBehindFits(const unsigned char *bytes, std::size_t size); // whether a look begun here would take it: asked before anything beside it is in force

// A row's questions of the record (testhooks), and a chest's flag set as its script sets it.
bool MapBit(int map, int bit);
void SetMapBit(int map, int bit);

// test_items_plain_town's: a subject photographed and so many medals won, by the game's own (LevelCheck, AddShutterNum,
// AddYarikomiMedal); and the plain record as one line: " subjects=<a bit each of those asked, in their order> photos= medals=".
void        RowPlain(int subject, int medals);
std::string RowPlainSaid(std::span<const int> subjects);

// The floor being built now (the one the save says its player is on): its record's place in the save plus one; nothing: no floor of the save's.
std::optional<std::uint32_t> FloorBuilt();
// ... and the floor a load that starts now goes to (the game's next loop a dungeon's: the floor its mode change is given, dng_main.cpp
// InitDungeonMain, else the save's; or LoadDungeonMapFile's own load told: the save's floor, as it reads it; from the town or another floor);
// nothing: it goes to no floor (a town, a house, the title, a menu).
std::optional<std::uint32_t> FloorLoading();
// LoadDungeonMapFile's load is of the save's floor (CoopSeamLoadFloor): told before its start, untold (with a town's) at a load's end.
void FloorLoadTold(bool told);
// A floor of a dungeon (stage) by its number there, as the save keeps it: its record's place in the save plus one; nothing: none.
std::optional<std::uint32_t> FloorOf(int stage, int floor_no);
// The town's place a load is of (CoopSeamLoadTown; players TownKeyAhead): told before its start, untold at a load's end (FloorLoadTold(false)).
void TownLoadTold(int map_no, int interior_no);
// The place a load that starts now goes to, as one key (s9-town-record): a floor (FloorLoading), a town's place told, or the town a mode
// change goes to; nothing: no place a player stands in (the title, a menu).
std::optional<PlaceKey> PlaceLoading();
// ... and a place ahead's (a go's, players story_place.hpp), the same key: for a load that is to start at the go (s9-go-to).
std::optional<PlaceKey> KeyAhead(const PlaceAhead &place);

void Start(); // the module's records in the registry (the copy's start, after players')

} // namespace coop::sync
