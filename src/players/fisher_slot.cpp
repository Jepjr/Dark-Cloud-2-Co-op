// fisher_slot.cpp: a player's own fishing (fisher_slot.hpp). Jep, 2026-12-26. The words are listed at the ends of the game's own files
// (fishing_words.ipp, fishing_line_words.ipp, sub_game_words.ipp) and change places as an own event's do (word_slots.hpp).
#include "coop/players/fisher_slot.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <tuple>

#include "coop/core/log_line.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/word_slots.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop::fisher {
namespace {

constexpr std::size_t kSlotBytes = 16 * 1024; // (some 9.5 KB by the build's map; Words checks it)

// SHARED, lifetime: zone. By its player's row: whether it fishes and, outside its passes, its fishing's words; inside one, the place's.
// Written by the step's passes alone. Summed: the player part "own fishing" (the words fishing_words.ipp names); the rest sum: carried.
struct FisherSlot {
    bool                      fishes = false;
    alignas(16) unsigned char aside[kSlotBytes]{};
};
FisherSlot g_fisher_slots[kMaxPlayers];
// SHARED, lifetime: zone. By the player's row: the five arenas of its fishing. The first row's are the game's own, so what one player fishes lies where it
// always did. sum: none: carried (the arenas' own numbers are compared as a state goes in: state arena_leases.cpp).
struct FisherArenas {
    mgCMemory bait, sounds, moves, read, fish;
};
FisherArenas g_fisher_arenas[kMaxPlayers];
// SHARED, lifetime: tick. Whose pass runs.
std::optional<PlayerNo> g_fisher_in;

FisherSlot &SlotOf(PlayerNo player) {
    return g_fisher_slots[player.row()];
}

// Every word of one fishing, in the one order every copy exchanges them. None starts as the place's: plain ones start at zero, as the game's own do
// in a new process, so what somebody fished before a session is in nobody's.
struct List {
    words::Fields                                                          fields;
    std::array<const char *, std::tuple_size_v<decltype(words::Fields::list)>> summed{}; // (its name in the checksum, by the word's place in the list)
};
List Listed() {
    List                  whole;
    words::Fields        &fields = whole.fields;
    const words::WordSink sink{&whole, [](void *to, void *at, unsigned long long bytes, words::WordMake make, words::WordMake drop, const char *summed) {
                                   words::Fields &list = static_cast<List *>(to)->fields;
                                   static_cast<List *>(to)->summed[static_cast<std::size_t>(list.count)] = summed;
                                   words::AddBytes(list, at, bytes);
                                   words::Field &field = list.list[static_cast<std::size_t>(list.count - 1)];
                                   field.make = make;
                                   field.drop = drop;
                               }};
    words::AddFishingWords(sink);
    words::AddFishingLineWords(sink);
    words::AddSubGameWords(sink);
    for (int i = 0; i < fields.count; ++i) {
        if (words::Field &field = fields.list[static_cast<std::size_t>(i)]; field.make == nullptr) {
            field.make = [](unsigned char *at, std::size_t bytes) { std::memset(at, 0, bytes); };
        }
    }
    return whole;
}

const List &Whole() {
    static const List whole = Listed(); // CONST: the addresses of the game's own statics
    return whole;
}

const words::Fields &Words() {
    return Whole().fields;
}

// The arena of the player whose pass runs.
mgCMemory &Arena(mgCMemory *words::FishingArenas::*games, mgCMemory FisherArenas::*own) {
    if (!g_fisher_in || g_fisher_in->row() == 0) {
        return *(words::FishingArenasOfGame().*games);
    }
    return g_fisher_arenas[g_fisher_in->row()].*own;
}

// The player's fishing and what the globals hold change places; whoever does not fish has none.
void Change(std::optional<PlayerNo> player) {
    if (player && SlotOf(*player).fishes) {
        words::Exchange(Words(), SlotOf(*player).aside);
    }
}

void Part(PlayerNo player, state::Fields &fields) {
    const int fishes = SlotOf(player).fishes ? 1 : 0;
    fields.Field("fishes", &fishes, sizeof fishes);
    // (a sum is taken between two passes: the words lie aside)
    const unsigned char *aside = SlotOf(player).aside;
    for (std::size_t i = 0; i < static_cast<std::size_t>(Words().count); ++i) {
        const words::Field &word = Words().list[i];
        if (fishes != 0 && Whole().summed[i] != nullptr) {
            fields.Field(Whole().summed[i], aside, word.bytes);
        }
        aside += word.Room();
    }
}

} // namespace

