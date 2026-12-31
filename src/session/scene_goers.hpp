// scene_goers.hpp: some of a place go to a story scene ("Start now") and others stay, so each copy that goes loads the scene's place alone. Which of those
// copies starts the scene, and how long the others hold their own start back for it. Jep, 2026-12-31.
// Each started it for itself before: each was given what the scene gives, an item in every bag and a counted key item once for each. DC1 keeps who stays in one
// group (DCO-561) and lets those who go start alone too (coop_worlds.cpp:12806); here the one way into a running scene is there (link KeepScene), so they use it:
// the lowest player of those who go starts, the others ask in to it. Game-free: the selftest's (session-selftest-who.ipp).
#pragma once

#include <cstdint>
#include <optional>

#include "coop/core/player_types.hpp"
#include "coop/session/arrival_hold.hpp"
#include "coop/session/who_serves.hpp"

namespace coop::session {

class SceneGoers {
public:
    // One whose state does not come is waited for no longer than an arriver's screen stays black for it (arrival_hold.hpp; DC1's 8 s), then the next is.
    static constexpr long long kMostMs = 8000;
    // One whose area opens with the scene (a floor, a town by a change of mode) loads all of it first: as long as a floor's screen stays black for a friend.
    static constexpr long long kAreaMostMs = ArrivalHold::kFloorMostMs;

    // This copy's way out is taken. with: of the others that take it too, the lowest player of each copy (none: the way is its own). arrival: the number of it.
    void Goes(wire::PlayerSet with, PlayerNo own, std::uint32_t arrival) {
        *this = SceneGoers{};
        with_ = with;
        own_ = own;
        arrival_ = arrival;
    }
    // Others go to the scene too: who starts it keeps its state for them.
    bool any() const {
        return !with_.empty();
    }
    // Those waited for in vain, asked nothing while its start is still held back for the next (GroupStandings::PassOver).
    wire::PlayerSet passed() const {
        return waits_ ? passed_ : wire::PlayerSet();
    }
    // The scene opens an area, and nobody stands in a place till it is over: where those who start it and those who wait for it say they stand, to each other
    // alone, as it is this arrival's name. (The top bits are a mark: no place of the game's is asked for by it.)
    std::uint64_t Place() const {
        return 0x5CE4E60E00000000ull | arrival_;
    }
    std::uint32_t arrival() const { // (said with that place: an area's own loads may have numbered this arrival once more)
        return arrival_;
    }
    // It is held back before its area is loaded.
    bool waits_outside() const {
        return waits_ && outside_;
    }
    // Its own start is held back.
    bool waits() const {
        return waits_;
    }
    void Over() {
        *this = SceneGoers{};
    }
    // The scene is about to start here: whether it is held back for one before this copy. outside: before its area is loaded.
    template <typename Sees, typename Quit>
    bool HoldsBack(const GroupStandings &all, const Sees &sees, const Quit &quit, bool outside = false) {
        outside_ = outside;
        waits_ = First(all, sees, quit).has_value();
        since_ms_ = -1;
        return waits_;
    }
    // Each frame it is held back: whether it still is. offered: the state of one of them is on its way in, which no clock ends (the ask's own end does).
    template <typename Sees, typename Quit>
    bool Step(long long now, const GroupStandings &all, const Sees &sees, const Quit &quit, bool offered) {
        for (PlayerNo player : AllPlayers()) {
            seen_ = with_.Has(player) && sees(player) ? seen_.With(wire::PlayerSet::Of(player)) : seen_;
        }
        while (waits_ && !offered) {
            const std::optional<PlayerNo> first = First(all, sees, quit);
            if (first && TakesNobody(all.Of(*first))) {
                passed_ = passed_.With(wire::PlayerSet::Of(*first));
                continue;
            }
            if (!first) {
                waits_ = false;
                break;
            }
            if (since_ms_ < 0 || first != awaited_) {
                awaited_ = first;
                since_ms_ = now;
            }
            if (now - since_ms_ < (outside_ ? kAreaMostMs : kMostMs)) {
                break;
            }
            passed_ = passed_.With(wire::PlayerSet::Of(*first));
        }
        return waits_;
    }

private:
    // It stands there, by its word of this very arrival, and its scene cannot be come into.
    bool TakesNobody(const StandingWord &word) const {
        return word.count != 0 && word.first == arrival_ && word.place != 0 && word.busy;
    }
    // sees (Lockstep::Sees) wants a probe's answer, and one who was in this copy's group till the way out was asked none: till its first answer it is held to be
    // there, by the clock alone.
    // The lowest of them before this copy that may still start it: heard, in the session, not gone on to another place, not passed over.
    template <typename Sees, typename Quit>
    std::optional<PlayerNo> First(const GroupStandings &all, const Sees &sees, const Quit &quit) const {
        for (PlayerNo player : AllPlayers()) {
            if (!own_ || player.number() >= own_->number()) {
                break;
            }
            if (with_.Has(player) && !passed_.Has(player) && (sees(player) || !seen_.Has(player)) && !quit(player) && (all.Of(player).first <= arrival_ || (outside_ && all.Of(player).place == 0))) { // (in its area's loads: arrival())
                return player;
            }
        }
        return std::nullopt;
    }

    wire::PlayerSet         with_, passed_, seen_;
    std::optional<PlayerNo> own_, awaited_;
    std::uint32_t           arrival_ = 0;
    long long               since_ms_ = -1;
    bool                    waits_ = false, outside_ = false;
};

} // namespace coop::session
