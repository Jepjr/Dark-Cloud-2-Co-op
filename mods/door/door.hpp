// door.hpp: how a mod in this program says what must be alike on every screen that plays: its own values and its acts. Jep, 2026-12-26.
// It stands alone: no other header of ours, nothing to link. A mod's entries hang on the list below; who seats several players (a host)
// reads the list when it is in the program. With no host a mod is played by one player: a value is a plain variable, an act runs at once.
//
//   static Marks marks;                                        // each player has their own
//   static const door::Value marks_value{"me.my-mod:marks", marks, door::Whose::kPlayer, door::Lasts::kPlace};
//   static const door::Act<Ring> ring{"me.my-mod:ring", OnRing}; // void OnRing(door::Who who, const Ring &act)
//   if (door::Who who = door::Turn()) { ... }                  // in the game's step: whose turn this is; none between turns
//   ring.Do(who, Ring{3});                                     // from a menu or a draw, never from the game's step
//
// Entries are statics: made before main, never destroyed while the game runs. What a refused one does is the host's to say, in the log.
#pragma once

#include <cstddef>
#include <type_traits>

namespace door {

enum class Whose : unsigned char { kWorld, kPlayer };         // one for everybody, or each player their own
enum class Lasts : unsigned char { kPlace, kSession, kSave }; // when it goes back to its start value (kSave: with a new game; a host keeps it beside the save)

inline constexpr std::size_t kMostBytes = 4096; // a value's
inline constexpr std::size_t kActBytes = 60;    // an act's
inline constexpr std::size_t kNameMost = 88;    // "package.id:thing", of a-z, 0-9, '.', '_' and '-'

// Whose turn it is: a type of its own, so that no other number is taken for it. From 1; 0: nobody's (between turns).
class Who {
public:
    constexpr Who() = default;
    static constexpr Who FromNumber(int number) { // (the host's; a mod gets its own from Turn or an act)
        Who who;
        who.number_ = number;
        return who;
    }
    constexpr int number() const { // to mark a thing as this player's
        return number_;
    }
    constexpr explicit operator bool() const {
        return number_ != 0;
    }
    friend constexpr bool operator==(Who, Who) = default;

private:
    int number_ = 0;
};

inline constexpr Who kAlone = Who::FromNumber(1); // the one player there is, with nobody else

using ActBytes = void (*)(void *context, Who who, const unsigned char *bytes, std::size_t size);

// One line of the list, a value or an act (run: nullptr, a value). Host's reading; a mod uses Value and Act below.
struct Entry {
    const char  *name;
    void        *at = nullptr; // the value's variable
    std::size_t  bytes = 0;
    Whose        whose = Whose::kWorld;
    Lasts        lasts = Lasts::kPlace;
    ActBytes     run = nullptr;
    void        *context = nullptr;
    const Entry *next = nullptr;
};

struct Host {
    void (*take)(const Entry &entry);
    bool (*act)(Who who, const Entry &entry, const void *bytes); // said for the player, run on every screen
    Who (*turn)();
};

namespace detail {
inline constinit const Entry *g_first = nullptr;
inline constinit const Host  *g_host = nullptr;

inline void Hang(Entry &entry) {
    entry.next = g_first;
    g_first = &entry;
    if (g_host != nullptr) {
        g_host->take(entry);
    }
}

inline constexpr std::size_t kAddress = static_cast<std::size_t>(-1); // (somewhere inside lies an address)
template <class T> consteval std::size_t Leaves();
template <class... Each> consteval std::size_t LeavesOfAll() {
    std::size_t sum = 0;
    ((sum = sum == kAddress || Leaves<Each>() == kAddress ? kAddress : sum + Leaves<Each>()), ...);
    return sum;
}
template <class T> auto LeavesOfFields(T &value) {
    auto &[... each] = value;
    return std::integral_constant<std::size_t, LeavesOfAll<std::remove_cvref_t<decltype(each)>...>()>{};
}
// The bytes of a type's own numbers, all the way in: its size when nothing lies between them, kAddress with a pointer inside.
template <class T> consteval std::size_t Leaves() {
    if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) {
        return sizeof(T);
    } else if constexpr (std::is_bounded_array_v<T>) {
        const std::size_t one = Leaves<std::remove_cv_t<std::remove_extent_t<T>>>();
        return one == kAddress ? kAddress : one * std::extent_v<T>;
    } else if constexpr (std::is_aggregate_v<T> && !std::is_union_v<T>) {
        return decltype(LeavesOfFields(*static_cast<T *>(nullptr)))::value;
    } else {
        return kAddress; // (a pointer, or a type that cannot be looked into)
    }
}
template <class T> consteval void Check() {
    static_assert(std::is_trivially_copyable_v<T> && Leaves<T>() != kAddress, "a value a mod registers holds no address: another PC's memory is not this one's");
    static_assert(Leaves<T>() == kAddress || Leaves<T>() == sizeof(T),
                  "a value a mod registers has unused bytes between its fields: name them, or two PCs differ in bytes nobody wrote");
}
} // namespace detail

// The one who seats the players, at its own start: every entry there is, and each that comes after, is taken.
inline void Attach(const Host &host) {
    detail::g_host = &host;
    for (const Entry *entry = detail::g_first; entry != nullptr; entry = entry->next) {
        host.take(*entry);
    }
}

// Whether a host is in the program (what a mod does must not turn on it: for its log alone).
inline bool Hosted() {
    return detail::g_host != nullptr;
}

// Whose turn the game's step is in. With no host always the one player's.
inline Who Turn() {
    return detail::g_host != nullptr ? detail::g_host->turn() : kAlone;
}

// A variable of the mod's: a global or static, never one of the game's. What it holds now is its start value.
class Value {
public:
    template <class T> Value(const char *name, T &value, Whose whose, Lasts lasts) : entry_{name, &value, sizeof(T), whose, lasts} {
        detail::Check<T>();
        static_assert(sizeof(T) <= kMostBytes, "a value a mod registers is at most 4096 bytes");
        detail::Hang(entry_);
    }
    Value(const Value &) = delete;
    Value &operator=(const Value &) = delete;

private:
    Entry entry_;
};

// "This player did that", from what is one screen's own: its menu, its draw. Run on every screen at one frame, in that player's turn. Its bytes
// may come from another PC: numbers alone, never a bool or an enum, and the routine checks them.
template <class T> class Act {
public:
    using Run = void (*)(Who who, const T &act);
    Act(const char *name, Run run) : entry_{name, nullptr, sizeof(T), Whose::kPlayer, Lasts::kPlace, Call, reinterpret_cast<void *>(run)} {
        detail::Check<T>();
        static_assert(sizeof(T) <= kActBytes, "an act is at most 60 bytes");
        detail::Hang(entry_);
    }
    Act(const Act &) = delete;
    Act &operator=(const Act &) = delete;
    // False, nothing done: the host did not take it (too many wait, or said from the game's step).
    bool Do(Who who, const T &act) const {
        if (detail::g_host != nullptr) {
            return detail::g_host->act(who, entry_, &act);
        }
        reinterpret_cast<Run>(entry_.context)(who, act);
        return true;
    }

private:
    static void Call(void *run, Who who, const unsigned char *bytes, std::size_t) {
        T act;
        __builtin_memcpy(&act, bytes, sizeof act);
        reinterpret_cast<Run>(run)(who, act);
    }
    Entry entry_;
};

} // namespace door
