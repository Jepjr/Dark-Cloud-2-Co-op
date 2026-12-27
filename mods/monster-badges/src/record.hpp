// record.hpp: what is kept of a badge that the game's own box has no place for (open forms, bonuses, points, the form and life it was left
// with), the acts on it, and how the box and the record are read from each other (debug\notes\badge-design.md 8). Jep, 2026-12-26.
// The level and the gauge stay the box's; the record holds the level only as it was at the last save, to see what was won since without the mod.
// Nothing here touches the game: a hook gives what the box has and puts there what comes back, by the game's own routines.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "mods/monster-badges/numbers.hpp"

namespace badges {

inline constexpr float kLifeMost = 255.0f;

struct Record {
    std::int16_t              level = 0; // as the box counts
    std::int32_t              points = 0;
    Stats                     bonus{};
    std::vector<std::int16_t> open; // the form it began as is always among them; each after the one it opens from
    std::int16_t              form = kNoForm;
    float                     life = 0;

    bool Has(int id) const;
    bool operator==(const Record &) const = default;
};
using Records = std::array<std::optional<Record>, kBadges>; // by the badge's place; none: not won

// Every number of a record, against the table: nothing that play cannot have made.
bool Sound(Badge badge, const Record &record);

// One badge of the game's box. path: the four forms of its row in the game's table of paths.
struct InBox {
    bool                             won = false;
    std::int16_t                     level = 0;
    std::int16_t                     class_level = 0; // how far along the path, from 0
    std::array<std::int16_t, kRanks> path{};
    std::int16_t                     form = kNoForm;
};
using Box = std::array<InBox, kBadges>;

// What the box is to hold for the plain game. The hook finds the row by (class_level, last) in the game's own table, and raises a level by the
// game's own LevelUp. The gauge of life is written full.
struct ForBox {
    std::int16_t level;
    std::int16_t class_level;
    std::int16_t last; // the furthest open form: where the path leads
    std::int16_t form; // the one shown
};
ForBox ToBox(const Record &record);

// A badge with no record: read from the box alone. life: a full gauge of today.
Record FromBox(Badge badge, const InBox &box, float life);
// What the save holds now and what the file does. same_save: written with this very save, so nothing was played in between.
Record FromBoth(Badge badge, const InBox &box, const Record &kept, float life, bool same_save);

// The acts. Each says what came of it, and changes nothing unless it is kDone.
enum class Said { kDone, kPointsShort, kNothingToGain, kNotFromHere, kNeedsMore, kOpenAlready, kNotOpen };
// What the sphere would add in the form it stands in, as far as that form's caps go: what the page shows before anything is spent.
Stats Gain(const Record &record, const Stats &sphere);
Said  Spend(Record &record, const Stats &sphere, int cost);
Said  CanOpen(const Record &record, int id);
Said  Open(Record &record, int id); // (opened, not taken)
Said  Take(Record &record, int id);
// The box's level went up to this; and a full gauge past the last level.
void LevelReached(Record &record, int level);
void GaugePastLast(Record &record);

} // namespace badges
