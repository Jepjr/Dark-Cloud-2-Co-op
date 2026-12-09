// hello_refusal.cpp: the joiner's refusal as this copy holds it (lobby.hpp HelloRefused). Jep, 2026-12-09.
// The reason codes alone: the plain words are session's (session::Compare), the window that shows them view's (the lobby,
// mockup 6, stage 7 later). Nothing here draws.
#include "coop/lobby/lobby.hpp"

namespace {

// LOCAL, lifetime: process. The verdicts this copy was handed, and the last refusal's axes.
coop::lobby::HelloRefusal g_refusal;

} // namespace

void coop::lobby::HelloRefused(const session::Verdict &verdict) {
    ++g_refusal.verdicts;
    if (verdict.same()) {
        return;
    }
    ++g_refusal.refusals;
    for (bool &axis : g_refusal.axes) {
        axis = false;
    }
    if (!verdict.readable) {
        g_refusal.axes[static_cast<int>(session::Axis::kRelease)] = true;
    }
    for (const session::Difference &difference : verdict.differences) {
        g_refusal.axes[static_cast<int>(difference.axis)] = true;
    }
}

const coop::lobby::HelloRefusal &coop::lobby::HelloRefusalShown() {
    return g_refusal;
}
