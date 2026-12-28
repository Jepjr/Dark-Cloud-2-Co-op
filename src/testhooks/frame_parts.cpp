// frame_parts.cpp: the game's menu and model loads, said part by part into the stand marks (core stands.hpp). Jep, 2026-12-19.
#include "coop/core/stands.hpp"
#include "coop/seam/coop_seam.hpp"

#include <cstring>
#include <iterator>

// The game's menu and the port's models (menumain.cpp, menusys.cpp, menuchr.cpp, model_assets.cpp): that part of its frame has ended. A name that starts with a dash is one every menu frame has.
void CoopSeamFramePart(const char *name, const char * /*file*/) {
    if (std::strcmp(name, "-frame: drawn and shown") == 0) { // (mgEndFrame's end: every loop of the game's that draws comes by it)
        coop::stands::Frame(name);
    } else {
        coop::stands::Mark(name);
    }
}

void CoopSeamModelPart(int part) {
    static constexpr const char *kParts[] = {"document: its gameplay file parsed",
                                             "document: read",
                                             "document: parsed",
                                             "textures: up to its set decoded",
                                             "textures: their pictures decoded",
                                             "textures: entered",
                                             "build: up to a description",
                                             "build: a model's description copied",
                                             "build: the scaled nodes found",
                                             "build: a frame",
                                             "build: a mesh's description copied",
                                             "build: a mesh's points and faces",
                                             "build: a mesh's weights",
                                             "build: a mesh's bounds and drawn faces",
                                             "build: the frames' tree",
                                             "build: the motion",
                                             "document: a gameplay file read and parsed in the frame",
                                             "textures: a picture's size read from its file in the frame",
                                             "textures: pictures read and decoded in the frame"};
    if (part >= 0 && part < static_cast<int>(std::size(kParts))) {
        CoopSeamFramePart(kParts[part]);
    }
}
