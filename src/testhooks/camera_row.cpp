// camera_row.cpp: the camera each picture was drawn from, one line a game tick (debug\test\tests\test_camera_line.py; h-cam-line). Jep,
// 2026-12-23. The game-free form of DC1's camflash line (coop_camtest.cpp:2128), for the reader both games share. DC2_ROW_CAMTICK=1:
// each tick that drew a view, to DC2_ROW_LOG, "camtick: view p<player> tick <t> cam <floor|town|scene|other><its active camera> eye (x y z)
// dir (x y z) cut <0|1> black <0-128> at <i> of <n>"; unset, a frame's end returns at once.
//   tick   the row's on a copy at a moment (none before it), else the frame
//   eye    where the camera stands that the most meshes of the picture were drawn with: from the view matrix each mesh was recorded with
//          (gfx::DisplayList::cameras, what the renderer gets), never the game's camera object. dir: the way it looks, 1 long
//   cut    1: the renderer does not blend this camera from the last tick's (kazarov displaylist.cpp RenderList, BuildMatches): the list
//          cut, its camera cut, no list before it, or no camera at the same place in that one. A player's own "no interpolation" is not in it
//   black  the strongest black laid over the whole picture after its last mesh, whoever's fade it is: read from the draws themselves, so a
//          fade this copy leaves out (view\camera.cpp CoopSeamTownFadeDraw) is 0 here. A cross-fade (the old screen over the new) is not black
//   at, of the camera's place in the list and how many cameras the list has (a camera is blended with the one at its place before)
// A tick whose list was let go undrawn (view\ui_native.cpp CoopSeamFrameList), or with no mesh (a movie, a load's card), has no line.
// Every 100 lines, what they cost this copy: "row: camtick cost lines=100 read_us=<sum> all_us=<sum, the writing too> worst_us=<n> entries=<the last list's>".
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "coop/players/players.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/view/view.hpp"

namespace {

constexpr int   kAllBlack = 128;
constexpr int   kDark = 8;        // a colour up to it is black
constexpr float kWhole = 0.98f;   // of the screen's area
constexpr int   kCostEvery = 100;

// What one camera of a list drew on the screen.
struct Drawn {
    int meshes = 0;
    int black = 0; // over its last mesh
};

// LOCAL, lifetime: process. The row's own: nothing of the step reads it.
struct CameraRow {
    bool               configured = false;
    std::FILE         *log = nullptr;
    std::uint64_t      serial = 0; // the last list said
    std::vector<Drawn> drawn;      // by the list's cameras
    int                lines = 0;
    long long          read_us = 0, all_us = 0, worst_us = 0;
};
CameraRow g_camera_row;

using Clock = std::chrono::steady_clock;

long long Us(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration_cast<std::chrono::microseconds>(to - from).count();
}

float Area(const gfx::Vertex2D &a, const gfx::Vertex2D &b, const gfx::Vertex2D &c) {
    const auto x = [](const gfx::Vertex2D &v) { return std::clamp(v.x, 0.0f, gfx::LogicalWidth()); };
    const auto y = [](const gfx::Vertex2D &v) { return std::clamp(v.y, 0.0f, gfx::LogicalHeight()); };
    return std::fabs((x(b) - x(a)) * (y(c) - y(a)) - (x(c) - x(a)) * (y(b) - y(a))) / 2.0f;
}

float Area(gfx::Primitive primitive, std::span<const gfx::Vertex2D> v) {
    float area = 0.0f;
    if (primitive == gfx::Primitive::Quads) {
        for (std::size_t i = 0; i + 3 < v.size(); i += 4) {
            area += Area(v[i], v[i + 1], v[i + 2]) + Area(v[i], v[i + 2], v[i + 3]);
        }
    } else if (primitive == gfx::Primitive::Triangles) {
        for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
            area += Area(v[i], v[i + 1], v[i + 2]);
        }
    } else if (primitive == gfx::Primitive::TriangleStrip) {
        for (std::size_t i = 0; i + 2 < v.size(); ++i) {
            area += Area(v[i], v[i + 1], v[i + 2]);
        }
    }
    return area;
}

// How black a draw lays the whole screen, 0 to 128 (the game's fades: effectlist.cpp CFadeInOut::Draw; the pause's shade).
int BlackOf(const gfx::detail::Draw2DEntry &draw) {
    if (draw.binding.texture != gfx::kNullTexture || draw.vertices.empty() || draw.presentation_only) {
        return 0;
    }
    int alpha = kAllBlack;
    for (const gfx::Vertex2D &vertex : draw.vertices) {
        if (std::max({vertex.color[0], vertex.color[1], vertex.color[2]}) > kDark) {
            return 0;
        }
        alpha = std::min(alpha, static_cast<int>(vertex.color[3]));
    }
    const gfx::GsBlend &by = draw.state.alpha; // (the source over the screen by its own alpha: then `fix` is not read)
    if (draw.state.blend && (by.a != 0 || by.b != 1 || by.c != 0 || by.d != 1)) {
        return 0;
    }
    const float screen = gfx::LogicalWidth() * gfx::LogicalHeight();
    return Area(draw.primitive, draw.vertices) >= kWhole * screen ? (draw.state.blend ? alpha : kAllBlack) : 0;
}

