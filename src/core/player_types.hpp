// player_types.hpp: six questions about a player, six types (design-principles A1, A2). Jep, 2026-12-08.
//   PlayerNo     a player, 1 to kMaxPlayers; player 1 is row 1 (index 0) of every table sized by kMaxPlayers.
//   Seat         a pad on this PC (which pad, not which player): the order the port opens pads in, at most kMaxPlayers.
//   PeerIx       a link of this copy (which PC, not which player): a row of a link table sized by kMaxPlayers.
//   LocalPlayer  a player this copy plays itself: the player and the seat on this PC it plays from.
//   HeroId       the body a player is shown in: Max, Monica, the Ridepod, a monster form (the game's USER_CHARA numbers).
//   Character    who a player plays, held by one player: Max, Monica, or a monster badge (which badge, not the form it stands in).
// None converts from an int, or from another, except by a named function; a number from outside (a wire byte, a setting, the
// game's int) becomes one only through a From... function that checks it and answers nothing when it is out of range, so no
// reader checks the range again. None compares with an int. DC1's form of the bug: "no link so the number is 0", "every joiner
// says 2" (11-15, 11-18, 11-24, 11-30). Every member constexpr, each an int or smaller and trivially copyable (carried and summed
// as plain bytes). The compile test, build-selftest.ps1 "player types", shows each bare conversion refused.
#pragma once

#include <algorithm>
#include <array>
#include <compare>
#include <iterator>
#include <optional>
#include <type_traits>

#include "coop/core/max_players.hpp"

