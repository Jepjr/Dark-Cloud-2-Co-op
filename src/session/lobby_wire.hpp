// lobby_wire.hpp: the lobby's two messages, before the link (s7-lobby; mockup 6 frames 05-08; design-principles B3, C1, C3,
// C5). Jep, 2026-12-09. A joiner whose Hello is the host's (lobby\join.hpp kSame) says its choice to the host from the Endpoint
// it asked from (kLobbySay: profile, hero, ready); the host decides every seat (one copy decides a meeting) and says the room
// to each joiner (kLobbyRoom: every seat, which one is the reader's, the profiles the host's save holds, and Start once the
// host began). Both go with no player named (from none, to the copy at the end): before the link no copy is a member, and the
// transport refuses a stranger's datagram that names one. Read only through the checked reader; written only through the
// writer; each with its fuzz case (session-selftest messages). DC1's lobby messages had no case of their own (R2's class).
// Each carries its end (s7-lobby-leave; DC1 coop_lobby.cpp kBye, kTableClosed): a joiner's say with bye is its leave (said
// three times, its seat freed at once), a room with closed is the host's (said three times to every seated joiner before its
// Endpoint closes), so no copy is left waiting on one that went (design-principles B5).
// A say carries its copy's Hello as one number (session HelloFit), and the host gives a seat only to one that is its own
// (lobby_seats.hpp SayHeard; DC1's DCO-793, the host judges too); a room with unfit answers any other: it asks the Hello again.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/join_wait.hpp"
#include "coop/core/max_players.hpp"
#include "coop/core/may_play.hpp" // WornItems
#include "coop/core/player_types.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

inline constexpr std::size_t kLobbyNameBytes = 40;   // a profile's name: the name entry's 20 letters, each up to two bytes
inline constexpr int         kLobbyHeroes = Character::kCount; // characters a message may name, by number (0 Max, 1 Monica, the badges)
inline constexpr std::size_t kLobbyProfilesMost = 16; // profiles a room lists (a save's bags: kMaxPlayers and those away)
inline constexpr int         kLobbyMonsterMost = 4095; // a monster's number (the game's table has 330, none near it)
// By a character's number: nobody stands as a monster.
constexpr std::array<std::int16_t, static_cast<std::size_t>(kLobbyHeroes)> NoMonsters() {
    std::array<std::int16_t, static_cast<std::size_t>(kLobbyHeroes)> none{};
    none.fill(kNoMonster);
    return none;
}

inline constexpr int         kLobbyItemMost = 4095; // an item's number (the game's table has 431, none near it)
// By a hero's number: not said.
constexpr std::array<WornItems, static_cast<std::size_t>(Character::kHeroes)> NothingSaidWorn() {
    std::array<WornItems, static_cast<std::size_t>(Character::kHeroes)> none{};
    none.fill(kWornUnknown);
    return none;
}

enum class SeatState : std::uint8_t {
    kOpen,     // nobody
    kChoosing, // a player, not ready
    kReady,    // a player, ready
    kCount
};

// A joiner's choice. `profile`: a profile the room lists, or a new one's name (new_profile; "" until named, never when ready);
// hero: the hero under its cursor (its hover; -1: none yet), its pick once ready. bye: this joiner leaves the lobby (never
// ready: a ready player's Circle takes Ready back first).
struct LobbySay {
    std::string profile;
    bool        new_profile = false;
    int         hero = -1;
    bool        ready = false;
    bool        bye = false;
    std::uint64_t fit = 0; // its copy's HelloFit (0: none, which fits no host); link's to fill, not the lobby's
    // Whose say it is: a random number of the player's own, by which the host knows its seat whatever address it comes from (0: none said). asker:
    // the player whose copy asks for this one, a second controller at a joining PC, whose own copy is not there yet (0: its own copy speaks).
    // DC1 Wire::identity, Wire::asker (DCO-4225). An asker with no `who` asks for nobody: it wants the room said to it (its page in play).
    std::uint64_t who = 0;
    std::uint64_t asker = 0;
    // An asker's word of the way to that player's own copy, which has no seat yet: the port the internet sees it at (its router's), at the asker's own
    // address, so that the host's router lets it in (session punch_list.hpp; DC1 DCO-4231). No seat is asked for by it. 0: none said.
    std::uint16_t door = 0;
    // By box of its hero (core may_play.hpp OutfitOf): how many pieces on (or back) its player has asked for since it came, a count that goes round: said
    // again and again, each step is taken once (lobby room.cpp StepsSaid).
    std::array<std::int8_t, kOutfitBoxesMost> pieces{};
    friend bool operator==(const LobbySay &, const LobbySay &) = default;
};

