// load_again.hpp: needed where two friends stand in different parts of Palm Brinks and a line drops for some seconds (coop-palm-back): the one who comes back
// has let a part go and read it again, so the town's memory lies otherwise there than here, and no numbers taken mend that (arena_turns.ipp). A copy whose
// own load counts are why a state was refused loads its place again, once, by the giver's record, and asks again (s14-friend-meets-host). Jep, 2026-12-23. DC1's answer: netplay_catchup.cpp:1705 LeaveForState: a joiner that is not in the
// checkpoint's place leaves for it and loads it there. Here it stands in the place already, but by a load that did not count from the giver's.
// What it is for: a place's counts can be set at a load's begins alone (load_record.hpp), so a load that began with nobody's record in reach
// (the host in a house of the town, two who load one town at once, a common Start after unlike amounts) can be put right by a load alone.
// The bound: once for each giver and each town of its: a load of ours comes out the same as long as that player's record says the same of the arenas
// it began, whichever houses that player goes in and out of. Its record says another there (its town settled anew under it): one more load (town-meets).
// A load that did not count from that record (its giver went on first) was none. So over as this copy and that player met, or this copy loaded another
// town or a floor (a house's door begins none of its town's arenas, so it
// changes nothing). Met: with it alone. Another's meeting says nothing of the one that refused: with a third player there, one that fits and one
// that never does, a mark cleared by either could make this copy load again at each meeting, a load its player sees every time.
// With three: another player's world came in here after that load and before the two met, so what the load set is gone. One more load then, and no more till
// they met, unless that player's state was refused after the load too: then no load mends it (load-again-three).
// Refused again where no load of ours helps now: it asks on, with nothing to see, and the giver gives a state as something changed (StateTries).
// The hold (s9-same-floor): a state no frame here can make fit is not asked for again until this copy's place or where its giver stands changes, or
// it met: other mods, a floor, and while the load above is due. Beside the marks, so one word ends both (Met), by whichever way they came together: a state put here, an anchor, or as the one who gave it.
// Game-free and header-only (no unit of its own: no module's closure grows). link_again.ipp runs it.
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/state/load_record.hpp"