namespace coop {

struct PlayerRange;

class PlayerNo {
public:
    // A player from its number (a wire byte, a setting, a log's): nothing unless 1 to kMaxPlayers.
    static constexpr std::optional<PlayerNo> FromNumber(int number) {
        if (number < 1 || number > kMaxPlayers) {
            return std::nullopt;
        }
        return PlayerNo(number);
    }
    // A player from its row of a [kMaxPlayers] table (row 0 is player 1): nothing past the table.
    static constexpr std::optional<PlayerNo> FromRow(int row) {
        if (row < 0 || row >= kMaxPlayers) {
            return std::nullopt;
        }
        return PlayerNo(row + 1);
    }
    // The lowest number, row 1: single player's one player, and the leader of any group it is in (design-principles B4).
    static constexpr PlayerNo First() {
        return PlayerNo(1);
    }
    constexpr int number() const { // 1 to kMaxPlayers: for a log, a wire field, an int the game takes
        return v_;
    }
    constexpr int row() const { // 0 to kMaxPlayers - 1: the index into a table sized by kMaxPlayers
        return v_ - 1;
    }
    friend constexpr bool operator==(PlayerNo, PlayerNo) = default;
    friend constexpr std::strong_ordering operator<=>(PlayerNo, PlayerNo) = default; // the lower number leads (B4)

private:
    constexpr explicit PlayerNo(int number) : v_(number) {}
    int v_;
    friend struct PlayerRange;
};

// Every row of a player table, player 1 first, joined or not: for (PlayerNo player : AllPlayers()).
struct PlayerRange {
    struct It {
        int v;
        constexpr PlayerNo operator*() const {
            return PlayerNo(v); // (1 to kMaxPlayers by the range)
        }
        constexpr It &operator++() {
            ++v;
            return *this;
        }
        constexpr bool operator!=(It o) const {
            return v != o.v;
        }
    };
    constexpr It begin() const {
        return It{1};
    }
    constexpr It end() const {
        return It{kMaxPlayers + 1};
    }
};
constexpr PlayerRange AllPlayers() {
    return PlayerRange{};
}

class Seat {
public:
    // The seat of this PC's pad at index pad (0 is the first pad the port opened): nothing past kMaxPlayers pads.
    static constexpr std::optional<Seat> FromPadIndex(int pad) {
        if (pad < 0 || pad >= kMaxPlayers) {
            return std::nullopt;
        }
        return Seat(pad);
    }
    constexpr int pad_index() const {
        return pad_;
    }
    friend constexpr bool operator==(Seat, Seat) = default;

private:
    constexpr explicit Seat(int pad) : pad_(pad) {}
    int pad_;
};

class PeerIx {
public:
    // A link of this copy by its row in the link table (sized by kMaxPlayers): nothing past it. A row is this copy's own: the
    // same PC is a different row on each copy, so a PeerIx is never carried or summed (LOCAL).
    static constexpr std::optional<PeerIx> FromIndex(int index) {
        if (index < 0 || index >= kMaxPlayers) {
            return std::nullopt;
        }
        return PeerIx(index);
    }
    constexpr int index() const {
        return ix_;
    }
    friend constexpr bool operator==(PeerIx, PeerIx) = default;

private:
    constexpr explicit PeerIx(int index) : ix_(index) {}
    int ix_;
};

class LocalPlayer {
public:
    // A player this copy plays itself, made only with the seat it plays from (players: LocalPlayerOf reads the table's seat).
    constexpr LocalPlayer(PlayerNo player, Seat seat) : player_(player), seat_(seat) {}
    constexpr PlayerNo player() const {
        return player_;
    }
    constexpr Seat seat() const {
        return seat_;
    }
    friend constexpr bool operator==(LocalPlayer, LocalPlayer) = default;

private:
    PlayerNo player_;
    Seat     seat_;
};

// Three roles a player can hold toward the game's own globals and this copy's screen, each its own type (A2, A5):
//   ResidentNo  the place's lowest member: the leader, whose pass runs first
//   HolderNo    the player whose values the game's globals hold between passes (the swap set's hand-over sets it)
//   ViewNo      the player this copy draws (its camera, HUD, menus): this copy's own answer, never the step's
//   TakerNo     the player whose own pass started the place's event or sub game (A5): carried by it until it is over
// A role is made from a player by its one query (players: Resident, swap::Holder; view: View) and gives its player back by
// player(). None compares with another role or with a PlayerNo: "is the resident the holder" is a named question
// (players: ResidentHolds), never an ==. The compile test, build-selftest.ps1 "player types", shows each mix refused.
template <class Tag> class PlayerRole {
public:
    constexpr explicit PlayerRole(PlayerNo player) : player_(player) {}
    constexpr PlayerNo player() const {
        return player_;
    }
    friend constexpr bool operator==(PlayerRole, PlayerRole) = default; // (the same role only)

private:
    PlayerNo player_;
};
using ResidentNo = PlayerRole<struct ResidentRoleTag>;
using HolderNo   = PlayerRole<struct HolderRoleTag>;
using ViewNo     = PlayerRole<struct ViewRoleTag>;
using TakerNo    = PlayerRole<struct TakerRoleTag>;

class HeroId {
public:
    // The game's USER_CHARA numbers (ChronicleTwo port\include\userdata.hpp:23-28, CBattleCharaInfo::chr_no);
    // players\hero_game.cpp checks them against the game's header.
    enum class Kind : unsigned char {
        Max         = 0,
        Monica      = 1,
        Ridepod     = 2, // Max's
        MonsterForm = 3, // Monica's (the monster badge's form)
    };
    static constexpr int kCount = 4; // USER_CHARA_NUM

    constexpr HeroId(Kind kind) : kind_(kind) {} // (from a named kind only: HeroId hero = HeroId::Kind::Monica)
    // A hero from the game's chr_no: nothing past USER_CHARA_NUM.
    static constexpr std::optional<HeroId> FromChrNo(int chr_no) {
        if (chr_no < 0 || chr_no >= kCount) {
            return std::nullopt;
        }
        return HeroId(static_cast<Kind>(chr_no));
    }
    constexpr int chr_no() const {
        return static_cast<int>(kind_);
    }
    constexpr Kind kind() const {
        return kind_;
    }
    // Whether it is a form a character changes into (the Ridepod, a monster), not Max or Monica as themselves.
    constexpr bool IsForm() const {
        return kind_ == Kind::Ridepod || kind_ == Kind::MonsterForm;
    }
    // Whose the body is in the plain game: the Ridepod Max's, a monster form Monica's. A player who plays a badge stands in a
    // monster form that is not Monica's: whose a player's body is, is the Roster's to say (players: roster::WhoseBody).
    constexpr HeroId GamesPerson() const {
        return kind_ == Kind::Ridepod ? HeroId(Kind::Max) : kind_ == Kind::MonsterForm ? HeroId(Kind::Monica) : *this;
    }
    friend constexpr bool operator==(HeroId, HeroId) = default;

private:
    Kind kind_;
};

// No monster, where one is said by the game's number: those begin at 0, a rat.
inline constexpr int kNoMonster = -1;

// Who a player plays (design-principles F2: each player a different one): Max, Monica, or one of the game's monster badges, a
// player's full time. A form a character changes into is no character: Monica in a monster form is Monica. None is made from
// a HeroId but by Hero, and which of the two heroes it is, Person, answers nothing for a badge: every reader that needs Max or
// Monica says what a badge gets there.
class Character {
public:
    static constexpr int kHeroes = 2;      // Max and Monica
    static constexpr int kBadgeKinds = 10; // the badges that hold a family of monsters (players\hero_game.cpp checks it: MOS_SELECT_BADGE_KIND_NUM)
    static constexpr int kCount = kHeroes + kBadgeKinds;

