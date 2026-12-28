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
// The state's bytes are read once, on the thread that unpacks them (StateWords: every word that could be a handle's first or an address in an
// arena's memory, whatever is asked later), and each question of this copy's is answered from those words (s9-comer-put-frame: the bytes,
// 12 to 30 MB, were read anew for each question, in a frame of the game).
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

// The words of a state that can lead to a loaded thing: the first of a handle (an arena's head) and an address in an arena's memory, each with
// the word after it (0: none in its run), run by run as the state's bytes lie side by side.
class StateWords {
public:
    struct Word {
        std::uint64_t at, value, next;
    };
    struct Run {
        std::uint64_t start, end;
        std::size_t   first, last; // of words()
    };
    static constexpr std::size_t kMost = std::size_t{1} << 24; // (a peer's bytes: a place's state of 30 MB has under 4 million words in all)

    // Owners: the heads of the giver's arenas; memory: where each of them lies.
    StateWords(std::vector<std::uint64_t> owners, std::vector<Stretch> memory) : owners_(std::move(owners)), memory_(Joined(std::move(memory))) {
        std::sort(owners_.begin(), owners_.end());
    }

    // A run of the state's bytes as it lies at that address. False: more words than a state has.
    bool Bytes(std::uint64_t address, const unsigned char *from, std::size_t size) {
        const std::uint64_t head_low = owners_.empty() ? 1 : owners_.front(), head_high = owners_.empty() ? 0 : owners_.back();
        const std::uint64_t low = memory_.empty() ? 1 : memory_.front().first, high = memory_.empty() ? 0 : memory_.back().first + memory_.back().second;
        const std::size_t   first = words_.size();
        for (std::size_t at = static_cast<std::size_t>((8 - address % 8) % 8); at + 8 <= size; at += 8) {
            std::uint64_t value = 0;
            std::memcpy(&value, from + at, 8);
            const bool head = value >= head_low && value <= head_high, inside = value >= low && value < high;
            if (value == 0 || (!head && !inside) || (!(inside && Holds(memory_, value)) && !(head && std::binary_search(owners_.begin(), owners_.end(), value)))) {
                continue;
            }
            if (words_.size() == kMost) {
                return false;
            }
            std::uint64_t next = 0;
            if (at + 16 <= size) {
                std::memcpy(&next, from + at + 8, 8);
            }
            words_.push_back({address + at, value, next});
        }
        runs_.push_back({address, address + size, first, words_.size()});
        return true;
    }
    const std::vector<Word> &words() const {
        return words_;
    }
    const std::vector<Run> &runs() const {
        return runs_;
    }

private:
    std::vector<std::uint64_t> owners_;
    std::vector<Stretch>       memory_;
    std::vector<Word>          words_;
    std::vector<Run>           runs_;
};

class Reached {
public:
    struct Lead { // a word outside that leads in
        std::uint64_t at, value; // (at 0: in a value made in play)
        std::size_t   arena;     // (of those told)
    };