namespace coop::state {

class LoadAgain {
public:
    enum class Refusal : std::uint8_t { kLoads, kSpent, kNoRecord };
    // A state of that giver's was refused for the counts, with the record that came beside it.
    Refusal Refused(PlayerNo giver, const LoadRecord &record) {
        const bool same = loaded_[giver.row()] && !Another(giver, record);
        if (record.load == 0 || (same && (spent_[giver.row()] || !overtaken_[giver.row()]))) {
            spent_[giver.row()] = spent_[giver.row()] || same;
            Over();
            return record.load == 0 ? Refusal::kNoRecord : Refusal::kSpent;
        }
        step_ = Step::kDue;
        once_more_ = same;
        giver_ = giver.number();
        record_ = record;
        return Refusal::kLoads;
    }
    // Each frame. holds: the refusal still stands (neither place changed). under_way: the way out asked for is not run yet. suits: a load may
    // start here now. True: the way out is to be asked for now (Asked).
    bool Asks(bool holds, bool under_way, bool suits) {
        if (step_ == Step::kAsked && !under_way) {
            step_ = Step::kDue; // (an event was first: asked again once that is over)
        }
        if (step_ != Step::kDue) {
            return false;
        }
        if (!holds) {
            Over();
            return false;
        }
        return suits;
    }
    void Asked() {
        step_ = Step::kAsked;
    }
    // A load starts. there: it goes to the place the way out was asked for last (one arrival may be several load calls), or to none that is known.
    // elsewhere: it goes to another town or a floor; neither: into a house.
    void Starts(bool there, bool elsewhere = false) {
        if (elsewhere) {
            Anew();
        }
        if (step_ != Step::kAsked || !there) {
            Over();
            return;
        }
        step_ = Step::kLoads;
        loaded_[PlayerNo::FromNumber(giver_)->row()] = true;
        spent_[PlayerNo::FromNumber(giver_)->row()] = once_more_;
        overtaken_[PlayerNo::FromNumber(giver_)->row()] = false;
        town_[PlayerNo::FromNumber(giver_)->row()].clear();
        counts_ = Counts::kUntold;
    }
    // Each load call of that load: whether it counts from the record (one arrival may be several: any will do).
    void CountsBy(bool record) {
        counts_ = record || counts_ == Counts::kRecord ? Counts::kRecord : Counts::kUnrecorded;
    }
    // ... and as each ends the arenas it began: what the record said of them is what a next one has to say otherwise.
    void Began(const std::vector<LoadCounts> &arenas) {
        if (step_ != Step::kLoads) {
            return;
        }
        std::vector<LoadCounts> &town = town_[PlayerNo::FromNumber(giver_)->row()];
        for (const LoadCounts &one : arenas) {
            const LoadCounts *const said = Of(record_.arenas, one.arena);
            if (said != nullptr && Of(town, one.arena) == nullptr) {
                town.push_back(*said);
            }
        }
    }
    // This copy and that player are in one group. came: this copy took that one's world, by a state or an anchor; else that player came here. An
    // anchor's way in may overtake a load asked for, whose mark its own load then took: nothing was loaded by that record (AgainStarts, no place known).
    void Met(PlayerNo who, bool came) {
        loaded_[who.row()] = false;
        for (PlayerNo giver : AllPlayers()) {
            overtaken_[giver.row()] = loaded_[giver.row()] && (came || overtaken_[giver.row()]);
        }
        HoldOver();
    }
    void Hold(std::uint64_t place, std::uint32_t stands) {
        held_place_ = place;
        held_stands_ = stands;
    }
    void HoldOver() {
        Hold(0, 0);
    }
    bool Held() const {
        return held_place_ != 0;
    }
    std::uint64_t HeldPlace() const { // (0: no hold)
        return held_place_;
    }
    std::uint32_t HeldStands() const {
        return held_stands_;
    }
    const LoadRecord *Record() const { // the one this load counts from where nobody stands there by its word; none: not this rule's load
        return step_ == Step::kLoads ? &record_ : nullptr;
    }
    bool UnderWay() const { // (asked for and gone, or loading)
        return step_ == Step::kAsked || step_ == Step::kLoads;
    }
    int Giver() const { // the player's number whose place is being loaded; 0: none
        return step_ == Step::kLoads ? giver_ : 0;
    }
    int For() const { // whose record the load asked for, or due, is by; 0: none
        return giver_;
    }
    // A state of that giver's was refused as it has this part of the town read and this copy another: a load by its record is due though one was made,
    // where the part is another than at the last such refusal. So each such load follows a change of the giver's own, and there is no loop of them
    // (s10-part-given).
    void PartRefused(PlayerNo giver, int part) {
        if (part_[giver.row()] != part) {
            part_[giver.row()] = part;
            loaded_[giver.row()] = false;
        }
    }
    bool Due() const {
        return step_ == Step::kDue;
    }
    // The load is over, or its reason is. Whose record was loaded by stays so.
    void Over() {
        if (step_ == Step::kLoads && counts_ == Counts::kUnrecorded) {
            loaded_[PlayerNo::FromNumber(giver_)->row()] = false;
        }
        step_ = Step::kNone;
        giver_ = 0;
        record_ = {};
    }

private:
    static const LoadCounts *Of(const std::vector<LoadCounts> &arenas, std::uint64_t arena) {
        const auto at = std::find_if(arenas.begin(), arenas.end(), [&](const LoadCounts &one) { return one.arena == arena; });
        return at != arenas.end() ? &*at : nullptr;
    }
    // Whether a load by this record would come out otherwise than the one made by that giver's record before.
    bool Another(PlayerNo giver, const LoadRecord &record) const {
        const std::vector<LoadCounts> &town = town_[giver.row()];
        return std::any_of(town.begin(), town.end(), [&](const LoadCounts &one) {
            const LoadCounts *const now = Of(record.arenas, one.arena);
            return now != nullptr && (now->counts.generation != one.counts.generation || now->counts.lease != one.counts.lease || now->counts.text != one.counts.text);
        });
    }
    void Anew() { // (another town or a floor: every count here is another)
        for (bool &loaded : loaded_) {
            loaded = false;
        }
    }
    enum class Step : std::uint8_t { kNone, kDue, kAsked, kLoads };
    Step          step_ = Step::kNone;
    int           giver_ = 0;
    LoadRecord    record_;
    std::uint64_t held_place_ = 0; // where the hold stands
    std::uint32_t held_stands_ = 0; // ... and where that state's giver stood
    int           part_[kMaxPlayers] = {}; // the part of the town each giver had as its state was refused for that last (0: never)
    enum class Counts : std::uint8_t { kUntold, kRecord, kUnrecorded };
    Counts        counts_ = Counts::kUntold; // the load under way (CountsBy)
    std::vector<LoadCounts> town_[kMaxPlayers]; // ... by each giver's record: what that said of the arenas the load began
    bool          once_more_ = false; // the load due, or under way, is the one more
    bool          overtaken_[kMaxPlayers] = {}; // another's world came in since the load by that one's record
    bool          spent_[kMaxPlayers] = {}; // refused by that one after a load by its record, or the one more was made: no further one
    bool          loaded_[kMaxPlayers] = {}; // by whose record this copy loaded its place since it met that player or came to that town
};

// That load made from inside a house: the town's own load puts its player before the door, where the friend is behind it still. It goes in by itself on the
// first frame the place is its player's again, once; not where the friend is elsewhere by then (town-meets-2; before, its player had to press again).
class BackInside {
public:
    void Asked(PlayerNo giver, std::uint32_t house) { // (house 0: it was asked for outdoors)
        *this = {};
        giver_ = giver.number();
        house_ = house;
    }
    void Loads() {
        loads_ = house_ != 0;
    }
    // Each frame this copy stands in a place. field: outdoors in the town, nothing running. friend_house: the door that player stands behind, by its word.
    std::optional<PlayerNo> Goes(bool inside, bool field, std::uint32_t friend_house) {
        if (!loads_ || (!inside && !field)) {
            return std::nullopt;
        }
        const std::optional<PlayerNo> to = !inside && friend_house == house_ ? PlayerNo::FromNumber(giver_) : std::nullopt;
        *this = {};
        return to;
    }
    int Giver() const { // (0: none)
        return loads_ ? giver_ : 0;
    }

private:
    int           giver_ = 0;
    std::uint32_t house_ = 0;
    bool          loads_ = false;
};

// The giver's side: how often one arriver is made a state that did not go in there. Each is a take here and some 6 MB on this copy's line, so after
// kAtOnce in one place only once what this copy has loaded is another than at the refused one's take, looked at kAgainMs apart. Another place, or
// the arriver's own things loaded anew since (its record's number): anew. Before, only this copy's side counted: a friend who went away and came back
// with a world that fits now was offered nothing, for good (town-meets). Its side is more than its loads: what an event or a monster made there may be
// what did not fit, so its copy says with each ask what it has loaded, by the same look (refused-again). A take that could not be made here is a try as
// one refused is (NotTaken; DC1 netplay_stateset.cpp:2424: that catch-up alone goes without): before, one ended every later state of the session.
enum class Take : std::uint8_t { kMade, kNotNow, kNever }; // never: this copy has no list of what a state is made of
class StateTries {
public:
    static constexpr int       kAtOnce = 3;
    static constexpr long long kAgainMs = 5000;
    void At(std::uint64_t place, std::uint32_t arriver_load) {
        if (place != place_ || arriver_load != arriver_load_) {
            *this = {};
            place_ = place;
            arriver_load_ = arriver_load;
        }
    }
    void Refused(long long now, std::uint64_t loaded, std::uint32_t arriver_has = 0) {
        ++times_;
        ms_ = now;
        loaded_ = loaded;
        arriver_has_ = arriver_has;
    }
    // Its answer: whether no state can ever be made on this copy.
    bool NotTaken(Take take, long long now, std::uint64_t loaded, std::uint32_t arriver_has = 0) {
        Refused(now, loaded, arriver_has);
        return take == Take::kNever;
    }
    bool Bars(long long now, std::uint64_t loaded, std::uint32_t arriver_has = 0) {
        if (times_ < kAtOnce) {
            return false;
        }
        if (now - ms_ < kAgainMs) {
            return true;
        }
        ms_ = now; // (looked at again as late: not each frame)
        return loaded == loaded_ && arriver_has == arriver_has_;
    }
    int Times() const {
        return times_;
    }

private:
    std::uint64_t place_ = 0, loaded_ = 0; // loaded_: what this copy had loaded as the state refused was taken
    std::uint32_t arriver_load_ = 0, arriver_has_ = 0; // arriver_has_: what the arriver's copy said it has loaded, as it refused
    int           times_ = 0;
    long long     ms_ = 0;
};

} // namespace coop::state
