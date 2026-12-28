// kept_looks.hpp: what this copy's looks at the world found in the last frames, kept for a cut to come (s9-drop-kept, s14-return-looks; read
// by link link_cut.ipp). Jep, 2026-12-23. As a player cut off is parted in place, every copy of the group numbers what was found since the first
// frame that player lacked, in a table that is summed: so which looks are here goes by the group's frames alone, never by what this copy knows
// of its own (DC1's answer: DCO-418, DCO-468: a replay goes by what the frames say, never by the copy's own part).
//   - One bound for every copy. A hold ends kHoldMost frames on at most (Lockstep::KeepHolds names the player gone), its out rides some frames
//     later. A copy that comes back takes those frames again and holds nobody there: its looks went after two seconds, and it numbered fewer
//     words than the rest (twin looks-by-own-hold).
//   - A copy that arrived has none from before its first frame (Gone); the frames it was at before are another group's (Begin).
// Game-free: session-selftest.cpp, case `words`. Found: what one look found (the link's).
#pragma once

#include <algorithm>
#include <deque>
#include <optional>
#include <utility>

#include "coop/core/apart.hpp"
#include "coop/core/switches.hpp"
#include "coop/session/lockstep.hpp"

namespace coop::session {

// From which frame an out taken has its player told what this group did: the first its copy lacks. Not one this group has as parted already (its door
// stepped here too, before its Leave was heard): it is told each frame's as it is found, and would hear them twice (twin parted-told-again).
inline std::optional<Tick> ToldFrom(const ApartRecord &was, const OutCommand &out) {
    if (out.why != OutWhy::kParted || out.lacks < 0 || (was.Of(out.player) == Apart::kParted && !SwitchOn(TestSwitch::kPartedToldAgain))) {
        return std::nullopt;
    }
    return out.lacks;
}

inline constexpr Tick kLooksKept = kHoldMost + 64;

template <class Found>
class KeptLooks {
public:
    static constexpr std::size_t kDroppedMost = 8192;
    struct Look {
        Tick  frame = 0;
        Found found;
    };

    // This copy's lockstep begins at `first`: the frame before it is the last whose step its record has (the twin look-step-kept: a look found
    // on the first frame bore the number of the old group's frame).
    void Begin(Tick first) {
        looks_.clear();
        gone_ = first - 1;
        step_ = SwitchOn(TestSwitch::kLookStepKept) ? step_ : first - 1;
    }
    // The step the next looks are of.
    void Step(Tick frame) {
        step_ = frame;
    }
    Tick step() const {
        return step_;
    }
    // held: the twin looks-by-own-hold's: the first frame of a player this copy itself holds.
    // dropped: somebody of the group is named gone. Its copy may live and part once it is heard again, however late, so none goes meanwhile, but
    // past kDroppedMost (half an hour of a fight's, as KeptWords::kMost): the oldest then.
    void Keep(Found found, std::optional<Tick> held = std::nullopt, bool dropped = false) {
        constexpr Tick kTwoSeconds = 64;
        looks_.push_back(Look{step_, std::move(found)});
        const Tick keep = !SwitchOn(TestSwitch::kLooksByOwnHold) ? step_ - kLooksKept : std::min(step_, held.value_or(step_)) - kTwoSeconds;
        while (looks_.front().frame < keep && (!dropped || looks_.size() > kDroppedMost)) {
            gone_ = std::max(gone_, looks_.front().frame);
            looks_.pop_front();
        }
    }
    // The looks from `from` on, the oldest first; none is kept after (the group has them numbered).
    std::deque<Look> Take(Tick from) {
        std::deque<Look> looks = std::exchange(looks_, {});
        gone_ = looks.empty() ? gone_ : std::max(gone_, looks.back().frame);
        while (!looks.empty() && looks.front().frame < from) {
            looks.pop_front();
        }
        return looks;
    }
    // The last frame this copy may lack a look of.
    Tick Gone() const {
        return gone_;
    }
    std::size_t size() const {
        return looks_.size();
    }

private:
    std::deque<Look> looks_;
    Tick             step_ = -1;
    Tick             gone_ = -1;
};

} // namespace coop::session
