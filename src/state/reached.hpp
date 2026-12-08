// reached.hpp: which loaded things of an arena anything in use still leads to (own_words.hpp HandleNames). Jep, 2026-12-17.
// A finished event's models lie on in the event's memory till the next event begins it anew, and name each other there: to count those
// names kept the state of a floor where a chest had been opened from every copy that was not there. So a name inside such an arena counts
// only where its own allocation is led to from outside it: by a handle (two words: arena, number) or by any word that could be an address in it.
// Two places outside lead nowhere: memory given back, whose words are what was left there, and an arena's own head, which only says where
// its memory lies (s10-join-after-event: the two that led into a finished chest's memory).
// A word that only looks like one keeps a thing too much, never too little; one that leads between two allocations, where nobody can say what
// it means, keeps all of that arena's. Past the last allocation nothing lies: what is read there is what a larger event before it left, so
// it leads nowhere either, but for the live allocations of other arenas there (within).
// A value made in play is no bytes of the state: what one in use names or holds a place in is led to as by a word of it (values).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace coop::state {

using ThingNumber = std::pair<std::uint64_t, std::uint64_t>; // an arena's address, a number in it

using Stretch = std::pair<std::uint64_t, std::uint64_t>; // start, bytes

// An arena whose loaded things this copy has none of: its memory as far as anything lies in it, its allocations and which loaded thing
// lies in which.
struct ArenaInside {
    struct Piece {
        std::uint64_t              start, bytes, id;
        std::vector<std::uint64_t> things;
    };
    std::uint64_t      owner = 0, start = 0, bytes = 0;
    std::vector<Piece> pieces; // by start
    std::vector<Stretch> within; // live allocations of arenas not told in this one's memory: outside it
    std::uint64_t      whole = 0; // the arena's memory; past `bytes` nothing lies
};
// What a value made in play names, and the places it holds.
struct ValueLeads {
    std::set<ThingNumber>      handles;
    std::vector<std::uint64_t> places;
};
// What a search is told beside the things wanted, and what it says of the arenas told.
struct ArenasTold {
    std::vector<ArenaInside> arenas;
    std::vector<Stretch>     heads; // every arena's head, sorted
    std::vector<Stretch>     idle;  // (said) the allocations nothing in use leads to, sorted
    std::map<ThingNumber, ValueLeads> values; // the values made in play, by the number of each
};

struct ArenaAt {
    std::uint64_t head, start, bytes;
    bool          live;
};

// Of sorted stretches, whether one holds the address.
inline bool Holds(const std::vector<Stretch> &sorted, std::uint64_t at) {
    const auto next = std::upper_bound(sorted.begin(), sorted.end(), Stretch(at, UINT64_MAX));
    return next != sorted.begin() && at - std::prev(next)->first < std::prev(next)->second;
}

// Sorted, those that touch or overlap joined to one: Holds looks at the nearest alone.
inline std::vector<Stretch> Joined(std::vector<Stretch> stretches) {
    std::sort(stretches.begin(), stretches.end());
    std::vector<Stretch> out;
    for (const auto &[start, bytes] : stretches) {
        if (!out.empty() && start - out.back().first <= out.back().second) {
            out.back().second = std::max(out.back().second, start - out.back().first + bytes);
        } else {
            out.emplace_back(start, bytes);
        }
    }
    return out;
}

// The heads whose words only say where an arena's memory lies: a live arena's, itself in no arena's memory. A dead one's place, or one in
// memory begun anew since, may hold anything by now, so its words count as any other's.
inline std::vector<Stretch> HeadsOf(const std::vector<ArenaAt> &arenas, std::uint64_t head_bytes) {
    std::vector<Stretch> heads;
    for (const ArenaAt &arena : arenas) {
        const bool in_memory = std::any_of(arenas.begin(), arenas.end(), [&](const ArenaAt &each) { return arena.head >= each.start && arena.head - each.start < each.bytes; });
        if (arena.live && !in_memory) {
            heads.emplace_back(arena.head, head_bytes);
        }
    }
    std::sort(heads.begin(), heads.end());
    return heads;
}

class Reached {
public:
    struct Lead { // a word outside that leads in
        std::uint64_t at, value; // (at 0: in a value made in play)
        std::size_t   arena;     // (of those told)
    };

