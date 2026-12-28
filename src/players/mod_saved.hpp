// mod_saved.hpp: what another mod keeps with the save (state mod_door.hpp Lasts::kSave; debug\notes\mod-door.md says it for a mod's
// writer). Jep, 2026-12-23. Internal to players.
// A value of each player's is its profile's, as its bag is, and goes with the bag (bags.cpp: the one give, what an arriver takes): a kept
// field of the swap set, so the variable holds the value of whose bag the game's record holds. DC1's rule for the bag:
// src\coop\coop_inventory_profilebags.ipp:38-41 (owners, kept), :338 (one give), :850-879 (written), :1028 (read).
// All of it, the world's too, is in a file of its own beside the save, "<save>.coop-mods", written last of ours. The bags' and the towns' files
// never hold any of it, so a co-op build from before this reads and writes those as ever and leaves this one alone (decided 2026-12-23).
// With nothing to keep no file is made, and one that is there is another playthrough's, or one no load could read: put aside. Its head says which
// save it was written with: that save's counter and play time. Both alike, it is this save's. Unlike, and the save has played as long or
// longer: a write cut off, or a save made since by a build or a port without it: used whole, as the bags' is. The save has played less: another
// playthrough in the slot, or an older save put back: not used (decided 2026-12-23). Either is kept beside before a save goes there.
// By name and size: a value of a name not registered here is kept and written back as it is; one of another size starts at its start value.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/kept_file.hpp"
#include "coop/players/player_table.hpp"
#include "coop/state/mod_door.hpp"

namespace coop::saved {

using Profile = decltype(PlayerUserData::profile);
struct Value {
    std::string                name;
    std::vector<unsigned char> bytes;
};
using Values = std::vector<Value>;
struct OfProfile {
    Profile profile{};
    Values  values;
};
// All that is kept with one save: the world's values, each profile's, and whose the save's own bag was.
struct ModsKept {
    Profile                record{};
    Values                 world;
    std::vector<OfProfile> each;
    bool                   this_save = false; // read from a file of this very save (ReadBeside): `record` is the image's
};
// Of names not registered here, a profile and the world keep this many: past it the last ones are let go, said in the log.
inline constexpr std::size_t kNotHereMost = 16, kWorldNotHereMost = 64;

// The world's registered values as they are; and each put, one not in the list or of another size at its start. The answer: those of the list
// whose name is not registered here.
Values World();
Values PutWorld(const Values &values);

// The registered values as the game's record has them (the variables), and as the player has them; and each put, one not in the list or of
// another size at its start.
Values Record();
void   PutRecord(const Values &values);
Values Seat(PlayerNo player);
void   PutSeat(PlayerNo player, const Values &values);
// Those of the list whose name is not registered here.
Values NotHere(const Values &values);
// The first list, then what of the second has another name.
Values Both(Values first, const Values &second);

// The bytes of all of it: nothing for a ModsKept with no value in it. At most mods::kMostKept, whatever it is given: what is past that is let
// go, the last profiles first, said in the log. Read back whole, or nothing at all.
void                Write(std::vector<unsigned char> &to, const ModsKept &held);
std::optional<ModsKept> Read(std::span<const unsigned char> bytes);

// Which save: its counter, and its play time as it holds it (the game's units, fifty a second; it only grows, but for a player who comes back to
// a group that has played less: debug\notes\mod-door.md).
struct Stamp {
    std::uint64_t counter = 0;
    std::int64_t  played = 0;
};
// The file, staged with the save's others (false: it cannot be); and at its load.
bool     StageBeside(kept::Together &files, const std::filesystem::path &save, const ModsKept &held, Stamp stamp, kept::Patience &patience);
ModsKept ReadBeside(const std::filesystem::path &save, Stamp stamp, kept::Patience &patience);

} // namespace coop::saved
