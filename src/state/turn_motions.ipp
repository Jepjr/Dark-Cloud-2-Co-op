// turn_motions.ipp: the arena handle of every motion set registered here (state arena_turns.ipp), the last line of the port's
// character_motion.cpp (recipe 2190): the registry is that file's own. Jep, 2026-12-24.
#include "coop/seam/coop_seam.hpp"

void CoopTurnMotions(CoopValueFields &fields) {
    for (auto &[anchor, set] : character_motion::Registry()) {
        if (set.anchor) {
            fields.Buffer(*set.anchor);
        }
    }
}
