// snapshot.hpp: the game's state as bytes, taken and put back (s8-raw-copy; ported from DC1's snapshot_state.hpp). Jep, 2026-12-15.
// The state set: the globals darkchronicle.snapregions names (beside the exe; debug\build\snapregions.py makes it from the link
// map: the game's own but those its list leaves out, and ours marked SHARED or PER_ACTOR) and every arena block whose owner lies in
// the set (the main arena's, which the list names, and the pinned state block, state_heap.hpp, besides): an arena of a copy's own
// drawing is in no state. Sockets, sound, the renderer and each copy's own things are in no set; what inside it is each copy's
// own, and what of the world lies outside it, own_words.hpp says.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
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
// Every arena block of this copy, in the set or not.
std::vector<Region> SnapshotBlocks();
// Blocks added to a set where their owners lie in it, one in another's bytes too, as SnapshotRegions adds this copy's; those of no such
// owner stay in `more` (false).
bool SnapshotTakesIn(std::vector<Region> &set, std::vector<Region> &more);
// Whether each of its arenas lies at its pinned place: only then can it be put on another copy.
bool SnapshotPinned(const std::vector<Region> &regions);
// The arenas left out of it, each with its size, for the logs.
std::string SnapshotLeftOut();

// What one frame's work went to, for its line in the log: each part's time since the one before.
class PartsMs {
public:
    void Done(const char *part) {
        const auto now = std::chrono::steady_clock::now();
        char       one[64];
        std::snprintf(one, sizeof one, "%s%s %.1f", said_.empty() ? "" : ", ", part, std::chrono::duration<double, std::milli>(now - last_).count());
        said_ += one;
        last_ = now;
    }
    const std::string &Said() const {
        return said_;
    }

private:
    std::chrono::steady_clock::time_point last_ = std::chrono::steady_clock::now();
    std::string                           said_;
};

// The set as one run of bytes, for this copy or another of this build (DC1's SnapshotTakeBytes, SnapshotApplyBytes): the pages
// not all zero, tested and copied on helper threads while the caller waits, so it is one moment's state. Put: parsed whole
// first; a block that would lie elsewhere than the giver's, one of no owner in the set, or an own word whose thing this copy lacks, refuses the
// put (false, why), nothing written, made or moved. Then an arena this copy never carved, or holds smaller, is carved at the giver's size (one
// that does not come to lie where it was reckoned to: a FAULT line, and false). No pointer is rewritten.
// `prep`: a preparation that is done, or none (snapshot_prep.hpp): the same bytes, sooner.
struct SnapshotPrep;
void SnapshotTakeBytes(const std::vector<Region> &regions, std::vector<unsigned char> &out, SnapshotPrep *prep = nullptr);
// `alike`: whether this copy and the giver stand in one place built alike (link_state.ipp OneBuild): where only the counts of its arenas differ
// the giver's are taken (arena_turns.ipp); else such a set is refused.
// `read`: the set read before (SetReadOf); none: read here. `parts`: what the time went to. `zeros`: this copy's pages looked through before
// (SnapshotPutPrepare); none, or not good any more: every page is looked at here. The same bytes either way.
struct SetRead;
struct PicturesAhead; // (`ahead`: the pictures this copy lacks, found before: PicturesAheadOf below)
bool SnapshotApplyBytes(const std::vector<unsigned char> &data, std::string &why, const BuiltAlike &alike = {}, const SetRead *read = nullptr, PartsMs *parts = nullptr,
                        const SnapshotPrep *zeros = nullptr, const PicturesAhead *ahead = nullptr);
// All of a set's bytes that asks nothing of this copy's: its regions, the register's rows, and the words that can lead to a loaded thing. For the
// thread that unpacks it: reading is long, and no frame waits for it. It reads `data`, which stays where it is while this lives. Never null: a
// malformed set is refused by its put.
std::shared_ptr<const SetRead> SetReadOf(const std::vector<unsigned char> &data);
// The giver's body arenas as its set's bytes have them (own_words.hpp). Null: malformed.
class GiverArenas;
std::unique_ptr<GiverArenas> GiverArenasOf(std::shared_ptr<const SetRead> read, const BuiltAlike &alike);
// ... and its pictures that this copy lacks, decoded before the put (own_textures.hpp PicturesReady says when).
std::shared_ptr<PicturesAhead> PicturesAheadOf(const SetRead &read);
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
