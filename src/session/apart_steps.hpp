// apart_steps.hpp: what a frame says of who is apart, and the group's standing that comes of it (s14-who-serves; out of link_words.ipp FollowApart). Jep, 2026-12-26.
// DC1's answer: coop_worlds.cpp:2746-2902 (ApartLeaveRun): one change of who is apart, by one rule on every copy. Here the frame's commands, or this copy's
// cut, as steps of the one record (core apart.hpp). The link and the session's selftest both take them from here, so neither writes them again.
// Values only: every copy of a group makes the same steps of the same frame.
#pragma once

#include <limits>
#include <optional>
#include <vector>

#include "coop/core/apart.hpp"
#include "coop/core/player_types.hpp"
#include "coop/session/command.hpp"
#include "coop/session/lockstep.hpp"
#include "coop/session/who_serves.hpp"

namespace coop::session {

// An out taken, as the record has it.
inline Apart OutState(OutWhy why) {
    return why == OutWhy::kParted ? Apart::kParted : SaidQuit(why) ? Apart::kQuit : Apart::kDropped;
}

// The steps of a frame taken. cut_parted: of a copy cut off, whom it is parted from (every player of the session but its own and those let go).
inline std::vector<ApartStep> ApartSteps(const Lockstep &lockstep, const Due &due, wire::PlayerSet own, wire::PlayerSet cut_parted) {
    std::vector<ApartStep> steps;
    if (lockstep.CutOff()) {
        ApartStep &step = steps.emplace_back(ApartStep{ApartStep::Kind::kCut, cut_parted.bits()});
        step.stale = lockstep.CutAt().stale;
        for (PlayerNo player : AllPlayers()) {
            step.quit |= lockstep.Quit(player) && !own.Has(player) ? wire::PlayerSet::Of(player).bits() : 0u;
        }
        return steps;
    }
    for (const Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<Outcome>{}) {
        if (outcome.refusal != Refusal::kNone) {
            continue;
        }
        if (const std::optional<OutCommand> out = AsOut(outcome.command)) {
            steps.push_back(ApartStep{.kind = ApartStep::Kind::kOut, .players = wire::PlayerSet::Of(out->player).bits(), .out = OutState(out->why), .told = out->lacks >= 0});
        } else if (const std::optional<InCommand> in = AsIn(outcome.command)) {
            steps.push_back(ApartStep{.kind = ApartStep::Kind::kIn, .players = wire::PlayerSet::Of(in->player).bits()});
        }
    }
    return steps;
}

// A group's standing but its count, which GroupStandings makes. in: who is in it; place: where it stands (0: nowhere); arrival: each player's there.
template <typename ArrivalOfT>
StandingWord StandingOf(wire::PlayerSet in, std::optional<PlayerNo> leader, std::uint64_t place, const ApartRecord &apart, const ArrivalOfT &arrival) {
    StandingWord now;
    now.in = in;
    now.leader = leader && in.Has(*leader) ? leader : std::nullopt;
    now.place = place;
    now.first = std::numeric_limits<std::uint32_t>::max();
    now.stale = apart.Stale();
    for (PlayerNo player : AllPlayers()) {
        now.first = in.Has(player) ? std::min<std::uint32_t>(now.first, arrival(player)) : now.first;
        now.untold = (apart.Dropped() >> player.row() & 1u) != 0 && !in.Has(player) ? now.untold.With(wire::PlayerSet::Of(player)) : now.untold;
    }
    return now;
}

} // namespace coop::session