    // Gone: memory given back, sorted.
    Reached(const std::set<ThingNumber> &wanted, const ArenasTold &told, std::vector<Stretch> gone)
        : wanted_(wanted), heads_(told.heads), values_(told.values), gone_(std::move(gone)), low_(UINT64_MAX), high_(0) {
        for (const ArenaInside &arena : told.arenas) {
            arenas_.push_back({&arena, std::vector<unsigned char>(arena.bytes), std::vector<bool>(arena.pieces.size()), {}});
            for (const ArenaInside::Piece &piece : arena.pieces) {
                std::vector<std::uint64_t> &ends = arenas_.back().ends;
                ends.push_back(std::max(ends.empty() ? 0 : ends.back(), piece.start + piece.bytes));
            }
            low_ = std::min(low_, arena.start);
            high_ = std::max(high_, arena.start + arena.bytes);
            for (std::size_t p = 0; p < arena.pieces.size(); ++p) {
                by_number_.emplace(ThingNumber(arena.owner, arena.pieces[p].id), std::pair(arenas_.size() - 1, p));
                for (const std::uint64_t thing : arena.pieces[p].things) {
                    by_number_.emplace(ThingNumber(arena.owner, thing), std::pair(arenas_.size() - 1, p));
                }
            }
        }
    }

    // A run of the state's bytes as it lies at that address. An arena inside another (a child's) is its own.
    void Bytes(std::uint64_t address, const unsigned char *from, std::size_t size) {
        while (size != 0) {
            Inside       *in = nullptr;
            bool          past = false; // (where nothing lies in an arena told)
            std::uint64_t end = address + size;
            for (Inside &each : arenas_) {
                const std::uint64_t start = each.arena->start, stop = start + each.arena->bytes, last = std::max(stop, start + each.arena->whole);
                if (address >= start && address < stop) {
                    in = in == nullptr || each.arena->bytes < in->arena->bytes ? &each : in;
                    end = std::min(end, stop);
                } else if (address >= stop && address < last) {
                    past = true;
                    end = std::min(end, last);
                } else if (start > address) {
                    end = std::min(end, start);
                }
            }
            const std::size_t run = static_cast<std::size_t>(end - address);
            if (in != nullptr) {
                std::memcpy(in->bytes.data() + (address - in->arena->start), from, run);
            } else if (!past) {
                Words(address, from, run, true);
            }
            address += run;
            from += run;
            size -= run;
        }
    }

    // All told: the things led to, by what was outside and by what that leads to in turn.
    const std::set<ThingNumber> &End() {
        for (const Inside &in : arenas_) {
            for (const auto &[start, bytes] : in.arena->within) {
                const std::uint64_t from = std::max(start, in.arena->start), to = std::min(start + bytes, in.arena->start + in.arena->bytes);
                if (from < to) {
                    Words(from, in.bytes.data() + (from - in.arena->start), static_cast<std::size_t>(to - from), true);
                }
            }
        }
        while (!left_.empty() || !in_use_.empty()) {
            if (!in_use_.empty()) {
                const ValueLeads *const value = in_use_.back();
                in_use_.pop_back();
                for (const auto &[owner, number] : value->handles) {
                    Handle(0, owner, number, true);
                }
                for (const std::uint64_t place : value->places) {
                    Address(0, place, true);
                }
                continue;
            }
            const auto [arena, piece] = left_.back();
            left_.pop_back();
            const Inside             &in = arenas_[arena];
            const ArenaInside::Piece &at = in.arena->pieces[piece];
            if (at.start < in.arena->start || at.start - in.arena->start >= in.arena->bytes) {
                continue;
            }
            const std::uint64_t from = at.start - in.arena->start;
            Words(at.start, in.bytes.data() + from, static_cast<std::size_t>(std::min(at.bytes, in.arena->bytes - from)), false);
        }
        return named_;
    }
    // After End: the allocations nothing led to, sorted and joined; none that shares memory with one led to (a heap's block and what lies in it).
    std::vector<Stretch> Idle() const {
        std::vector<Stretch> out;
        for (const Inside &in : arenas_) {
            std::vector<Stretch> led;
            for (std::size_t p = 0; p < in.led.size(); ++p) {
                if (in.led[p]) {
                    led.emplace_back(in.arena->pieces[p].start, in.arena->pieces[p].bytes);
                }
            }
            for (std::size_t p = 0; p < in.led.size(); ++p) {
                const ArenaInside::Piece &piece = in.arena->pieces[p];
                if (std::none_of(led.begin(), led.end(), [&](const Stretch &each) { return piece.start < each.first + each.second && each.first < piece.start + piece.bytes; })) {
                    out.emplace_back(piece.start, piece.bytes);
                }
            }
        }
        return Joined(std::move(out));
    }
    const std::vector<Lead> &leads() const {
        return leads_;
    }

private:
    struct Inside {
        const ArenaInside         *arena;
        std::vector<unsigned char> bytes;
        std::vector<bool>          led;
        std::vector<std::uint64_t> ends; // by piece: the furthest end of it and of those before it
    };

