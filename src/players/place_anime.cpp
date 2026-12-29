// place_anime.cpp: whose each going placing animation is (place_anime.hpp). Jep, 2026-12-28.
#include "coop/players/place_anime.hpp"

#include <array>

#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: floor. The editor that is in, and the player each of the game's places was last taken by (nothing: nobody's editor). Looks
// only: an animation goes by this copy's draws, and the step reads none. An ended one's owner is never asked for anything.
struct PlaceAnimes {
    std::optional<PlayerNo>                      in;
    std::array<std::optional<PlayerNo>, kPlaceAnimes> owner{};
};
PlaceAnimes g_place_animes;

} // namespace

EditorIn::EditorIn(std::optional<PlayerNo> player) : was_(g_place_animes.in) {
    g_place_animes.in = player;
}

EditorIn::~EditorIn() {
    g_place_animes.in = was_;
}

void ResetPlaceAnimes(PlayerNo player) {
    for (std::optional<PlayerNo> &owner : g_place_animes.owner) {
        if (owner == player) {
            owner.reset();
        }
    }
}

} // namespace coop

using namespace coop;

void CoopSeamPlaceAnimeSet(int place) {
    if (place >= 0 && place < kPlaceAnimes) {
        g_place_animes.owner[static_cast<std::size_t>(place)] = g_place_animes.in;
    }
}

// The animation in that place is another builder's than the one whose editor is in, or was one's who left. With no editor in (the town's start, one player alone):
// never, so the game's own rule stands.
int CoopSeamPlaceAnimeBeside(int place) {
    if (!g_place_animes.in || place < 0 || place >= kPlaceAnimes) {
        return 0;
    }
    return g_place_animes.owner[static_cast<std::size_t>(place)] != g_place_animes.in ? 1 : 0;
}
