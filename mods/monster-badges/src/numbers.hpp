// numbers.hpp: what the badges are made of, in one table: the forms, what each asks for and lets count, what a badge begins with; and the
// rules on them, which touch nothing of the game's. Jep, 2026-12-26. The numbers are debug\notes\badge-design.md's, sections 3 to 5;
// debug\build\selftest\badges\design_check.py reads them there and refuses a line that differs. A form is the game's own monster number.
#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace badges {

// In the order of the game's box (a badge's place in it, from 0).
enum class Badge : std::uint8_t { kBeast, kWindup, kAquatic, kFlora, kMagical, kDarkling, kReptile, kSpirit, kUndead, kCard };
inline constexpr int kBadges = 10;
constexpr int PlaceOf(Badge badge) {
    return static_cast<int>(badge);
}

// In the order of the game's ten numbers of a sphere (ATTACH_USED: status, then attribute). Defence is what a weapon calls Durable.
enum class Stat : std::uint8_t { kAttack, kDefence, kFlame, kChill, kLightning, kCyclone, kSmash, kExorcism, kBeast, kScale };
inline constexpr int kStats = 10;
using Stats = std::array<std::int16_t, kStats>;
constexpr std::uint16_t Bit(Stat stat) {
    return static_cast<std::uint16_t>(1u << static_cast<unsigned>(stat));
}

inline constexpr int          kRanks = 4;        // the game's own steps of a badge's path
inline constexpr std::int16_t kNoForm = -1;
inline constexpr int          kLastLevel = 98;   // as the box counts, from 0; the menu shows one more
inline constexpr int          kPointsALevel = 4; // and for each full gauge past the last level
inline constexpr int          kPointsMost = 99999;

struct Form {
    std::int16_t  id;        // the monster's number
    Badge         badge;
    std::uint8_t  rank;      // 1 to kRanks
    std::int16_t  attack;    // its own, as written: the level's part comes on top
    std::int16_t  defence;
    std::int16_t  toughness; // in hundredths of the damage taken
    std::int16_t  from;      // the form it opens from (kNoForm: the badge's first)
    Stats         needs;     // of the badge's bonuses alone
    std::uint16_t strong;    // stats whose cap is a quarter higher
    std::uint16_t weak;      // and a quarter lower
};
std::span<const Form> Forms();
const Form           *FindForm(int id); // nullptr: no form of a badge's

// What a badge begins with, however it is won.
struct Start {
    std::int16_t form;
    std::int16_t level;    // as the box counts
    Stats        built_in; // bonuses from the first day
};
const Start &StartOf(Badge badge);

// How much of a bonus counts in a form; and the most any form of the badge lets count.
int CapOf(const Form &form, Stat stat);
int HighestCap(Badge badge, Stat stat);
// What a badge fights with: the form's own number, its level's part in it, and the bonus as far as the form lets it count.
int WithBonus(int own, const Stats &bonus, const Form &form, Stat stat);

// What a form gains from a sphere's ten numbers. A weapon's Attack is whole in its sphere: a badge takes a quarter.
Stats FromSphere(const Stats &sphere, bool of_weapon);

} // namespace badges
