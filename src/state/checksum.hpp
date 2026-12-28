// checksum.hpp: the checksum's named parts (design-principles B1 "summed means carried", B6; DC1's named parts, reuse.md:99).
// Jep, 2026-12-08. A part sums a set of values by name, so two copies that differ say which part, and a per-player part says
// which player: "swap p2". The same visit gives each field's own sum, so the part that differs then says which field. A part
// sums values only: an address (a pointer into this process) is never summed (B1; the swap set's kind, players). Nothing here
// reads the game: each module registers its own parts (players: each player's swap-set values).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"

namespace coop::state {

// FNV-1a, 64 bits, over bytes as they are (a part hands it values whose padding it does not sum: fields, not whole structs).
class Sum {
public:
    void Bytes(const void *data, std::size_t size) {
        const auto *p = static_cast<const unsigned char *>(data);
        for (std::size_t i = 0; i < size; ++i) {
            h_ = (h_ ^ p[i]) * 0x100000001B3ull;
        }
    }
    std::uint64_t value() const {
        return h_;
    }

private:
    std::uint64_t h_ = 0xCBF29CE484222325ull;
};

// What a part visits: each of its fields by name and bytes.
class Fields {
public:
    virtual void Field(const char *name, const void *data, std::size_t size) = 0;

protected:
    ~Fields() = default;
};

// A per-player part: the player's fields, visited in one fixed order on every copy.
using PlayerPart = void (*)(PlayerNo player, Fields &fields);

// Registers a per-player part (once per name; a second call for the name does nothing). Its sums are "<name> p<n>".
void AddPlayerPart(const char *name, PlayerPart part);

struct PartSum {
    const char   *part;
    PlayerNo      player;
    std::uint64_t sum;
};
// Every registered per-player part's sum, for each player 1..kMaxPlayers, parts in registration order.
std::vector<PartSum> PlayerPartSums();

struct FieldSum {
    const char   *field;
    std::uint64_t sum;
};
// One part's fields for one player, each with its own sum (a part found differing names its field). Empty for no such part.
std::vector<FieldSum> PlayerFieldSums(const char *part, PlayerNo player);

// A part of the world, not a player's: its fields, visited in one fixed order on every copy. A module registers its own (once
// per name); the world's own (random, save, characters, monsters, mode: world_parts.cpp) by WorldPartsStart.
using WorldPart = void (*)(Fields &fields);
void AddWorldPart(const char *name, WorldPart part);
void WorldPartsStart();

// The link has counted the parts as it opened (every frame is summed by that count, and one with another count by none): from here the list stands, and a new
// name is refused and told. A module registers at the copy's start (players start.cpp), a mod's value and the link's own before the count (link AddLinkParts).
void PartsCounted();
// A fault of the parts, said in the copy's log; `told` runs after it (testhooks: it ends a row's copy, so every row is red by it).
void PartsFault(const std::string &line);
void OnPartsFault(void (*told)());

// The frame's checksum in named parts (the lockstep's, session\lockstep.hpp): every world part by its name, then every
// per-player part for each player 1..kMaxPlayers as "<part> p<n>", each in registration order: the build's, the same on
// every copy. Names and sums in one order.
std::vector<std::string>   PartNames();
std::vector<std::uint64_t> PartSums();
// PartSums, and in the same walk the bytes it sums (DCO2-NEW-coop-s7-desync-files; DC1's DCO-843): `held` is cleared and gets
// every part in PartNames' order, each field with its bytes when kHeldMostBytes or under (a bigger one, the save image's long
// pieces, left out with its size: DC1 left its big arenas out). A desync's files keep the differing frame's (session
// desync_files.hpp) so two copies' bytes are set side by side (debug\test\desync_read.py). Little-endian: a part is u16 name
// bytes, its name, u32 fields; a field u16 name bytes, its name, u32 size, u8 held, then its bytes if held. Never sent.
inline constexpr std::size_t kHeldMostBytes = 64 * 1024;
std::vector<std::uint64_t>   PartSumsHeld(std::vector<unsigned char> &held);
// One world part's fields, each with its own sum. Empty for no such part.
std::vector<FieldSum> WorldFieldSums(const char *part);
// One world part's fields handed to fields as the sum reads them, bytes and all: a probe's dump (testhooks link_row.cpp
// DC2_ROW_PART) shows the very values the part sums. False: no such part.
bool VisitWorldPart(const char *part, Fields &fields);

// Every part's fields, each with its own sum, parts in PartNames' order: a copy's own check that a span of its code changed
// nothing the step sums (view's own-write guard, DC2_OWN_GUARD: a player's own part on this copy alone). Never sent, never
// compared between copies.
struct PartField {
    std::string   part;  // as PartNames says it ("save", "swap p2")
    const char   *field; // as the part names it
    std::uint64_t sum;
};
std::vector<PartField> AllFieldSums();

} // namespace coop::state
