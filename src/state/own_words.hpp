// own_words.hpp: what of the state set is each copy's own, and what of the world lies outside it (s8-raw-copy; DC1 leaves the
// pixels to each copy too: its texture rebuild after an apply). Jep, 2026-12-15.
// Own words: pointers of the set into files this copy loaded, each found through its own object, never by how its value looks: a
// texture's pixels, palette and registry key (the texture pool), a message window's two tables (each window, as its SetBuff
// tells), the character sound bank, the floor's room presets, a map's ledger, a motion set's registration stamp (a
// number of this process: every pose checks it, character_motion.cpp Lookup; the set must be the same here, by its actions). A put keeps the taker's value in each, and only
// where the taker's object is the same thing (a texture: its slot, name, size and depth); anything else is named and refuses it. A window
// the giver alone has made takes the taker's own table of the same messages; the sound bank's file is the taker's last, never compared.
// Beside the set, as values: each map's ledger, and the arena leases (mg_memory.cpp's register: which allocation is live, asked
// by every script's liveness check), whose loaded records the taker likewise keeps where they are the same, and the towns' layouts
// (town_layouts.cpp: vectors on the process's heap under the save's edit data).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "coop/state/load_record.hpp"

#include "coop/state/reached.hpp"
#include "coop/state/texture_from.hpp"