void Start() {
    if (const std::size_t bytes = words::Bytes(Words()); bytes > kSlotBytes) {
        LogLine("players: CHECK a fishing's words take %zu bytes, over %zu\n", bytes, kSlotBytes);
        std::abort();
    }
    state::AddPlayerPart("own fishing", Part);
}

void PassIn(PlayerNo player) {
    g_fisher_in = player;
    Change(player);
}

void PassOut(PlayerNo player) {
    FisherSlot &slot = SlotOf(player);
    if (slot.fishes && words::SubGameWord() == SUBGAME_FISHING) {
        words::Exchange(Words(), slot.aside);
    } else if (slot.fishes) { // (it ended in this pass)
        words::Drop(Words(), slot.aside);
        slot.fishes = false;
        std::ranges::fill(slot.aside, static_cast<unsigned char>(0)); // (an old name of a loaded thing in it would count as in use for one who comes: reached.hpp)
    }
    g_fisher_in.reset();
}

void Begins() {
    if (g_fisher_in && !SlotOf(*g_fisher_in).fishes) {
        words::Make(Words(), SlotOf(*g_fisher_in).aside);
        SlotOf(*g_fisher_in).fishes = true;
    }
}

void ViewIn(PlayerNo player) {
    g_fisher_in = player;
    Change(player);
}

void ViewOut() {
    Change(g_fisher_in);
    g_fisher_in.reset();
}

void With(PlayerNo player, const std::function<void()> &block) {
    const std::optional<PlayerNo> was = g_fisher_in;
    if (was == player) {
        block();
        return;
    }
    Change(was);
    g_fisher_in = player;
    Change(player);
    block();
    Change(player);
    g_fisher_in = was;
    Change(was);
}

std::optional<PlayerNo> In() {
    return g_fisher_in;
}

std::optional<PlayerNo> First() {
    for (const PlayerNo player : AllPlayers()) {
        if (fisher::Fishes(player)) { // (coop::Fishes asks the taker: players.hpp)
            return player;
        }
    }
    return std::nullopt;
}

bool Fishes(PlayerNo player) {
    return SlotOf(player).fishes;
}

bool AnyFishes() {
    return std::ranges::any_of(g_fisher_slots, &FisherSlot::fishes);
}

void Reset(PlayerNo player) {
    With(player, [&] { // (in whoever's pass that is asked)
        if (SlotOf(player).fishes) { // (what it owns goes)
            words::Drop(Words(), SlotOf(player).aside);
        }
        SlotOf(player) = FisherSlot{};
    });
}

void ResetArenas(PlayerNo player) {
    FisherArenas &own = g_fisher_arenas[player.row()];
    for (mgCMemory *const arena : {&own.bait, &own.sounds, &own.moves, &own.read, &own.fish}) {
        arena->stSetBuffer(nullptr, 0);
    }
}

void ResetIn() {
    g_fisher_in.reset();
}

} // namespace coop::fisher

using coop::fisher::Arena;
using coop::fisher::FisherArenas;
using coop::words::FishingArenas;

mgCMemory &CoopSeamFishingBaitArena() {
    return Arena(&FishingArenas::bait, &FisherArenas::bait);
}
mgCMemory &CoopSeamFishingSoundsArena() {
    return Arena(&FishingArenas::sounds, &FisherArenas::sounds);
}
mgCMemory &CoopSeamFishingMovesArena() {
    return Arena(&FishingArenas::moves, &FisherArenas::moves);
}
mgCMemory &CoopSeamFishingReadArena() {
    return Arena(&FishingArenas::read, &FisherArenas::read);
}
mgCMemory &CoopSeamFishingFishArena() {
    return Arena(&FishingArenas::fish, &FisherArenas::fish);
}
