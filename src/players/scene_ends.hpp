// scene_ends.hpp: where a floor's opening scene leaves those who walk in behind its player (entrance.cpp), in numbers. The restarted
// project's; DCO2-NEW-coop-conv-games-scene. Jep, 2026-12-28.
#pragma once

#include <array>
#include <cmath>

namespace coop::entrance {
using Spot = std::array<float, 3>;

// Whether a scene put its player there at once: nobody walks so far in one step.
inline bool PutThere(const Spot &before, const Spot &now) {
    constexpr float kCut = 60.0f;
    return std::hypot(now[0] - before[0], now[1] - before[1], now[2] - before[2]) > kCut;
}

// Whether those behind the scene's player are put beside it as the scene ends, as no way leads there. A skipped scene may put its player
// there only as it ends, in no step the scene ran.
inline bool WalkersPutThere(bool cut, const Spot &last_seen, const Spot &at_end) {
    return cut || PutThere(last_seen, at_end);
}
} // namespace coop::entrance
