// face_files.hpp: a monster's face as a picture, drawn once on this PC from its own disc data and kept beside the saves (face_files.cpp). Jep, 2026-12-29.
#pragma once

#include <optional>
#include <string>

#include "coop/view/faces/face_draw.hpp"

namespace coop::faces {

// The face of dungeon/monster/<model>.gltf, small and round (kShown across, its alpha the round's). None: it is not there yet, or cannot be drawn:
// the first ask has it read, or drawn, on a thread of its own, and a later one gets it. Waits for nothing and reads no file. Game's thread.
inline constexpr int kShown = 128;
std::optional<Image> Of(const std::string &model);

} // namespace coop::faces
