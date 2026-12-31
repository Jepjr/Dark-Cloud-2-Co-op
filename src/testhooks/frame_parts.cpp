// frame_parts.cpp: the game's menu and model loads, said part by part into the stand marks (core stands.hpp). Jep, 2026-12-19.
#include "coop/core/stands.hpp"
#include "coop/core/zone.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/testhooks/game_api.hpp"

#include <cstddef>
#include <cstring>
#include <iterator>
#include <string>

#ifdef TRACY_ENABLE
namespace {

// Our zones and words (core zone.hpp), given to the Tracy client the game has.
using TracyPlace = ___tracy_source_location_data;
static_assert(sizeof(TracyPlace) == sizeof(coop::zone::Place) && offsetof(TracyPlace, function) == offsetof(coop::zone::Place, function) &&
              offsetof(TracyPlace, file) == offsetof(coop::zone::Place, file) && offsetof(TracyPlace, line) == offsetof(coop::zone::Place, line));
static_assert(sizeof(TracyCZoneCtx) <= sizeof(coop::zone::Open::held));

// CONST: whether the hooks are set, as this unit is initialised.
[[maybe_unused]] const bool g_zones_set = [] {
    coop::zone::g_hooks.connected = [] { return ___tracy_connected() != 0; };
    coop::zone::g_hooks.begin = [](const coop::zone::Place *place, coop::zone::Open *open) {
        if (___tracy_connected() != 0) {
            const TracyCZoneCtx zone = ___tracy_emit_zone_begin(reinterpret_cast<const TracyPlace *>(place), 1);
            std::memcpy(open->held, &zone, sizeof zone);
            open->on = true;
        }
    };
    coop::zone::g_hooks.end = [](const coop::zone::Open &open) {
        TracyCZoneCtx zone;
        std::memcpy(&zone, open.held, sizeof zone);
        ___tracy_emit_zone_end(zone);
    };
    coop::zone::g_hooks.say = [](const char *text, std::size_t size) { TracyCMessage(text, size); };
    return true;
}();

} // namespace
#endif

// The game's menu and the port's models (menumain.cpp, menusys.cpp, menuchr.cpp, model_assets.cpp): that part of its frame has ended. A name that starts with a dash is one every menu frame has.
void CoopSeamFramePart(const char *name, const char * /*file*/) {
    if (*name == '-') { // (a handful a frame, where the game has no zone of its own: up to it, the part it names)
        COOP_SAY(std::string("part ") + name);
    }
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
