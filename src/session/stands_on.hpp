// stands_on.hpp: who went from this group (by a way out, or cut off) while the event they were in still runs here: their body stands in it until
// it is over (s9-floors-apart; DC1 coop_eventslots_ponds.ipp, coop-roompickup). Jep, 2026-12-23.
// Every copy of the group decides by it in the same frames (link_leave.ipp LeaveFrame: when a body steps out, whose menu closes), so it is
// one value, and a copy that comes back by a state takes the giver's whole (link_state.ipp BesideState). Before, it was the link's own on each
// copy, and one that came back while a third player's body stood knew of nobody (s10-own-save-cut). By an anchor none is needed: it is of a
// place's start, where nobody stands yet, and the frames after it say each going again.
// Game-free: session-selftest.cpp, case `standing` (twin stands-uncarried).
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "coop/core/apart.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/switches.hpp"
#include "coop/session/command.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

class StandsOn {
public:
    struct Row {
        bool        cut = false;      // cut off, not gone by a way out: its buttons come no more
        bool        in_place = false; // ... and it stands on in this place, in a group of its own
        Tick        from = 0;         // since which frame
        friend bool operator==(const Row &, const Row &) = default;
    };
    static constexpr std::size_t kRowBytes = 1 + sizeof(std::int64_t);
    static constexpr std::size_t kBytes = static_cast<std::size_t>(kMaxPlayers) * kRowBytes;

    bool Has(PlayerNo player) const {
        return stands_[player.row()];
    }
    const Row &Of(PlayerNo player) const { // (one that does not stand: neither cut nor in place)
        return rows_[player.row()];
    }
    void Stands(PlayerNo player, const Row &row) {
        stands_[player.row()] = true;
        rows_[player.row()] = row;
    }
    void Over(PlayerNo player) {
        stands_[player.row()] = false;
        rows_[player.row()] = Row{};
    }

    template <class W> void Write(W &w) const { // (W: a wire::Writer, or a wire::Growing)
        for (const PlayerNo player : AllPlayers()) {
            const Row &row = Of(player);
            w.put(static_cast<std::uint8_t>((Has(player) ? kStands : 0) | (row.cut ? kCut : 0) | (row.in_place ? kInPlace : 0)));
            w.put(static_cast<std::int64_t>(row.from));
        }
    }
    // The giver's; r refuses the message at a row no Write makes.
    static StandsOn Read(wire::Reader &r) {
        StandsOn standing;
        for (const PlayerNo player : AllPlayers()) {
            const auto bits = r.within(r.take<std::uint8_t>("standing"), 0, kStands | kCut | kInPlace, "standing");
            const auto from = r.take<std::int64_t>("standing from");
            r.fits((bits & kStands) != 0 ? from >= 0 : bits == 0 && from == 0, "standing row", bits);
            if ((bits & kStands) != 0) {
                standing.Stands(player, Row{(bits & kCut) != 0, (bits & kInPlace) != 0, static_cast<Tick>(from)});
            }
        }
        return standing;
    }
    friend bool operator==(const StandsOn &, const StandsOn &) = default;

private:
    static constexpr int kStands = 1, kCut = 2, kInPlace = 4;

    std::array<bool, kMaxPlayers> stands_{};
    std::array<Row, kMaxPlayers>  rows_{};
};

// Whether the buttons of a player whose body is here come no more (s10-list-nobodys). In the group that stays: who was cut off and stands in their
// event. On a copy cut off nobody is stepped out (DC1 DCO-877: apart in place), so its row says nothing: the apart record does (parted, or quit
// before the cut), which every copy of a group has alike and which stays as two copies cut from one player meet. The copy's own cut mark ends
// there, and that player's menu stood for good (twin absent-unrecorded: the row alone). Not the member table: who is out of it to catch up is back at once.
inline bool AbsentHere(const StandsOn &stands, const ApartRecord &apart, PlayerNo player) {
    if (stands.Has(player)) {
        return stands.Of(player).cut;
    }
    const Apart now = apart.Of(player);
    return (now == Apart::kParted || now == Apart::kQuit) && !SwitchOn(TestSwitch::kAbsentUnrecorded);
}

// What a state's giver has of each player beside the state's bodies: whom the link took in, and who stands on. One value with one way in, so a
// return takes both or neither.
struct PlaceRows {
    static constexpr std::size_t kBytes = static_cast<std::size_t>(kMaxPlayers) + StandsOn::kBytes;
    bool                         took[kMaxPlayers] = {};
    StandsOn                     stands;

    template <class W> static void Write(W &w, const bool (&took)[kMaxPlayers], const StandsOn &stands) {
        for (const bool one : took) {
            w.put(static_cast<std::uint8_t>(one ? 1 : 0));
        }
        stands.Write(w);
    }
    static PlaceRows Read(wire::Reader &r) {
        PlaceRows rows;
        for (bool &one : rows.took) {
            one = r.within(r.take<std::uint8_t>("state took"), 0, 1, "state took") != 0;
        }
        rows.stands = StandsOn::Read(r);
        return rows;
    }
    // The state is in: this copy's own are the giver's from here.
    void Into(bool (&its_took)[kMaxPlayers], StandsOn &its_stands) const {
        std::copy(std::begin(took), std::end(took), std::begin(its_took));
        if (!SwitchOn(TestSwitch::kStandsUncarried)) {
            its_stands = stands;
        }
    }
};

} // namespace coop::session
