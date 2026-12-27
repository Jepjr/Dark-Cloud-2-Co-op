// record_file.hpp: the records as bytes, "<save>.badges", and whether a file goes with the save that is loaded. No disk here (file_thread.hpp)
// and nothing of the game's. Jep, 2026-12-26.
// A file is read whole or not at all: its sum, its version and each number of it (Sound). Its mark is the save's counter and play time.
// Both alike: written with this very save. Unlike, the save has played as long or longer and no badge is behind the file's: the game was played
// on without the mod, or a save was cut off before the file; it is used, and the box says what was won since. Else it is another playthrough's.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "mods/monster-badges/record.hpp"

namespace badges {

inline constexpr std::size_t kFileMost = 4096; // (ten badges with every form open are under 700 bytes)

struct Mark {
    std::uint64_t counter = 0;
    std::int64_t  played = 0; // the save's own play time; it only grows
    bool          operator==(const Mark &) const = default;
};
struct Kept {
    Mark    mark;
    Records records;
};

std::vector<unsigned char> ToBytes(const Kept &kept);

enum class Reads { kWhole, kNewer, kStrange }; // (kNewer: of a version after this one's)
Reads FromBytes(std::span<const unsigned char> bytes, Kept &kept);
bool  IsWhole(std::span<const unsigned char> bytes);

enum class Goes { kThisSave, kPlayedOn, kAnother };
Goes GoesWith(const Kept &kept, const Mark &save, const Box &box);

// A save is loaded: every badge won, from the box and from the file where there is one that goes with it. bytes: nullptr, no file was read.
struct Loaded {
    enum class File { kNone, kUsed, kUnreadable, kAnother } file = File::kNone; // (kUnreadable, kAnother: to be kept beside before a save goes there)
    Records     records;
    std::string said; // for the log
};
Loaded Load(const std::vector<unsigned char> *bytes, const Mark &save, const Box &box, float life);

} // namespace badges
