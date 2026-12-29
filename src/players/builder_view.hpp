// builder_view.hpp: whose bodies a builder's own screen shows (geo-see-each-other; DC1's coop_town.cpp CoopGeoramaDrawWalker and coop_georama_own.cpp
// CoopGeoramaDrawVillagers). The game draws nobody while the Georama mode is open; with somebody else in the town the walkers and the townsfolk
// are drawn there too, and nobody who builds. A builder with the town to itself sees it as the game alone shows it.
// Game-free: built into the selftest (debug\build\selftest\builder-view-selftest.cpp). Jep, 2026-12-29.
#pragma once

#include <algorithm>

#include "coop/core/player_types.hpp"

namespace coop {

struct BuilderSees {
    bool people = false;           // the townsfolk (and the walkers with them): the game's two draws run
    bool walker[kMaxPlayers]{};    // the player's body, by row
};

template <class Here, class Builds> BuilderSees SeenByBuilder(PlayerNo builder, Here &&here, Builds &&builds) {
    BuilderSees sees;
    for (const PlayerNo player : AllPlayers()) {
        if (player != builder && here(player)) {
            sees.people = true;
            sees.walker[player.row()] = !builds(player);
        }
    }
    return sees;
}

// Whose pointer (the game's cone where a builder with empty hands points) a player's own screen shows beside its own, by row: every builder's
// here whose hands are empty, on a builder's screen; none on a walker's. points: builds, with nothing in hand.
struct PointersSeen {
    bool shown[kMaxPlayers]{};
};
template <class Here, class Builds, class Points> PointersSeen SeenPointers(PlayerNo viewer, Here &&here, Builds &&builds, Points &&points) {
    PointersSeen seen;
    for (const PlayerNo player : AllPlayers()) {
        seen.shown[player.row()] = player != viewer && builds(viewer) && here(player) && points(player);
    }
    return seen;
}

// The light on the cone's model that gives it the player's colour, its shading kept (128: as painted). The model is painted in kConeBlue, darker
// and lighter (its pixels in the game's own picture, their mean); kConeBright is the colour's strongest part in the approved picture (mockup
// georama-pointer, 3): no colour needs a light past 255 for it, where the game's draw stops.
inline constexpr float kConeBlue[3] = {71.0f, 86.0f, 126.0f}, kConeBright = 141.0f;
struct ConeLight {
    float rgb[3]{};
};
constexpr ConeLight ConeLightOf(PlayerRgb colour) {
    const float strongest = static_cast<float>(std::max({colour.r, colour.g, colour.b, static_cast<unsigned char>(1)}));
    const auto  light = [&](unsigned char part, float blue) { return 128.0f * kConeBright * static_cast<float>(part) / (strongest * blue); };
    return ConeLight{{light(colour.r, kConeBlue[0]), light(colour.g, kConeBlue[1]), light(colour.b, kConeBlue[2])}};
}

// The light of a player's pointer on every screen, its own too: its colour while anybody else is joined, for each its own (Jep, 12-29); alone the
// game's blue, as painted.
constexpr ConeLight PointerLight(PlayerNo player, bool company) {
    return company ? ConeLightOf(PlayerColour(player)) : ConeLight{{128.0f, 128.0f, 128.0f}};
}

} // namespace coop
