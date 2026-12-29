// words_had.hpp: the world's words a group has in its record (s9-words-kept; design-principles B1, C4, G1). Jep, 2026-12-16.
// DC1's answer: coop_items_tell.cpp, where a change is in a world's lists or not by its own id. Here an id is a word's player, the
// epoch it was found in and its number there, and what is had is the last number of each such stream: a number goes in only right
// after the one before it, so twice is once, whoever gives it and however many partings' words wait at one time, and one that comes
// before its turn is refused (it is given again), never lost unseen.
// The group's own finds are numbered here too, alike on every copy of it: the epoch is new with every change of who is in the
// group, made from the one before, the members and the frame, so no two groups ever number in one stream.
// A value and no static, no address in it: sync-world holds the one instance, SHARED (summed, in the anchor and the state).
// Game-free: session-selftest.cpp, case `words`.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

#include "coop/core/apart.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/world_word.hpp"

namespace coop {

struct WordsHad {
    // Streams remembered: past it one is forgotten (MakeRoom). A parting, a return or a drop makes one a player whose words were said, and one for
    // large things: an evening of 20 partings of four players is 160 (s8-wire-lists-bounded).
    static constexpr int kMost = 256;
    using Numbers = std::array<std::uint32_t, kMaxPlayers>; // by player row
    struct Stream {
        std::uint32_t epoch = 0;
        std::uint32_t number = 0; // the last one in
        std::uint32_t player = 0;
        std::uint32_t here = 0; // the last one here: past `number` those of one look whose last is still to come (Holds)
    };
    Stream        streams[kMost];
    std::int32_t  count = 0;
    std::uint32_t epoch = 0; // the group's own now (0: none yet)
    std::uint32_t group = 0; // the players it is of, as bits
    ApartRecord   apart;     // who is apart, as the group's own commands said it (apart.hpp: changed by its Take alone)
    std::uint32_t parted = 0; // a number of the last parting of everyone (Parts), the same on both its sides: a floor's agreed build (link_floor.ipp)
    // How many builds of each floor (its number, WorldWhat::kFloorStood) were made since that parting, as far as the group knows: counted from the
    // build itself, so the count is never known without it (DC1 coop_worlds.cpp FloorCountsNow, its build's number beside its rand).
    static constexpr int kFloors = WorldWhatPlaces(WorldWhat::kVisits) + 1;
    std::uint16_t        builds[kFloors] = {};
    // The epoch this group was cut off in (0: none, or its counts are said): its last numbers were given to other finds by the group it was cut from. No word
    // of it goes in till that group says where each count stood at the first frame this one lacks (Stood), or till nobody is apart who could (Opens).
    std::uint32_t        closed = 0;
    std::uint32_t        clock = 0; // the furthest clock of another group heard and not in the record yet (a scene runs here: sync-world SettleClock; 0: none)

