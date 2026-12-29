// roster.hpp: the Roster (design-principles A5, B3, B4, F2; DC1 v0.4 items 18, 19): who is playing, which character each plays and
// where each plays from, one table every copy agrees on and the one place those questions are asked. Jep, 2026-12-08.
// In players: its rows are the player table's (SHARED, session), and view, sync-* and the test hooks already include players;
// session (core, wire, transport only: modules.toml) cannot be included from here and holds nothing the step reads: it will
// hand the commands below down as they arrive on a tick.
// A row: its state (out: never in this session; in; gone: it left), whether its own copy said it quit (DC1 DCO-889: written
// by the leave, cleared by the one command that takes a player in; no mark of it anywhere else), and its character: Max,
// Monica or a monster badge, as the player picked when it came in (F2: each held by one player). The form a character is in
// (the Ridepod, a monster) is the game's own per-player value (its active_chr_no in the swap set), never the Roster's.
// A row changes only by a command; the commands are the same on every copy on the same tick (the test hooks give them until
// stage 7's link does). One way in: TakeIn is join, rejoin and return alike. One way out: Leave runs the leave step (records.hpp).
// A gone player that did not say it quit keeps its character for its return; one that said so frees it.
// Game-free: built into the selftest (debug\build\selftest\players-selftest.cpp).
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

namespace coop::roster {

enum class Member : unsigned char { kOut, kIn, kGone };

// One player's row as every question reads it: SHARED values only. Where the player plays from (its seat on this PC, its
// link) is this copy's own and is asked of the player table (LocalPlayerOf): never through the row, so the step cannot.
struct Entry {
    PlayerNo  player;
    Member    state;
    bool      said_quit; // only while gone
    Character character; // the one it plays; gone: played last (held for it only while it has not said it quit); out: none
};
Entry Of(PlayerNo player);

bool In(PlayerNo player);
// The lowest player in, or nothing: nobody plays (no session; the plain game).
std::optional<PlayerNo> LowestIn();
// The player's character: nothing unless it is in.
std::optional<Character> CharacterOf(PlayerNo player);
// ... or, of one gone that is only elsewhere (Leave::elsewhere), the one it plays there for all this group knows: a trade made with it is.
std::optional<Character> CharacterAnywhere(PlayerNo player);
// Which of the two heroes the player plays, for what is Max's or Monica's alone (their records, their scenes): nothing unless
// it is in, and nothing for a badge.
std::optional<HeroId> PersonOf(PlayerNo player);
// The player in who plays this character, or nothing.
std::optional<PlayerNo> PlayerOf(Character character);
// Whose the character is, and what it wears: the player in who plays it, or the one gone who keeps it for its return; nobody's: nothing.
std::optional<PlayerNo> HolderOf(Character character);
// Whose a body is, on this player: a monster form is the character the game has that monster as (GameSaysWhose: also another badge than the
// player's own), else a badge player's own, else its hero's (HeroId::GamesPerson). So a change into a monster somebody plays is a change of character.
Character WhoseBody(PlayerNo player, HeroId body);
// Players' start alone. `monster`: the character that body is, where it is a monster's a hero's player would change into and may be played as one; nothing in the plain game.
void GameSaysWhose(std::optional<Character> (*monster)(PlayerNo, HeroId));
// Whether the player may take the character: nobody else in plays it and nobody else gone keeps it.
bool CharacterFree(Character character, PlayerNo for_player);
// The character a player coming in takes when it picks none: the one it kept, else first if free, else the first free one of those who may be
// played (core may_play.hpp). Never one that another player on its way in picked. Nothing: every one of them is taken.
std::optional<Character> FreeCharacter(PlayerNo for_player, Character first);

// The players on their way in, by what each picked in the lobby: said at the session's open by the copy that leads it, carried to an arriver with
// the rows, over as the player is taken in or its coming is over (ComesNoMore). Every copy of a group holds the same, so a place's start may ask it.
void                     ComesAs(PlayerNo player, std::optional<Character> pick); // (of a player never in; of another nothing)
void                     ComesNoMore(PlayerNo player);
std::optional<Character> PickOf(PlayerNo player); // of one on its way in: nothing for one in, gone, or that picked none
std::optional<PlayerNo>  PickerOf(Character character);

enum class Refusal : unsigned char { kNone, kAlreadyIn, kCharacterTaken, kNotIn };

// The commands. Each answers kNone when it changed the row, else why it changed nothing.
struct TakeIn {
    PlayerNo  player;
    Character character; // its pick
};
struct Leave {
    PlayerNo player;
    bool     said_quit; // its own copy said so (a quit); false: it dropped
    // Named gone by its silence while this group has it as parted (core apart.hpp): alive in another place for all anyone knows, and to be met
    // there. What it held in this place went as it stepped out; the rest (where it stands, its words' numbers, its values) its copy says only as it
    // changes, so it is as for any player parted: the row alone says gone. The leave step runs once it is over: a Leave that says quit.
    // A Leave that says quit is taken of any player gone who had not said so: it keeps its hero no more (DC1 netplay_hold.cpp:218).
    bool     elsewhere = false;
};
struct SetCharacter { // the trade's and the lobby's change of a player in
    PlayerNo  player;
    Character character;
    // Also from one gone who keeps it for its return: that one keeps the player's old character from here (a floor's rule, seal.hpp; DC1
    // coop_members.cpp Displaces, who then gets the next free member: with two heroes that is the taker's old one). Never from one in, nor from one gone
    // that is only elsewhere: it plays the character there (DC1 DCO-97).
    bool      from_gone = false;
};
// The hero trade's change (trade.hpp): two players in, or gone and only elsewhere, take each the other's character, in one command. One command for both
// because every row but these two must see each character held by one player at most before and after it: two SetCharacter commands
// would each be refused (the character is the other's) or pass through a row state where one character has two players.
struct Trade {
    PlayerNo first;
    PlayerNo second;
};
Refusal Apply(const TakeIn &command);
Refusal Apply(const Trade &command);
Refusal Apply(const Leave &command);
Refusal Apply(const SetCharacter &command);

// How a player gone went, as an arriver is told it (link RowsBytes, TakeRows): 0 dropped, 1 it said it quit, 2 only elsewhere; 0 for one not gone. Said and
// not worked out there from who is apart: that goes on after the leave. One dropped here is apart too once the copy with the rows is cut off, and
// one named gone while parted is so no more when the cut ends before its out is taken. Nothing: no such byte.
unsigned char        GoneByte(PlayerNo player);
std::optional<Leave> LeaveOf(PlayerNo player, unsigned char gone);

// A session's start: every row out, every record of every player {} (records.hpp StartLifetime). A copy's boot calls it; a
// copy that had a session calls players.hpp StartPlayersSession, which runs it and then empties the place.
void StartSession();

// The rows' own line of the record registry (players\start.cpp lists it; kept at the leave: the leave writes the row).
void ResetRow(PlayerNo player);

} // namespace coop::roster