    // Gone: memory given back, sorted. All of them are read till End is over.
    Reached(const std::set<ThingNumber> &wanted, const ArenasTold &told, const std::vector<Stretch> &gone, const StateWords &state)
        : wanted_(wanted), heads_(told.heads), values_(told.values), gone_(gone), state_(state), low_(UINT64_MAX), high_(0) {
        for (const ArenaInside &arena : told.arenas) {
            arenas_.push_back({&arena, {}, std::vector<bool>(arena.pieces.size()), {}, {}, arena.pieces.size()});
            Inside &in = arenas_.back();
            for (const ArenaInside::Piece &piece : arena.pieces) {
                // (of the pieces before this one, the nearest that ends past its start: through it lies every other that does)
                std::size_t around = in.ends.size();
                while (around != 0 && in.ends[around - 1] <= piece.start) {
                    around = in.around[around - 1];
                }
                in.around.push_back(around);
                in.ends.push_back(piece.start + piece.bytes);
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
        for (const StateWords::Run &run : state.runs()) {
            Laid(run);
        }
        for (Inside &in : arenas_) {
            std::sort(in.spans.begin(), in.spans.end(), [](const StateWords::Run &x, const StateWords::Run &y) { return x.start < y.start; });
        }
    }

    // All told: the things led to, by what was outside and by what that leads to in turn.
    const std::set<ThingNumber> &End() {
        for (const Inside &in : arenas_) {
            for (const auto &[start, bytes] : in.arena->within) {
                const std::uint64_t from = std::max(start, in.arena->start), to = std::min(start + bytes, in.arena->start + in.arena->bytes);
                if (from < to) {
                    WordsIn(in, from, to, true);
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
            WordsIn(in, at.start, at.start + std::min(at.bytes, in.arena->bytes - (at.start - in.arena->start)), false);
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
        const ArenaInside           *arena;
        std::vector<StateWords::Run> spans; // of the state's words, those in its memory, by start
        std::vector<bool>            led;
        std::vector<std::uint64_t>   ends;   // by piece
        std::vector<std::size_t>     around; // by piece: one past the nearest before it that ends past its start (0: none)
        std::size_t                  left;   // pieces nothing led to yet
    };

    // Where a run of the state lies: in the memory of an arena told, the smallest that holds it (an arena inside another, a child's, is its own),
    // where nothing lies in one, or outside them all, where every word counts.
    void Laid(const StateWords::Run &run) {
        for (std::uint64_t address = run.start; address < run.end;) {
            Inside       *in = nullptr;
            bool          past = false; // (where nothing lies in an arena told)
            std::uint64_t end = run.end;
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
            if (in != nullptr) {
                if (!in->spans.empty() && in->spans.back().end == address && in->spans.back().first == run.first) {
                    in->spans.back().end = end; // (cut only where another arena's memory ends: a handle may lie across)
                } else {
                    in->spans.push_back({address, end, run.first, run.last});
                }
            } else if (!past) {
                Words({address, end, run.first, run.last}, true);
            }
            address = end;
        }
    }

    void WordsIn(const Inside &in, std::uint64_t from, std::uint64_t to, bool outside) {
        auto span = std::partition_point(in.spans.begin(), in.spans.end(), [&](const StateWords::Run &each) { return each.end <= from; });
        for (; span != in.spans.end() && span->start < to; ++span) {
            Words({std::max(from, span->start), std::min(to, span->end), span->first, span->last}, outside);
        }
    }

    // The words that lie whole in it.
    void Words(const StateWords::Run &in, bool outside) {
        const auto          begin = state_.words().begin() + static_cast<std::ptrdiff_t>(in.first), end = state_.words().begin() + static_cast<std::ptrdiff_t>(in.last);
        const std::uint64_t first = wanted_.empty() ? 1 : wanted_.begin()->first, last = wanted_.empty() ? 0 : wanted_.rbegin()->first;
        for (auto word = std::partition_point(begin, end, [&](const StateWords::Word &each) { return each.at < in.start; }); word != end && word->at + 8 <= in.end; ++word) {
            const bool handle = word->value >= first && word->value <= last && word->at + 16 <= in.end, inside = word->value >= low_ && word->value < high_;
            if ((!handle && !inside) || (outside && Holds(gone_, word->at))) {
                continue;
            }
            if (handle) {
                Handle(word->at, word->value, word->next, outside);
            }
            if (inside && !Holds(heads_, word->at)) {
                Address(word->at, word->value, outside);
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
            if (arenas_[a].left == 0 || value < arena.start || value - arena.start >= arena.bytes) {
                continue;
            }
            const auto next = std::upper_bound(arena.pieces.begin(), arena.pieces.end(), value, [](std::uint64_t v, const ArenaInside::Piece &piece) { return v < piece.start; });
            bool       held = false; // (every one that holds it: a heap's block and its first allocation begin at one place)
            for (std::size_t p = static_cast<std::size_t>(next - arena.pieces.begin()); p != 0; p = arenas_[a].around[p - 1]) {
                if (value - arena.pieces[p - 1].start < arena.pieces[p - 1].bytes) {
                    Led(a, p - 1, at, value, outside);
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
        --arenas_[arena].left;
        left_.emplace_back(arena, piece);
        if (outside) {
            leads_.push_back({at, value, arena});
        }
    }

    const std::set<ThingNumber>                     &wanted_;
    const std::vector<Stretch>                      &heads_;
    const std::map<ThingNumber, ValueLeads>         &values_;
    std::vector<const ValueLeads *>                  in_use_; // values named and not yet followed
    const std::vector<Stretch>                      &gone_;
    const StateWords                                &state_;
    std::vector<Inside>                              arenas_;
    std::uint64_t                                    low_, high_; // the arenas' memory lies between them
    std::multimap<ThingNumber, std::pair<std::size_t, std::size_t>> by_number_; // an allocation's number or a thing's: the arena, the piece
    std::vector<std::pair<std::size_t, std::size_t>> left_;
    std::set<ThingNumber>                            named_;
    std::vector<Lead>                                leads_;
};

} // namespace coop::state
