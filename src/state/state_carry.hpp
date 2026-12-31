// state_carry.hpp: the state as it is now, for the copy that comes back beside the others (s8-state-offer; DC1's
// netplay_stateset.cpp StateSetApplyCore: what each copy keeps as its own across the put). Jep, 2026-12-15.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "coop/state/load_again.hpp"

namespace coop::state {

struct BuiltAlike;
struct SnapshotPrep;
struct SetRead;
class PartsMs;

// A name of the place this copy stands in, its files loaded: the same on two copies only on the same floor of the same dungeon,
// or in the same town, with the same house or sub map and the same scene under way. 0: nowhere a state is put (a mode being
// left, the floor list, and the parts of a town the log names: the game's one Georama editor (each player's own editor bars nothing), a world's menu, a sub game none can load as it stands: the ledger).
std::uint64_t PlaceNow();
// Where this copy stands, for whom it meets (s9-drop-kept): PlaceNow, but a town with the game's one Georama mode open is that town as walked. The mode is
// the town's own view, and on a copy cut off it may be in the hands of a player who is not there to end it; no state is put there (PlaceNow 0). An event's menu on a floor, the
// floor list, is a place of its own for the same reason: who stands at it meets who stands at it.
std::uint64_t PlaceStood();

// Whether anyone builds the town's Georama (players georama_own.hpp AnyoneBuilds), handed in at the copy's start (link
// RecordsStart): state includes no players.
void SetTownBuilt(bool (*built)());

// Whether the sub game that runs is a fishing another copy can load as it stands (players bodies.hpp FishingServed), handed in with it.
void SetFishingServed(bool (*served)());
// Whether a Spheda shot runs by an unseen lead (players swing_body.hpp AnySwingByLead), handed in with it.
void SetSwingRuns(bool (*runs)());

// A part of the town read beside the play is whole: the scene lets go of the file it was made from.
void PartFileDone();

// Whether the floor is in the frame a menu opens in: the world's mode is the menu's until the game has made it, so no state is
// taken at that frame (beside an open own menu the mode between two frames is the world's).
bool MenuOpening();

// The next TakeState made ready on threads of its own (snapshot_prep.hpp): started by the first ask, held in `prep`; true once it is
// done. Asked between two frames, each frame until then.
bool TakeStateReady(std::shared_ptr<SnapshotPrep> &prep);

// The state set's bytes between two frames, the caller's thread held meanwhile (its pack is for a thread of its own:
// snapshot.hpp SnapshotPack). Not made (why): never, no set on this copy; not now, an arena not at its pinned place (a later load may put it there).
Take TakeState(std::vector<unsigned char> &set, std::shared_ptr<SnapshotPrep> prep, std::string *why);

// Another copy's bytes (unpacked) and its pad block put here, between two frames. This copy's own options stay its own, but Time
// Speed, the session's. alike: snapshot.hpp SnapshotApplyBytes. False (why): nothing of the set written.
// read, parts, zeros: the same.
struct PicturesAhead;
bool PutState(const std::vector<unsigned char> &set, const std::string &pad, const BuiltAlike &alike, std::string *why, const SetRead *read, PartsMs *parts,
              const SnapshotPrep *zeros, const PicturesAhead *ahead = nullptr);
// This copy's memory looked through on threads of its own for that put, as TakeStateReady for a take: true once it is done.
bool PutStateReady(std::shared_ptr<SnapshotPrep> &zeros);

// The fish prizes' table a script loads and reads (menuaqua.cpp LoadFishPrize, GetFishPrize): each copy's own file, its kind (0, 1) or
// -1 for none loaded; and this copy's made the giver's, before a put.
int  PrizeTable();
void PrizeTableAs(int kind);
// The town this copy is in as PlaceNow names it for one who walks there, whatever runs in it. 0: no town.
std::uint64_t TownWalked();
// Whether this place's start was a save's load and no script has taken that yet (INIT_LOOP_ARG::mc_load: an arrival's script asks it, and so does
// players HeldAtLoad): the mode's argument lies outside the set, so it goes beside a state, and is made the giver's at the put.
bool StartedByLoad();
void StartedByLoadAs(bool by_load);

} // namespace coop::state