    static constexpr Character Max() {
        return Character(0);
    }
    static constexpr Character Monica() {
        return Character(1);
    }
    // The hero whose body it is in the plain game (HeroId::GamesPerson).
    static constexpr Character Hero(HeroId body) {
        return Character(body.GamesPerson().chr_no());
    }
    // A badge by its place in the monster box (monster_progress_tbl's first column): nothing past the kinds.
    static constexpr std::optional<Character> Badge(int kind) {
        if (kind < 0 || kind >= kBadgeKinds) {
            return std::nullopt;
        }
        return Character(kHeroes + kind);
    }
    // A character from its number (a wire byte, a lobby's pick, a log's): the heroes' are their chr_no, the badges' follow.
    static constexpr std::optional<Character> FromNumber(int number) {
        if (number < 0 || number >= kCount) {
            return std::nullopt;
        }
        return Character(number);
    }
    constexpr int number() const {
        return v_;
    }
    constexpr std::optional<HeroId> Person() const {
        return v_ < kHeroes ? HeroId::FromChrNo(v_) : std::nullopt;
    }
    constexpr std::optional<int> badge() const {
        return v_ < kHeroes ? std::nullopt : std::optional<int>(v_ - kHeroes);
    }
    // The body it stands in as itself: a hero's own, a badge's monster form.
    constexpr HeroId OwnBody() const {
        return Person().value_or(HeroId(HeroId::Kind::MonsterForm));
    }
    friend constexpr bool operator==(Character, Character) = default;

private:
    constexpr explicit Character(int number) : v_(static_cast<unsigned char>(number)) {}
    unsigned char v_;
};

// Each player's one colour on every screen, by player number (the map arrows, lock-on corners, where-is lines, a pad's light
// bar). Player 1 is red (Jep, 2026-12-29): the lit red of the game's own lock-on corners. The others are DC1's, read from DC1's code:
// C:\Projects\Dark Cloud Co-op\mods\Dark Cloud Co-op\src\coop\coop_actor.cpp:232-249 at DC1 9418a550: 2 teal, 3 yellow, 4 green,
// 5 orange, 6 violet. Past six each colour is worked out from its number: the bright colour least like every one before it
// (ColoursOf), so none comes twice, and a player's is the same whatever the count is.
struct PlayerRgb {
    unsigned char r, g, b;
    friend constexpr bool operator==(PlayerRgb, PlayerRgb) = default;
};
inline constexpr PlayerRgb kNamedColours[] = {
    {248, 22, 0},    // red (the game's lock-on corners on TEX_SystenFrame)
    {16, 255, 192},  // teal (DC1: 0x10, 0xFF, 0xC0)
    {255, 220, 60},  // yellow
    {90, 220, 90},   // green
    {255, 150, 40},  // orange
    {170, 120, 255}, // violet
};
inline constexpr const char *kColourNames[] = {"red", "teal", "yellow", "green", "orange", "violet"};
static_assert(std::size(kNamedColours) == std::size(kColourNames));

// How unlike two colours are to the eye: red, green and blue weighed by how red the two are ("redmean"), squared.
constexpr int Unlike(PlayerRgb a, PlayerRgb b) {
    const int red = (a.r + b.r) / 2, dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
    return (((512 + red) * dr * dr) >> 8) + 4 * dg * dg + (((767 - red) * db * db) >> 8);
}
// The first `kCount` players' colours: the named ones, then each of the bright ones round the colour wheel that is least like all before it and
// white, which a word in a player's place is written in.
template <std::size_t kCount> consteval std::array<PlayerRgb, kCount> ColoursOf() {
    std::array<PlayerRgb, kCount> out{};
    for (std::size_t at = 0; at < kCount; ++at) {
        if (at < std::size(kNamedColours)) {
            out[at] = kNamedColours[at];
            continue;
        }
        int best = -1;
        for (int turn = 0; turn < 36; ++turn) {
            for (const int pale : {0, 90, 150}) { // (the least of the three lights: how far to white)
                for (const int bright : {255, 190}) {
                    const int  sixth = turn / 6, part = turn % 6, low = pale * bright / 255, up = low + (bright - low) * part / 6, down = low + (bright - low) * (6 - part) / 6;
                    const int  lights[6][3] = {{bright, up, low}, {down, bright, low}, {low, bright, up}, {low, down, bright}, {up, low, bright}, {bright, low, down}};
                    const auto light = [&](int which) { return static_cast<unsigned char>(lights[sixth][which]); };
                    const PlayerRgb one{light(0), light(1), light(2)};
                    if (299 * one.r + 587 * one.g + 114 * one.b < 90'000) {
                        continue; // (too dark for a name on a dark floor)
                    }
                    int least = Unlike(one, {255, 255, 255});
                    for (std::size_t before = 0; before < at; ++before) {
                        least = std::min(least, Unlike(one, out[before]));
                    }
                    if (least > best) {
                        best = least;
                        out[at] = one;
                    }
                }
            }
        }
    }
    return out;
}
inline constexpr std::array<PlayerRgb, kMaxPlayers> kPlayerColours = ColoursOf<kMaxPlayers>();

constexpr PlayerRgb PlayerColour(PlayerNo player) {
    return kPlayerColours[static_cast<std::size_t>(player.row())];
}
constexpr const char *PlayerColourName(PlayerNo player) { // (a log's word; one worked out has none, its three numbers are said beside it)
    return static_cast<std::size_t>(player.row()) < std::size(kColourNames) ? kColourNames[player.row()] : "its own";
}

static_assert(sizeof(PlayerNo) == sizeof(int) && sizeof(Seat) == sizeof(int) && sizeof(PeerIx) == sizeof(int));
static_assert(sizeof(HeroId) == 1 && sizeof(Character) == 1 && sizeof(LocalPlayer) == 2 * sizeof(int));
static_assert(std::is_trivially_copyable_v<PlayerNo> && std::is_trivially_copyable_v<Seat> && std::is_trivially_copyable_v<PeerIx> &&
              std::is_trivially_copyable_v<LocalPlayer> && std::is_trivially_copyable_v<HeroId> && std::is_trivially_copyable_v<Character>);
static_assert(!std::is_default_constructible_v<PlayerNo> && !std::is_convertible_v<int, PlayerNo> &&
              !std::is_constructible_v<PlayerNo, int> && !std::is_convertible_v<PlayerNo, int>);
static_assert(!std::is_constructible_v<Seat, int> && !std::is_constructible_v<PeerIx, int> && !std::is_constructible_v<HeroId, int> &&
              !std::is_constructible_v<Seat, PlayerNo> && !std::is_constructible_v<PlayerNo, Seat> &&
              !std::is_constructible_v<LocalPlayer, PlayerNo> && !std::is_constructible_v<PlayerNo, LocalPlayer>);
static_assert(!std::is_constructible_v<Character, int> && !std::is_constructible_v<Character, HeroId> && !std::is_constructible_v<Character, HeroId::Kind> &&
              !std::is_constructible_v<HeroId, Character> && !std::is_default_constructible_v<Character>);
static_assert(Character::Hero(HeroId::Kind::MonsterForm) == Character::Monica() && Character::Max().Person() == HeroId(HeroId::Kind::Max) &&
              !Character::Badge(0)->Person());

} // namespace coop
