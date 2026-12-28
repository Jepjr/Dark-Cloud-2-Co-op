// story_kept.hpp: the story as a group came onto a floor, to put back should everyone fall in a boss's fight (s10-boss-again-after-defeat).
// Jep, 2026-12-27. A boss's script marks its fight as begun in the story's flags, and the plain game reloads a save after a defeat, so the mark
// goes with it; we play on (decision 117), so the mark is put back by us. No flag's number is here: what the flags were is kept, whichever they are.
//   - A stay begins as the group arrives on a floor. A map a script loads there itself (the ship after its deck, the palace's three rooms) is the
//     same stay: all of it is lost at once, so all of it is put back to before its first room.
//   - Marks: a flag this group's own play set while the game's bar on leaving was up (every boss's script has it up from its fight's begin to its
//     win). Another group's word never clears such a mark: one cut off falls alone, and those who fight on, or have won, keep theirs.
//   - A flag another group set meanwhile is theirs: it stays at a put-back.
// A value and no static, no address in it: players before_fight.cpp holds the one instance. Game-free: session-selftest.cpp, case `story-kept`.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "coop/core/world_word.hpp"

namespace coop {

struct StoryKept {
    static constexpr std::size_t kWords = static_cast<std::size_t>(WorldWhatPlaces(WorldWhat::kStoryBit)) / 32;
    static constexpr std::size_t kSpentMost = 8; // (a boss's floor takes one)
    using Flags = std::array<std::uint32_t, kWords>;
    using Live = std::span<std::uint32_t, kWords>;
    using Seen = std::span<const std::uint32_t, kWords>;
    struct Party { // who is in the story's party and who may be changed to
        std::uint32_t member = 0, change = 0, unmasked = 0;
        bool          operator==(const Party &) const = default;
    };

    std::uint32_t                         known = 0; // 1: a floor was come to
    std::uint32_t                         floor = 0; // which
    Party                                 party;
    Flags                                 before{}; // the story's flags as the stay began, and what others set since
    Flags                                 marks{};
    std::array<std::int16_t, kSpentMost> spent{}; // the story's items this group used up in the stay, 0: none

    bool operator==(const StoryKept &) const = default;

    // A floor's load starts. arrives: by the way onto a floor, no script's own load.
    void Come(std::uint32_t to, bool arrives, Seen live, const Party &now) {
        if (known != 0 && floor == to && !arrives) {
            return;
        }
        known = 1;
        floor = to;
        party = now;
        std::ranges::copy(live, before.begin());
        spent = {};
    }
    // Each step while the bar is up.
    void Fights(Seen live) {
        for (std::size_t i = 0; known != 0 && i < kWords; ++i) {
            marks[i] |= live[i] & ~before[i];
        }
    }
    // Another group's word of a flag: whether it goes into this group's record.
    bool Heard(int flag, bool set) {
        const std::size_t   i = static_cast<std::size_t>(flag) / 32;
        const std::uint32_t bit = 1u << (flag % 32);
        if ((marks[i] & bit) != 0) {
            return set;
        }
        before[i] = set ? before[i] | bit : before[i] & ~bit;
        return true;
    }
    // false: no room for it, or no floor.
    bool Spent(int item_no) {
        const auto place = std::ranges::find(spent, std::int16_t{0});
        if (known == 0 || place == spent.end()) {
            return false;
        }
        *place = static_cast<std::int16_t>(item_no);
        return true;
    }
    // Everyone fell in the fight: the flags as before it; how many went back.
    int PutBack(Live live) {
        int changed = 0;
        for (std::size_t i = 0; i < kWords; ++i) {
            for (std::uint32_t differ = live[i] ^ before[i]; differ != 0; differ &= differ - 1) {
                ++changed;
            }
            live[i] = before[i];
            marks[i] &= before[i];
        }
        return changed;
    }
};

} // namespace coop