// The camera the most meshes on the screen were drawn with, by its place in the list.
std::optional<std::uint32_t> CameraOf(const gfx::DisplayList &list, std::vector<Drawn> &drawn) {
    drawn.assign(list.cameras.size(), {});
    gfx::TextureHandle target = gfx::kMainTarget;
    for (const gfx::detail::Entry &entry : list.entries) {
        if (const auto *to = std::get_if<gfx::detail::TargetEntry>(&entry)) {
            target = to->target;
        } else if (target != gfx::kMainTarget) {
            continue;
        } else if (const auto *mesh = std::get_if<gfx::detail::MeshEntry>(&entry)) {
            const gfx::detail::MeshRecord &record = list.records[mesh->record];
            if (record.has_transform && record.camera < drawn.size()) {
                ++drawn[record.camera].meshes;
                drawn[record.camera].black = 0; // (what lay on the screen before it is under it)
            }
        } else if (const auto *draw = std::get_if<gfx::detail::Draw2DEntry>(&entry)) {
            if (const int black = BlackOf(*draw); black > 0) {
                for (Drawn &one : drawn) {
                    one.black = std::max(one.black, black);
                }
            }
        }
    }
    const auto most = std::ranges::max_element(drawn, {}, &Drawn::meshes);
    if (most == drawn.end() || most->meshes == 0) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(most - drawn.begin());
}

const char *WhereNow(int &camera) {
    CScene *scene = GetNowLoopNo() == LOOP_DUNGEON ? DngMainScene : GetNowLoopNo() == LOOP_EDIT ? GetMainScene() : nullptr;
    camera = scene != nullptr ? scene->active_camera : 0;
    return scene == nullptr ? "other" : scene->event_run != 0 ? "scene" : GetNowLoopNo() == LOOP_DUNGEON ? "floor" : "town";
}

void SayCost(CameraRow &row, std::size_t entries) {
    std::fprintf(row.log, "row: camtick cost lines=%d read_us=%lld all_us=%lld worst_us=%lld entries=%zu\n", row.lines, row.read_us, row.all_us, row.worst_us, entries);
    std::fflush(row.log);
    row.lines = 0;
    row.read_us = row.all_us = row.worst_us = 0;
}

} // namespace

void coop::testhooks::CameraRowFrame(long long tick) {
    CameraRow &row = g_camera_row;
    if (!row.configured) {
        row.configured = true;
        const char *log = std::getenv("DC2_ROW_LOG");
        if (std::getenv("DC2_ROW_CAMTICK") != nullptr && log != nullptr) {
            row.log = std::fopen(log, "a");
        }
    }
    if (row.log == nullptr || tick < 0) {
        return;
    }
    const Clock::time_point      begun = Clock::now();
    const gfx::DisplayListRef    list = mgPortLastListRef(), before = mgPortPreviousListRef();
    if (!list || list->serial == row.serial) {
        return;
    }
    row.serial = list->serial;
    const std::optional<std::uint32_t> camera = CameraOf(*list, row.drawn);
    float                              place[16];
    if (!camera || !gfx::InvertAffineTransform(list->cameras[*camera].data(), place)) {
        return;
    }
    const gfx::detail::Mat4 &view = list->cameras[*camera];
    const float              length = std::max(std::hypot(view[2], view[6], view[10]), 1.0e-6f); // (the view's z row: ahead)
    const bool               cut = list->cut || list->camera_cut || !before || before->instance != list->instance || *camera >= before->cameras.size();
    const std::optional<coop::PlayerNo> player = coop::ViewPlayer();
    int                                 active = 0;
    const char *const                   where = WhereNow(active);
    const Clock::time_point             read = Clock::now();
    std::fprintf(row.log, "camtick: view p%d tick %lld cam %s%d eye (%.2f %.2f %.2f) dir (%.3f %.3f %.3f) cut %d black %d at %u of %zu\n",
                 player ? player->number() : 0, tick, where, active, static_cast<double>(place[12]), static_cast<double>(place[13]), static_cast<double>(place[14]),
                 static_cast<double>(view[2] / length), static_cast<double>(view[6] / length), static_cast<double>(view[10] / length), cut ? 1 : 0,
                 row.drawn[*camera].black, *camera, list->cameras.size());
    std::fflush(row.log);
    const long long all = Us(begun, Clock::now());
    row.read_us += Us(begun, read);
    row.all_us += all;
    row.worst_us = std::max(row.worst_us, all);
    if (++row.lines == kCostEvery) {
        SayCost(row, list->entries.size());
    }
}
