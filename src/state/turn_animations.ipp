// turn_animations.ipp: the arena handles of every texture animation (state arena_turns.ipp), the last line of the port's
// mg_tanime.cpp (recipe 2191): the map is that file's own. Jep, 2026-12-24.
#include "coop/seam/coop_seam.hpp"

void CoopTurnAnimations(CoopValueFields &fields) {
    for (auto &[animation, allocations] : AnimationStorage()) {
        for (auto &allocation : allocations) {
            fields.Buffer(allocation.storage);
        }
    }
}
