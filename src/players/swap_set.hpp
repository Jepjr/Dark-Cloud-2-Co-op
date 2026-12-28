// swap_set.hpp: the swap set (plan.md stage 6 task 4; design-principles A3): the game's globals that name "the player", each
// player's copy of them, and the exchange around a player's pass. Internal to players. Jep, 2026-12-08.
// Between passes the game's own globals hold one player's values, the holder: the place's resident (players.hpp Resident), put
// there by Handover and by nothing else (a per-tick check, RolesCheck). Every player has its own copy, the holder's included:
// the holder's pass puts its pad and camera angle in (Hold) and its copy takes what the pass left (Keep); another player's pass
// exchanges: Enter keeps the globals' values aside and puts the player's copy in; Leave takes what the pass left back into the
// player's copy and puts the kept values back. What a player's pass writes stays that player's; the holder's values come back
// bit-equal (the round trip, checked by the players_swap_round_trip row).
#pragma once

#include <optional>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/players.hpp"

namespace coop::swap {

// The swap part in the checksum's registry ("swap p<n>": each player's copies), at the players' start (PlayersStart) as every
// player part is, so the parts a link counts at its open are fixed however and whenever its players come in (s8-join: a
// part registered at the first binding, a place's start with a player in, grew the count after a leader's open).
void Start();

// A mod's own per-player values (state mod_door.hpp; debug\notes\mod-door.md), lines after the table's: a player's begins as the
// value's start value, never as another player's, and is a checksum part of its own; one of a place ends with every place.
// BindModValues: at a place's start, those not bound. The rest of the door's: players.hpp ModDoorShut, ModValuesCarried.
void BindModValues();
// A mod's per-player values of a place, the player gone out of it: at their start values again, as they are where it goes (StepOut).
void ModPlaceValuesOver(PlayerNo player);
// One of them written whole, wherever the player's is now, and its own from then on: a joiner's first place leaves it alone (CopyLive).
// False: no registered value of a player's is at that address.
bool PutModOwn(PlayerNo player, const void *address, const void *from);
// A mod's per-player value kept with the save (players mod_saved.hpp), wherever the player's is now; and the player's put there. Never
// the variable while nobody holds the globals: it is the game's record's then, which mod_saved.cpp reads and writes itself.
std::vector<unsigned char> SavedMod(PlayerNo player, const mods::Registered &mod);
void PutSavedMod(PlayerNo player, const mods::Registered &mod, const unsigned char *from);
// The player's records of them at their start (a session's start: its line in the record registry, start.cpp).
void ResetSavedMods(PlayerNo player);

// What a field's bytes are (design-principles B1, C4), three kinds:
//   kValue    a value of the step: summed per player (the part "swap") and carried
//   kAddress  it holds this process's addresses (a pointer, a scene entry, an object with pointers in it): never summed or
//             carried as bytes; a joiner's is made by its own load of the place
//   kView     a value the draw of the copy that shows the player advances (its message strip, a cursor's fade): the player's
//             own on each copy, never summed or carried, never read by the step
enum class Kind : unsigned char { kValue, kAddress, kView };
// The swap set is one fixed table (swap_set.cpp kTable): every field's name, place, kind and whether a drawing pass exchanges
// it, in the one order every copy exchanges and sums them in. Nothing joins the set at first use: a routine's seam hands in
// where its field is (Bind), and the field takes its own line's place whenever that happens. A name with no line is refused
// and counted (Unlisted; the round trip row reads 0).
// Bind: the field of that name is at address (once; again for the same address does nothing). Every player's copy starts as
// the field's value now. False: no line of that name.
bool Bind(void *address, int size, const char *name);
// The same for a line of kind kAddress and of kind kView. The call names the kind as the line does: a call whose line says
// another kind is refused and counted with the unlisted, and steplint reads the kind from the call it finds in the build
// (a view field or an address is no summed field to its reader rule).
bool BindAddress(void *address, int size, const char *name);
bool BindView(void *address, int size, const char *name);
// For the routine seams alone (CoopSeamActorStatic, CoopSeamActorAddress: the game's routine hands a name, and its kind
// is its line's).
bool BindByLine(void *address, int size, const char *name);
// A kept field (a session value): each player's value is its own record's bytes (store(player), size bytes), not a copy the
// swap set makes: a player's record is its own from the start and is never filled from another player's values (bags.hpp).
// While no player holds the globals a kept field's value is the resting player's (Resting): a hand-over from nobody puts it back in that
// player's record, and one to nobody leaves the last holder's in (DCO2-NEW-coop-s7-continue-slot: the first holder took the resting bag).
// apart, aside: a kept field whose players' values are their own only while apart() says so (bags.hpp: the aquarium while it is not
// shared). While not, no pass exchanges it, the globals hold one value for everyone, and the value they would hold (the holder's,
// or the resting player's) is at aside, which a hand-over moves as it moves the globals. Neither: always apart.
using Store = unsigned char *(*)(PlayerNo player);
using Apart = bool (*)();
bool BindKept(void *address, int size, const char *name, Store store, Apart apart = nullptr, void *aside = nullptr);
// A line's static as its seam hands it in: the first bytes of a `first` line's are kept, and each binding starts it with them.
void NoteFirst(const void *address, int size, const char *name);
bool Has(const void *address);
int  Unlisted();
// The player's copy of a bound field, its size bytes (nullptr: not bound): what the next exchange puts in, to stage or set it
// (a body's placement, a pad image). It is not the player's value now: the globals hold that for the holder between passes and
// for the player whose copy an exchange put in (a pass, a copy's view pass), and the holder's is kept aside meanwhile. Every
// read of a player's value goes through ValueAt.
unsigned char *StagedCopy(PlayerNo player, const void *address);
// Where the player's value of a bound field is now, its size bytes (nullptr: not bound): the globals' for the player whose
// values they hold now (Live), the kept bytes for the holder while another player's copy is in, else the player's copy. The one
// answer to "which player's value is this" (s7-party-life: a party row read the holder's value from the globals while the
// view pass had the view's player's copy in).
const unsigned char *ValueAt(PlayerNo player, const void *address);
const unsigned char *ValueNamed(PlayerNo player, const char *name); // ... of the line of that name (a static of the game's its seam alone names)
// The same place to write (a bag put in or taken out inside a pass: bags.cpp PlaceOfBag), and the player whose value the field's globals
// hold now: the one whose copy an exchange put in this field, else the holder (nothing: no player holds them).
unsigned char *PlaceOf(PlayerNo player, const void *address);
std::optional<PlayerNo> ValueIn(const void *address);
// Whether the game's globals hold the player's values right now: the player whose copy an exchange put in, else, with none in,
// the holder (Holds). The question a reader or a block that runs as the player asks; Holds is the exchange's own question.
bool Live(PlayerNo player);
// Whether an exchange has a player's copy in now (Enter or EnterView to Leave): a change of what the globals hold waits for its end.
bool Exchanging();
// The player's copy of every field it has no value of yet begins as the field's line says (swap_set.cpp Comes): at the line's own start,
// so nothing the resident is doing comes with it, or at the resident's value where that is the place's (a body placed in a place; what it
// carries from an earlier place, its bag and battle view, stays its own).
void CopyLive(PlayerNo player);
// One field by its line's name: the player's becomes the value another holds now; and the value the player holds (nullptr: unbound).
void                 TakeValue(PlayerNo player, PlayerNo from, const char *name);
const unsigned char *NamedValue(PlayerNo player, const char *name);
// One field's copy is the player's own (no CopyLive takes another's over it) exactly where the field `as` is.
void OwnAs(PlayerNo player, const char *name, const char *as);
// The field itself, while the globals hold the player's values (Live; else nullptr): a pass's own write of it.
unsigned char *LiveNamed(PlayerNo player, const char *name);
// A session's start (players StartPlayersSession): every field unbound, nobody holds the globals, and whose bag the record holds nobody knows.
void SessionStarts();
// A place's start (bodies.cpp NewPlace, and the selftests' places: one order for both): the door of the mods' values shut and the place's before
// it unbound, which this set knows itself. A session's first has none before it: every field, holder and last player goes, but not who rests
// (Rests), whom an anchor or a give named since the session's start (s10-join-bag-seats: it went too, and the lowest player had the bag again).
void PlaceStarts(Place place);
// Whether no copy of the player's holds a value of its own (a row's check after a leave).
bool OwnsNothing(PlayerNo player);
// The player's line of the record registry (records.hpp): its copies hold nothing of its own (the leave, a session's start).
void ResetPlayer(PlayerNo player);
// The same for what this copy's own drawing wrote in mods' variables with the player's values in (and with nobody's: a drawing's counter anew).
void ResetOwnWrites(PlayerNo player);

// The IN_PARTY bit of the shared party list is each player's (census 1, a8): its own part of the exchange.
void SetPartyBits(PlayerNo player, unsigned bits);
unsigned LivePartyBits();
// The player's party bits now (as Now answers for a field: the globals' for the player whose values they hold, else its copy), and
// the globals' bits written (support.cpp: the game's own pick of another player's bits, the globals' put back right after).
unsigned PartyBitsOf(PlayerNo player);
void     PutLivePartyBits(unsigned bits);

void Enter(PlayerNo player, bool draw);
// A copy's draw of one player's own things (its HUD): the player's whole copy in, as a step pass holds it, with the camera
// the frame draws from left as it is. Leave(player, false) takes it out.
void EnterView(PlayerNo player);
void Leave(PlayerNo player, bool draw);
// The holder's pass: Hold puts its pad fields and camera angle in (its own PlayerInput, as every player's), Keep takes every
// field into its copy after (its row whole: a hand-over is then only "put the new holder's copy in").
void Hold(PlayerNo player, bool draw);
void Keep(PlayerNo player, bool draw);
// The one change of whose values the globals hold: from's copy takes the globals (its last state), to's copy goes in. With
// nobody holding them (from nothing) the globals' values are the game's own and become to's, but a kept field's, which are its
// resting player's (Resting) and go back to that player's record; to nobody, they stay from's, who is the resting player from
// then on. The holder stays the holder across places: what the game changes outside a pass (an event, a menu, a
// loaded save) is the holder's, in every place.
void Handover(std::optional<PlayerNo> from, std::optional<PlayerNo> to);
std::optional<HolderNo> Holder();
// The resting player: whose value every kept field has in the globals (the bag of the game's record) while no player holds them. Said by who
// knows it (Rests), else by the last hand-over; with neither (a session's start, a save's load: no bag is laid yet) the lowest player in. The
// one answer, and the one place that may take the lowest for it (playerlint resting_guess; DCO2-NEW-coop-s10-join-bag-seats).
std::optional<PlayerNo> Resting();
// It is that player from here, or nobody is known to be (nothing). It counts while no player holds the globals, and a hand-over ends it.
void Rests(std::optional<PlayerNo> player);
// Whether the game's globals hold this player's values between passes (the one question about the holder a player asks).
bool Holds(PlayerNo player);
// Whether the game's globals still are this player's values between passes: its holder's, or, with no holder, whoever held them last.
bool InGlobals(PlayerNo player);
// A copy that arrived, before its first place starts: they are the player's on the copy its anchor is of (players.hpp TakeGlobals).
void Brought(PlayerNo player);

// The round trip (DC2_SWAP_CHECK=1): every field's live bytes, in order.
std::vector<unsigned char> Snapshot();
const char *FirstDifferent(const std::vector<unsigned char> &a, const std::vector<unsigned char> &b);
// Enter then Leave with nothing between: the live values and the player's copy come back bit-equal.
bool PureRoundTrip(PlayerNo player);
int FieldCount();
int ValueFieldCount(); // ... of those, the value fields: what a view pass's write guard guards (a view field may be handed in by a draw)

// A townsperson's status without a player's pick, as the game's own leaves the one picked before (SetPartyCharaStatus, userdata.cpp): in its
// house, else joined; one nobody picked: as it is. The rest of the status is the world's.
int UnpickedStatus(int status);
// A view pass's write guard (players.hpp ViewWrites): every value field's live bytes, then the party bits; PutValues puts them
// back and names the first field found changed ("" when none was).
std::vector<unsigned char> ValueSnapshot();
// What a view writes in a mod's variable the build found (a counter of its drawing) stays this copy's, that player's: the step's values are back at its end.
void OwnViewBegins();
void OwnViewEnds();
const char *PutValues(const std::vector<unsigned char> &values);

// pads.cpp: the angle of the camera the place's step turns the left stick by (nullptr: none), and the player's this tick.
float *StepCameraAngle();
bool   PlayerYaw(PlayerNo player, float &yaw);
// pads.cpp: the game's one eye_reverse option (nullptr: no save), and the player's own this tick (its PlayerInput's): a step
// pass puts it in as it puts the yaw, and the way back puts this copy's option back.
signed char *EyeReverseOption();
bool         PlayerEyeReverse(PlayerNo player, signed char &eye_reverse);

} // namespace coop::swap
