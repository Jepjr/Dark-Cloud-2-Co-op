// load_record.hpp: a load's record (s9-return-in): the numbers each arena counted on from at its last begin in a load. Jep, 2026-12-18.
// The port numbers each arena's turns, allocations and records by this process's own history (mg_memory.cpp InvalidateArenaGeneration,
// RecordArenaAllocation, StoreErased), and those numbers are held inside a state set (handles) and outside it (the motion registry's
// ArenaBuffer, record values). A copy that loads a place the group already stands in counts each arena the load begins on from the
// group's leader's record, so its load makes the leader's numbers itself and the put finds the load-made records the same, as at a
// first meeting. DC1's answer: netplay_catchup.cpp:85-160 Checkpoint(place), netplay_join.cpp:936-944 (the joiner lands where the host
// began). It differs because mg_memory.cpp:690 keeps the counts beside each arena, outside any block DC1 would copy.
// Game-free and header-only (no unit of its own: no module's closure grows); arena_leases.cpp keeps the statics and answers the seam.
#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::state {

// An arena's three numbers in the port's register: its turn (generation), its next allocation and its next record.
struct ArenaCounts {
    std::uint64_t generation = 0, lease = 0, text = 0;
};
// The numbers a load has to count from to end at the giver's, which are `ahead` of this copy's after a load that stood at `stood` (each modulo
// 2^64: behind is a number near the top). Nothing: from below zero, so the giver's body never came by such a load, whose allocations are more
// than all it made. Counted from there all the same, the next allocation would be the port's last number, and it ends the game (mg_memory.cpp:719).
inline std::optional<ArenaCounts> CountsToLoadFrom(const ArenaCounts &stood, const ArenaCounts &ahead) {
    const auto below = [](std::uint64_t at, std::uint64_t by) { return by > std::numeric_limits<std::uint64_t>::max() / 2 && at < std::uint64_t{0} - by; };
    if (below(stood.generation, ahead.generation) || below(stood.lease, ahead.lease) || below(stood.text, ahead.text)) {
        return std::nullopt;
    }
    return ArenaCounts{stood.generation + ahead.generation, stood.lease + ahead.lease, stood.text + ahead.text};
}
// One arena of a load's record: the arena (its address, the same on every copy of one build) and its numbers after its last begin.
struct LoadCounts {
    std::uint64_t arena = 0;
    ArenaCounts   counts;
};
// One world texture of the place at the record's end (s9-texture-map-jump): its slot in the texture pool (an index into the pool's
// textures) and what it is (own_textures.hpp TextureKey's parts: a body's outline under its one name). A comer's load that counts from
// the record enters each texture of that name into that slot (own_textures.hpp TexturesNamed), whatever its own load history was.
struct TextureSlot {
    std::uint16_t slot = 0;
    std::int16_t  block = 0;
    std::uint16_t width = 0, height = 0;
    std::uint8_t  bpp = 0;
    std::string   name;
};
struct LoadRecord {
    std::uint32_t            load = 0; // which record of its copy's this is, counted by its process: one more each time it changes; 0: none
    std::vector<LoadCounts>  arenas;   // in the order of their first begin
    std::uint16_t            pool = 0; // the texture pool's slots at the record's end (0: none)
    std::vector<TextureSlot> textures; // the place's world textures then, by slot (none of a body's or an own menu's)
};
// Whether the place a state is of was built as this copy's own is, so that where nothing but the numbers of its arenas differ this copy takes the
// giver's (arena_turns.ipp): not at all; a dungeon's floor of one build: any arena; a town loaded by the giver's own record: those arenas alone
// that the giver has begun no more since that record (`only`, its arenas; s14-town-mode-memory). One begun since is of a load no record tells of.
struct BuiltAlike {
    bool                    place = false;
    std::vector<LoadCounts> only; // (none: any arena)
    bool                    May(std::uint64_t arena, std::uint64_t generation) const {
        return place && (only.empty() || std::any_of(only.begin(), only.end(), [&](const LoadCounts &one) { return one.arena == arena && one.counts.generation == generation; }));
    }
};
// Whether no slot is named twice and each lies in the pool.
bool SlotsOnce(const LoadRecord &record);
// The slots the record names for a texture that enters, in its order. None of that size there: those of its name in that block. A map may bring a
// picture twice, first in another size, and the second takes the slot of the first (mg_texture.cpp EnterCatalog: a replacement in place), so the
// first goes where the second is to lie.
std::vector<std::uint16_t> SlotsNamed(const std::vector<TextureSlot> &textures, const TextureSlot &enters);