// hero: the seat's pick, the hero it is ready on (-1 while choosing); hover: the hero its player is on, which holds nothing and is
// what its slot shows on every copy (-1: none yet; the pick once ready). DC1 coop_lobby.hpp: a seat's hover and its pick.
struct LobbySeat {
    SeatState   state = SeatState::kOpen;
    std::string name; // the profile's (empty while open; may be empty while choosing, before a new profile is named)
    int         hero = -1;
    int         hover = -1;
    std::uint8_t changes = 0; // the boxes of the hero it is on that it has another piece for, a bit each (the host's word: RoomFor)
    friend bool operator==(const LobbySeat &, const LobbySeat &) = default;
};

// The host's room as one joiner reads it. yours: the reader's seat, 1 to kMaxPlayers (0: no seat, the room is full).
// closed: the host left its lobby, the room ended (no seat, no start, nothing listed: the word alone).
// unfit: the reader's Hello is not the host's now: no seat, the word alone too (a stranger is told nobody's name).
struct LobbyRoom {
    std::array<LobbySeat, kMaxPlayers> seats{};
    int                                yours = 0;
    bool                               start = false;
    std::vector<std::string>           profiles;
    bool                               closed = false;
    JoinWait                           waits = JoinWait::kNone; // the reader is ready and cannot start now in the host's game: why (s8-drop-in)
    bool                               unfit = false;
    std::uint32_t                      may = 0; // who may be played in the host's game, a bit a character's number (0: not said)
    std::array<std::int16_t, static_cast<std::size_t>(kLobbyHeroes)> monsters = NoMonsters(); // the monster each stands in the host's game as, by its number (kNoMonster: a hero, or nobody to play)
    std::array<WornItems, static_cast<std::size_t>(Character::kHeroes)> worn = NothingSaidWorn(); // what each hero has on in the host's game, by its number
    bool                               monica_met = false; // the host's story has met Monica (core may_play.hpp)
    std::array<std::uint64_t, kMaxPlayers> asked{}; // by seat: the `who` it was asked for, by a copy beside its player's, till that player's own speaks (0: none)
    friend bool operator==(const LobbyRoom &, const LobbyRoom &) = default;
};

void                    WriteLobbySay(wire::Writer &w, const LobbySay &say);
std::optional<LobbySay> ReadLobbySay(wire::Reader &r);
void                     WriteLobbyRoom(wire::Writer &w, const LobbyRoom &room);
std::optional<LobbyRoom> ReadLobbyRoom(wire::Reader &r);

// A name a profile may have: 1 to kLobbyNameBytes bytes, no control byte.
bool NameFits(const std::string &name);

// A name's bytes, here and in the commands that say who comes in (command.cpp).
inline void PutName(wire::Writer &w, const std::string &name) {
    w.put(static_cast<std::uint8_t>(name.size()));
    w.bytes(name.data(), name.size());
}

// A name, its length first: empty allowed only where `empty_ok` (an open seat's).
inline std::string TakeName(wire::Reader &r, bool empty_ok, const char *name) {
    const auto  size = r.take<std::uint8_t>(name);
    std::string text;
    if (!r.fits(size <= kLobbyNameBytes && (empty_ok || size > 0), name, size)) {
        return text;
    }
    for (std::size_t i = 0; i < size && r.ok(); ++i) {
        const auto c = r.take<std::uint8_t>(name);
        r.fits(c >= 0x20 && c != 0x7F, name, c);
        text += static_cast<char>(c);
    }
    return text;
}

} // namespace coop::session