namespace coop::state {

struct Region;

// The set's addresses, for "does this lie in it".
class SetRanges {
public:
    explicit SetRanges(const std::vector<Region> &regions);
    bool Holds(std::uint64_t address) const;
    bool Holds(const void *address) const {
        return Holds(reinterpret_cast<std::uintptr_t>(address));
    }

private:
    std::vector<std::pair<std::uint64_t, std::uint64_t>> ranges_;
};

// Bytes written and read in order: a read past the end gives zeros and ok turns false.
struct SideWriter {
    std::vector<unsigned char> &out;
    void Word(std::uint64_t value) {
        Bytes(&value, sizeof value);
    }
    void Bytes(const void *from, std::size_t size) {
        const auto *at = static_cast<const unsigned char *>(from);
        out.insert(out.end(), at, at + size);
    }
    void Words(std::initializer_list<std::uint64_t> values) {
        Bytes(values.begin(), values.size() * sizeof(std::uint64_t));
    }
    void Text(const std::string &text) {
        Word(text.size());
        Bytes(text.data(), text.size());
    }
};
struct SideReader {
    const unsigned char *at;
    std::size_t          left;
    bool                 ok = true;
    const unsigned char *Bytes(std::size_t size) {
        if (!ok || size > left) {
            ok = false;
            return nullptr;
        }
        const unsigned char *was = at;
        at += size;
        left -= size;
        return was;
    }
    std::uint64_t Word() {
        std::uint64_t        value = 0;
        const unsigned char *from = Bytes(sizeof value);
        if (from != nullptr) {
            std::memcpy(&value, from, sizeof value);
        }
        return value;
    }
    std::string Text() {
        const std::uint64_t  size = Word();
        const unsigned char *from = Bytes(size);
        return from != nullptr ? std::string(reinterpret_cast<const char *>(from), size) : std::string();
    }
    // A count of things at least each bytes long: never more than the bytes left could hold.
    std::size_t Count(std::size_t each) {
        const std::uint64_t count = Word();
        ok = ok && count <= left / each;
        return ok ? count : 0;
    }
};

// What a put will keep: an address, which of its bits, this copy's value.
struct KeptWord {
    std::uint64_t at, mask, value;
};

// A motion set's key is made once, at the first preparation or take after its registration, and goes with it. OwnWordsAhead (a preparation's
// start, on the game's thread) makes those not made yet, frames before the take. afresh: every key made again (a row compares the bytes).
struct WordsTook {
    std::size_t keys = 0, made = 0; // of the motion sets; of these, made in this take
};
void      OwnWordsAhead();
WordsTook OwnWordsTake(const SetRanges &set, SideWriter &out, bool afresh = false);
// Before anything is written: every own thing of the giver's found here and the same, its words read into kept. What is not is
// named, one a line of refused. A motion set where nothing in use leads (left_out.idle) is not asked for; one refused that was made in
// play is counted there.
struct LeftOut {
    std::size_t          made_in_play = 0; // of the refused: a set taken later may have none of them
    std::vector<Stretch> idle;             // allocations nothing in use leads to, sorted (reached.hpp)
    std::vector<Stretch> played;           // allocations of the arenas things were made in play in, sorted
};
// pictures: the giver's this copy lacks and can make (own_textures.hpp PicturesCheck). They are made after the last check and before the set's
// bytes; OwnWordsMade does it, and reads their words into kept.
struct PictureDue;
struct PicturesAhead;
struct PicturesMade {
    std::vector<PictureDue>                              due;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> own; // each one's slot, and which of its words are the giver's own
};
void OwnWordsCheck(const SetRanges &set, SideReader &in, LeftOut &left_out, std::vector<KeptWord> &kept, std::vector<std::string> &refused, PicturesMade &pictures,
                   const PicturesAhead *ahead);
void OwnWordsMade(const PicturesMade &pictures, std::vector<KeptWord> &kept);
// The textures the giver's own words tell: a slot of the pool, its key (own_textures.hpp TextureKey), and where it came from.
struct GiverTexture {
    std::uint64_t              at;
    std::string                key;
    bool                       stand_in = false;
    std::optional<PictureFrom> from; // the document it can be made from
};
std::vector<GiverTexture> TexturesOf(SideReader in);
// After the put: the words back (the number whose value was another than the giver's), and the maps' ledgers from the same bytes.
int OwnWordsBack(const std::vector<KeptWord> &kept, SideReader &in);
// The addresses of this copy's own words now, sorted: the heap search passes them over.
std::vector<std::uint64_t> OwnWordAddresses(const SetRanges &set);

// arena_leases.cpp: the register's rows of the set's own arenas. The loaded records
// of a take are kept from ending until the next: a copy that puts its own set back finds them.
// A loaded record of the giver's no handle of its set names (two words: its arena, its number) needs none like it here: it is left out.
// HandleNames: of the records asked for, those the set's bytes name; inside the arenas told, only where something outside leads (reached.hpp).
using HandleNames = std::function<std::set<ThingNumber>(const std::set<ThingNumber> &, ArenasTold &)>;
std::size_t ArenaLeasesTake(const SetRanges &set, SideWriter &out); // (how many records)
// The register's rows of a giver's set, read once from its bytes alone, on any thread (snapshot_bytes.cpp SetReadOf). Null: malformed.
struct GiverRows;
std::shared_ptr<const GiverRows> GiverRowsOf(SideReader in);
// Its arenas' heads, and where the memory of each lies (reached.hpp StateWords).
void GiverArenaPlaces(const GiverRows &giver, std::vector<std::uint64_t> &heads, std::vector<Stretch> &memory);
// What the check of a giver's rows found, for the same frame's put: both ask the same of the same bytes, and the check has the answer.
struct LeasesPlan;
// Before a set the check found to fit goes in: this copy's numbers of the arenas that are the giver's but for them become the giver's,
// wherever one is held (arena_turns.ipp; s10-floor-word-late). None such: nothing is done. Only for a place built alike.
void ArenaTurnsTake(const SetRanges &set, const LeasesPlan &plan);
// A row asks for it (DC2_ROW_TURNS_LOOK=1): that step also looks through the exe's own words for one that still names an old turn, and says how many (too slow for play).
void TurnsLookedAfter(bool on);
// Writes nothing. left_out: what of the giver's nothing in use leads to, and how many of the refused were made in play. Never null.
std::shared_ptr<LeasesPlan> ArenaLeasesCheck(const SetRanges &set, const GiverRows &giver, const BuiltAlike &alike, const HandleNames &names, std::vector<std::string> &refused,
                                             LeftOut &left_out);
// ... and it goes in, past ArenaTurnsTake and the set's bytes: once.
void ArenaLeasesPut(const SetRanges &set, LeasesPlan &plan);

// The giver's arenas, for a body it loaded since (players BodyAsGiver): what this copy's arena has not of the loaded records the giver's
// has, number for number (the first of them told; none: empty); and how far the giver's numbers are ahead of this copy's for the same load. A load counts from its arena's
// counters alone, so counted on from there it gives the giver's numbers in every handle, record and table it makes.
class GiverArenas {
public:
    GiverArenas(SideReader own, std::shared_ptr<const GiverRows> giver, HandleNames names, const BuiltAlike &alike);
    ~GiverArenas();
    std::string Unlike(const void *arena) const;
    // What no load of those arenas' own bodies mends: loaded records the giver's state names in any other arena that was begun anew another
    // number of times here, each of them holding that number, and that is not alike but for its numbers (arena_turns.ipp: these are taken
    // as the state goes in, and Unlike reads this copy's as if they were). None: empty.
    std::string TurnsUnlike(const std::vector<const void *> &bodies) const;
    // Whether what this copy names in the arena is alive once the state is in: begun as often here as there, or its numbers are turned (after TurnsUnlike).
    bool Meets(const void *arena) const;
    ArenaCounts AheadOf(const void *arena) const;
    const std::vector<GiverTexture> &textures() const {
        return textures_;
    }

private:
    struct Rows;
    std::unique_ptr<Rows>     rows_;
    std::vector<GiverTexture> textures_;
};
// One sum over which loaded records the register has (each by its arena and number): another once anything was loaded or let go.
std::uint64_t LoadedNow();
// "arenas/allocations/records" of the whole register, for a log.
std::string RegisterTotals();
ArenaCounts CountsOf(const void *arena);
// The arena counts on from there, with no allocation or record: only one whose things were all let go.
void CountFrom(const void *arena, const ArenaCounts &counts);

// An arena is begun (CoopSeamArenaBegun, before anything lies in it): the main stack's, and the windows of the place before hold no message table.
void MainStackBegun(const void *arena);

// A load's record (load_record.hpp, s9-return-in): from the load's start to its end, each arena begun is noted with the numbers it counts
// on from (CoopSeamArenaBegun), on every copy, linked or not, from the process's start on: whoever links later stands in a place loaded
// before (s9-record-with-join). Noting only reads. LoadRecordCounts: the group's record the load under way counts from (none: its own
// history), each of its arenas set to the record's at each begin unless something of the register still names it (refused, the first
// said): the one way a number is set. The end gives what the load did; none: a load inside a load, or no load's end.
struct LoadCounted {
    std::size_t begun = 0, set = 0, refused = 0; // arenas begun in the load; of these, set from the record, and refused
    std::size_t unbegun = 0;                     // arenas of the record the load did not begin
    std::size_t ended = 0;                       // dead bindings inside its set arenas ended at their begins (load_record.hpp)
    std::string first_refused;
    std::vector<LoadCounts> arenas;              // those it began, as it left them
};
bool                       LoadRecordBegins(); // (false: inside a load that runs already)
void                       LoadRecordCounts(const LoadRecord *from);
std::optional<LoadCounted> LoadRecordEnds(bool merges = true);
// A load beside the place's own (a fishing's, for a state with one in it: players fishing_as_giver.ipp), counted from `from` and in no record of
// this copy's. None: a load of the place runs, and `load` did not.
std::optional<LoadCounted> LoadCountedFrom(const LoadRecord &from, const std::function<void()> &load);
// `own` and the arenas that lie in its memory, and those that lie in `under`'s, not `under` itself (a fishing begins its own arena, where its rod
// lies: job 67288; the menu's, where it reads its files, it does not), each with the numbers it counted on from at its last begin, in a load or
// in play: a copy whose load begins them at these numbers makes what lies in them now with the numbers it has here.
std::vector<LoadCounts> BegunInside(const void *own, const void *under);
// This copy's record over its loads (each arena's numbers at its newest begin; load 0: none yet).
const LoadRecord &OwnLoadRecord();
// The giver's record made this copy's own, as a put made the giver's numbers its own: the next of this process's.
void TakeLoadRecord(const LoadRecord &record);

// town_layouts.cpp: what the port keeps of each town's Georama on the process's heap. Put with commit false checks and writes nothing.
void TownLayoutsTake(SideWriter &out);
void TownLayoutsPut(SideReader &in, bool commit);

} // namespace coop::state
