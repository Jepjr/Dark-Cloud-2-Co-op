// trade_gear.cpp: see trade_gear.hpp. Jep, 2026-12-26.
#include "coop/players/trade_gear.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/gear_settle.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/trade.hpp"

namespace coop::gear {
namespace {

constexpr std::size_t kPlaceBytes = sizeof(CGameDataUsed);
static_assert(kPlaceBytes == PlayerUserData::kPlaceBytes && trade::kBagPlaces == PlayerUserData::kPlaces);
using Bytes = std::array<unsigned char, kPlaceBytes>;
// The places a hero wears things in: its equipment, its active items, the Ridepod's parts (Max; empty with any other).
constexpr std::size_t kEquip = std::extent_v<decltype(CHARA_DATA::equip)>, kActive = std::extent_v<decltype(CHARA_DATA::active_item)>;
constexpr std::size_t kParts = std::extent_v<decltype(ROBO_DATA::parts)>;
using Worn = std::array<Bytes, kEquip + kActive + kParts>;
static_assert(trade::kWornPlaces == kEquip + kActive + kParts, "the trade keeps what a hero wears whole (trade.hpp GearAsked)");

// SHARED, lifetime: tick (from a yes put in to the end of the same frame's words). What the hero given wore as its old player left it.
struct GearHeld {
    std::optional<trade::Settling> of;
    Worn                           worn{};
};
static_assert(std::is_trivially_destructible_v<GearHeld>, "shared state: its bytes go with the state's, so nothing of it is on the heap");
GearHeld g_gear_held;

Bytes BytesOf(const void *place) {
    Bytes bytes;
    std::memcpy(bytes.data(), place, bytes.size());
    return bytes;
}
Piece PieceOf(const Bytes &bytes) {
    CGameDataUsed place;
    std::memcpy(static_cast<void *>(&place), bytes.data(), bytes.size());
    std::uint64_t sum = 0xCBF29CE484222325ull; // (FNV-1a)
    for (const unsigned char one : bytes) {
        sum = (sum ^ one) * 0x100000001B3ull;
    }
    return place.item_no > 0 ? Piece{place.item_no, sum} : Piece{};
}
std::vector<Piece> PiecesOf(std::span<const Bytes> places) {
    std::vector<Piece> pieces;
    for (const Bytes &one : places) {
        pieces.push_back(PieceOf(one));
    }
    return pieces;
}

Worn WornBy(HeroId hero) {
    Worn              worn{};
    CUserDataManager &user = *GetUserDataMan();
    const CHARA_DATA &chara = user.chara_data[hero.chr_no()];
    std::size_t       at = 0;
    for (const CGameDataUsed &place : chara.equip) {
        worn[at++] = BytesOf(&place);
    }
    for (const CGameDataUsed &place : chara.active_item) {
        worn[at++] = BytesOf(&place);
    }
    if (hero.chr_no() == 0) {
        for (const CGameDataUsed &place : user.robo_data.parts) {
            worn[at++] = BytesOf(&place);
        }
    }
    return worn;
}
std::vector<Bytes> BagOfPlayer(const LiveBag &bag) {
    std::vector<Bytes> places;
    for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
        places.push_back(BytesOf(bag.board + static_cast<std::size_t>(i) * kPlaceBytes));
    }
    return places;
}

} // namespace

void NoteAsks() {
    for (PlayerNo player : AllPlayers()) {
        const std::optional<LiveBag> bag = trade::BagUnkept(player) && GetUserDataMan() != nullptr ? LiveBagOf(player) : std::nullopt;
        if (!bag) {
            continue;
        }
        trade::GearAsked         asked;
        const std::vector<Bytes> places = BagOfPlayer(*bag);
        for (std::size_t i = 0; i < asked.bag.size(); ++i) {
            const Piece piece = PieceOf(places[i]);
            asked.bag[i] = piece.no > 0 ? piece.sum : 0;
        }
        const std::optional<Character> plays = roster::CharacterOf(player);
        if (const std::optional<HeroId> hero = plays ? plays->Person() : std::nullopt) { // (a hero alone wears gear)
            std::ranges::copy(PiecesOf(WornBy(*hero)), asked.worn.begin());
        }
        trade::KeepBag(player, asked);
    }
}

void Hold() {
    if (const std::optional<trade::Settling> now = trade::TakeSettling(); now && GetUserDataMan() != nullptr) {
        MenuItemsHome(now->asker); // (what its open menu holds may be a piece of the hero's: in the bag it is seen as come since the ask)
        trade::HandHome(now->asker);
        g_gear_held = GearHeld{now, WornBy(now->hero)};
    }
}

void Settle() {
    const GearHeld held = std::exchange(g_gear_held, GearHeld{});
    if (!held.of || GetUserDataMan() == nullptr) {
        return;
    }
    const PlayerNo               asker = held.of->asker;
    const std::optional<LiveBag> bag = LiveBagOf(asker);
    if (!bag) {
        return;
    }
    const std::vector<Bytes> places = BagOfPlayer(*bag);
    const Moves              moves = MovesOf(PiecesOf(held.worn), trade::BagKept(asker).worn, PiecesOf(places), trade::BagKept(asker).bag);
    for (const int at : moves.out) { // (it is on the hero)
        CGameDataUsed none;
        none.Init();
        std::memcpy(bag->board + static_cast<std::size_t>(at) * kPlaceBytes, static_cast<const void *>(&none), kPlaceBytes);
    }
    int in = 0, owed = 0;
    for (const int from : moves.back) { // (first the bag's own places, then those past it, as the game keeps what a bag has no room for)
        CGameDataUsed      piece;
        const Bytes       &bytes = held.worn[static_cast<std::size_t>(from)];
        std::memcpy(static_cast<void *>(&piece), bytes.data(), kPlaceBytes);
        const std::uint64_t mixed = (PieceOf(bytes).sum ^ (static_cast<std::uint64_t>(trade::WordOf(asker, 0)) << 8 | static_cast<std::uint64_t>(from))) * 0x9E3779B97F4A7C15ull;
        const auto          id = static_cast<std::uint32_t>(mixed >> 32) % between::kIdMost + 1; // (this piece of this ask, alike on every copy)
        switch (between::GiveBack(asker, piece, id)) {
            case between::Returned::kIn: ++in; break;
            case between::Returned::kOwed: ++owed; break;
            case between::Returned::kNo:
                KeepForRoom(asker, bytes);
                ++owed;
                break;
        }
    }
    if (!moves.out.empty() || !moves.back.empty()) {
        coop::LogLine("players: trade: gear player %d moved before it heard the yes: %d pieces are the hero's again, %d back in the bag, %d wait for room there\n", asker.number(),
                      static_cast<int>(moves.out.size()), in, owed);
    }
}

void Reset() {
    g_gear_held = {};
}

} // namespace coop::gear
