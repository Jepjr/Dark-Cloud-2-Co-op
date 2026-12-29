// loan.hpp: the hero loan (setup-decisions 122, DC1's README-players.md and debugunlock.md; plan.md 7 a2). Jep, 2026-12-09.
// Each player plays a different person, so with more than one player in, every person a player plays is playable from the
// start: a person the story has not joined (its bit of the save's party, CUserDataManager::party_member) is LENT. The game's
// reads that decide what a player may do (CheckQuickChange, GetEnableCharaChangeFlag, the menus' party reads: the seams
// CoopSeamHeroLoanParty and CoopSeamHeroLoanChange) see a lent person as joined; the story's own reads keep the save's party:
// the scripts' party query and the floor's drops read party_member with no seam, and the scripts' change check
// (_CHECK_ENABLE_CHARA_CHANGE: the georama events' gates, the defeat sequence) runs inside CoopSeamStoryPartyRead, where
// nothing is lent. Two conditions in CMenuChrCngMenu read party_member inline (the healing check for "Monica hurt", the power
// item): CoopSeamHeroLoanLend lends to them, the story's bits put back right after. The story's own party is never kept written.
// The lent person plays on its own record (chara_data): before the story's join that is the game's initial one
// (CUserDataManager::Initialize, LanguageEquipChange: its default weapons; the story's join grants no weapon). Its record as
// the story left it is kept when the loan begins (nothing of the game's record is written: the kept record alone knows its own
// items); every save image is built with the kept record in (CoopSeamSaveImageLoans), and the loan's end puts it back. Items
// are game progress and save as usual (DC1's rule): before the kept record goes back, an item the lent record holds that came
// from a bag (an equip slot holding another item number than the kept record's) goes back to a bag, through the game's own
// swap with its own item where that is, else to a free place of its player's bag, and Monica's active items by the game's own
// LeaveMonicaItemCheck. A save made with an active person lent
// saves the story's first person as active. The loan ends when the story joins
// the person or when it is no player's any more (its player quit or plays another), never because a player dropped, the lent person's own neither:
// the kept record goes back into the game's record and the story's stands from then on. A loaded save is the story's: its records are the ones kept from then.
// A hero the story has had and took out for a while (Monica: Mount Gundor's floors 17 to 21, chapter 8 to the mine's floor 5) is played on as
// its own: no record is kept, and what its weapons and life win, and what it wears, stays on it in every save and when the story takes it back.
// A player in another place: their bag, and their hero's record, are written by their own copy alone. A loan that ends here leaves both as last
// told; and a lent person here whose own item lies in such a bag keeps what they have on instead (it is that player's from there on).
// A loan is of the game's world, a town or a floor: none begins outside it (the title, whose record a New Game's InitSaveData
// replaces and whose party the New Game's story then sets), and one of a world the game left is dropped, nothing written.
// A lent person's player never holds the story's globals while a member's person is the story's (bodies.cpp Resident): the
// story's own scenes run as its own party's person.
// Not lent: the forms (the Ridepod, a monster form) follow the game's own rule for their person (GetEnableCharaChangeFlag reads
// the person's party bit; the monster form also its badge box).
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "coop/core/player_types.hpp"

namespace coop::loan {

// Once a tick, at its start (the pad read), on every copy: loans begin and end by the rule above.
void Step();
// The story's party, a word a person or form (sync-world's kStoryParty): in it or not, and of a hero whether the scenes let it be changed to
// (the forms' change bits are the place's: SetEnvUserDataMan sets them as each town or floor starts).
std::uint32_t PartyWord(int chr_no);
// Another group's word of it, put in by the script commands' own routines. The loan of a hero whose player is in another place ends or begins at
// once, so the words behind it land on the right record. One of a player here waits for the next Step, whose changes of its bag are told as any are.
void PartyHeard(int chr_no, std::uint32_t word);
// A save was loaded into the game's record: what it holds is the story's, kept again at the next Step.
void SaveLoaded();
// The record registry's line (a session's start): nobody is lent, nothing written back.
void ResetLoans();
// The story takes Monica out of its party: her active items go to the bag of the player who holds her (one who dropped keeps her), on every
// copy, by the game's own routine; one that bag has no place for stays on her and a pile past its most is cut, as in the game. False: nobody holds her, the bag in the game's.
// With her player in another place, or dropped, nothing moves here: they stay on her till her next loan begins with that player there.
// Run at the story's own command (CoopSeamMonicaLeaves). ends: the session closes, and no copy does it after. The first ending's command runs once the session is over and its other players are let
// go, so there it is run as the session closes (link_api.ipp CloseEnded), and the command finds her places empty.
bool MonicaLeaves(bool ends);
// Whether the story of the game's record has met Monica: she is in its party, or was (the lobby's offer, core may_play.hpp).
bool MonicaMet();
// Around a read of who may be changed to as the story has it (CoopSeamStoryPartyRead, and the defeat's own question: downs.cpp HeroLeft): nothing is
// lent to the reads inside, and a defeat finds no hero another player plays. Begun and ended in one routine.
void StoryPartyRead(bool start);
// The monster form Monica was last in or is to be in (the game's monster_id), whoever holds the globals and whoever plays her: hers as her player
// has it while that player is in this place, else as it was last. Every save image has it: with a badge player leading, the globals hold that badge's.
std::int16_t MonicaForm();
// The persons lent now, as party bits by USER_CHARA (a row's line). Before the first Step of a world, on a copy that arrived too: those it lends.
unsigned LentBits();
// The world's key items as a save holds them (key_items.hpp ForSave), taken before its image puts a lent hero's items elsewhere.
std::vector<std::int16_t> KeysForSave();
// What the last image built has otherwise than the game's record as it is played, for the copy its anchor goes to (s10-lent-worn): who is lent and
// to whom, and whole, each hero's record and the item board the image was given another of. Read right after that image's anchor is made.
std::vector<unsigned char> AsPlayed();
// Whether those bytes are one; and they are taken: after the anchor's document and bags are in (the document's record of a lent hero is its own,
// kept for the loan's end), before the place starts, which loads a hero's body by what it wears.
bool AsPlayedFits(std::span<const unsigned char> bytes);
void TakeAsPlayed(std::span<const unsigned char> bytes);
// The copy's start: the checksum's part "loan".
void Start();
// The player's part of a save image's bracket (its bag as it was) to {} (the record registry's line; empty between calls).
void ResetBracket(PlayerNo player);

} // namespace coop::loan
