// who_serves.hpp: of the groups of one session that are apart, who takes whom in (s14-who-serves; design-principles B4, G2). Jep, 2026-12-26.
// DC1's answer: coop_worlds.cpp ThereFirst, SplitTo, DropApart: who came to a place first takes in who came later; a drop numbers nobody anew. Not taken over:
// player 1's copy as the one that decides, as a group here may have none of its players.
// One rule for every way two groups came apart: each says its standing, the least of those that hear each other serves, every other asks it. The rule and each
// case it holds in are in debug\coord\specs\s14-who-serves.md ("The rule as agreed").
// Values only, no clock: the link gives the time. LOCAL: what a copy heard is its own.
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <tuple>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/stood_at.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

// A group's standing, as a copy of it says it (wire kStanding; an arriver's ask and an offer's head say it too). Past the count, the group's own values
// alone: every copy of it says the same.
struct StandingWord {
    std::uint32_t           count = 0;     // the saying copy's: one more at each change, so of two of its words the higher is the newer (0: none said)
    wire::PlayerSet         in;            // who is in the group
    std::optional<PlayerNo> leader;        // whose copy takes in for it
    std::uint64_t           place = 0;     // the exact place it stands in (0: none, a load, a way out: it neither asks nor serves)
    std::uint32_t           first = 0;     // the arrival there of the first of them
    bool                    stale = false; // its world was judged wrong (core apart.hpp ApartRecord::Stale)
    wire::PlayerSet         untold;        // of those apart, whom it has told nothing of what it did since (ApartRecord::Dropped: named gone, its cut not known)
    bool                    left_out = false; // a group that is heard told it nothing of what that one did since (GroupStandings::LeftOut)

    bool                    busy = false;  // it can take nobody in for now (its player builds, a scene nobody comes into): who asks it does not wait in the dark (DC1's
                                           // presence, coop_worlds.cpp:2092 peer_busy, peer_builds)

    // The order: a sound world before a stale one, one that lacks nothing before one left out, then who was there first, then the lower leader. No two groups have one leader, so no two are alike.
    auto Rank() const {
        return std::tuple(stale, left_out, first, leader ? leader->number() : kMaxPlayers + 1);
    }
    friend bool operator==(const StandingWord &, const StandingWord &) = default;
};
inline constexpr std::size_t kStandingBytes = 4 + sizeof(wire::PlayerSet::Bits) + 1 + 8 + 4 + 1 + sizeof(wire::PlayerSet::Bits);

inline void WriteStanding(wire::Writer &w, const StandingWord &word) {
    w.put(word.count);
    w.put(word.in.bits());
    w.put(static_cast<std::uint8_t>(word.leader ? word.leader->number() : 0));
    w.put(word.place);
    w.put(word.first);
    w.put(static_cast<std::uint8_t>((word.stale ? 1 : 0) | (word.left_out ? 2 : 0) | (word.busy ? 4 : 0)));
    w.put(word.untold.bits());
}
inline StandingWord ReadStanding(wire::Reader &r) {
    StandingWord word;
    word.count = r.take<std::uint32_t>("standing: count");
    const std::optional<wire::PlayerSet> in = wire::PlayerSet::FromBits(r.take<wire::PlayerSet::Bits>("standing: in"));
    const int                            leader = static_cast<int>(r.within(r.take<std::uint8_t>("standing: leader"), 0, kMaxPlayers, "standing: leader"));
    word.place = r.take<std::uint64_t>("standing: place");
    word.first = r.take<std::uint32_t>("standing: first");
    const auto marks = r.within(r.take<std::uint8_t>("standing: marks"), 0, 7, "standing: marks");
    word.stale = (marks & 1) != 0;
    word.left_out = (marks & 2) != 0;
    word.busy = (marks & 4) != 0;
    const std::optional<wire::PlayerSet> untold = wire::PlayerSet::FromBits(r.take<wire::PlayerSet::Bits>("standing: untold"));
    r.fits(in && untold, "standing: players", 0);
    word.in = in.value_or(wire::PlayerSet());
    word.untold = untold.value_or(wire::PlayerSet());
    word.leader = leader > 0 ? PlayerNo::FromNumber(leader) : std::nullopt;
    r.fits(!word.leader || word.in.Has(*word.leader), "standing: leader", leader); // (one of its own)
    r.fits(word.count != 0 || word == StandingWord{}, "standing: count", 0);
    return word;
}