    void Words(std::uint64_t address, const unsigned char *from, std::size_t size, bool outside) {
        const std::uint64_t first = wanted_.empty() ? 1 : wanted_.begin()->first, last = wanted_.empty() ? 0 : wanted_.rbegin()->first;
        for (std::size_t at = static_cast<std::size_t>((8 - address % 8) % 8); at + 8 <= size; at += 8) {
            std::uint64_t value = 0;
            std::memcpy(&value, from + at, 8);
            const bool handle = value >= first && value <= last && at + 16 <= size, inside = value >= low_ && value < high_;
            if ((!handle && !inside) || (outside && Holds(gone_, address + at))) {
                continue;
            }
            if (handle) {
                std::uint64_t number = 0;
                std::memcpy(&number, from + at + 8, 8);
                Handle(address + at, value, number, outside);
            }
            if (inside && !Holds(heads_, address + at)) {
                Address(address + at, value, outside);
            }
        }
    }

    void Handle(std::uint64_t at, std::uint64_t owner, std::uint64_t number, bool outside) {
        if (wanted_.contains({owner, number})) {
            const bool first = named_.emplace(owner, number).second;
            if (const auto value = values_.find({owner, number}); first && value != values_.end()) {
                in_use_.push_back(&value->second);
            }
        }
        const auto [from, end] = by_number_.equal_range({owner, number});
        for (auto each = from; each != end; ++each) {
            Led(each->second.first, each->second.second, at, owner, outside);
        }
    }

    void Address(std::uint64_t at, std::uint64_t value, bool outside) {
        for (std::size_t a = 0; a < arenas_.size(); ++a) {
            const ArenaInside &arena = *arenas_[a].arena;
            if (value < arena.start || value - arena.start >= arena.bytes) {
                continue;
            }
            const auto next = std::upper_bound(arena.pieces.begin(), arena.pieces.end(), value, [](std::uint64_t v, const ArenaInside::Piece &piece) { return v < piece.start; });
            bool       held = false; // (every one that holds it: a heap's block and its first allocation begin at one place)
            for (std::size_t p = static_cast<std::size_t>(next - arena.pieces.begin()); p-- > 0 && arenas_[a].ends[p] > value;) {
                if (value - arena.pieces[p].start < arena.pieces[p].bytes) {
                    Led(a, p, at, value, outside);
                    held = true;
                }
            }
            if (!held && next != arena.pieces.end()) {
                for (std::size_t p = 0; p < arena.pieces.size(); ++p) {
                    Led(a, p, at, value, outside);
                }
            }
        }
    }

    void Led(std::size_t arena, std::size_t piece, std::uint64_t at, std::uint64_t value, bool outside) {
        if (arenas_[arena].led[piece]) {
            return;
        }
        arenas_[arena].led[piece] = true;
        left_.emplace_back(arena, piece);
        if (outside) {
            leads_.push_back({at, value, arena});
        }
    }

    const std::set<ThingNumber>                     &wanted_;
    const std::vector<Stretch>                      &heads_;
    const std::map<ThingNumber, ValueLeads>         &values_;
    std::vector<const ValueLeads *>                  in_use_; // values named and not yet followed
    std::vector<Stretch>                             gone_;
    std::vector<Inside>                              arenas_;
    std::uint64_t                                    low_, high_; // the arenas' memory lies between them
    std::multimap<ThingNumber, std::pair<std::size_t, std::size_t>> by_number_; // an allocation's number or a thing's: the arena, the piece
    std::vector<std::pair<std::size_t, std::size_t>> left_;
    std::set<ThingNumber>                            named_;
    std::vector<Lead>                                leads_;
};

} // namespace coop::state
