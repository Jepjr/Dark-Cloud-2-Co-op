// arrivals.hpp: who was first at a place, and whom a copy that comes there asks (s9-meet; design-principles B4, G2). Jep, 2026-12-16.
// DC1's answer: coop_worlds.cpp ThereNumber, ThereFirst, ThereSplit: each arrival at a place has a number, and who came later comes
// to who came first. Taken over: the number, given on the step that takes a player through a door (ThereSplit), so every copy of its
// group gives the same one. Not taken: player 1's copy as the one that numbers those it hears of (here no copy numbers another's).
// A group's number is its first member's: the least, and of two alike the lower player's. One order, the same two numbers read on both
// sides, and a copy asks only who it has heard stands in its own place: of two groups exactly one asks. Late news (one went in before
// it heard of the other's number) can only change which of them it is.
#pragma once

#include <cstdint>
#include <optional>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/switches.hpp"
#include "coop/session/lockstep.hpp" // kHoldAfterMs
#include "coop/wire/datagram.hpp"

namespace coop::session {

// What a copy knows of each player's standing.
struct Standing {
    std::uint32_t           place = 0;  // the exact place it stands in (0: none it can be joined in, or not told)
    std::uint32_t           number = 0; // its arrival there
    std::optional<PlayerNo> leader;     // who leads its group (its copy serves)
};
using Standings = Standing[kMaxPlayers]; // by player row

// The number of an arrival from here: past every one this copy's group knows.
inline std::uint32_t NextArrival(const Standings &all) {
    std::uint32_t highest = 0;
    for (const Standing &one : all) {
        highest = one.number > highest ? one.number : highest;
    }
    return highest + 1;
}

// The first of some players by arrival; by player alone where `by_player` (the twin host-always-sends).
inline std::optional<PlayerNo> FirstThere(const Standings &all, wire::PlayerSet of, bool by_player = false) {
    std::optional<PlayerNo> first;
    for (PlayerNo player : AllPlayers()) { // (lowest first: of two alike the lower stays)
        if (of.Has(player) && (!first || (!by_player && all[player.row()].number < all[first->row()].number))) {
            first = player;
        }
    }
    return first;
}

// The player whose copy a group standing at `here` asks to be taken in: the leader of who was first there, when that is none of this
// group's; nothing when this group was there first, or stands with nobody. group: this copy's; apart: those in other groups.
inline std::optional<PlayerNo> WhomToAsk(const Standings &all, wire::PlayerSet group, wire::PlayerSet apart, std::uint32_t here, bool by_player = false) {
    wire::PlayerSet there;
    for (PlayerNo player : AllPlayers()) {
        if (apart.Has(player) && here != 0 && all[player.row()].place == here) {
            there = there.With(wire::PlayerSet::Of(player));
        }
    }
    const std::optional<PlayerNo> first = FirstThere(all, there.empty() ? there : there.With(group), by_player);
    return first && there.Has(*first) ? all[first->row()].leader : std::nullopt;
}

// The leader's copy: whom it takes in by a meeting may go on by another door before the offer reached it (s9-meet-leave, the review's X2):
// it never heard of the offer, so it gives no frame here, and its newest word of where it stands gives a later arrival than the one it was
// taken in with. DC1's answer: coop_worlds.cpp, "the merge did not hold": apart again at once, each looks for the other anew.
class Comings {
public:
    // Its word said this arrival: whether it went on since its offer (open) was made.
    bool Heard(PlayerNo player, std::uint32_t number, bool open) {
        newest_[player.row()] = number > newest_[player.row()] ? number : newest_[player.row()];
        return open && newest_[player.row()] > with_[player.row()];
    }
    // Whether a later arrival than `number` (what the group has of it) was heard: no offer by the old one.
    bool WentOn(PlayerNo player, std::uint32_t number) const {
        return newest_[player.row()] > number;
    }
    // An offer made to it, with the arrival the group has of it, and the one its ask said it stands by (asked; 0: none said). A copy cut
    // off comes to its place anew before it asks, and its word of that goes along with it: heard after the offer, and read as gone on,
    // it took the player out again, its copy waiting for good (s9-pass-reds-1219; twin ask-arrival-unsaid).
    void Offered(PlayerNo player, std::uint32_t number, std::uint32_t asked = 0) {
        newest_[player.row()] = number;
        with_[player.row()] = asked > number && !SwitchOn(TestSwitch::kAskArrivalUnsaid) ? asked : number;
    }

private:
    std::uint32_t newest_[kMaxPlayers] = {}; // each player's newest arrival as this copy heard it (LOCAL: before the group has it in)
    std::uint32_t with_[kMaxPlayers] = {};   // ... and the one its offer was made with
};

// Whether a copy apart ends the ask of its rejoin (no meeting's): nobody is left that could serve it, so it is a host as any other; or the rejoin is no
// more its way back (its old group's late word has it as parted) and it is with nobody it would ask, or meets one, so it meets as any. Neither while an
// offer is made to it by a copy still there (OfferStands): that copy has it in its group, and would hold it at rest till the gone rule named it, or make it
// a second offer from another frame than the group has (two put out on one frame, their leader gone: the one is a host first and serves the other, which
// counts nobody that could; twin offered-ask-ended).
inline bool AskEnds(bool rejoins_only, bool nobody_serves, bool offered, bool otherwise) {
    return !rejoins_only && (nobody_serves || otherwise) && (!offered || SwitchOn(TestSwitch::kOfferedAskEnded));
}
// Whether a copy cut off, whose old group says after all that it parted, keeps the ask it sent before that word (AskEnds: not yet otherwise). That ask is
// noted where it was asked and is served there, so it is not given up while it may be: one of those asked, who is heard and has not quit, has not said yet
// where it stands (unknown), or is whom this copy would meet and ask anew (met). Given up, it was served all the same: the group there stood 750 ms for a
// player who was not coming, and the word of its place comes behind all that was kept for this copy (s14-named-gone; twin parted-ask-ends). It ends with
// a door of its own (went_on: it was asked by another arrival), and once everybody asked is known to be elsewhere, has quit or is heard no more.
inline bool AskStands(bool cut_off, bool went_on, wire::PlayerSet asked, std::optional<PlayerNo> met, wire::PlayerSet unknown) {
    return cut_off && !went_on && (met ? asked.Has(*met) : !asked.Only(unknown).empty()) && !SwitchOn(TestSwitch::kPartedAskEnds);
}
// The place a player said (0: none), and the number of its arrival there.
struct SaidPlace {
    std::uint32_t stands = 0, number = 0;
    bool          operator==(const SaidPlace &) const = default;
};
// Whether a word of a place says to a copy cut off where that player stands now (AskStands: else it is unknown). One heard before the cut (before), from an
// earlier parting, does not: the two went on together since. Counted, the ask was given up all the same (s14-named-gone; twin old-place-known).
inline bool SaysWhere(const SaidPlace &word, const SaidPlace &before) {
    return word.stands != 0 && (word != before || SwitchOn(TestSwitch::kOldPlaceKnown));
}
// Whether an arrival (session Arrival) has an offer whose giver still plays.
template <typename ArrivalT, typename LockstepT>
bool OfferStands(const ArrivalT &arrival, const LockstepT &lockstep) {
    const std::optional<PlayerNo> giver = arrival.head() ? arrival.Server() : std::nullopt;
    return giver && !lockstep.Quit(*giver) && !lockstep.Silent(*giver);
}

// Those of some players whose copy is heard and whose game goes on (Lockstep::Silent): whom a meeting may ask. One whose game died stands where it last
// said: asked for good, this copy took nobody in (twin silent-asked).
template <typename LockstepT>
wire::PlayerSet MayAnswer(const LockstepT &lockstep, wire::PlayerSet of) {
    for (PlayerNo player : AllPlayers()) {
        of = of.Has(player) && lockstep.Silent(player) && !SwitchOn(TestSwitch::kSilentAsked) ? of.Without(wire::PlayerSet::Of(player)) : of;
    }
    return of;
}

// What keeps a state from one who comes, on the copy that would give it: a scene that runs there, whose things are in use; or its states refused till this
// copy's own changes (link StateMayFit).
struct Barred {
    bool scene = false, refused = false;
    bool any() const {
        return scene || refused;
    }
};
// Who builds a town's Georama, for a copy that asks to come in: a player of its own group, or only one who is not here, whose body stays with its
// editor open (a cable out, and still there once this copy has taken another in). Nobody here steers such an editor and nobody ends it.
struct Building {
    bool here = false, left = false;
};
inline Building BuildingOf(wire::PlayerSet group, wire::PlayerSet builders) {
    const bool here = !builders.Only(group).empty();
    return {.here = here, .left = !here && !builders.empty()};
}
// The place one asks from while a player of its group builds: no place's name. It is offered nothing until the mode ends, neither a state nor an anchor:
// it would keep either waiting with its player at rest there, and in the end hold the group.
inline constexpr std::uint64_t kAsksAsItBuilds = 1;

// A way out a group took, as this step finds it: still on its way (a load, the answer not acted on, its own place again); the event it goes by, or its
// floor's opening; and whether that event stands at the floor list.
struct WayTaken {
    bool under_way = false, event = false, opens = false, list = false;
    bool over() const {
        return !under_way && !event && !opens;
    }
};
// Whether a group that took a way out stands nowhere yet. It stands at the floor list: a player is choosing there, and one cut off beside them
// comes back there by the kept anchor while that is young (link kAnchorKeptFrames, from the area's start; none is made while the list is open, so one cut
// off later picks a floor of its own and meets who picked the same). A town's list is a place no more than before (state PlaceNow, PlaceStood: 0 under a walk menu). Those who came there each by a way of their own do not meet: the arrival's number is in the
// place's name, and each picks a floor (DC1 coop_worlds.cpp MergeReady, "not at the entrance's floor menu"). Past the list it is on its way again.
inline bool StandsNowhere(bool way, const WayTaken &now) {
    return way && !now.over() && (now.under_way || !now.list || SwitchOn(TestSwitch::kListBetween));
}

// Whether one apart is served the kept anchor of where this group stands: both in one place, and it asks from none, as no state goes in there (a floor's list;
// a town for one cut off as it builds). The scene bar is the state's alone: an anchor is from the area's start and takes nothing of the scene. The floor list counts as a scene
// (players SceneRuns: a floor's mode but its field), so who was cut off there was never answered (twin scene-bars-anchor).
inline bool AnchorServes(bool apart, std::uint64_t asks_from, bool elsewhere, Barred barred) {
    return apart && asks_from == 0 && !elsewhere && !barred.refused && !(barred.scene && SwitchOn(TestSwitch::kSceneBarsAnchor));
}

// Why a meeting not done yet ends before it (nothing: it goes on), from what this copy knows of the player it asks: still apart from it; the arrival it
// asked by and the one it has now; who leads there now; an offer's head here. One heard no more (its game died, or hangs, with no word) ends it too,
// and the next look at who was first passes it over: its last word of where it stands stands on, so nothing else ended the ask before its own time
// was up, and then the same copy was asked again (offer.hpp kArrivalSilentMs; twin asked-dead-waits).
template <typename LockstepT>
const char *MeetingOver(const LockstepT &lockstep, PlayerNo asked, bool apart, std::uint32_t number, std::uint32_t number_now, std::optional<PlayerNo> leads, bool head) {
    if (!apart) {
        return "it is gone";
    }
    if (lockstep.Silent(asked) && !SwitchOn(TestSwitch::kAskedDeadWaits)) {
        return "it is heard no more";
    }
    if (number_now != number) {
        return "it went to another place";
    }
    return !head && leads != asked ? "another leads there now" : nullptr;
}

// Whether an own player's door waits for a meeting that began so long ago: while the copy there has taken it in (head), or may be about to: who goes then
// would leave that copy waiting for a player that never comes. Never for one that has fallen silent, its program answering or not, so no crash and
// no hang leaves a door shut.
template <typename LockstepT>
bool DoorHeld(const LockstepT &lockstep, PlayerNo asked, bool head, long long since_ms) {
    const std::optional<long long> quiet = lockstep.QuietMs(asked);
    return quiet && *quiet < kHoldAfterMs && !lockstep.Silent(asked) && (head || since_ms < kHoldAfterMs);
}

} // namespace coop::session
