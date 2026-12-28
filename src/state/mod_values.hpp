// mod_values.hpp: what the mods registered (mod_door.hpp), as co-op's own lists read it. Not for a mod. Jep, 2026-12-21.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/state/mod_door.hpp"

namespace coop::state {
struct Region;
}

namespace coop::mods {

// What is kept with a save of all the mods' values, the world's and every player's, is this many bytes at most: in its file, and in what an
// arriver takes (anchor.hpp kMostCoop). It holds every value there can be for the world and this many players (players mod_saved.cpp checks it
// as it is built, against kMostValues and kMostBytes, which every call is held to: mod_door.cpp AddValue).
inline constexpr std::size_t kMostKept = 8u << 20;
inline constexpr std::size_t kKeptProfiles = 50;

// A mod's own variables, found by the build (debug\build\modvars.py: the "mod" lines beside the state set's; coop-plain-mods-work): the mod
// says nothing of them. Each is every player's own, until the session ends; a write outside every player's turn is everyone's (players
// swap_set.cpp SpreadFound). As many as this, and as many bytes of them in all: the build refuses more.
inline constexpr int         kMostFound = 64;
inline constexpr std::size_t kMostFoundBytes = 32768;
inline constexpr int         kMostHere = kMostValues + kMostFound;

struct Registered {
    char                 name[kNameMost + 1];
    char                 part[kNameMost + 5]; // the checksum part's: "mod <name>"
    unsigned char       *at;
    std::size_t          bytes;
    Whose                whose;
    Lasts                lasts;
    const unsigned char *start; // its start value, bytes long
    int                  room = 0;     // the piece of lent memory it lies in, from 1 by the order of the calls; 0: a variable of its own
    bool                 left = false; // the game's own variable after all: never written (Leave)
    std::vector<unsigned char> numbers{}; // found by the build: the size of each number in it, in order; empty: the mod registered it
    bool                 found() const { return !numbers.empty(); }
};
// The door shut, the values put in name order (the same on every copy, whatever order the mods called in). True the first time.
// Out of them first: what the game's own list holds (GameHoldsBy), said in the log.
bool              Shut();
// Who tells whether a variable is the game's or co-op's own, in the state already (snapshot.cpp).
void              GameHoldsBy(bool (*holds)(const void *at, std::size_t bytes));
// Who reads the build's list of the mods' variables (snapshot.cpp): asked once, as the door shuts, and says each by AddFound. One that lies in a
// value the mod registered itself is left to that.
void              FoundBy(void (*read)());
void              AddFound(const char *name, void *at, std::vector<unsigned char> numbers);
// A value found, at a place's start, to be a variable the game's swap line exchanges (one the state's list leaves out): no reset writes it.
void              Leave(const Registered &value);
int               Count(); // (0 until it is shut)
const Registered &At(int which);

// What is registered, a line of words each in name order: what Digest is made of, and what an arriver is given to hold its own beside.
std::string Listed();
// How another copy's Listed is unlike this one's, in words that name the mod's value or act; empty: alike. theirs: any bytes.
std::string Unlike(std::string_view theirs);

// The world values' checksum parts, after the caller's own (link Open: one point in the order on every copy), and before them the part
// "mods", their Digest, where anything is registered: so copies with other mods, or mods with acts alone, differ at the first frame.
void AddWorldParts();
// Each value's variable that no region holds yet (the state set, snapshot.cpp).
void AddRegions(std::vector<state::Region> &regions);
// The variables back to their start values: those of a place, or every one that is not kept with the save (the record registry's whole lines).
void ResetPlace();
void ResetSession();

struct SaidAct {
    std::uint32_t                         id = 0; // of its name, never 0
    int                                   size = 0;
    std::array<unsigned char, kActBytes> bytes{};
};
struct SaidActs {
    static constexpr int       kMost = kMostSaid;
    std::array<SaidAct, kMost> list{};
    int                        count = 0;
};
// What the player's own parts here did since the last take, for its frame's input.
SaidActs TakeSaid(PlayerNo player);
void     ResetSaid(PlayerNo player);
// The acts beside those that wait already, in their order; past kMost dropped and said.
void Keep(SaidActs &waiting, const SaidActs &more, PlayerNo player);
// Runs them in the player's pass, and none waits then. An unknown id or another size is dropped and said, and so is what an act throws
// (every copy alike: the pass that runs it ends as any other).
void RunAll(PlayerNo player, SaidActs &waiting);

} // namespace coop::mods
