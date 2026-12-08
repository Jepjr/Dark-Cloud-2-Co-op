// mod_door.hpp: the one public header for another mod's own state and acts (debug\notes\mod-door.md says it for a mod's writer).
// Jep, 2026-12-21. A mod names a variable of its own, whose it is and how long it lasts; co-op then exchanges it with its player
// (players swap_set.cpp), sums it under its name (checksum.hpp), gives it to a joiner (snapshot.cpp, the anchor's part of the
// link) and puts its start value back when its time is over (players' record registry): the lists that are there, no second one.
// DC2-only: DC1 has no call by which another mod names its state. No game header, and nothing else of co-op's to include.
#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "coop/core/player_types.hpp"

namespace coop::mods {

enum class Whose : unsigned char { kWorld, kPlayer };         // one for everybody, or each player their own
enum class Lasts : unsigned char { kPlace, kSession, kSave }; // when it goes back to its start value (kSave: with a new game; kept beside the save, players mod_saved.hpp)
// [[nodiscard]]: an answer nobody looks at does not build without a warning: a refused value is one co-op does not know (Say logs it).
enum class [[nodiscard]] Answer : unsigned char { kTaken, kName, kNameTwice, kSize, kNotOwn, kOverlaps, kFull, kLate, kNoRoutine, kCount };

inline constexpr std::size_t kMostBytes = 4096; // a value's (MoonFactory's own limit of a stored value is the same)
inline constexpr std::size_t kActBytes = 60;    // an act's (a command's bytes less its id: link checks both)
inline constexpr std::size_t kNameMost = 88;    // "package.id:thing" (MoonFactory's package ids are 3 to 64 long)
// (A value per player is kMaxPlayers of the checksum's parts, and all parts of a frame are said in one datagram: session kPartsMost. With
// 4 players all 16 fit; built for 8, about 5 a player: link Open refuses past it, in words.)
inline constexpr int kMostValues = 16;
inline constexpr int kMostActs = 16;
inline constexpr int kMostSaid = 4; // one player's acts waiting for one frame

// The calls by bytes, for a mod runtime that has no C++ type to give (a script's value, a plugin library of its own).
// AddValue: `at` is a global of this program. AddRoom: co-op lends the memory, zeros at first, at `*at` from then on. Nothing
// checks the bytes for an address or for padding here: they must hold neither.
Answer AddValue(const char *name, void *at, std::size_t bytes, Whose whose, Lasts lasts);
Answer AddRoom(const char *name, std::size_t bytes, Whose whose, Lasts lasts, void **at);
using ActBytes = void (*)(void *context, PlayerNo player, const unsigned char *bytes, std::size_t size);
// (An act's bytes come from another PC: in them numbers alone, never a bool or an enum, which not every byte is one of.)
Answer AddAct(const char *name, std::size_t bytes, ActBytes run, void *context);
bool   DoBytes(PlayerNo player, const char *name, const void *act, std::size_t bytes);

namespace detail {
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
template <class T> void CallAct(void *run, PlayerNo player, const unsigned char *bytes, std::size_t) {
    T act;
    __builtin_memcpy(&act, bytes, sizeof act);
    reinterpret_cast<void (*)(PlayerNo, const T &)>(run)(player, act);
}
} // namespace detail

// The variable is the mod's, one for the world or one a player. What it holds now is its start value.
template <class T> Answer Value(const char *name, T &value, Whose whose, Lasts lasts) {
    detail::Check<T>();
    return AddValue(name, &value, sizeof(T), whose, lasts);
}
// An act of a player's: run on every copy at one frame, in that player's pass. Its bytes come from another PC: check them.
template <class T> Answer Act(const char *name, void (*run)(PlayerNo player, const T &act)) {
    detail::Check<T>();
    return AddAct(name, sizeof(T), run != nullptr ? detail::CallAct<T> : nullptr, reinterpret_cast<void *>(run));
}
// The player, played on this copy, does it. Called from what is this copy's own: its menu, its draw. False, nothing sent: no such act of
// that size, kMostSaid wait already, or called from the world's step, which runs on every copy (there: change the value itself; logged).
template <class T> bool Do(PlayerNo player, const char *name, const T &act) {
    detail::Check<T>();
    return DoBytes(player, name, &act, sizeof(T));
}

const char *Words(Answer answer);
// Logs a refusal ("mods: <the name last asked>: <words>"); true when it was taken.
bool Say(Answer answer);
// One number over every registered name, size, whose, lasts and start value, and every act's name and size; 0: nothing registered.
// Two copies whose numbers differ must not play together (the Hello's, later).
std::uint64_t Digest();

} // namespace coop::mods
