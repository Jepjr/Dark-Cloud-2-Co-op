// face_draw.hpp: a monster's face as a picture, drawn from its own model (glTF; ChronicleTwo docs\PORT_MODEL_FORMAT.md). Jep, 2026-12-26.
// No game in here: files and PNGs come by the calls it is given, so it runs on any thread and in a selftest. The way of the approved
// sheet (debug\build\monster_pictures.py form and other, mockups\make\form_faces.py): the model 0.3 of the way through its idle, turned
// 25 degrees and tilted 6, no perspective, one light from the upper left; a dark one a little lighter; on the ground it stands out from
// best. The round edge and the ring are the drawer's of the picture, not in it.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace coop::faces {

struct Image {
    std::uint32_t             width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};

struct Source {
    std::function<bool(const std::string &path, std::vector<std::uint8_t> &bytes)> read;    // a file of the disc's data, by its path there
    std::function<bool(const std::vector<std::uint8_t> &png, Image &image)>        picture; // a PNG's pixels
    std::function<bool()>                                                         stop;    // asked often: true ends the drawing at once
};

struct Face {
    Image       image;           // side by side pixels, opaque; empty when it was not drawn
    std::string how;             // the cut: "form", "by hand", "head" or "top"
    std::string error;           // why it was not drawn
    bool        stopped = false; // ... because it was told to stop
};

// The face of dungeon/monster/<model>.gltf.
Face Draw(const Source &source, std::string_view model, int side);

} // namespace coop::faces
