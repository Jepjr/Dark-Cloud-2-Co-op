// numbers.cpp: see numbers.hpp. Jep, 2026-12-26.
#include "mods/monster-badges/numbers.hpp"

#include <algorithm>

#include "mods/monster-badges/twins.hpp"

namespace badges {
namespace {

// Needs in the order of Stat: Attack, Defence, Flame, Chill, Lightning, Cyclone, Smash, Exorcism, Beast, Scale.
constexpr Form kForms[] = {
    {  0, Badge::kBeast, 1,   8,   4, 115, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Sewer Rat
    {  1, Badge::kBeast, 2,  22,  12, 115,   0, {12, 0, 0, 10, 0, 0, 0, 0, 14, 0}, Bit(Stat::kBeast) | Bit(Stat::kCyclone), Bit(Stat::kDefence)}, // Beach Rat
    {136, Badge::kBeast, 2,  24,  12,  80,   0, {14, 8, 0, 0, 0, 0, 14, 0, 0, 0}, Bit(Stat::kSmash) | Bit(Stat::kDefence), Bit(Stat::kCyclone)}, // Ram
    {  2, Badge::kBeast, 3,  64,  24, 115,   1, {30, 0, 0, 0, 0, 0, 40, 0, 50, 0}, Bit(Stat::kBeast) | Bit(Stat::kLightning), Bit(Stat::kChill)}, // Castle Eater
    { 22, Badge::kBeast, 3,  60,  20, 105,   1, {26, 0, 42, 0, 0, 52, 0, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kCyclone), Bit(Stat::kDefence)}, // Rifle Wolf
    {137, Badge::kBeast, 3,  62,  24,  80, 136, {34, 14, 0, 0, 0, 0, 56, 0, 0, 16}, Bit(Stat::kSmash) | Bit(Stat::kDefence), Bit(Stat::kCyclone)}, // Savage Ram
    {  3, Badge::kBeast, 4,  96,  42, 115,   2, {58, 0, 0, 0, 84, 0, 0, 0, 98, 0}, Bit(Stat::kBeast) | Bit(Stat::kLightning), Bit(Stat::kChill)}, // Death Mouse
    { 23, Badge::kBeast, 4,  88,  39, 105,  22, {60, 0, 88, 0, 0, 92, 0, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kCyclone), Bit(Stat::kDefence)}, // Smiling Wolf
    {139, Badge::kBeast, 4,  90,  34,  80, 137, {58, 20, 0, 0, 0, 0, 104, 0, 0, 58}, Bit(Stat::kSmash) | Bit(Stat::kDefence), Bit(Stat::kCyclone)}, // Bandou
    {220, Badge::kWindup, 1,   8,   3, 105, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Bomber Head
    {221, Badge::kWindup, 2,  22,  10, 105, 220, {12, 0, 12, 0, 0, 0, 12, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kSmash), Bit(Stat::kChill)}, // Triple Cracker
    {222, Badge::kWindup, 3,  64,  21, 105, 221, {28, 0, 46, 0, 0, 0, 46, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kSmash), Bit(Stat::kChill)}, // Danger Bomb
    {223, Badge::kWindup, 4,  96,  39, 105, 222, {52, 0, 94, 0, 0, 0, 94, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kSmash), Bit(Stat::kChill)}, // Sweet Dynamite
    {  8, Badge::kAquatic, 1,   7,   3, 105, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Froggy
    {  9, Badge::kAquatic, 2,  23,  11, 105,   8, {12, 0, 0, 12, 0, 0, 0, 0, 0, 12}, Bit(Stat::kChill) | Bit(Stat::kScale), Bit(Stat::kLightning)}, // Geron
    { 10, Badge::kAquatic, 3,  66,  23, 105,   9, {28, 0, 0, 46, 0, 0, 0, 0, 0, 46}, Bit(Stat::kChill) | Bit(Stat::kScale), Bit(Stat::kLightning)}, // Gamal
    { 11, Badge::kAquatic, 4, 104,  41, 105,  10, {52, 0, 0, 94, 0, 0, 0, 0, 0, 94}, Bit(Stat::kChill) | Bit(Stat::kScale), Bit(Stat::kLightning)}, // Putos
    {150, Badge::kAquatic, 3,  60,  23,  80,   9, {32, 0, 0, 0, 0, 0, 44, 0, 0, 44}, Bit(Stat::kScale) | Bit(Stat::kSmash), Bit(Stat::kFlame)}, // Moon Goyone
    {151, Badge::kAquatic, 4,  95,  41,  80, 150, {52, 0, 0, 0, 0, 0, 94, 0, 0, 94}, Bit(Stat::kScale) | Bit(Stat::kSmash), Bit(Stat::kFlame)}, // Mariner
    { 52, Badge::kFlora, 1,   9,   4,  95, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Himarra
    { 53, Badge::kFlora, 2,  23,  12,  95,  52, {12, 0, 0, 12, 0, 0, 0, 12, 0, 0}, Bit(Stat::kChill) | Bit(Stat::kExorcism), Bit(Stat::kFlame)}, // Balalla
    { 54, Badge::kFlora, 3,  65,  24,  95,  53, {28, 0, 0, 46, 0, 0, 0, 46, 0, 0}, Bit(Stat::kChill) | Bit(Stat::kExorcism), Bit(Stat::kFlame)}, // Stormflower
    { 55, Badge::kFlora, 4,  99,  42,  95,  54, {52, 0, 0, 94, 0, 0, 0, 94, 0, 0}, Bit(Stat::kChill) | Bit(Stat::kExorcism), Bit(Stat::kFlame)}, // Mandora
    {102, Badge::kFlora, 3,  66,  30, 105,  53, {32, 0, 0, 0, 0, 44, 0, 0, 44, 0}, Bit(Stat::kBeast) | Bit(Stat::kCyclone), Bit(Stat::kFlame)}, // Mallone
    {103, Badge::kFlora, 4, 102,  50, 105, 102, {52, 0, 0, 0, 0, 94, 0, 0, 94, 0}, Bit(Stat::kBeast) | Bit(Stat::kCyclone), Bit(Stat::kFlame)}, // Scarecrow
    { 24, Badge::kMagical, 1,   8,   3, 105, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Baron Balloon
    { 25, Badge::kMagical, 2,  22,  10, 105,  24, {12, 0, 0, 0, 12, 12, 0, 0, 0, 0}, Bit(Stat::kCyclone) | Bit(Stat::kLightning), Bit(Stat::kScale)}, // Flotsam Balloon
    { 26, Badge::kMagical, 3,  64,  21, 105,  25, {28, 0, 0, 0, 46, 46, 0, 0, 0, 0}, Bit(Stat::kCyclone) | Bit(Stat::kLightning), Bit(Stat::kScale)}, // Count Balloon
    { 27, Badge::kMagical, 4,  96,  39, 105,  26, {52, 0, 0, 0, 94, 94, 0, 0, 0, 0}, Bit(Stat::kCyclone) | Bit(Stat::kLightning), Bit(Stat::kScale)}, // Duke Balloon
    {166, Badge::kMagical, 3,  65,  30,  70,  25, {32, 0, 0, 0, 0, 0, 44, 44, 0, 0}, Bit(Stat::kSmash) | Bit(Stat::kExorcism), Bit(Stat::kCyclone)}, // Guardia
    {167, Badge::kMagical, 4,  85,  50,  70, 166, {52, 0, 0, 0, 0, 0, 94, 94, 0, 0}, Bit(Stat::kSmash) | Bit(Stat::kExorcism), Bit(Stat::kCyclone)}, // Dark Keeper
    { 72, Badge::kDarkling, 1,   7,   3,  70, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Spider Lady
    { 73, Badge::kDarkling, 2,  23,  11,  70,  72, {12, 0, 0, 0, 12, 0, 0, 12, 0, 0}, Bit(Stat::kExorcism) | Bit(Stat::kLightning), Bit(Stat::kBeast)}, // Shiva
    { 74, Badge::kDarkling, 3,  60,  23,  70,  73, {28, 0, 0, 0, 46, 0, 0, 46, 0, 0}, Bit(Stat::kExorcism) | Bit(Stat::kLightning), Bit(Stat::kBeast)}, // Spider Lady
    { 75, Badge::kDarkling, 4,  95,  41,  70,  74, {52, 0, 0, 0, 94, 0, 0, 94, 0, 0}, Bit(Stat::kExorcism) | Bit(Stat::kLightning), Bit(Stat::kBeast)}, // Bambamchoo
    {154, Badge::kDarkling, 3,  66,  30,  95,  73, {32, 0, 0, 44, 0, 0, 0, 0, 0, 44}, Bit(Stat::kScale) | Bit(Stat::kChill), Bit(Stat::kFlame)}, // Miss Gourgon
    {155, Badge::kDarkling, 4, 100,  42,  95, 154, {52, 0, 0, 94, 0, 0, 0, 0, 0, 94}, Bit(Stat::kScale) | Bit(Stat::kChill), Bit(Stat::kFlame)}, // Mrs. Gourgon
    {124, Badge::kReptile, 1,   9,   4,  95, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Wind Gemron
    {116, Badge::kReptile, 2,  24,  11,  95, 124, {12, 0, 12, 0, 12, 0, 0, 0, 0, 0}, Bit(Stat::kLightning) | Bit(Stat::kFlame), Bit(Stat::kChill)}, // Ice Gemron
    {120, Badge::kReptile, 3,  62,  24,  95, 116, {28, 0, 46, 0, 46, 0, 0, 0, 0, 0}, Bit(Stat::kLightning) | Bit(Stat::kFlame), Bit(Stat::kChill)}, // Thunder Gemron
    {112, Badge::kReptile, 4,  96,  38,  95, 120, {52, 0, 94, 0, 94, 0, 0, 0, 0, 0}, Bit(Stat::kLightning) | Bit(Stat::kFlame), Bit(Stat::kChill)}, // Fire Gemron
    {128, Badge::kReptile, 4,  90,  42,  95, 120, {56, 0, 0, 0, 102, 0, 0, 82, 0, 0}, Bit(Stat::kExorcism) | Bit(Stat::kLightning), Bit(Stat::kScale)}, // Holy Gemron
    { 44, Badge::kSpirit, 1,   7,   3, 115, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Pixie
    { 45, Badge::kSpirit, 2,  23,  10, 115,  44, {12, 0, 12, 0, 12, 0, 0, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kLightning), Bit(Stat::kSmash)}, // Sylph
    { 46, Badge::kSpirit, 3,  60,  21, 115,  45, {28, 0, 46, 0, 46, 0, 0, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kLightning), Bit(Stat::kSmash)}, // Faerie
    { 47, Badge::kSpirit, 4,  95,  39, 115,  46, {52, 0, 94, 0, 94, 0, 0, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kLightning), Bit(Stat::kSmash)}, // Imp
    {176, Badge::kUndead, 1,   7,   3, 115, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Skeleton Soldier
    {177, Badge::kUndead, 2,  23,  11, 115, 176, {12, 0, 0, 12, 0, 0, 0, 12, 0, 0}, Bit(Stat::kExorcism) | Bit(Stat::kChill), Bit(Stat::kFlame)}, // Hornhead
    {180, Badge::kUndead, 3,  66,  23, 115, 177, {28, 0, 0, 46, 0, 0, 0, 46, 0, 0}, Bit(Stat::kExorcism) | Bit(Stat::kChill), Bit(Stat::kFlame)}, // Master Jacket
    {183, Badge::kUndead, 4,  95,  41, 115, 180, {52, 0, 0, 94, 0, 0, 0, 94, 0, 0}, Bit(Stat::kExorcism) | Bit(Stat::kChill), Bit(Stat::kFlame)}, // Rare Jacket
    {186, Badge::kUndead, 3,  61,  25,  95, 177, {32, 0, 0, 0, 0, 0, 44, 0, 0, 44}, Bit(Stat::kScale) | Bit(Stat::kSmash), Bit(Stat::kExorcism)}, // Whitebeard
    {187, Badge::kUndead, 4,  89,  38,  95, 186, {52, 0, 0, 0, 0, 0, 94, 0, 0, 94}, Bit(Stat::kScale) | Bit(Stat::kSmash), Bit(Stat::kExorcism)}, // Oyakata
    {224, Badge::kCard, 1,   9,   5,  90, kNoForm, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0, 0}, // Club
    {236, Badge::kCard, 2,  23,  12,  90, 224, {12, 0, 0, 0, 0, 0, 12, 12, 0, 0}, Bit(Stat::kSmash) | Bit(Stat::kExorcism), Bit(Stat::kScale)}, // Diamond
    {228, Badge::kCard, 3,  60,  24,  90, 236, {28, 0, 0, 0, 0, 0, 46, 46, 0, 0}, Bit(Stat::kSmash) | Bit(Stat::kExorcism), Bit(Stat::kScale)}, // Heart
    {232, Badge::kCard, 4,  88,  48,  90, 228, {52, 0, 0, 0, 0, 0, 94, 94, 0, 0}, Bit(Stat::kSmash) | Bit(Stat::kExorcism), Bit(Stat::kScale)}, // Spade
    {240, Badge::kCard, 4, 100,  34,  90, 228, {60, 0, 84, 0, 0, 84, 12, 0, 0, 0}, Bit(Stat::kFlame) | Bit(Stat::kCyclone), Bit(Stat::kScale)}, // Joker
};

// Attack, Defence, each of the eight; by rank.
constexpr int kCaps[kRanks][3] = {{20, 8, 20}, {35, 12, 45}, {60, 16, 85}, {110, 45, 150}};

// By the badge's place. The Cards' are not designed yet: the game's own, from its first level with nothing built in.
constexpr Start kStarts[kBadges] = {
    {0, 2, {4, 4, 0, 0, 0, 4, 0, 0, 4, 0}},        // Beast
    {220, 19, {38, 14, 50, 0, 0, 0, 50, 0, 0, 0}}, // Windup
    {8, 2, {4, 4, 0, 4, 0, 0, 0, 0, 0, 4}},        // Aquatic
    {52, 2, {4, 4, 0, 4, 0, 0, 0, 4, 0, 0}},       // Flora
    {24, 11, {22, 12, 0, 0, 27, 27, 0, 0, 0, 0}},  // Magical Creature
    {72, 5, {10, 10, 0, 0, 10, 0, 0, 10, 0, 0}},   // Darkling
    {124, 5, {10, 10, 0, 0, 0, 10, 0, 0, 0, 10}},  // Reptile Family
    {44, 4, {8, 10, 7, 0, 7, 0, 0, 0, 0, 0}},      // Spirit
    {176, 2, {4, 4, 0, 4, 0, 0, 0, 4, 0, 0}},      // Undead
    {224, 0, {}},                                  // Card
};

} // namespace

std::span<const Form> Forms() {
    return kForms;
}

const Form *FindForm(int id) {
    const Form *form = std::ranges::find(kForms, id, &Form::id);
    return form == std::end(kForms) ? nullptr : form;
}

const Start &StartOf(Badge badge) {
    return kStarts[PlaceOf(badge)];
}

int CapOf(const Form &form, Stat stat) {
    const int column = stat == Stat::kAttack ? 0 : stat == Stat::kDefence ? 1 : 2;
    const int cap = kCaps[form.rank - 1][column];
    return (form.strong & Bit(stat)) != 0 ? cap * 5 / 4 : (form.weak & Bit(stat)) != 0 ? cap * 3 / 4 : cap;
}

int HighestCap(Badge badge, Stat stat) {
    int most = 0;
    for (const Form &form : kForms) {
        most = form.badge == badge ? std::max(most, CapOf(form, stat)) : most;
    }
    return most;
}

int WithBonus(int own, const Stats &bonus, const Form &form, Stat stat) {
    const int has = bonus[static_cast<std::size_t>(stat)];
    return own + (TwinOn(Twin::kBonusUncapped) ? has : std::min(has, CapOf(form, stat)));
}

Stats FromSphere(const Stats &sphere, bool of_weapon) {
    Stats gain = sphere;
    if (of_weapon && !TwinOn(Twin::kWeaponAttackWhole)) {
        gain[static_cast<std::size_t>(Stat::kAttack)] /= 4;
    }
    return gain;
}

} // namespace badges
