// back_to_build.hpp: a builder's editor kept over the state its copy takes as it meets friends, and opened again after it (georama_own.cpp KeptEditorOf,
// link link_state.ipp EditorsBack; town-build-meets). Jep, 2026-12-29. DC1's answer: coop_georama_own.cpp CoopGeoramaPark and CoopGeoramaParkedPress, which
// open it again by the game's own press; not kept there: the cursor and the part in hand. Plain values, so the fast test runs these lines.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <type_traits>

namespace coop {

// The act kEditor's note: the editor as it was. A part's and a paint's number: -1 none.
struct EditorNote {
    float         at[3] = {};       // where its cursor stands
    float         angle = 0.0f;     // its camera's
    float         distance = 0.0f;  // ... and how far off
    std::int16_t  part = -1;        // the part in hand
    std::int16_t  turn = 0;         // the way the cursor is turned (the game's edit angle)
    std::int16_t  paint = -1;       // the paint's item
    std::int16_t  colour[3] = {};   // ... and its colour, 0 to 255
    std::uint16_t met = 0;          // the town's requests met since the build began, a bit each: its end tells them (editloop.cpp EditAnalyzeChanged)
    std::uint8_t  mode = 0;         // the tool (EDIT_MODE_*)
    std::uint8_t  magnet = 0;
    std::uint8_t  map = 0;          // the town
    std::uint8_t  rest = 0;
};
static_assert(sizeof(EditorNote) == 40 && std::is_trivially_copyable_v<EditorNote>, "the note is an act's, whole");

// The note as it came over the wire, any bytes at all: nothing where the game could not have said them.
inline std::optional<EditorNote> ReadEditorNote(const std::array<unsigned char, sizeof(EditorNote)> &bytes) {
    constexpr float kFar = 100000.0f; // (past any town's edge)
    EditorNote      note;
    std::memcpy(&note, bytes.data(), sizeof note);
    for (const float value : {note.at[0], note.at[1], note.at[2], note.angle, note.distance}) {
        if (!std::isfinite(value) || std::fabs(value) > kFar) {
            return std::nullopt;
        }
    }
    for (const std::int16_t colour : note.colour) {
        if (colour < 0 || colour > 255) {
            return std::nullopt;
        }
    }
    if (note.part < -1 || note.paint < -1 || note.magnet > 1 || note.rest != 0) {
        return std::nullopt;
    }
    return note;
}

// Whether the editor may be asked open again. What its player built apart goes into the shared town only while nobody builds there (sync-items TownFree), so it is
// let in first; where another builds on, that waits for their editor's end whatever this one does, and the editor opens at once.
inline bool MayBuildAgain(bool another_builds, bool own_words_wait, bool things_settle) {
    return another_builds || (!own_words_wait && !things_settle);
}

} // namespace coop