    std::uint32_t NumberOf(PlayerNo player, std::uint32_t of) const {
        const Stream *stream = Find(player, of);
        return stream != nullptr && stream->epoch == of ? stream->number : 0;
    }
    // The last one this group's own commands brought: in, or held till the rest of its look is here (session KeptWords::Arrives).
    std::uint32_t HereOf(PlayerNo player, std::uint32_t of) const {
        const Stream *stream = Find(player, of);
        return stream != nullptr && stream->epoch == of ? stream->here : 0;
    }
    bool Has(PlayerNo player, std::uint32_t of, std::uint32_t number) const {
        return number <= NumberOf(player, of);
    }
    // Whether the epoch's words wait: one closed, or the stream for large things beside it.
    bool Closed(std::uint32_t of) const {
        return closed != 0 && (of == closed || of == LargeEpoch(closed));
    }
    // In here, and known to be the word the other groups mean.
    bool In(PlayerNo player, std::uint32_t of, std::uint32_t number) const {
        return !Closed(of) && Has(player, of, number);
    }
    // A player's counts of the closed epoch, as the group it was cut from says them. last: with them all are said.
    void Stood(PlayerNo player, std::uint32_t of, std::uint32_t number, std::uint32_t large, bool last) {
        if (closed == 0 || of != closed) {
            return; // (said by each copy of that group: the first is taken)
        }
        for (const auto &[stream, count_] : {std::pair{of, number}, std::pair{LargeEpoch(of), large}}) {
            if (Stream *at = const_cast<Stream *>(Find(player, stream)); at != nullptr) {
                at->number = at->here = count_;
            } else if (count_ != 0) {
                Line(Stream{stream, count_, static_cast<std::uint32_t>(player.number()), count_});
            }
        }
        closed = last ? 0 : closed;
    }
    void Opens() { // (at this group's own counts)
        closed = 0;
    }
    // The word goes in now: false when it is in already, or when one before it is not.
    bool Put(PlayerNo player, std::uint32_t of, std::uint32_t number) {
        if (Closed(of) || Has(player, of, number) || number != NumberOf(player, of) + 1) {
            return false;
        }
        const Stream now{of, number, static_cast<std::uint32_t>(player.number()), std::max(number, HereOf(player, of))};
        if (Stream *stream = const_cast<Stream *>(Find(player, of)); stream != nullptr) {
            *stream = now;
        } else {
            Line(now);
        }
        return true;
    }
    // The next word of a look whose last is still to come: here on every copy of the group, in on none.
    void Holds(PlayerNo player, std::uint32_t of, std::uint32_t number) {
        const std::uint32_t in = NumberOf(player, of);
        if (Find(player, of) == nullptr) {
            Put(player, of, 1); // (its line, made as Put makes one)
        }
        *const_cast<Stream *>(Find(player, of)) = Stream{of, in, static_cast<std::uint32_t>(player.number()), number};
    }
    // Who is in the group from this frame: a change begins an epoch (true), the same on every copy of the group.
    bool Group(std::uint32_t members, std::int64_t frame) {
        if (epoch != 0 && members == group) {
            return false;
        }
        group = members;
        epoch = Mixed(members, frame);
        return true;
    }
    // Whether the group's look comes as `go` take a way out, or load where they stand (link SayGoes): by whose record it is, so on every copy that
    // follows it, one that takes the group's frames again too, which has no player of its own there.
    bool LooksAsGoes(std::uint32_t go) const {
        return (go & group) != 0;
    }
    // The first of everyone to go elsewhere goes on this frame: called on every copy while nobody is apart yet.
    void Parts(std::int64_t frame) {
        parted = Mixed(0, frame);
        std::fill(std::begin(builds), std::end(builds), std::uint16_t{0});
    }
    // The build of a floor nobody stands on, the same for every group that knows the same builds of it: the next one.
    std::uint32_t NextBuild(std::uint32_t floor) const {
        return BuildOf(floor, floor < kFloors ? builds[floor] : 0u);
    }
    // A build of the floor was made, here or by another group (its word): counted once, in whatever order they are heard. One of none of
    // the numbers was made while everyone was together.
    void Built(std::uint32_t floor, std::uint32_t build) {
        constexpr std::uint32_t kAhead = 64; // (builds a group made and said nothing of between two looks)
        for (std::uint32_t n = floor < kFloors ? builds[floor] : 0xFFFFu, end = n + kAhead; n < end && n < 0xFFFFu; ++n) {
            if (BuildOf(floor, n) == build) {
                builds[floor] = static_cast<std::uint16_t>(n + 1);
                return;
            }
        }
    }
    // An epoch no stream of the group is in (a copy's last look as it leaves: link LastWords): the same members never give it.
    std::uint32_t Aside(std::uint32_t members, std::int64_t frame) const {
        return Mixed(members | 1u << 31, frame);
    }

    // The stream beside an epoch's own for the things larger than one command (world_word.hpp LargeThing): made from it alone.
    static constexpr std::uint32_t LargeEpoch(std::uint32_t of) {
        std::uint32_t mix = 2166136261u;
        for (const std::uint32_t value : {of, 0x4C415247u}) {
            for (int shift = 0; shift < 32; shift += 8) {
                mix = (mix ^ (value >> shift & 0xFFu)) * 16777619u;
            }
        }
        return mix != 0 ? mix : 1;
    }

