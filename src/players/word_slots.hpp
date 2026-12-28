// word_slots.hpp: some of the game's globals as one list, and a player's own of them aside in a slot's bytes: an own event's (event_slot.cpp) and
// an own fishing's (fisher_slot.cpp). Internal to players. Jep, 2026-12-26 (event_slot.cpp's, 12-23, moved here for the second of them).
// The exchange is of bytes, at one address: what is in a slot is never used there, so a pointer into itself or from one of its values to
// another is right again whenever the slot is in. Not for a memory of the game's (mgCMemory): the port's register knows those by their address.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <new>
#include <type_traits>

#include "coop/players/fishing_word_list.hpp"

namespace coop::words {

inline constexpr int kMostFields = 192;

struct Field {
    unsigned char *at = nullptr;
    std::size_t    bytes = 0;
    void (*make)(unsigned char *at, std::size_t bytes) = nullptr; // a new one where the place's was (nullptr: it starts as the place's)
    void (*drop)(unsigned char *at, std::size_t bytes) = nullptr;

    // What it takes of a slot.
    std::size_t Room() const {
        return (bytes + 15) & ~std::size_t{15};
    }
};
struct Fields {
    std::array<Field, kMostFields> list{};
    int                            count = 0;

    const Field *begin() const {
        return list.data();
    }
    const Field *end() const {
        return list.data() + count;
    }
};

inline void AddBytes(Fields &fields, void *at, std::size_t bytes) {
    fields.list.at(static_cast<std::size_t>(fields.count++)) = Field{static_cast<unsigned char *>(at), bytes};
}

// A value of plain bytes starts as the place's, which nobody uses now; one that owns something starts new, so nothing is owned twice.
template <class T> void Add(Fields &fields, T &value) {
    using One = std::remove_all_extents_t<T>;
    AddBytes(fields, const_cast<std::remove_const_t<T> *>(&value), sizeof(T));
    Field &field = fields.list[static_cast<std::size_t>(fields.count - 1)];
    if constexpr (!std::is_trivially_copyable_v<One>) {
        field.make = [](unsigned char *at, std::size_t bytes) {
            for (std::size_t i = 0; i < bytes; i += sizeof(One)) {
                ::new (static_cast<void *>(at + i)) One();
            }
        };
        field.drop = [](unsigned char *at, std::size_t bytes) {
            for (std::size_t i = 0; i < bytes; i += sizeof(One)) {
                std::launder(reinterpret_cast<One *>(at + i))->~One();
            }
        };
    }
}

// A plain value whose place's one is each copy's own (its menus' last words): it starts empty, the same on every copy.
template <class T> void AddEmpty(Fields &fields, T &value) {
    Add(fields, value);
    fields.list[static_cast<std::size_t>(fields.count - 1)].make = [](unsigned char *at, std::size_t bytes) { std::memset(at, 0, bytes); };
}

// A window but for its two message tables (buff, buff_system), which stay the place's: each is an address of this process's heap, and a state mends
// those at the windows alone (state own_words.cpp), so one who came in the middle of an event read the giver's at that event's next message.
// No own event of a floor binds a table: the floor's load does, on every copy for itself. (A template: the game's window is its includer's to name.)
template <class Window> void AddWindow(Fields &fields, Window &window) {
    auto *const at = reinterpret_cast<unsigned char *>(&window), *const tables = reinterpret_cast<unsigned char *>(&window.buff);
    auto *const after = reinterpret_cast<unsigned char *>(&window.buff_system + 1); // (the two lie side by side: nd_meswin.hpp)
    AddBytes(fields, at, static_cast<std::size_t>(tables - at));
    AddBytes(fields, after, static_cast<std::size_t>(at + sizeof window - after));
}

inline std::size_t Bytes(const Fields &fields) {
    std::size_t bytes = 0;
    for (const Field &field : fields) {
        bytes += field.Room();
    }
    return bytes;
}

// Where in a slot's bytes that field lies.
inline std::size_t OffsetOf(const Fields &fields, const void *value) {
    std::size_t at = 0;
    for (const Field &field : fields) {
        if (field.at == value) {
            break;
        }
        at += field.Room();
    }
    return at;
}

// The globals and the slot's bytes change places.
inline void Exchange(const Fields &fields, unsigned char *aside) {
    for (const Field &field : fields) {
        std::swap_ranges(field.at, field.at + field.bytes, aside);
        aside += field.Room();
    }
}

// A new slot in the globals, the place's values aside in it; and the one that is in over: what it owns goes, the place's values are back.
inline void Make(const Fields &fields, unsigned char *aside) {
    for (const Field &field : fields) {
        std::memcpy(aside, field.at, field.bytes);
        if (field.make != nullptr) {
            field.make(field.at, field.bytes);
        }
        aside += field.Room();
    }
}
inline void Drop(const Fields &fields, const unsigned char *aside) {
    for (const Field &field : fields) {
        if (field.drop != nullptr) {
            field.drop(field.at, field.bytes);
        }
        std::memcpy(field.at, aside, field.bytes);
        aside += field.Room();
    }
}

} // namespace coop::words
