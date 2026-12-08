// snapshot.hpp: the game's state as bytes, taken and put back (s8-raw-copy; ported from DC1's snapshot_state.hpp). Jep, 2026-12-15.
// The state set: the globals darkchronicle.snapregions names (beside the exe; debug\build\snapregions.py makes it from the link
// map: the game's own but those its list leaves out, and ours marked SHARED or PER_ACTOR) and every arena block whose owner lies in
// the set (the main arena's, which the list names, and the pinned state block, state_heap.hpp, besides): an arena of a copy's own
// drawing is in no state. Sockets, sound, the renderer and each copy's own things are in no set; what inside it is each copy's
// own, and what of the world lies outside it, own_words.hpp says.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "coop/state/load_record.hpp"

namespace coop::state {

enum Kind : std::uint32_t { kGlobal = 1, kArena = 2 };

struct Region {
    std::uint32_t  kind;
    std::uint64_t  id; // a global's offset in the image, or the arena owner's
    unsigned char *start;
    std::size_t    size;
    std::string    name;
    std::size_t    lead = 0; // an arena's: its bytes before the base its owner was given
};

// This copy's state set now: the globals of its file, then its arenas. False (said on stderr) when the file is not this exe's.
bool SnapshotRegions(std::vector<Region> &out);
// Whether each of its arenas lies at its pinned place: only then can it be put on another copy.
bool SnapshotPinned(const std::vector<Region> &regions);
// The arenas left out of it, each with its size, for the logs.
std::string SnapshotLeftOut();

// The set as one run of bytes, for this copy or another of this build (DC1's SnapshotTakeBytes, SnapshotApplyBytes): the pages
// not all zero, tested and copied on helper threads while the caller waits, so it is one moment's state. Put: parsed whole
// first; an arena this copy never carved, or holds smaller, is carved at the giver's size; a block that then lies elsewhere than
// the giver's, or an own word whose thing this copy lacks, refuses the put (false, why), nothing written. No pointer is rewritten.
// `prep`: a preparation that is done, or none (snapshot_prep.hpp): the same bytes, sooner.
struct SnapshotPrep;
void SnapshotTakeBytes(const std::vector<Region> &regions, std::vector<unsigned char> &out, SnapshotPrep *prep = nullptr);
// `alike`: whether this copy and the giver stand in one place built alike (link_state.ipp OneBuild): where only the counts of its arenas differ
// the giver's are taken (arena_turns.ipp); else such a set is refused.
bool SnapshotApplyBytes(const std::vector<unsigned char> &data, std::string &why, const BuiltAlike &alike = {});
// The giver's body arenas as its set's bytes have them (own_words.hpp): reads `data` while it lives. Null: not a state set.
class GiverArenas;
std::unique_ptr<GiverArenas> GiverArenasOf(const std::vector<unsigned char> &data, const BuiltAlike &alike);
// DC1's packing: literals and matches, counts as 7-bit varints.
void SnapshotPack(const std::vector<unsigned char> &in, std::vector<unsigned char> &out);
bool SnapshotUnpack(const std::vector<unsigned char> &in, std::vector<unsigned char> &out);
// The arena leases of each of the set's arenas (own_words.hpp), for a log: how many, and one sum over every value of them: two
// copies whose registers say the same of every allocation have the same.
struct LeaseSum {
    const void   *owner;
    std::size_t   allocations, records;
    std::uint64_t sum;
};
std::vector<LeaseSum> SnapshotLeases(const std::vector<Region> &regions);
// DC1's DC_SNAPSHOT_HEAPPTR, a test tool: each aligned word of the set that leads into a live block of this process's heap and is
// no own word (own_words.hpp), given to told as its region, its offset, its value and that block's start and size.
void SnapshotHeapWords(const std::vector<Region> &regions, void (*told)(const Region &region, std::size_t offset, std::uint64_t value, std::uint64_t block, std::size_t size));

} // namespace coop::state
