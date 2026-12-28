// place_lead.cpp: the rule of place_lead.hpp. Jep, 2026-12-22.
#include "coop/players/place_lead.hpp"

#include "coop/core/switches.hpp"
#include "coop/players/trade.hpp"

namespace coop::lead {
namespace {

bool Comes(PlayerNo player) {
    return roster::In(player) && !SessionRow(player).away.away;
}

} // namespace

std::array<unsigned char, kBytes> Bytes(const Globals &globals) {
    return {static_cast<unsigned char>(globals.whose ? globals.whose->number() : 0), static_cast<unsigned char>(globals.active.chr_no())};
}

std::optional<Globals> Read(std::span<const unsigned char> bytes) {
    if (bytes.size() != kBytes || bytes[0] > kMaxPlayers) {
        return std::nullopt;
    }
    const std::optional<HeroId> active = HeroId::FromChrNo(bytes[1]);
    return active ? std::optional<Globals>(Globals{PlayerNo::FromNumber(bytes[0]), *active}) : std::nullopt;
}

unsigned Lends(unsigned story_party, unsigned lent) {
    int      in = 0;
    unsigned played = 0;
    unsigned kept = 0; // (by one who dropped, for its return: its own copy, where it is in, has the loan still, and what it changes there is told by the place)
    for (PlayerNo player : AllPlayers()) {
        in += roster::In(player) ? 1 : 0;
        if (const std::optional<HeroId> hero = roster::PersonOf(player)) { // (a badge has no record of the story's to lend)
            played |= 1u << hero->chr_no();
        }
        const std::optional<HeroId> its = roster::Of(player).character.Person();
        if (its && roster::HolderOf(Character::Hero(*its)) == player && !SwitchOn(TestSwitch::kLoanDroppedEnds)) {
            kept |= 1u << its->chr_no();
        }
    }
    if (SwitchOn(TestSwitch::kHeroLoanOff)) {
        return 0u;
    }
    const unsigned begins = in > 1 ? played : 0u;
    const unsigned lasts = SwitchOn(TestSwitch::kLoanEndsAlone) ? 0u : (played | kept) & lent;
    return (begins | lasts) & ~story_party;
}

bool OfBadge(const Globals &globals) {
    const std::optional<Character> plays = globals.whose ? roster::CharacterOf(*globals.whose) : std::nullopt;
    return plays && plays->badge();
}

std::optional<PlayerNo> Starts(const Globals &globals, unsigned lent) {
    const std::optional<PlayerNo> leader = LeadOf(Comes, lent);
    const std::optional<PlayerNo> active = OfBadge(globals) ? std::nullopt : roster::PlayerOf(Character::Hero(globals.active));
    return leader && roster::PersonOf(*leader) && active && Comes(*active) ? active : leader;
}

std::optional<Character> Takes(const Globals &globals, PlayerNo starts) {
    const std::optional<Character> plays = roster::CharacterOf(starts);
    const Character                story = Character::Hero(globals.active);
    const bool                     takes = plays && !plays->badge() && !OfBadge(globals) && !roster::HolderOf(story) && !trade::InTrade(starts);
    return takes ? std::optional<Character>(story) : std::nullopt;
}

} // namespace coop::lead