// The rule at a begin, in a load counting from a record: the numbers the arena counts on from. `from`: the record's for this arena
// (none: the arena is not in it, it counts on as begun). `naming`: what of the register still names the arena or a turn of it the
// record's numbers would make live again (records of it, rows bound inside it at that turn): any, and it is refused (none given),
// as a holder of its own history could come back to life.
struct AtBegin {
    std::optional<ArenaCounts> set; // the numbers to set; none: as begun
    bool                       refused = false;
};
AtBegin CountsAtBegin(const ArenaCounts *from, std::size_t naming);

// A copy's record over its load calls (job 61876: one place is several load calls before one frame, a floor's mode load, then its map's
// and its monsters' in dng_event.cpp): each arena's numbers after its newest begin in any load, in the order of first begins; the load
// number its process's next (a link's end sets it back to nothing: s9-record-with-join). What a copy keeps and gives: every arena's numbers its things count from now, whichever load began it last.
void MergeLoadRecord(LoadRecord &into, const LoadRecord &load);
// The giver's record made this copy's own at a put, which made the giver's numbers its own: its process's next too.
void ReplaceLoadRecord(LoadRecord &own, const LoadRecord &givers);

// The record one place's load calls count from (an arriver's): found at the call that goes where a group stands, kept for the calls that
// start before the same frame (that place's map and monsters: they go to "no floor"), until the put of its meeting (Over). A call
// after a frame stepped is another place's: the record is forgotten there.
class PlaceRecord {
public:
    void              Found(const LoadRecord &record, std::uint32_t player, std::int64_t frame);
    const LoadRecord *For(std::int64_t frame); // none: no place's record, or one forgotten now (a frame stepped since it was found)
    void              Over();
    std::uint32_t     Player() const {
        return player_;
    }

private:
    LoadRecord    record_;
    std::uint32_t player_ = 0; // 0: none
    std::int64_t  frame_ = 0;
};

// The record on the wire, in words of at most `room` bytes each (the control channel's): its load number, the word's index and how many
// words it takes, the pool's slots, how many arenas and textures the word has, then its arenas, then its textures (slot, block, size,
// depth, the name's length and bytes). A word read back, through the checked reader; none: refused (an arena with no turn, as an ended binding
// has, or a count past kMostCount, which no process reaches and from which the port's own next one could stop the game: mg_memory.cpp:694).
struct LoadRecordWord {
    std::uint32_t            load = 0;
    std::uint16_t            part = 0, parts = 0, pool = 0;
    std::vector<LoadCounts>  arenas;
    std::vector<TextureSlot> textures;
};
inline constexpr std::size_t kLoadCountsBytes = 32;
inline constexpr std::size_t kLoadRecordHead = 14;
inline constexpr std::size_t kTextureSlotHead = 10; // (and the name's bytes)
inline constexpr std::size_t kMostTextureName = 31; // (mgCTexture::name holds 32 with its end)
inline constexpr std::size_t kMostPoolSlots = 0x1000; // (the dungeon's roster stress pool, dng_main.cpp:354, the largest any loop makes)
inline constexpr std::size_t kMostTextureSide = 8192;
inline constexpr std::size_t kMostRecordParts = 256; // (a record is some 3 words of a datagram)
inline constexpr std::uint64_t kMostCount = 1ull << 48;
std::vector<std::vector<unsigned char>> LoadRecordWords(const LoadRecord &record, std::size_t room);
std::optional<LoadRecordWord>           ReadLoadRecordWord(wire::Reader &in);
// A record's bytes on the wire in words of `room`, all its words' together.
std::size_t LoadRecordBytes(const LoadRecord &record, std::size_t room);
// The whole record in one piece, as a state's offer carries its giver's (link_state.ipp BesideState); no bytes: no record (load 0).
std::vector<unsigned char> LoadRecordPiece(const LoadRecord &record);
std::optional<LoadRecord>  ReadLoadRecordPiece(const unsigned char *bytes, std::size_t size);

// A record put together from its words, one sender's: the newest load's, complete or not. It is of one session of its sender's copy (its
// datagrams' session): that process counts its records, so another session's word, whatever its number, is a new copy's and starts anew.
class LoadRecordHeard {
public:
    void                       Heard(const LoadRecordWord &word, std::uint32_t session);
    // A record of this sender's that came whole by another way (a town's save carries the host's: s14-friend-meets-host): it stands until
    // the sender's own words are whole, and never in place of ones that are.
    void                       Given(LoadRecord record);
    const LoadRecord          *Whole() const; // none: no load's words all heard, and none given
    std::uint32_t              Newest() const {
        return load_;
    }

private:
    std::uint32_t                         session_ = 0;
    std::uint32_t                         load_ = 0;
    std::uint16_t                         parts_ = 0;
    std::vector<std::vector<LoadCounts>>  words_;
    std::vector<bool>                     have_;
    LoadRecord                            whole_;
    LoadRecord                            given_; // (load 0: none)
    bool                                  complete_ = false;
    std::vector<std::uint16_t>            pools_;
    std::vector<std::vector<TextureSlot>> textures_;
};

