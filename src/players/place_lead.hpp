// place_lead.hpp: who leads those who come into a place, and whose body the game loads there as its own. One rule for the copies of the group
// and for a copy that arrives with that place: it reads the Roster, who is away, and the values below, which the arriver is told. Jep, 2026-12-22.
// Game-free: built into the selftest (debug\build\selftest\players-selftest.cpp PlaceLeadSelftest).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/roster.hpp"

namespace coop::lead {

// Whose the game's globals are between places (their holder, or with none who held them last) and the body they name. An arriver's own say
// neither: nobody held them there, and the save it came by names a person of the story's for a badge and for a lent hero (loan.cpp).
struct Globals {
    std::optional<PlayerNo> whose;
    HeroId                  active = HeroId::Kind::Max;
    friend constexpr bool   operator==(const Globals &, const Globals &) = default;
};
// As an anchor carries them (link TakeRows, whose answer they are: an arrival that lost them does not compile).
constexpr std::size_t kBytes = 2;
std::array<unsigned char, kBytes> Bytes(const Globals &globals);
std::optional<Globals>            Read(std::span<const unsigned char> bytes);

// The persons to lend, as party bits: each one a player of the session plays whom the story's party (its bits) does not have, by one left alone in it too. A loan
// under way (`lent`, the same bits) lasts as long as its hero is its player's: though everyone else dropped or left, and while that player is the one
// who dropped, until it says it quit (roster HolderOf). So it lasts on every copy alike, and a return finds every item in the same place on both sides.
unsigned Lends(unsigned story_party, unsigned lent);

// Who leads those players: the lowest whose person is the story's, else the lowest. One who dropped and whose body still stands here (a copy cut off
// keeps it) is who it was, by the character kept for it: a drop alone changes no leader, since nothing hands the globals over at one.
template <class Among> std::optional<PlayerNo> LeadOf(Among among, unsigned lent) {
    std::optional<PlayerNo> lowest;
    for (PlayerNo player : AllPlayers()) {
        if (!among(player)) {
            continue;
        }
        const roster::Entry         row = roster::Of(player);
        const bool                  kept = row.state == roster::Member::kGone && !row.said_quit;
        const std::optional<HeroId> hero = kept ? row.character.Person() : roster::PersonOf(player);
        if (hero ? (lent & (1u << hero->chr_no())) == 0 : !kept && !roster::In(player)) {
            return player;
        }
        lowest = lowest ? lowest : std::optional<PlayerNo>(player);
    }
    return lowest;
}

// Whose input the game's readers outside a pass act on (pads.cpp HolderInputIn): the globals' holder's. The holder may be in this copy's
// group (`group`, players as bits; nothing: no link) no more while its body stays here: on a copy that was cut off, whose group is its own players'.
// Nobody here plays it then: who leads those of the group who are here is read, and with none of them here the holder still.
template <class Here> std::optional<PlayerNo> Outside(std::optional<PlayerNo> holder, std::optional<std::uint32_t> group, Here here, unsigned lent) {
    const auto with = [&](PlayerNo player) { return (*group >> player.row() & 1u) != 0; };
    if (!holder || !group || with(*holder)) {
        return holder;
    }
    const std::optional<PlayerNo> leads = LeadOf([&](PlayerNo player) { return with(player) && here(player); }, lent);
    return leads ? leads : holder;
}

// Who answers the place's one event (a scene, a menu everyone waits under) in the place of `owner`, whose copy is not heard: the lowest who is
// here and heard, once the owner was at rest for `quiet` frames in a row, as long as a question waits for a silent copy (session ctl.hpp
// kSilentWordsMs). Nobody: the owner itself, who has it back with its first own input.
constexpr int kQuietAnswers = 60;
template <class Heard> std::optional<PlayerNo> AnswersFor(PlayerNo owner, int quiet, Heard heard) {
    for (PlayerNo player : AllPlayers()) {
        if (quiet >= kQuietAnswers && player != owner && heard(player)) {
            return player;
        }
    }
    return std::nullopt;
}

// Whether they are a badge player's: their active body is then no person of the story's (a floor's exit writes Monica over a monster form,
// dng_main.cpp:1161).
bool OfBadge(const Globals &globals);
// The player whose body the game loads as a place starts, among those in and not away: where a hero leads, the active person's player, else
// that leader (and where that person is lent and the leader's is not); players on badges alone, their leader.
std::optional<PlayerNo> Starts(const Globals &globals, unsigned lent);
// The character that player takes as the place starts, or nothing: bodies.cpp PlaceBody's hold. Never one that a player on its way in picked,
// and nothing for a hero of the story's own party (`story_party`, its bits): the game itself may be played as either of them then, and it goes on as that one.
// Nor for a Monica its player picked, whom the story has not met or has out (Jep, 12-28: nobody is made Max who picked her): one the prologue
// made her, or its own change, goes on as the story does.
std::optional<Character> Takes(const Globals &globals, PlayerNo starts, unsigned story_party);

} // namespace coop::lead
