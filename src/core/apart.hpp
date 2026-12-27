// apart.hpp: who is apart from this copy's group, one record a player (s9-apart-record; design-principles B1, G1). Jep, 2026-12-18.
// DC1's answer: coop_worlds.cpp:2746-2902 (ApartLeaveRun and its steps): one flag and one row a player, changed together in one
// transition. Here each player has one state, changed only by Take, from what a frame's commands (or a step's door, or this copy's
// cut) said; who is parted, who comes by a meeting, and the bits the words table carries are read from it, never kept beside it.
// Before, who was apart was kept in the words table's `apart` and `met` bits, written by hand at three places and a test hook, and
// read beside the lockstep's own view of a cut (PartedFrom): the class came back six times (s9-words-kept, s9-meet, s9-part-house,
// s9-jump-apart twice, s9-same-floor's hook). apartlint (debug\build\lint) refuses a write anywhere else.
// A value and no static: the words table (words_had.hpp) holds the one record, SHARED (summed, in the anchor and the state).
// Game-free: session-selftest.cpp, case `words`.
#pragma once

#include <cstdint>
#include <utility>

#include "coop/core/player_types.hpp"
#include "coop/core/switches.hpp"

namespace coop {

// A player's state as this copy's group knows it.
enum class Apart : std::uint8_t {
    kHere,    // in the group, or never apart
    kParted,  // went to another place (a door, its copy's own going, a cut parted in place): out as parted, words told to it
    kDropped, // out by the gone rule, not parted (it comes back by the one way in, as anyone; its copy cut off and heard again, it parts after all: session PartsAfter)
    kQuit,    // out as it said it quits (left, ended)
    kComing,  // in again, and its last In found it parted: it comes by a meeting, until its copy stands with the group (ComesByMeeting)
};

// What one change says: a frame's out or In taken, a door that parts some players within a step, this copy cut off (everyone it was
// cut from parted, the rest here), or a row's test hold of one player (testhooks: DC2_ROW_HELD_PARTS).
struct ApartStep {
    enum class Kind : std::uint8_t { kOut, kIn, kParts, kCut, kTestHold, kTestRelease };
    Kind          kind = Kind::kIn;
    std::uint32_t players = 0; // as bits
    Apart         out = Apart::kDropped; // kOut: kParted, kDropped or kQuit
    std::uint32_t quit = 0;              // kCut: who said it quits, as bits (its out is no step of a cut copy's: s14-cut-then-quit)
};

namespace link {
class ApartChange; // link_words.ipp: the one holder of the key below, used by ChangeApart alone (apartlint: named nowhere else)
}

// The key to the record's one change: made by link::ApartChange alone (its constructor is private), so a Take anywhere else is a compile
// error, whatever the record is called there (s9-apart-review: a lint by names let `auto &r = Had().apart; r.Take(s)` pass).
class ApartTestKey; // debug\build\selftest\session-selftest.cpp's case `words` alone (apartlint: never in src or a recipe)
class ApartKey {
    ApartKey() = default;
    friend class link::ApartChange;
    friend class ApartTestKey;
};

class ApartRecord {
public:
    Apart Of(PlayerNo player) const {
        return of_[player.row()];
    }
    std::uint32_t Parted() const { // as bits
        return Bits(Apart::kParted);
    }
    std::uint32_t Coming() const {
        return Bits(Apart::kComing);
    }
    std::uint32_t Dropped() const { // (their copies may live, and part after all: what is found meanwhile is kept for them, session KeptLooks)
        return Bits(Apart::kDropped);
    }
    bool Any() const {
        return Parted() != 0;
    }
    // The one change (by link_words.ipp's ChangeApart alone, which alone holds the key: by every copy of the group on one frame).
    void Take(const ApartStep &step, ApartKey) {
        for (int row = 0; row < kMaxPlayers; ++row) {
            if ((step.players >> row & 1u) == 0) {
                continue;
            }
            Apart &now = of_[row];
            if (step.kind <= ApartStep::Kind::kParts && !SwitchOn(TestSwitch::kTestHoldForgets) && std::exchange(holds_[row], false)) {
                now = held_[row]; // (what the group's commands say goes on under a test's hold: its release leaves it so, s14-return-looks)
            }
            switch (step.kind) {
            case ApartStep::Kind::kOut:
                now = step.out;
                break;
            case ApartStep::Kind::kIn: // (an In of one apart: it came by a meeting)
                now = now == Apart::kParted ? Apart::kComing : Apart::kHere;
                break;
            case ApartStep::Kind::kParts:
                now = Apart::kParted;
                break;
            case ApartStep::Kind::kTestHold:
                held_[row] = std::exchange(holds_[row], true) ? held_[row] : now;
                now = Apart::kParted;
                break;
            case ApartStep::Kind::kTestRelease:
                now = std::exchange(holds_[row], false) ? held_[row] : now;
                break;
            case ApartStep::Kind::kCut:
                break;
            }
        }
        if (step.kind == ApartStep::Kind::kCut) { // (the cut's parted, from the cut copy's own: everyone else not parted is here, or quit)
            for (int row = 0; row < kMaxPlayers; ++row) {
                holds_[row] = false;
                const bool quit = (step.quit >> row & 1u) != 0 && !SwitchOn(TestSwitch::kCutQuitHere);
                of_[row] = (step.players >> row & 1u) != 0 ? Apart::kParted : quit ? Apart::kQuit : of_[row] == Apart::kParted ? Apart::kHere : of_[row];
            }
        }
    }
    // The words table's carried form (words_had.hpp Bytes, Take: apartlint lets it alone build one): four bits a player.
    std::uint32_t Packed() const {
        std::uint32_t packed = 0;
        for (int row = 0; row < kMaxPlayers; ++row) {
            packed |= static_cast<std::uint32_t>(of_[row]) << (row * kBits);
        }
        return packed;
    }
    static bool Carried(std::uint32_t packed, ApartRecord &into) {
        ApartRecord read;
        for (int row = 0; row < kRows; ++row) {
            const std::uint32_t state = packed >> (row * kBits) & 0xFu;
            if (state > static_cast<std::uint32_t>(Apart::kComing) || (row >= kMaxPlayers && state != 0)) {
                return false;
            }
            if (row < kMaxPlayers) {
                read.of_[row] = static_cast<Apart>(state);
            }
        }
        into = read;
        return true;
    }

private:
    static constexpr int kBits = 4, kRows = 32 / kBits; // (the carried word's rows: every table up to kRows players fits)
    static_assert(kMaxPlayers <= kRows, "four bits a player in one word");
    std::uint32_t Bits(Apart state) const {
        std::uint32_t bits = 0;
        for (int row = 0; row < kMaxPlayers; ++row) {
            bits |= of_[row] == state ? 1u << row : 0u;
        }
        return bits;
    }
    Apart of_[kMaxPlayers] = {};
    Apart held_[kMaxPlayers] = {}; // a test hold's: the state under it (not carried: the row holds on every copy alike)
    bool  holds_[kMaxPlayers] = {};
};

} // namespace coop