// ---- the definitions ----
inline AtBegin CountsAtBegin(const ArenaCounts *from, std::size_t naming) {
    if (from == nullptr) {
        return {};
    }
    if (naming != 0) {
        return {std::nullopt, true};
    }
    return {*from, false};
}

inline std::size_t TextureSlotBytes(const TextureSlot &one) {
    return kTextureSlotHead + one.name.size();
}

inline bool SlotsOnce(const LoadRecord &record) {
    std::vector<bool> named(record.pool, false);
    for (const TextureSlot &one : record.textures) {
        if (one.slot >= record.pool || named[one.slot]) {
            return false;
        }
        named[one.slot] = true;
    }
    return true;
}

inline std::vector<std::uint16_t> SlotsNamed(const std::vector<TextureSlot> &textures, const TextureSlot &enters) {
    std::vector<std::uint16_t> same, resized;
    for (const TextureSlot &one : textures) {
        if (one.block == enters.block && one.name == enters.name) {
            const bool size = one.width == enters.width && one.height == enters.height && one.bpp == enters.bpp;
            (size ? same : resized).push_back(one.slot);
        }
    }
    return same.empty() ? resized : same;
}

inline std::vector<std::vector<unsigned char>> LoadRecordWords(const LoadRecord &record, std::size_t room) {
    std::vector<std::vector<unsigned char>> words;
    if (room < kLoadRecordHead + kLoadCountsBytes || record.load == 0) {
        return words;
    }
    for (const TextureSlot &one : record.textures) {
        if (one.name.empty() || one.name.size() > kMostTextureName) {
            return words;
        }
    }
    // Which arenas and textures each word takes: in order, as many as its room holds.
    struct Span {
        std::size_t arenas_from, arenas_to, textures_from, textures_to, bytes;
    };
    std::vector<Span> spans;
    std::size_t       arena = 0, texture = 0;
    do {
        Span span{arena, arena, texture, texture, kLoadRecordHead};
        while (arena < record.arenas.size() && span.bytes + kLoadCountsBytes <= room) {
            span.bytes += kLoadCountsBytes;
            span.arenas_to = ++arena;
        }
        while (arena == record.arenas.size() && texture < record.textures.size() && span.bytes + TextureSlotBytes(record.textures[texture]) <= room) {
            span.bytes += TextureSlotBytes(record.textures[texture]);
            span.textures_to = ++texture;
        }
        const bool none = span.arenas_to == span.arenas_from && span.textures_to == span.textures_from;
        spans.push_back(span);
        if (spans.size() > kMostRecordParts || (none && (arena < record.arenas.size() || texture < record.textures.size()))) { // (one that fits no word)
            return words;
        }
    } while (arena < record.arenas.size() || texture < record.textures.size());
    for (std::size_t part = 0; part < spans.size(); ++part) {
        const Span                &span = spans[part];
        std::vector<unsigned char> bytes(span.bytes);
        wire::Writer               out(bytes.data(), bytes.size());
        out.put(record.load);
        out.put(static_cast<std::uint16_t>(part));
        out.put(static_cast<std::uint16_t>(spans.size()));
        out.put(record.pool);
        out.put(static_cast<std::uint16_t>(span.arenas_to - span.arenas_from));
        out.put(static_cast<std::uint16_t>(span.textures_to - span.textures_from));
        for (std::size_t at = span.arenas_from; at < span.arenas_to; ++at) {
            const LoadCounts &one = record.arenas[at];
            for (const std::uint64_t word : {one.arena, one.counts.generation, one.counts.lease, one.counts.text}) {
                out.put(word);
            }
        }
        for (std::size_t at = span.textures_from; at < span.textures_to; ++at) {
            const TextureSlot &one = record.textures[at];
            out.put(one.slot);
            out.put(one.block);
            out.put(one.width);
            out.put(one.height);
            out.put(one.bpp);
            out.put(static_cast<std::uint8_t>(one.name.size()));
            out.bytes(one.name.data(), one.name.size());
        }
        if (!out.ok() || out.size() != bytes.size()) {
            return {};
        }
        words.push_back(std::move(bytes));
    }
    return words;
}