// Where an arriver stands (core stood_at.hpp), in its ask and in the In that answers it.
inline void PutStood(wire::Writer &w, const StoodAt &stood) {
    for (const float value : {stood.at[0], stood.at[1], stood.at[2], stood.yaw}) {
        w.put(value);
    }
}
inline StoodAt TakeStood(wire::Reader &r) {
    StoodAt stood;
    for (float *const value : {&stood.at[0], &stood.at[1], &stood.at[2], &stood.yaw}) {
        *value = r.take<float>("stood");
    }
    r.fits(stood.Sound(), "stood", 0);
    return stood;
}

// Whether two groups may be made one: both stand in a place, and in the same one. Nobody is brought from elsewhere, however the two came apart: back after a long
// cut on a floor its group is on no more, a player goes to town as a game loaded there does, and meets them where they stand together (Jep, 12-26; DC1 the same).
inline bool MayMeet(const StandingWord &one, const StandingWord &two) {
    return one.place != 0 && two.place != 0 && (one.place == two.place);
}

// What a copy's group does about those apart from it.
struct WhoServes {
    enum class What : std::uint8_t { kNobody, kAsk, kServe };
    What                    what = What::kNobody;
    std::optional<PlayerNo> asked; // kAsk: whose copy
    friend bool operator==(const WhoServes &, const WhoServes &) = default;
};

// What one copy knows of every group outside its own, and what its own group does by it. One a session: it outlives a lockstep.
class GroupStandings {
public:
    // Its own group's standing as it is now (its count aside, which is made here). True: it changed, so it is to be said at once.
    bool Own(StandingWord now) {
        now.count = own_.count;
        if (now == own_ && own_.count != 0) {
            return false;
        }
        ++now.count;
        own_ = now;
        return true;
    }
    const StandingWord &own() const {
        return own_;
    }
    // A copy's word of its own group, by whichever way it came. An older one than the last changes nothing.
    // session: that copy's (wire Header::session): one started anew counts from the start again.
    void Heard(PlayerNo from, std::uint32_t session, const StandingWord &word) {
        Known &known = known_[from.row()];
        if (word.count != 0 && (word.count > known.word.count || known.session != session)) {
            known = Known{session, word};
        }
    }
    // The newest word of a player's copy (none: count 0).
    const StandingWord &Of(PlayerNo player) const {
        return known_[player.row()].word;
    }
    // Whether this copy's group, which serves, is to take in this player, who asked it: by that one's own word, which came with the ask as any other does, and
    // not by what was heard of its group from others (s14-who-serves, line 5). Who said nothing of a group yet is no matter for this: a newcomer.
    bool Takes(PlayerNo asker) const {
        const StandingWord &word = Of(asker);
        return own_.leader && word.count != 0 && MayMeet(own_, word) && own_.Rank() < word.Rank();
    }

    // Whether a group that is heard and goes on has some of this one (in) out and told them nothing of what it did since (named gone; Lockstep::PartsAfter ends
    // it once their cut is known). Taken in by this one, all it did would be lost, so this one's world is the one to give up: said in
    // its standing (left_out), which both sides go by. By the word of any of that group, as any of them asks, and over with it (s14-who-serves with s14-named-gone).
    template <typename Sees, typename Quit>
    bool LeftOut(wire::PlayerSet in, const Sees &sees, const Quit &quit) const {
        for (PlayerNo player : AllPlayers()) {
            const StandingWord &word = Of(player);
            if (!in.Has(player) && !word.untold.Only(in).empty() && !quit(player) && sees(player)) {
                return true;
            }
        }
        return false;
    }