    static constexpr std::size_t kApartWords = sizeof(ApartRecord::Word) / 4; // (who is apart, in the carried form)
    std::vector<unsigned char> Bytes() const {
        std::vector<unsigned char> bytes;
        const auto                 put = [&](std::uint32_t value) {
            for (int shift = 0; shift < 32; shift += 8) {
                bytes.push_back(static_cast<unsigned char>(value >> shift));
            }
        };
        put(epoch);
        put(group);
        for (std::size_t word = 0; word < kApartWords; ++word) { // (the low one first)
            put(static_cast<std::uint32_t>(static_cast<std::uint64_t>(apart.Packed()) >> 32 * word));
        }
        for (const std::uint32_t value : {parted, static_cast<std::uint32_t>(count), clock, closed}) {
            put(value);
        }
        for (int i = 0; i < count; ++i) {
            put(streams[i].epoch);
            put(streams[i].number);
            put(streams[i].player);
            put(streams[i].here);
        }
        for (const std::uint16_t value : builds) {
            put(value);
        }
        return bytes;
    }
    // Bytes' own, read back whole; false (nothing taken): no table of this build's.
    bool Take(const unsigned char *bytes, std::size_t size) {
        const auto at = [&](std::size_t i) {
            return static_cast<std::uint32_t>(bytes[i * 4]) | static_cast<std::uint32_t>(bytes[i * 4 + 1]) << 8 | static_cast<std::uint32_t>(bytes[i * 4 + 2]) << 16 |
                   static_cast<std::uint32_t>(bytes[i * 4 + 3]) << 24;
        };
        constexpr std::uint32_t kAll = (1u << kMaxPlayers) - 1u;
        constexpr std::size_t kBuilds = static_cast<std::size_t>(kFloors) * 4;
        constexpr std::size_t kParted = 2 + kApartWords, kCount = kParted + 1, kClock = kCount + 1, kClosed = kClock + 1, kHead = kClosed + 1;
        if (size < kHead * 4 || at(kCount) > static_cast<std::uint32_t>(kMost) || size != kHead * 4 + static_cast<std::size_t>(at(kCount)) * 16 + kBuilds || at(1) > kAll) {
            return false;
        }
        WordsHad read;
        read.epoch = at(0);
        read.group = at(1);
        std::uint64_t packed = 0;
        for (std::size_t word = 0; word < kApartWords; ++word) {
            packed |= static_cast<std::uint64_t>(at(2 + word)) << 32 * word;
        }
        if (!ApartRecord::Carried(static_cast<ApartRecord::Word>(packed), read.apart)) {
            return false;
        }
        read.parted = at(kParted);
        read.count = static_cast<std::int32_t>(at(kCount));
        read.clock = at(kClock);
        read.closed = at(kClosed);
        for (int i = 0; i < read.count; ++i) {
            const std::size_t from = kHead + static_cast<std::size_t>(i) * 4;
            read.streams[i] = Stream{at(from), at(from + 1), at(from + 2), at(from + 3)};
            if (read.streams[i].here < read.streams[i].number || read.streams[i].player < 1 || read.streams[i].player > static_cast<std::uint32_t>(kMaxPlayers)) {
                return false;
            }
        }
        for (std::size_t i = 0; i < static_cast<std::size_t>(kFloors); ++i) {
            const std::uint32_t value = at(kHead + static_cast<std::size_t>(read.count) * 4 + i);
            if (value > 0xFFFFu) {
                return false;
            }
            read.builds[i] = static_cast<std::uint16_t>(value);
        }
        *this = read;
        return true;
    }

private:
    void Line(const Stream &stream) {
        if (count == kMost) {
            MakeRoom();
        }
        streams[count++] = stream;
    }
    // The oldest stream of the player with the most goes, never one this group numbers its own finds in: a copy that makes epochs up pushes out
    // its own first, and this group's count never begins again (its words would be taken for ones already in). The same on every copy.
    void MakeRoom() {
        const auto own = [this](const Stream &one) { return epoch != 0 && (one.epoch == epoch || one.epoch == LargeEpoch(epoch)); };
        int        many[kMaxPlayers + 1] = {};
        for (const Stream &one : streams) {
            many[one.player] += own(one) ? 0 : 1;
        }
        const auto most = static_cast<std::uint32_t>(std::max_element(std::begin(many), std::end(many)) - std::begin(many));
        Stream    *goes = std::find_if(std::begin(streams), std::end(streams), [&](const Stream &one) { return one.player == most && !own(one); });
        if (goes == std::end(streams)) {
            goes = std::begin(streams);
        }
        std::copy(goes + 1, std::end(streams), goes);
        --count;
    }
    std::uint32_t BuildOf(std::uint32_t floor, std::uint32_t number) const {
        std::uint32_t mix = 2166136261u;
        for (const std::uint32_t value : {parted, floor, number}) {
            for (int shift = 0; shift < 32; shift += 8) {
                mix = (mix ^ (value >> shift & 0xFFu)) * 16777619u;
            }
        }
        return mix;
    }
    const Stream *Find(PlayerNo player, std::uint32_t of) const {
        for (int i = 0; i < count; ++i) {
            if (streams[i].player == static_cast<std::uint32_t>(player.number()) && streams[i].epoch == of) {
                return &streams[i];
            }
        }
        return nullptr;
    }
    std::uint32_t Mixed(std::uint32_t members, std::int64_t frame) const {
        std::uint32_t mix = 2166136261u;
        for (const std::uint32_t value : {epoch, members, static_cast<std::uint32_t>(frame), static_cast<std::uint32_t>(frame >> 32)}) {
            for (int shift = 0; shift < 32; shift += 8) {
                mix = (mix ^ (value >> shift & 0xFFu)) * 16777619u;
            }
        }
        return mix != 0 ? mix : 1;
    }
};

} // namespace coop