inline std::optional<LoadRecordWord> ReadLoadRecordWord(wire::Reader &in) {
    LoadRecordWord word;
    word.load = in.within(in.take<std::uint32_t>("load record: load"), 1, std::numeric_limits<std::uint32_t>::max(), "load record: load");
    const auto part = in.take<std::uint16_t>("load record: part");
    word.parts = in.within(in.take<std::uint16_t>("load record: parts"), 1, static_cast<std::int64_t>(kMostRecordParts), "load record: parts");
    word.part = in.index(part, word.parts, "load record: part");
    word.pool = in.within(in.take<std::uint16_t>("load record: pool"), 0, static_cast<std::int64_t>(kMostPoolSlots), "load record: pool");
    const auto arenas = in.take<std::uint16_t>("load record: arenas");
    const auto textures = in.take<std::uint16_t>("load record: textures");
    in.fits(static_cast<std::size_t>(arenas) * kLoadCountsBytes + static_cast<std::size_t>(textures) * kTextureSlotHead <= in.left(), "load record: counts",
            static_cast<long long>(in.left()));
    for (std::uint16_t i = 0; in.ok() && i < arenas; ++i) {
        LoadCounts one;
        one.arena = in.take<std::uint64_t>("load record: arena");
        one.counts.generation = in.take<std::uint64_t>("load record: turn");
        one.counts.lease = in.take<std::uint64_t>("load record: allocation");
        one.counts.text = in.take<std::uint64_t>("load record: record");
        in.fits(one.arena != 0, "load record: arena", 0);
        for (const std::uint64_t count : {one.counts.generation, one.counts.lease, one.counts.text}) { // (each counts from 1: mg_memory.cpp:121)
            in.fits(count >= 1 && count <= kMostCount, "load record: count", static_cast<long long>(count));
        }
        word.arenas.push_back(one);
    }
    for (std::uint16_t i = 0; in.ok() && i < textures; ++i) {
        TextureSlot one;
        one.slot = static_cast<std::uint16_t>(in.index(in.take<std::uint16_t>("load record: slot"), word.pool, "load record: slot"));
        one.block = in.take<std::int16_t>("load record: block");
        one.width = static_cast<std::uint16_t>(in.within(in.take<std::uint16_t>("load record: width"), 1, static_cast<std::int64_t>(kMostTextureSide), "load record: width"));
        one.height = static_cast<std::uint16_t>(in.within(in.take<std::uint16_t>("load record: height"), 1, static_cast<std::int64_t>(kMostTextureSide), "load record: height"));
        one.bpp = in.take<std::uint8_t>("load record: depth");
        in.fits(one.bpp == 4 || one.bpp == 8 || one.bpp == 16 || one.bpp == 24 || one.bpp == 32, "load record: depth", one.bpp);
        const auto length = static_cast<std::size_t>(in.within(in.take<std::uint8_t>("load record: name"), 1, static_cast<std::int64_t>(kMostTextureName), "load record: name"));
        const unsigned char *const name = in.bytes(length, "load record: name");
        if (in.ok() && name != nullptr) {
            one.name.assign(reinterpret_cast<const char *>(name), length);
            in.fits(one.name.find('\0') == std::string::npos, "load record: name", 0);
        }
        word.textures.push_back(std::move(one));
    }
    if (!in.done("load record")) {
        return std::nullopt;
    }
    return word;
}

inline std::size_t LoadRecordBytes(const LoadRecord &record, std::size_t room) {
    std::size_t bytes = 0;
    for (const std::vector<unsigned char> &word : LoadRecordWords(record, room)) {
        bytes += word.size();
    }
    return bytes;
}

inline std::vector<unsigned char> LoadRecordPiece(const LoadRecord &record) {
    std::size_t room = kLoadRecordHead + std::max<std::size_t>(1, record.arenas.size()) * kLoadCountsBytes;
    for (const TextureSlot &one : record.textures) {
        room += TextureSlotBytes(one);
    }
    std::vector<std::vector<unsigned char>> whole = LoadRecordWords(record, room);
    return whole.empty() ? std::vector<unsigned char>{} : std::move(whole.front());
}

inline std::optional<LoadRecord> ReadLoadRecordPiece(const unsigned char *bytes, std::size_t size) {
    if (size == 0) {
        return LoadRecord{};
    }
    wire::Reader                  in("load record", bytes, size);
    std::optional<LoadRecordWord> whole = ReadLoadRecordWord(in);
    if (!whole || whole->parts != 1) {
        return std::nullopt;
    }
    LoadRecord record{whole->load, std::move(whole->arenas), whole->pool, std::move(whole->textures)};
    return SlotsOnce(record) ? std::optional<LoadRecord>(std::move(record)) : std::nullopt; // (a slot named twice: refused whole)
}