    // Whose groups are asked nothing for now: waited for long enough for a scene's start (scene_goers.hpp).
    void PassOver(wire::PlayerSet leaders) {
        passed_ = leaders;
    }

    // The rule. sees: whether this copy and that player's hear each other as far as it knows (Lockstep::Sees); quit: whether that player left the session.
    // A group is judged by its leader's own word alone, whoever else of it was heard; a leader not heard is passed over, and so is its group.
    // at: as if its own group stood there already (a town whose arrival event still runs has another name till that is over: link HoldArrival).
    template <typename Sees, typename Quit>
    WhoServes Judge(const Sees &sees, const Quit &quit, std::optional<std::uint64_t> at = std::nullopt) const {
        using What = WhoServes::What;
        StandingWord own = own_;
        own.place = at.value_or(own_.place);
        for (PlayerNo player : AllPlayers()) { // (it has this copy's in its group: it took them in, and its offer is on its way, or lost. Asked, it says it again)
            if (const StandingWord &word = Of(player); word.leader == player && !own_.in.Has(player) && !word.in.Only(own_.in).empty() && !quit(player) && sees(player)) {
                return {What::kAsk, player};
            }
        }
        if (own.place == 0 || !own.leader) {
            return {};
        }
        std::optional<PlayerNo> least;
        for (PlayerNo player : AllPlayers()) {
            const StandingWord &word = Of(player);
            if (own_.in.Has(player) || passed_.Has(player) || word.count == 0 || word.leader != player || quit(player) || !sees(player) || !MayMeet(own, word)) {
                continue; // (its own word names another leader: that one's copy is asked by its own)
            }
            bool deaf = false;
            for (PlayerNo each : AllPlayers()) {
                deaf = deaf || (word.in.Has(each) && !sees(each)); // (a lockstep needs every two of it to hear each other)
            }
            if (deaf) {
                continue;
            }
            least = word.Rank() < (least ? Of(*least).Rank() : own.Rank()) ? player : least;
        }
        return least ? WhoServes{What::kAsk, least} : WhoServes{What::kServe, std::nullopt};
    }

private:
    struct Known {
        std::uint32_t session = 0;
        StandingWord  word;
    };
    StandingWord    own_;
    Known           known_[kMaxPlayers] = {};
    wire::PlayerSet passed_;
};

// Why an ask of `asked`'s copy that is on ends before its offer is in here (nothing: it goes on). head: the offer's (none yet: none). An offer once here is
// taken, whatever the standings say meanwhile, but for what makes it no offer any more: its giver gone, or its group's no longer, judged wrong, or elsewhere.
template <typename LockstepT>
const char *AskEnds(const GroupStandings &all, const LockstepT &lockstep, PlayerNo asked, const std::optional<StandingWord> &head) {
    if (lockstep.Quit(asked)) {
        return "it is gone";
    }
    if (lockstep.Silent(asked)) {
        return "it is heard no more";
    }
    const StandingWord &there = all.Of(asked);
    if (there.leader && there.leader != asked) {
        return "another leads there now";
    }
    if (head) {
        if (there.stale && !head->stale && !all.own().stale) {
            return "its world was judged wrong since";
        }
        if (there.place != 0 && head->place != 0 && there.place != head->place) {
            return "it went to another place";
        }
        for (PlayerNo player : AllPlayers()) {
            if (head->in.Has(player) && !all.own().in.Has(player) && !lockstep.Sees(player)) {
                return "one of its group and this copy do not hear each other";
            }
        }
        return nullptr;
    }
    const WhoServes now = all.Judge([&](PlayerNo player) { return lockstep.Sees(player); }, [&](PlayerNo player) { return lockstep.Quit(player); });
    return now.asked == asked ? nullptr : now.asked ? "another serves" : "it serves this group no more";
}

} // namespace coop::session
