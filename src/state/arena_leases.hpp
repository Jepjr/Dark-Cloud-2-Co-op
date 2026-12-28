// arena_leases.hpp: the rows of the port's arena lease register (mg_memory.cpp Generations()), which arena_leases.ipp reads and
// writes from inside that file, whose types are its own; arena_leases.cpp carries them (own_words.hpp). Jep, 2026-12-15. Plain
// words on purpose: a standard template over a type of ours leaves constants of its own in the game's unit (sizelint).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

class mgCMemory;

namespace coop::state {

// An arena's row: what it counts, and what it is bound to (bound 0: nothing, 1: a mapping gone since, 2: a live one).
struct LeaseRow {
    const void   *owner;
    std::uint64_t generation, next_lease, next_text, bound;
    const void   *root, *parent;
    std::uint64_t parent_generation, parent_lease, start, bytes, role;
};
// One of its live allocations.
struct Lease {
    std::uint64_t start, bytes, id, kind;
};
inline constexpr std::uint64_t kLeaseView = 2; // a lease's kind: a view of the rest of an arena, no allocation (arena_leases.ipp asserts it)
// A record kept as long as an allocation of it lives: a text, or a loaded thing (the port's shared_ptr).
struct LeaseRecord {
    const void                        *owner, *backing;
    std::uint64_t                      generation, backing_generation, allocation, start, bytes, id;
    const void                        *type;
    bool                               has_text;
    std::string_view                   text;
    const std::shared_ptr<const void> *loaded;
};
// What the record before it needs live besides.
struct LeaseNeed {
    const void   *owner;
    std::uint64_t generation, heap_block;
};

// Told every row in no order, each followed by its leases and its records, each of these by its needs.
class LeaseReader {
public:
    virtual void Row(const LeaseRow &row) = 0;
    virtual void Room(std::size_t, std::size_t) {} // (after its row: how many leases and records follow)
    virtual void One(const Lease &lease) = 0;
    virtual void Record(const LeaseRecord &record) = 0;
    virtual void Need(const LeaseNeed &need) = 0;

protected:
    ~LeaseReader() = default;
};

// arena_leases.ipp, the last line of mg_memory.cpp (recipe 1599).
void ReadLeases(LeaseReader &reader);
// A row anew, with no lease or record (bound 2: to this copy's own mapping at that root, under its own count); then each of them.
void WriteLeaseRow(const LeaseRow &row);
void WriteLease(const void *row, const Lease &lease);
void WriteLeaseRecord(const void *row, const LeaseRecord &record);
void WriteLeaseNeed(const void *row, const LeaseNeed &need);
// What any thread remembers of a row was of the register before.
void LeasesChanged();
// Other numbers for some arenas (arena_turns.ipp): an arena's counts; a turn and an allocation of it as a handle names them (the
// allocation 0: none named; one of an earlier turn, or gone: the turn kEndedTurn); an allocation's or a record's own number.
class TurnChange {
public:
    virtual void          Counts(const void *arena, std::uint64_t &generation, std::uint64_t &next_lease, std::uint64_t &next_text) const = 0;
    virtual void          Use(const void *arena, std::uint64_t &generation, std::uint64_t &allocation) const = 0;
    virtual std::uint64_t Allocation(const void *arena, std::uint64_t id) const = 0;
    virtual std::uint64_t Record(const void *arena, std::uint64_t id) const = 0;

protected:
    ~TurnChange() = default;
};
// Every row of the register with them, in one hold of its lock.
void TurnRegister(const TurnChange &change);
// The type word of an arena's record by its number (none: null). Takes the register's lock.
const void *RecordType(const void *arena, std::uint64_t id);
// Under the register's lock (CoopSeamArenaBegun): how many of the register's records name the arena (as theirs, as their backing, as a
// need), and how many rows are bound inside it at `generation`. Calls nothing that locks.
std::size_t NamingLocked(const void *arena, std::uint64_t generation);
// (s9-return-in) A binding inside an arena at a begin set from the record (job 81740): every arena bound inside it is dead once the port's begin counted
// its turn on (mg_memory.cpp:231 compares the binding's parent turn with the parent's), but its binding stays in the register till the
// next stSetChildBuffer replaces it: the port's prune ends texts, not bindings (the class of the orphan record). Set lower from the record,
// the arena would pass that compare again for a binding of its own old turn (MainBuffer's dungeon children of this copy's first visit).
// So on that path each binding inside it not of the turn the port just made is ended: its parent turn set to kEndedTurn, which no begun
// arena ever has (a begin counts from 0 up), and which nothing but :231 and our rows reads.
inline constexpr std::uint64_t kEndedTurn = 0;
inline bool EndsAtRecordedBegin(std::uint64_t parent_generation, std::uint64_t made) {
    return parent_generation != made && parent_generation != kEndedTurn;
}

// At a begin set from a load record, under the register's lock (the seam): every binding inside `arena` not of the turn the port just
// made (`made`) is ended (EndsAtRecordedBegin above); how many.
std::size_t EndDeadBindingsLocked(const void *arena, std::uint64_t made);

// The rows of the game's menu while another menu runs through the same globals (players menu_aside.ipp; s7-menu-beside-change). The register
// knows an arena by its head's address, and the game's menu has its heads once: a second open of it begins them anew, which ends every
// allocation of the open menu's pages. So the open menu's rows are moved out of the register and back, with their numbers: its handles hold them.
struct MenuSpan {
    unsigned char *at;
    std::size_t    bytes;
};
class MenuRowsTold {
public:
    virtual void Blank(const void *head) = 0; // it lay in the open menu's own memory: the other menu finds it as no arena at all
    virtual void Keeps(const void *head) = 0; // it lies elsewhere (the place's memory): the other menu finds it as it is

protected:
    ~MenuRowsTold() = default;
};
// Every row whose arena lies in the memory of `stack` (the open menu's), its records and those of others that name it, out; a copy of the row
// of each other head in `spans` (the menu's globals, by address; read again at the end, so they stay). `turn`: a number no call before had, so
// no handle the other menu leaves is ever live again. The caller gives what comes back to MenuRowsBack, once.
void *MenuRowsOut(const MenuSpan *spans, std::size_t count, const mgCMemory *stack, std::uint64_t turn, MenuRowsTold &told);
void  MenuRowsBack(void *rows);

} // namespace coop::state
