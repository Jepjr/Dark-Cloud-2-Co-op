// load_again.hpp: a copy whose own load counts are why a state was refused loads its place again, once, by the giver's record, and asks
// again (s14-friend-meets-host). Jep, 2026-12-23. DC1's answer: netplay_catchup.cpp:1705 LeaveForState: a joiner that is not in the
// checkpoint's place leaves for it and loads it there. Here it stands in the place already, but by a load that did not count from the giver's.
// What it is for: a place's counts can be set at a load's begins alone (load_record.hpp), so a load that began with nobody's record in reach
// (the host in a house of the town, two who load one town at once, a common Start after unlike amounts) can be put right by a load alone.
// The bound: once for each giver. Refused by it again after that load, no load of ours helps, whatever that player loads since: the hold, as
// before, until this copy and that player met or this copy loaded another town or a floor (a house's door begins none of its town's arenas, so it
// changes nothing). Met: with it alone. Another's meeting says nothing of the one that refused: with a third player there, one that fits and one
// that never does, a mark cleared by either could make this copy load again at each meeting, a load its player sees every time.
// The hold (s9-same-floor): a state no frame here can make fit is not asked for again until this copy's place or where its giver stands changes, or
// it met. Beside the marks, so one word ends both (Met), by whichever way they came together: a state put here, an anchor, or as the one who gave it.
// Game-free and header-only (no unit of its own: no module's closure grows). link_again.ipp runs it. Twin refused-stays.
#pragma once

#include <cstdint>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/switches.hpp"
#include "coop/state/load_record.hpp"

namespace coop::state {

class LoadAgain {
public:
    enum class Refusal : std::uint8_t { kLoads, kSpent, kNoRecord };
    // A state of that giver's was refused for the counts, with the record that came beside it.
    Refusal Refused(PlayerNo giver, const LoadRecord &record) {
        if (SwitchOn(TestSwitch::kRefusedStays)) {
            Over();
            return Refusal::kSpent;
        }
        if (record.load == 0 || loaded_[giver.row()]) {
            Over();
            return record.load == 0 ? Refusal::kNoRecord : Refusal::kSpent;
        }
        step_ = Step::kDue;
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
    }
    // This copy and that player are in one group. by_state: a state went in here just now; else it came by an anchor, or that player came here. An
    // anchor's way in may overtake a load asked for, whose mark its own load then took: nothing was loaded by that record (AgainStarts, no place known).
    void Met(PlayerNo who, bool by_state) {
        if (!by_state && SwitchOn(TestSwitch::kMetByStateAlone)) {
            return;
        }
        loaded_[who.row()] = false;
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
        step_ = Step::kNone;
        giver_ = 0;
        record_ = {};
    }

private:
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
    bool          loaded_[kMaxPlayers] = {}; // by whose record this copy loaded its place since it met that player or came to that town
};

} // namespace coop::state
