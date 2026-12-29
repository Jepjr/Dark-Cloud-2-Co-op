// friends_rule.hpp: what the game's make board tells of the friends' bags (mockup 1228 3; decision 54): which row gets which number, and where
// there is room for it. Numbers alone: no game, no window (players-selftest-friends.ipp). Jep, 2026-12-28.
#pragma once

#include <algorithm>
#include <array>
#include <optional>

#include "coop/core/player_types.hpp"

namespace coop::friends {

inline constexpr int kRows = 4; // the board's (menudraw.hpp MENUFORM_MAKEBRD_INFO)

struct Need {
    int item_no = 0;
    int lacks = 0; // how many more of it the making takes than its maker has (0 or less: enough)
};

// The number of each row: how many of its item every other player in the session holds together. 0, which shows nothing: the maker has enough,
// or no friend has any. in(player): whether it is in the session; holds(player, item_no): how many it has.
template <class In, class Holds>
std::array<int, kRows> Numbers(PlayerNo maker, const std::array<Need, kRows> &needs, const In &in, const Holds &holds) {
    std::array<int, kRows> numbers{};
    for (int row = 0; row < kRows; ++row) {
        const Need &need = needs[static_cast<std::size_t>(row)];
        if (need.item_no <= 0 || need.lacks <= 0) {
            continue;
        }
        for (PlayerNo player : AllPlayers()) {
            if (player != maker && in(player)) {
                numbers[static_cast<std::size_t>(row)] += std::max(0, holds(player, need.item_no));
            }
        }
    }
    return numbers;
}

// CONST. In the HUD's places, from the mockup: the numbers end this far left of the row's own (column), and keep this far from the name and
// from the game's red number.
inline constexpr float kColumn = 72.0f, kGap = 5.0f;

// The left edge of a number so wide in a row whose name ends at name_end, whose red number begins at red and whose own ends at right; nothing: no
// room, so it is not shown (never smaller letters, never over the game's own).
inline std::optional<float> PlaceOf(float width, float name_end, float red, float right) {
    const float left = std::min(right - kColumn, red - kGap) - width;
    return left >= name_end + kGap ? std::optional<float>(left) : std::nullopt;
}

} // namespace coop::friends
