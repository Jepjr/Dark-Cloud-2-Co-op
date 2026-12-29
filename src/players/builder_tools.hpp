// builder_tools.hpp: each builder's own brush, shovel and hammer (geo-tools-seen). The game has one model of each, which its editor steps, sets
// swinging, colours and draws through four pointers; every player has a set here, and the pointers hold the set of the player whose editor runs
// or is drawn. So the game's own lines move each builder's tools by that builder's work alone, on every copy.
// Game-free: built into the selftest (debug\build\selftest\builder-view-selftest.cpp). Jep, 2026-12-29.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <optional>

#include "coop/core/player_types.hpp"

namespace coop {

inline constexpr std::size_t kToolPointers = 4; // the brush's coloured part, the brush, the shovel, the hammer (CoopSeamEditCursor's order)
using ToolSet = std::array<void *, kToolPointers>;

struct BuilderTools {
    ToolSet                          at{};  // where the game keeps each pointer
    std::array<ToolSet, kMaxPlayers> own{}; // each player's models, by row; nullptr: the game's stays in
};

// The player's tools in the game's pointers for as long as this lives; what they held is back after it. One may live inside another.
class ToolsIn {
public:
    ToolsIn(const BuilderTools &tools, PlayerNo player) : at_(tools.at) {
        const ToolSet &own = tools.own[static_cast<std::size_t>(player.row())];
        for (std::size_t which = 0; which < kToolPointers; ++which) {
            if (at_[which] != nullptr) {
                std::memcpy(&was_[which], at_[which], sizeof(void *));
                if (own[which] != nullptr) {
                    std::memcpy(at_[which], &own[which], sizeof(void *));
                }
            }
        }
    }
    ~ToolsIn() {
        for (std::size_t which = 0; which < kToolPointers; ++which) {
            if (at_[which] != nullptr) {
                std::memcpy(at_[which], &was_[which], sizeof(void *));
            }
        }
    }
    ToolsIn(const ToolsIn &) = delete;
    ToolsIn &operator=(const ToolsIn &) = delete;

private:
    ToolSet at_, was_{};
};

// The light on the brush's coloured part for the paint its builder has (the editor's PaintColor: 0 to 255 over 128; below zero it takes paint off,
// with a white brush: StartEditModeFromMenu). From the builder's record at each draw: a copy that came in later never saw the paint picked.
struct BrushLight {
    float rgb[3]{};
};
inline BrushLight BrushLightOf(const float *paint) {
    BrushLight light;
    for (int part = 0; part < 3; ++part) {
        light.rgb[part] = paint[part] < 0.0f ? 255.0f : paint[part] * 128.0f;
    }
    return light;
}

// A colour of a tool's as it is on its player's (Jep, 12-29: the tools in the player's identity colour, as the cones): what is coloured has the player's
// colour, as dark or light and as pale as it was, lifted a little (a dark green read as black in red); what is grey, a blade, stays. brightest: the
// strongest part of the tool's coloured ones, which the player's colour itself stands for.
struct ToolColour {
    float r = 0.0f, g = 0.0f, b = 0.0f; // (0 to 255)
};
constexpr float kGreyBelow = 0.25f; // (so little colour in it is none)
constexpr float Strongest(ToolColour of) { return std::max({of.r, of.g, of.b}); }
constexpr bool  IsColoured(ToolColour of) { return Strongest(of) > 0.0f && (Strongest(of) - std::min({of.r, of.g, of.b})) >= kGreyBelow * Strongest(of); }
inline ToolColour ToolColourOf(ToolColour was, float brightest, PlayerRgb player) {
    if (!IsColoured(was) || brightest <= 0.0f) {
        return was;
    }
    const float strong = Strongest(was), full = static_cast<float>(std::max({player.r, player.g, player.b, static_cast<unsigned char>(1)}));
    const float shade = 255.0f * std::sqrt(std::min(strong / brightest, 1.0f));
    const float colour = std::min(1.5f * (strong - std::min({was.r, was.g, was.b})) / strong, 1.0f); // (the rest of it white: its shine)
    const auto  part = [&](unsigned char of) { return shade * (1.0f - colour + colour * static_cast<float>(of) / full); };
    return {part(player.r), part(player.g), part(player.b)};
}

} // namespace coop