inline void LoadRecordHeard::Heard(const LoadRecordWord &word, std::uint32_t session) {
    if (session != session_) { // (its channel hands on no word of the session before once this one spoke: ctl.hpp's outboxes)
        LoadRecord given = session_ == 0 ? std::move(given_) : LoadRecord{}; // (the first session heard is the one it was given for)
        *this = {};
        given_ = std::move(given);
        session_ = session;
    }
    if (word.parts == 0 || word.part >= word.parts || word.load < load_ || (word.load == load_ && word.parts != parts_)) {
        return; // (an older load's, or one that disagrees with its own load's count of words: the newest load's whole record wins)
    }
    if (word.load > load_) {
        load_ = word.load;
        parts_ = word.parts;
        words_.assign(parts_, {});
        have_.assign(parts_, false);
        pools_.assign(parts_, 0);
        textures_.assign(parts_, {});
        complete_ = false;
    }
    if (have_[word.part]) {
        return;
    }
    have_[word.part] = true;
    words_[word.part] = word.arenas;
    pools_[word.part] = word.pool;
    textures_[word.part] = word.textures;
    if (std::all_of(have_.begin(), have_.end(), [](bool one) { return one; })) {
        whole_ = {load_, {}, pools_[0], {}};
        for (const std::vector<LoadCounts> &part : words_) {
            whole_.arenas.insert(whole_.arenas.end(), part.begin(), part.end());
        }
        for (const std::vector<TextureSlot> &part : textures_) {
            whole_.textures.insert(whole_.textures.end(), part.begin(), part.end());
        }
        // (its words name other pools, or a slot twice: no record of a place, the load counts from its own history and says so)
        complete_ = std::all_of(pools_.begin(), pools_.end(), [&](std::uint16_t pool) { return pool == pools_[0]; }) && SlotsOnce(whole_);
        if (complete_) {
            given_ = {};
        }
    }
}

inline void LoadRecordHeard::Given(LoadRecord record) {
    given_ = complete_ ? LoadRecord{} : std::move(record);
}

inline const LoadRecord *LoadRecordHeard::Whole() const {
    return complete_ ? &whole_ : given_.load != 0 ? &given_ : nullptr;
}

inline void MergeLoadRecord(LoadRecord &into, const LoadRecord &load) {
    for (const LoadCounts &one : load.arenas) {
        const auto known = std::find_if(into.arenas.begin(), into.arenas.end(), [&](const LoadCounts &had) { return had.arena == one.arena; });
        if (known != into.arenas.end()) {
            known->counts = one.counts;
        } else {
            into.arenas.push_back(one);
        }
    }
    into.pool = load.pool; // (the place's textures as its last load call ended: they are all of it, and none of the place before)
    into.textures = load.textures;
    ++into.load;
}

inline void ReplaceLoadRecord(LoadRecord &own, const LoadRecord &givers) {
    own = {own.load + 1, givers.arenas, givers.pool, givers.textures};
}

inline void PlaceRecord::Found(const LoadRecord &record, std::uint32_t player, std::int64_t frame) {
    record_ = record;
    player_ = player;
    frame_ = frame;
}

inline const LoadRecord *PlaceRecord::For(std::int64_t frame) {
    if (player_ != 0 && frame != frame_) {
        Over();
    }
    return player_ != 0 ? &record_ : nullptr;
}

inline void PlaceRecord::Over() {
    record_ = {};
    player_ = 0;
    frame_ = 0;
}

// Whether a thing stored now is one play made, which a state brings by its fields, and not a load's, which the copy that takes the state loads itself.
// A body's load is one whenever it runs: a hero changed in play had its model taken for play's, so who came back loaded none and was refused each time.
constexpr bool MadeInPlay(bool place_loads, bool body_loads) {
    return !place_loads && !body_loads;
}

// Which of the giver's bodies names the model a copied body was copied from: one a load made, at once; else one read from its files in play, itself no copy (a monster
// loads its effects' bodies in its own first step, right after the floor's load: every copy of the game has those, and a ball of venom in the air is a copy of one).
// Never another copy: the arriver has none of these.
enum class NamesModel { kNo, kIfNoLoaded, kYes };
constexpr NamesModel NamesModelOf(bool in_play, bool a_copy) {
    return !in_play ? NamesModel::kYes : a_copy ? NamesModel::kNo : NamesModel::kIfNoLoaded;
}

} // namespace coop::state
