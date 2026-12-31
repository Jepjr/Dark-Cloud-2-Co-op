// ui_native.cpp: the game's own UI parts, drawn for view (ui_native.hpp; plan.md 8.3). Jep, 2026-12-08.
// No rule of the game's is here. The life row's numbers below are where DrawMainUnitStatusBord (dng_status.cpp) puts its
// heart, bar, fill and digits on TEX_SystenFrame: the game draws them only as part of the whole board at its one place, so
// the row is put together from the same sprites (as the port's quick_loadout.cpp builds its panel from that texture).
#include "coop/view/ui_native.hpp"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/zone.hpp"
#include "coop/players/body_files.hpp"
#include "coop/view/faces/face_files.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/low_edge.hpp"
#include "coop/view/picture_files.hpp"
#include "coop/view/view.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop::ui {
namespace {

// CONST. The status board's life row on TEX_SystenFrame, relative to its frame's top left (the board draws it at 24, hp_y).
constexpr int kFrameW = 203, kFrameH = 21, kFrameU = 0, kFrameV = 0x8C;
constexpr int kFillLeftTop = 26, kFillLeftBottom = 21, kFillTop = 6, kFillBottom = 11, kFillFull = 171, kFillMostRight = 187;
constexpr int kFillU0 = 0x46, kFillU1 = 0x4E, kFillV0 = 0xA2, kFillV1 = 0xA7;
constexpr int kDigit = 12, kDigitsV = 0xE8, kDigitStep = 10, kDigitsY = 14;
constexpr int kLifeX = 137, kLifeCells = 5, kSlashX = 188, kSlashU = 0x78, kMostX = 197;
// CONST. A Spheda count in the same measure (mockup spheda-hits, 01): the ball clear of the heart, then the digits, and two of two digits end before five of life.
// The ball ends a pixel over the digits' last row, as low as it may (measured there): nothing of the count is lower than the life's numbers.
constexpr float kBallX = 20.5f, kBallY = 14.0f + 1.0f / 3.0f, kBallSize = 11.0f, kCountX = 35.0f;
static_assert(kCountX + kDigitStep * 4 + kDigit < kLifeX && kBallY + kBallSize <= kDigitsY + kDigit + 1);
// The ball on Spheda's own sheet, silver alone (CSphida::DrawStatusSprite draws it beside the shots left), and its tint by the game's colour: red, blue. The tint is
// ours (0x80: the texel as it is): the pure colours of the map's marks (automap.cpp symbol_table) would leave none of its shading.
constexpr int kSheetBallU = 98, kSheetBallV = 2, kSheetBallTexels = 20, kBallTint[][3] = {{255, 72, 64}, {64, 128, 255}};
// ... and for when the game has not that sheet: the status board's small jewels (dng_status.cpp:392).
constexpr int kJewelTexels = 8, kJewelU[] = {219, 229}, kJewelV = 207;
// CONST. The status board's ailment icons, in its order from left to right: each one's bit and its cell of 24 by 24 on the sheet
// "status_icon" (dng_status.cpp DrawMainUnitStatusBord's status_mask and status_glyph).
struct AilmentCell {
    unsigned bit;
    int      u, v;
};
constexpr int         kAilmentCell = 24;
constexpr AilmentCell kAilmentCells[] = {{CHARA_STATUS_POISON, 0, 0},  {CHARA_STATUS_SLOW, 24, 24},  {CHARA_STATUS_STOP, 0, 24}, {CHARA_STATUS_CURSE, 48, 0},
                                         {CHARA_STATUS_POWER, 24, 0}, {CHARA_STATUS_STONE, 48, 24}, {CHARA_STATUS_DRY, 72, 0}};
// CONST. The floor map's arrow on TEX_SystenFrame (CMiniMapSymbol::DrawSymbol_Chara's texels).
constexpr int kArrowU0 = 0xC4, kArrowU1 = 0xD0, kArrowV0 = 0xF2, kArrowV1 = 0x100;
// CONST. A lock-on's four corners on TEX_SystenFrame (CLockOnModel::Draw's texels): red, its red the shade and its blue the shine
// (mockups\lock-on). A corner's side as Draw places it, and how far each further player's stand outside the last one's: in sixteenths.
constexpr int kCornersU0 = 0xC0, kCornersU1 = 0xE4, kCornersV0 = 0x16, kCornersV1 = 0x3A;
constexpr int kCornerSide = 0x120, kCornersStep = 4 * 16;
constexpr int kCornersShade = 253, kCornersShine = 255; // (the most of each on the texture)
// CONST. How strong the corners are drawn: one's own as the game's, the others' at 5/8 (Dark Cloud Co-op's coop_lockhud.cpp).
constexpr int kOwnStrength = 0x80, kBesideStrength = 0x50;
// CONST. The quick-use slots' gold ring on TEX_SystenFrame (dng_status.cpp's tray, texels 236,0 to 385,47, and the weapon slot under
// it), as two half circles: a slot's ring is broken where it joins its tray, so the left half is the first quick-use slot's and the
// right half the weapon slot's, each whole on that side. The middle of the gold, fitted (mockups\make\ring.py), and how far the ring
// goes outside it (its dark line) and inside. Angles are degrees from the top, clockwise; the left half runs kRingFade over the right
// at both ends, fading out, so no seam shows.
struct RingHalf {
    float u, v, radius;
    int   from, to;
};
constexpr int      kRingFade = 12, kRingPiece = 6; // (a piece of the strip: 60 of them go round)
constexpr RingHalf kRingHalves[] = {{156.14f, 61.76f, 17.66f, 0, 180}, {256.22f, 19.95f, 17.82f, 180 - kRingFade, 360 + kRingFade}};
constexpr float    kRingOut = 2.35f, kRingIn = 1.75f;
// CONST. The text sizes, by TextSize: the game's font (its cell 16 by 20, advance 15) at two thirds and at four fifths.
struct FontSize {
    int w, h, advance;
};
constexpr FontSize kFont[] = {{11, 13, 10}, {13, 16, 12}, {16, 20, 15}, {14, 18, 14}};
// CONST. The make board's grey figures on its texture, 0 to 9 side by side, and their line from a row's top (menudraw.cpp CommonBoardDraw's number_uv[0], number_y).
constexpr int kBoardDigitV = 116, kBoardDigitW = 10, kBoardDigitH = 13, kBoardDigitsY = 10;

int Gs(unsigned char c) { // a colour as the GS takes it: 0x80 is the texel as it is
    return (c + 1) / 2;
}

// A sprite of the texel rectangle (u, v, tw, th) stretched over (x, y, w, h), places in sixteenths as the GS takes them. The
// first corner is a texel in: these sprites are drawn smaller than the game draws them, smoothed, and a smoothed sprite reads
// half a texel before the place it is given (the GS's rule, kept by the port's AssembleSprite), so a first corner on the
// rectangle's edge takes in the texels before it (it drew a dark line over the life row's frame).
void Rect(CPreSprite &sprite, float x, float y, float w, float h, int u, int v, int tw, int th) {
    sprite.TextureCrd4(u * 16 + 16, v * 16 + 16);
    sprite.Vertex4(static_cast<int>(x * 16.0f), static_cast<int>(y * 16.0f), 0);
    sprite.TextureCrd4((u + tw) * 16, (v + th) * 16);
    sprite.Vertex4(static_cast<int>((x + w) * 16.0f), static_cast<int>((y + h) * 16.0f), 0);
}

// Digits, and a slash between them, of the life row's numbers, from (x, y).
void Figures(CPreSprite &sprite, const char *text, float x, float y, float s) {
    for (int i = 0; text[i] != 0; ++i) {
        const bool slash = text[i] == '/';
        const int  h = slash ? kDigit : kDigit + 1;
        Rect(sprite, x + kDigitStep * i * s, y, kDigit * s, h * s, slash ? kSlashU : kDigit * (text[i] - '0'), kDigitsV, kDigit, h);
    }
}

void Sprites(CPreSprite &sprite, mgCTexture *texture, int primitive = MG_PRIM_SPRITE) {
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(primitive);
    sprite.Bilinear(1);
    sprite.Texture(texture);
    sprite.Color(0x80, 0x80, 0x80, 0x80);
}

// The ring round (x, y), so many of the frames' pixels across and thick: a strip round the circle, its two edges on the texture's two
// radii. Answers the box of the corners it drew.
Box Ring(float x, float y, float across, float thick, mgCTexture *frame) {
    int left = INT_MAX, top = INT_MAX, right = INT_MIN, bottom = INT_MIN; // (sixteenths, as the GS takes them)
    for (const RingHalf &half : kRingHalves) {
        CPreSprite sprite;
        Sprites(sprite, frame, MG_PRIM_TRIANGLE_STRIP);
        sprite.Shading(1); // (each corner its own strength)
        for (int degrees = half.from; degrees <= half.to; degrees += kRingPiece) {
            const int   over = half.from == 0 ? 0 : std::max({180 - degrees, degrees - 360, 0}); // how far the left half is over the right
            const float angle = static_cast<float>(degrees) * std::numbers::pi_v<float> / 180.0f;
            const float across_x = std::sin(angle), down_y = -std::cos(angle);
            sprite.Color(0x80, 0x80, 0x80, 0x80 * (kRingFade - over) / kRingFade);
            for (const bool outer : {true, false}) {
                const float texels = half.radius + (outer ? kRingOut : -kRingIn);
                const float pixels = across / 2.0f - (outer ? 0.0f : thick);
                const int   at_x = static_cast<int>(std::lround((x + across_x * pixels / kPixelsX) * 16.0f));
                const int   at_y = static_cast<int>(std::lround((y + down_y * pixels / kPixelsY) * 16.0f));
                sprite.TextureCrd4(static_cast<int>(std::lround((half.u + across_x * texels) * 16.0f)),
                                   static_cast<int>(std::lround((half.v + down_y * texels) * 16.0f)));
                sprite.Vertex4(at_x, at_y, 0);
                left = std::min(left, at_x), right = std::max(right, at_x);
                top = std::min(top, at_y), bottom = std::max(bottom, at_y);
            }
        }
        sprite.Color(0x80, 0x80, 0x80, 0x80); // (the game's next primitive starts with the last colour given: never the faded one)
        sprite.End();
    }
    return {static_cast<float>(left) / 16.0f, static_cast<float>(top) / 16.0f, static_cast<float>(right - left) / 16.0f,
            static_cast<float>(bottom - top) / 16.0f};
}

// The Character page's faces: the page's own texture and where its layout says each face is on it.
struct Faces {
    static constexpr int kSlots = 128, kBlocks = 3, kBlock = 0;
    int                language = -1;    // whose files are entered here (-1: none yet)
    bool               sheet = false;    // the faces' sheet is entered, or there is none
    mgCMemory          memory;
    mgCTextureManager  manager; // view's own table, as the port's item icons have theirs
    struct Face {
        mgCTexture *texture = nullptr;
        int         u = 0, v = 0, w = 0, h = 0;
    };
    Face face[HeroId::kCount];
    // The status board's textures for where the game has none loaded (a town): the same pictures from the same file, by the game's loader.
    static constexpr int kFrameBlock = 1;
    bool                 board = false; // they are entered, or there are none
    struct Arrow { // (PlayerFrame: its texels kept while its texture lives)
        std::vector<u_long128> pixels;
        mgCTexture            *texture = nullptr;
    };
    Arrow arrow[kMaxPlayers];
    static constexpr int kMonsterBlock = 2;
    std::map<int, Arrow> monster; // the monsters' own faces, by the game's number (faces\face_files.hpp)
};
// LOCAL, lifetime: process. The last one is in use: made piece by piece as its files are there (PicturesStep); this copy's own pictures, nothing of
// the step reads them. Another language's before it stays: a frame still to be shown may have it.
std::vector<std::unique_ptr<Faces>> g_faces;
// LOCAL, lifetime: process. The message font is open: the party's letters may be drawn.
bool g_letters = false;
// LOCAL, lifetime: process. What the pictures cost the frames they were entered in, said once all are there.
struct PicturesCost {
    int    pieces = 0;
    double ms = 0.0, longest_ms = 0.0;
    bool   said = false;
};
PicturesCost g_cost;

Faces &NewFaces() {
    Faces                &faces = *g_faces.emplace_back(std::make_unique<Faces>());
    constexpr std::size_t bytes = Faces::kBlocks * sizeof(mgCTextureBlock) +
                                  Faces::kSlots * (sizeof(mgCTexture) + sizeof(mgTEXTURE_HASH) + sizeof(mgCTexture *) + sizeof(mgTEXTURE_HASH *)) + 1024;
    constexpr std::size_t quadwords = (bytes + sizeof(u_long128) - 1) / sizeof(u_long128);
    faces.memory.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&faces.memory, quadwords * sizeof(u_long128))),
                             static_cast<int>(quadwords));
    faces.manager.SetTableBuffer(Faces::kSlots, Faces::kBlocks, &faces.memory);
    faces.manager.Initialize(0, -1);
    return faces;
}

// The Character page's sheet into view's table, and where each face is on it.
void EnterFaces(Faces &faces, const FacesRead &read) {
    faces.sheet = true;
    faces.language = LanguageCode;
    if (read.document.empty()) {
        return;
    }
    MgTextureEnterDocument(&faces.manager, read.document, Faces::kBlock, nullptr, nullptr);
    for (int chr = 0; chr < HeroId::kCount; ++chr) {
        const FacesRead::Face &from = read.face[chr];
        std::string            texture = from.texture;
        faces.face[chr] = {texture.empty() ? nullptr : faces.manager.GetTexture(texture.data(), -1), from.u, from.v, from.w, from.h};
    }
}

std::string BoardFile() {
    return "dungeon/articles/tex01_" + std::to_string(LanguageCode) + ".gltf";
}

// The status board's textures into view's table, by the loader the game enters its own with (MainTextureInterface). The file's textures come
// in sets: one that came with another's set is not entered again.
void EnterBoard(Faces &faces) {
    faces.board = true;
    faces.language = LanguageCode;
    for (const char *each : {"frame", "status_icon"}) {
        std::string name = each;
        std::string error;
        if (faces.manager.GetTexture(name.data(), -1) == nullptr) {
            texture_bundle::Enter(BoardFile(), name, faces.manager, Faces::kFrameBlock, nullptr, error, true);
        }
    }
}

Faces &TheFaces() {
    if (g_faces.empty()) {
        NewFaces();
    }
    return *g_faces.back();
}

// A texture of the status board's: the game's own while it has it loaded (a floor), else view's copy of it; none till that is entered.
mgCTexture *BoardTexture(char *name) {
    if (mgCTexture *game = mgTexManager.GetTexture(name, -1)) {
        return game;
    }
    return TheFaces().manager.GetTexture(name, -1);
}

mgCTexture *LifeTexture() { // (the life row's)
    char name[] = "frame";
    return BoardTexture(name);
}

mgCTexture *AilmentTexture() {
    char name[] = "status_icon";
    return BoardTexture(name);
}

// The frame texture's picture with its arrow and its lock-on corners in the player's colour at each texel's own shade: in view's own table, never in the
// game's pool, whose order is the state's on every copy (s8-state-offer: a copy that had drawn another player's arrow had every
// later texture one slot on, and another copy's state did not go in there).
mgCTexture *PlayerFrame(PlayerNo player) {
    const mgCTexture *frame = TEX_SystenFrame;
    if (frame == nullptr || frame->image[0] == nullptr || frame->bpp != 32 || frame->width < kCornersU1 || frame->height < kArrowV1) {
        return nullptr;
    }
    Faces         &faces = TheFaces();
    Faces::Arrow  &made = faces.arrow[player.row()];
    const std::size_t bytes = static_cast<std::size_t>(frame->width) * static_cast<std::size_t>(frame->height) * 4;
    if (made.texture != nullptr) {
        return made.texture;
    }
    made.pixels.assign((bytes + sizeof(u_long128) - 1) / sizeof(u_long128), u_long128{});
    std::memcpy(static_cast<void *>(made.pixels.data()), frame->image[0], bytes);
    const auto *from = reinterpret_cast<const unsigned char *>(frame->image[0]);
    auto       *to = reinterpret_cast<unsigned char *>(made.pixels.data());
    const auto  at = [&](int u, int v) { return (static_cast<std::size_t>(v) * static_cast<std::size_t>(frame->width) + static_cast<std::size_t>(u)) * 4; };
    const auto  arrow = [&](const unsigned char *texel) { return texel[1] > texel[0] + 25 && texel[1] > texel[2] + 25; }; // its green
    int         most = 1;
    for (int v = kArrowV0; v < kArrowV1; ++v) {
        for (int u = kArrowU0; u < kArrowU1; ++u) {
            most = arrow(from + at(u, v)) ? std::max<int>(most, from[at(u, v) + 1]) : most;
        }
    }
    const PlayerRgb colour = PlayerColour(player);
    for (int v = kArrowV0; v < kArrowV1; ++v) {
        for (int u = kArrowU0; u < kArrowU1; ++u) {
            const unsigned char *texel = from + at(u, v);
            unsigned char       *out = to + at(u, v);
            if (arrow(texel)) {
                out[0] = static_cast<unsigned char>(colour.r * texel[1] / most);
                out[1] = static_cast<unsigned char>(colour.g * texel[1] / most);
                out[2] = static_cast<unsigned char>(colour.b * texel[1] / most);
            }
        }
    }
    for (int v = kCornersV0; v < kCornersV1; ++v) {
        for (int u = kCornersU0; u < kCornersU1; ++u) {
            const unsigned char *texel = from + at(u, v);
            unsigned char       *out = to + at(u, v);
            const auto           lit = [&](int of) { // (the colour at the texel's shade, and as much of it white as it shines)
                const int shaded = std::min(of * texel[0] / kCornersShade, 255);
                return static_cast<unsigned char>((shaded * (kCornersShine - texel[2]) + 255 * texel[2]) / kCornersShine);
            };
            out[0] = lit(colour.r);
            out[1] = lit(colour.g);
            out[2] = lit(colour.b);
        }
    }
    std::string name = "coop_arrow" + std::to_string(player.number());
    u_long128  *images[MG_TEXTURE_LEVEL_MAX] = {made.pixels.data()};
    made.texture = faces.manager.EnterTexture(Faces::kFrameBlock, name.data(), images, frame->width, frame->height, 32, nullptr, frame->tex1_bits, 0);
    return made.texture;
}

} // namespace

// LOCAL, lifetime: tick. The anchors to go back to, one for each piece of the screen's foot begun and not ended (empty between frames).
std::vector<gfx::UiAnchor> g_low_before;

// The one rule (low_edge.hpp): from which line of the frame a draw goes to the pane's bottom edge, and whether it goes to a side: each draw to the one it
// is on, or all to one (a line of text is a draw a letter).
enum class LowSide { kNone, kOwn, kLeft, kRight };
void LowBegin(float from, LowSide side = LowSide::kNone) {
    g_low_before.push_back(gfx::CurrentUiAnchor());
    gfx::UiAnchor anchor = g_low_before.back();
    if (LowMoves(gfx::VisibleLogicalRect(gfx::kMainTarget).h, gfx::LogicalHeight())) {
        anchor.bottom_from = std::min(from, anchor.bottom_from); // (a line in a whole piece goes with it)
        anchor.scissor = true;
    }
    if (side != LowSide::kNone && PaneAside() > 0.0f) {
        const float middle = gfx::LogicalWidth() * 0.5f;
        anchor.left_until = side == LowSide::kLeft ? INFINITY : side == LowSide::kRight ? -INFINITY : middle - kCentred;
        anchor.right_from = side == LowSide::kLeft ? INFINITY : side == LowSide::kRight ? -INFINITY : middle + kCentred;
        anchor.scissor = true;
    }
    gfx::SetUiAnchor(anchor);
}

void LowEnd() {
    if (!g_low_before.empty()) {
        gfx::SetUiAnchor(g_low_before.back());
        g_low_before.pop_back();
    }
}

float PaneAside() {
    const float shown = gfx::VisibleLogicalRect(gfx::kMainTarget).w, frame = gfx::LogicalWidth();
    return SidesMove(shown, frame) ? (shown - frame) * 0.5f : 0.0f;
}

LowScope::LowScope() {
    LowBegin(-INFINITY);
}
LowScope::~LowScope() {
    LowEnd();
}

struct HudScope::Held {
    gfx::UiAnchorScope anchor{gfx::UiAnchor::Side(-1, -1, true)};
};
HudScope::HudScope() : held_(std::make_unique<Held>()) {}
HudScope::~HudScope() = default;

void MenuBackdropFromFrame() {
    if (MenuFrameTex == nullptr) {
        return;
    }
    const gfx::TextureHandle target = mgPortRenderTarget(MenuFrameTex, true);
    gfx::BlitTexture(gfx::kMainTarget, gfx::Rect{.x = 0, .y = 0, .w = mgScreenWidth, .h = mgScreenHeight}, target,
                     gfx::Rect{.x = 0, .y = 0, .w = mgScreenWidth >> 1, .h = mgScreenHeight >> 1}, gfx::Filter::Linear);
}

float StatusBoardRate() {
    return BattleAreaScene != nullptr ? BattleAreaScene->statusbar_rate : 1.0f;
}

Box LifeRow(float x, float y, float scale, int life, int most) {
    mgCTexture *frame = LifeTexture();
    if (frame == nullptr) {
        return {};
    }
    const float s = scale;
    CPreSprite  sprite;
    Sprites(sprite, frame);
    Rect(sprite, x, y, kFrameW * s, kFrameH * s, kFrameU, kFrameV, kFrameW, kFrameH);
    char life_text[16], most_text[16];
    std::snprintf(life_text, sizeof life_text, "%d", std::clamp(life, 0, 99999));
    std::snprintf(most_text, sizeof most_text, "%d", std::clamp(most, 0, 99999));
    const int life_digits = static_cast<int>(std::strlen(life_text)), most_digits = static_cast<int>(std::strlen(most_text));
    Figures(sprite, life_text, x + (kLifeX + kDigitStep * (kLifeCells - life_digits)) * s, y + kDigitsY * s, s); // right-aligned in the board's five cells
    Figures(sprite, "/", x + kSlashX * s, y + kDigitsY * s, s);
    Figures(sprite, most_text, x + kMostX * s, y + kDigitsY * s, s);
    sprite.End();
    if (life > 0 && most > 0) {
        const int   width = static_cast<int>(kFillFull * (static_cast<float>(life) / static_cast<float>(most)));
        const float top_right = static_cast<float>(std::max(width + kFillLeftBottom, kFillLeftTop));
        const float bottom_right = static_cast<float>(std::min(width + kFillLeftBottom, kFillMostRight));
        sprite.Initialize(nullptr, nullptr);
        sprite.Preset2D();
        sprite.Begin(MG_PRIM_TRIANGLE_STRIP);
        sprite.Texture(frame);
        sprite.Color(0x80, 0x80, 0x80, 0x80);
        sprite.TextureCrd(kFillU0, kFillV0);
        sprite.Vertex(x + kFillLeftTop * s, y + kFillTop * s, 0.0f);
        sprite.TextureCrd(kFillU1, kFillV0);
        sprite.Vertex(x + top_right * s, y + kFillTop * s, 0.0f);
        sprite.TextureCrd(kFillU0, kFillV1);
        sprite.Vertex(x + kFillLeftBottom * s, y + kFillBottom * s, 0.0f);
        sprite.TextureCrd(kFillU1, kFillV1);
        sprite.Vertex(x + bottom_right * s, y + kFillBottom * s, 0.0f);
        sprite.End();
    }
    return {x, y, (kMostX + kDigitStep * (most_digits - 1) + kDigit) * s, (kDigitsY + kDigit + 1) * s};
}

HitCountShown HitCount(float x, float y, float scale, int hits, int par, std::optional<int> ball_color) {
    mgCTexture *frame = LifeTexture();
    if (frame == nullptr) {
        return {};
    }
    const float   s = scale;
    char          text[16];
    HitCountShown shown;
    std::snprintf(text, sizeof text, "%d/%d", std::clamp(hits, 0, 99), std::clamp(par, 0, 99)); // (the game's par is 99 at most: sphida.cpp SetUp)
    if (ball_color) {
        char        name[] = "sphida_bar"; // (the course's own, loaded as it is set up: minigame.luau set_up_sphida_course)
        mgCTexture *sheet = mgTexManager.GetTexture(name, -1);
        const int   color = *ball_color == 0 ? 0 : 1;
        CPreSprite  ball;
        Sprites(ball, sheet != nullptr ? sheet : frame);
        shown.ball = {x + kBallX * s, y + kBallY * s, kBallSize * s, kBallSize * s};
        shown.sheet = sheet != nullptr;
        if (shown.sheet) {
            ball.Color(kBallTint[color][0], kBallTint[color][1], kBallTint[color][2], 0x80);
            Rect(ball, shown.ball.x, shown.ball.y, shown.ball.w, shown.ball.h, kSheetBallU, kSheetBallV, kSheetBallTexels, kSheetBallTexels);
            ball.Color(0x80, 0x80, 0x80, 0x80); // (the game's next primitive starts with the last colour given)
        } else {
            Rect(ball, shown.ball.x, shown.ball.y, shown.ball.w, shown.ball.h, kJewelU[color], kJewelV, kJewelTexels, kJewelTexels);
        }
        ball.End();
    }
    CPreSprite sprite;
    Sprites(sprite, frame);
    shown.count = {x + kCountX * s, y + kDigitsY * s, static_cast<float>(kDigitStep * (static_cast<int>(std::strlen(text)) - 1) + kDigit) * s, (kDigit + 1) * s};
    Figures(sprite, text, shown.count.x, shown.count.y, s);
    sprite.End();
    return shown;
}

float AilmentsWidth(unsigned ailments) {
    const auto many = std::count_if(std::begin(kAilmentCells), std::end(kAilmentCells), [&](const AilmentCell &cell) { return (ailments & cell.bit) != 0; });
    return many > 0 ? kAilmentSize + static_cast<float>(many - 1) * kAilmentStep : 0.0f;
}

Box Ailments(float right, float y, unsigned ailments) {
    const float width = AilmentsWidth(ailments);
    mgCTexture *sheet = width > 0.0f ? AilmentTexture() : nullptr;
    if (sheet == nullptr) {
        return {};
    }
    CPreSprite sprite;
    Sprites(sprite, sheet);
    float x = right - width;
    for (const AilmentCell &cell : kAilmentCells) {
        if ((ailments & cell.bit) != 0) {
            Rect(sprite, x, y, kAilmentSize, kAilmentSize, cell.u, cell.v, kAilmentCell, kAilmentCell);
            x += kAilmentStep;
        }
    }
    sprite.End();
    return {right - width, y, width, kAilmentSize};
}

namespace {

// The monster's face into view's table, once the thread has it; false: it is there already, or not yet.
bool EnterMonster(Faces &faces, int monster) {
    if (faces.monster.contains(monster)) {
        return false;
    }
    const std::optional<std::string>   file = GetMonsterModelFile(monster, MONSTER_FILE_MODEL);
    const std::optional<faces::Image>  face = file ? faces::Of(file->substr(0, file->rfind('.'))) : std::nullopt;
    if (!face) {
        return false;
    }
    Faces::Arrow made;
    made.pixels.assign((face->rgba.size() + sizeof(u_long128) - 1) / sizeof(u_long128), u_long128{});
    std::memcpy(static_cast<void *>(made.pixels.data()), face->rgba.data(), face->rgba.size());
    std::string name = "coop_monster" + std::to_string(monster);
    u_long128  *images[MG_TEXTURE_LEVEL_MAX] = {made.pixels.data()};
    made.texture = faces.manager.EnterTexture(Faces::kMonsterBlock, name.data(), images, static_cast<int>(face->width), static_cast<int>(face->height), 32, nullptr, 0, 0);
    if (made.texture == nullptr) {
        return false;
    }
    faces.monster.emplace(monster, std::move(made)); // (its texels stay where they are)
    coop::LogLine("view: monster %d's face taken in\n", monster);
    return true;
}

// The next piece whose files are there, entered now, and what it is; nothing when there is none. One a frame, so none is late for all of them.
const char *EnterNextPiece(bool linked) {
    Faces *faces = &TheFaces();
    if (faces->language != -1 && faces->language != LanguageCode) { // (the title's language select)
        faces = &NewFaces();
    }
    if (!faces->board) {
        ReadModelAhead(BoardFile()); // (asked again it does nothing; the language may have changed, or the port emptied its tables)
    }
    const PictureFiles files = LookAtPictureFiles(LanguageCode);
    if (!g_letters && FontFileRead()) {
        g_letters = true;
        static_cast<void>(dc2::font::FaceOf(dc2::font::Typeface::Message));
        return "the letters' font";
    }
    if (!faces->sheet && files == PictureFiles::Read) {
        DecodeAhead(texture_catalog::Find(FacesAhead().document));
        return "the faces' document";
    }
    if (!faces->sheet && files == PictureFiles::Decoded) {
        EnterFaces(*faces, FacesAhead());
        return "the faces";
    }
    if (!faces->board && ModelReadAhead(BoardFile())) {
        EnterBoard(*faces);
        return "the status board's pictures";
    }
    if (linked && TEX_SystenFrame != nullptr) { // (a floor's: each player's arrow and corners, copied from the game's picture)
        for (PlayerNo player : AllPlayers()) {
            if (faces->arrow[player.row()].texture == nullptr && PlayerFrame(player) != nullptr) {
                return "a player's colour";
            }
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (const int monster = linked ? FaceNow(player).monster : kNoMonster; monster != kNoMonster && EnterMonster(*faces, monster)) {
            return "a monster's face";
        }
    }
    return nullptr;
}

} // namespace

void PicturesStep(bool linked) {
    const auto  began = std::chrono::steady_clock::now();
    const char *piece = EnterNextPiece(linked);
    if (piece != nullptr) {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        ++g_cost.pieces;
        g_cost.ms += ms;
        g_cost.longest_ms = std::max(g_cost.longest_ms, ms);
        if (ms > 5.0) {
            coop::LogLine("view: a picture of the party's rows took %.1f ms of a frame: %s\n", ms, piece);
        }
    }
    if (const Faces &faces = TheFaces(); !g_cost.said && g_letters && faces.sheet && faces.board) {
        g_cost.said = true;
        coop::LogLine("view: the party rows' pictures ready: %d pieces, %.1f ms of the frames they were entered in, the longest %.1f ms\n", g_cost.pieces, g_cost.ms,
                      g_cost.longest_ms);
    }
}

bool LettersReady() {
    return g_letters;
}

namespace {
PortraitShown InRing(float x, float y, PortraitSize size, const Faces::Face &face);
} // namespace

PortraitShown Portrait(float x, float y, PortraitSize size, const PlayerFace &who) {
    const auto &own = TheFaces().monster;
    if (const auto at = own.find(who.monster); at != own.end()) {
        mgCTexture *const texture = at->second.texture;
        return InRing(x, y, size, {texture, 0, 0, texture->width, texture->height});
    }
    return Portrait(x, y, size, who.chr_no);
}

PortraitShown Portrait(float x, float y, PortraitSize size, int chr_no) {
    const Faces &faces = TheFaces();
    if (chr_no < 0 || chr_no >= HeroId::kCount || faces.face[chr_no].texture == nullptr || faces.face[chr_no].w <= 0) {
        return {};
    }
    return InRing(x, y, size, faces.face[chr_no]);
}

namespace {
PortraitShown InRing(float x, float y, PortraitSize size, const Faces::Face &face) {
    const PortraitPixels &pixels = kPortraits[static_cast<int>(size)];
    PortraitShown         shown{RoundBox(x, y, pixels.face), {}};
    CPreSprite            sprite;
    Sprites(sprite, face.texture);
    Rect(sprite, shown.face.x, shown.face.y, shown.face.w, shown.face.h, face.u, face.v, face.w, face.h);
    sprite.End();
    mgCTexture *frame = LifeTexture(); // (there from PicturesStep, as the faces)
    if (frame != nullptr) {
        shown.ring = Ring(x, y, pixels.ring, pixels.thick, frame);
    }
    return shown;
}
} // namespace

Box Text(float x, float y, const char *text, PlayerRgb colour, TextSize size, float fade) {
    if (text == nullptr || *text == 0) {
        return {};
    }
    char  line[FONT_STR_MAX];
    CFont font;
    std::snprintf(line, sizeof line, "%s", text);
    font.SetFuchi(size == TextSize::BoardHeading ? FUCHI_OUTLINE_THICK : FUCHI_SHADOW_BLACK);
    font.SetColor(Gs(colour.r), Gs(colour.g), Gs(colour.b), 0x80);
    font.alpha = static_cast<decltype(font.alpha)>(std::clamp(fade, 0.0f, 1.0f) * 0x80); // (its letters and their shadow alike)
    const FontSize &cell = kFont[static_cast<int>(size)];
    font.SetDrawSize(cell.w, cell.h);
    font.SetClearance(cell.advance, cell.h);
    int w = 0, h = 0;
    font.CalcDrawWH(line, &w, &h);
    font.DrawDirect(line, static_cast<int>(x), static_cast<int>(y));
    return {static_cast<float>(static_cast<int>(x)), static_cast<float>(static_cast<int>(y)), static_cast<float>(w), static_cast<float>(h)};
}

PlayerRgb MenuGrey() {
    const CMenuFont font;
    const auto      shown = [](int part) { return static_cast<unsigned char>(std::clamp(part * 2 - 1, 0, 255)); }; // (Gs, the other way)
    return {shown(font.color.r), shown(font.color.g), shown(font.color.b)};
}

float TextWidth(const char *text, TextSize size) {
    if (text == nullptr || *text == 0) {
        return 0.0f;
    }
    char  line[FONT_STR_MAX];
    CFont font;
    std::snprintf(line, sizeof line, "%s", text);
    const FontSize &cell = kFont[static_cast<int>(size)];
    font.SetDrawSize(cell.w, cell.h);
    font.SetClearance(cell.advance, cell.h);
    int w = 0, h = 0;
    font.CalcDrawWH(line, &w, &h);
    return static_cast<float>(w);
}

float BoardNumberWidth(int number) {
    return static_cast<float>(GetNumberKeta(number) * kBoardDigitW);
}

Box BoardNumber(float right, float row_top, int number) {
    mgCTexture *const board = mgTexManager.GetTexture("makebrd", -1);
    if (board == nullptr) {
        return {};
    }
    const int    end = static_cast<int>(right), y = static_cast<int>(row_top) + kBoardDigitsY;
    mgCDrawPrim *prim = GetMenuPrim();
    SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
    prim->Bilinear(1);
    prim->Begin(MG_PRIM_SPRITE);
    prim->Texture(board);
    prim->Color(0x80, 0x80, 0x80, 0x80);
    PrimDrawNumber2(prim, number, 0, end, y, mgRect<int>(0, kBoardDigitV, kBoardDigitW, kBoardDigitH), 0, 0);
    prim->End();
    const float w = BoardNumberWidth(number);
    return {static_cast<float>(end) - w, static_cast<float>(y), w, static_cast<float>(kBoardDigitH)};
}

void PlayerColourIn(PlayerNo player) {
    if (TEX_SystenFrame != nullptr) {
        MgTextureSetDrawVariant(TEX_SystenFrame, PlayerFrame(player));
    }
}

void PlayerColourOut() {
    if (TEX_SystenFrame != nullptr) {
        MgTextureSetDrawVariant(TEX_SystenFrame, nullptr);
    }
}

namespace {

// The others' lock-ons: the game's own marker for each player, for the port keeps what a marker last showed by its address
// (dng_target.cpp), and a name of each player's corners for the smoothing between two ticks, whose own is the monster's.
struct LockMarks {
    CLockOnModel mark[kMaxPlayers];
    char         corners[kMaxPlayers]{};
};
// LOCAL, lifetime: process. Made at the first lock-on of another player drawn here.
std::unique_ptr<LockMarks> g_lock_marks;

// LOCAL, lifetime: tick. The lock-on whose draw runs now (nothing outside it): how far out and how strong its corners are, their name
// for the smoothing (null: the game's own), and what was drawn of them.
struct LockDraw {
    bool        on = false;
    int         step = 0, strength = kOwnStrength;
    const char *name = nullptr;
    LockCorners shown;
};
LockDraw g_lock_draw;

// The colour the corners have on the frame texture as it is drawn now: its reddest texel's.
PlayerRgb CornersColour() {
    const mgCTexture *frame = TEX_SystenFrame, *drawn = MgTextureDrawVariant(TEX_SystenFrame);
    if (frame->image[0] == nullptr || drawn->image[0] == nullptr || frame->bpp != 32 || frame->width < kCornersU1 || frame->height < kCornersV1) {
        return {0, 0, 0};
    }
    const auto *from = reinterpret_cast<const unsigned char *>(frame->image[0]);
    std::size_t best = 0;
    int         most = -256;
    for (int v = kCornersV0; v < kCornersV1; ++v) {
        for (int u = kCornersU0; u < kCornersU1; ++u) {
            const std::size_t at = (static_cast<std::size_t>(v) * static_cast<std::size_t>(frame->width) + static_cast<std::size_t>(u)) * 4;
            if (from[at] - from[at + 2] > most) {
                most = from[at] - from[at + 2];
                best = at;
            }
        }
    }
    const unsigned char *texel = reinterpret_cast<const unsigned char *>(drawn->image[0]) + best;
    return {texel[0], texel[1], texel[2]};
}

} // namespace

LockCorners BesideLockCorners(PlayerNo player, int step) {
    if (TEX_SystenFrame == nullptr || LockOnModel.scene == nullptr) {
        return {};
    }
    if (!g_lock_marks) {
        g_lock_marks = std::make_unique<LockMarks>();
    }
    CLockOnModel &mark = g_lock_marks->mark[player.row()];
    mark.scene = LockOnModel.scene;
    g_lock_draw = LockDraw{true, step, kBesideStrength, &g_lock_marks->corners[player.row()], {}};
    PlayerColourIn(player);
    mark.Draw();
    CPreSprite whole; // (the game's next primitive starts with the last colour given: never the faint one)
    Sprites(whole, TEX_SystenFrame);
    whole.End();
    PlayerColourOut();
    return std::exchange(g_lock_draw, LockDraw{}).shown;
}

void OwnLockCornersIn(std::optional<PlayerNo> player) {
    g_lock_draw = LockDraw{};
    g_lock_draw.on = true;
    if (player) {
        PlayerColourIn(*player);
    }
}

LockCorners OwnLockCornersOut() {
    PlayerColourOut();
    return std::exchange(g_lock_draw, LockDraw{}).shown;
}

void MapArrow(CActionChara *body, PlayerNo player) {
    if (body == nullptr) {
        return;
    }
    PlayerColourIn(player);
    AutoMapGen.mini_map.DrawSymbol_Chara(body);
    PlayerColourOut();
}

namespace {

// A message object of the game's, and where its pointer stood in the last frame drawn, and how long it has swung.
struct HeldMessage {
    std::unique_ptr<CDC2Mes> mes;
    int                      pointer_x = 0, pointer_y = 0, pointer_time = 0;
    int                      drawn_frame = -2; // (none)
};
// The message objects that view's boxes are drawn with (each made at its first box): the last, for a box nobody sees here.
struct Messages {
    HeldMessage window, question, menu, picture;
};
Messages g_messages; // LOCAL, lifetime: process

// LOCAL, lifetime: process. The small message of ours (made at the first one drawn) and the text it is laid out for.
struct SmallLine {
    std::unique_ptr<ClsMes> mes;
    std::string             text;
};
SmallLine g_small_lines[static_cast<int>(SmallUse::kCount)];

// LOCAL, lifetime: process. The defeat message of ours (made at the first one drawn) and the hero it is laid out for (-1: none).
struct DefeatLine {
    std::unique_ptr<ClsMes> mes;
    int                     chr_no = -1;
    std::string             words; // (a name of ours in it; "": the game's message)
};
DefeatLine g_defeat_line;

CDC2Mes &Message(HeldMessage &held, int preset) {
    if (!held.mes) {
        held.mes = std::make_unique<CDC2Mes>();
        held.mes->Init();
    }
    CDC2Mes &mes = *held.mes;
    mes.texture_block = MenuArg.mes_tex_block;
    mes.SetMessData(GetSystemMesBuffer(), GetMenuMainMessageBuffer());
    mes.MsgPreset(preset);
    mes.fade_speed = 1.0f;
    mes.fade = 1.0f;
    mes.put_centering = false; // (the game's centring centres the text's width: a window with its margins sits right of centre)
    return mes;
}

// The window drawn, its pointer going on from the frame before. Message sets the window up anew each frame, and with it the game's pointer
// (MenuMesInit): it stood at one end of its swing for good, over its word's first letter, and did not glide from choice to choice. A window
// not drawn the frame before starts it at its choice, as the game does.
void DrawKept(HeldMessage &held) {
    CDC2Mes  &mes = *held.mes;
    const int frame = mgPortFrameCount();
    if (frame - held.drawn_frame <= 1) {
        mes.cursor_x = held.pointer_x;
        mes.cursor_y = held.pointer_y;
        mes.cursor_time = held.pointer_time;
    }
    mes.DrawMsg();
    held.pointer_x = mes.cursor_x;
    held.pointer_y = mes.cursor_y;
    held.pointer_time = mes.cursor_time;
    held.drawn_frame = frame;
}

// CONST. The margin a box keeps from each side of the screen.
constexpr int kScreenMargin = 8;

// The frame's width the game lays one text out in (MakeMsg, StepMsg, CalcWindowOutRectFromInRect, as Drawn draws it).
int FrameWidth(CDC2Mes &mes, const std::string &text) {
    char line[sizeof mes.str];
    std::snprintf(line, sizeof line, "%s", text.c_str());
    mes.MakeMsg(line);
    mes.StepMsg();
    RECT frame{};
    CalcWindowOutRectFromInRect(mes.window_mode, RECT{0, 0, mes.text_w, mes.text_h}, &frame);
    return frame.width;
}

// The text with each line wider than the screen broken at its last space that fits, as the game's own messages are broken by
// hand: our words (a refusal's reason, a host's address, a player's name) come at any length, and the game's layout never
// breaks a line, so a long one ran off the screen (DCO2-NEW-coop-s7-host-settings: the datapacks' reason, 523 of 512 px). A
// word wider than the screen alone stays one line.
std::string Fitted(CDC2Mes &mes, const char *text) {
    const std::string in = text != nullptr ? text : "";
    const int         most = mgScreenWidth - 2 * kScreenMargin;
    if (FrameWidth(mes, in) <= most) {
        return in;
    }
    std::string out;
    std::size_t from = 0;
    while (true) {
        const std::size_t end = std::min(in.find('\n', from), in.size());
        std::string       rest = in.substr(from, end - from);
        bool              first = true;
        do {
            std::size_t cut = rest.size(); // (the longest head of the line, ending at a space, that fits; else its first word)
            while (FrameWidth(mes, rest.substr(0, cut)) > most) {
                const std::size_t space = cut == 0 ? std::string::npos : rest.rfind(' ', cut - 1);
                if (space == std::string::npos || space == 0) {
                    cut = std::min(rest.find(' '), rest.size());
                    break;
                }
                cut = space;
            }
            out += (from == 0 && first ? "" : "\n") + rest.substr(0, cut);
            first = false;
            rest = cut < rest.size() ? rest.substr(cut + 1) : "";
        } while (!rest.empty());
        if (end == in.size()) {
            return out;
        }
        from = end + 1;
    }
}

Box Drawn(HeldMessage &held, const char *text, int y) {
    CDC2Mes          &mes = *held.mes;
    const std::string fitted = Fitted(mes, text);
    char              line[sizeof mes.str];
    std::snprintf(line, sizeof line, "%s", fitted.c_str());
    mes.MakeMsg(line);
    mes.StepMsg();
    // The frame DrawMesWin draws: its size from the laid-out text by the game's own CalcWindowOutRectFromInRect (and
    // OffsetYesNoWin for a question), its corner at abs_win (SetAbsWinData: abs_win.x is the frame's left, not the text's).
    // text_x is no input here: DrawMesWin leaves it at the last drawn frame's, so a box read from it moved every tick.
    RECT frame{};
    CalcWindowOutRectFromInRect(mes.window_mode, RECT{0, 0, mes.text_w, mes.text_h}, &frame);
    if (mes.window_mode == MES_WIN_YESNO) {
        RECT shadow = frame;
        OffsetYesNoWin(&frame, &shadow);
    }
    frame.x = (mgScreenWidth - frame.width) / 2;
    frame.y = y;
    mes.SetPutPos(frame.x, frame.y, mes.abs_win.width, mes.abs_win.height);
    mgTexManager.ReloadTexture(MenuArg.mes_tex_block, static_cast<sceVif1Packet *>(nullptr));
    mes.StepMsg();
    DrawKept(held);
    return {static_cast<float>(frame.x), static_cast<float>(frame.y), static_cast<float>(frame.width), static_cast<float>(frame.height)};
}

} // namespace

Box MessageWindow(const char *text, int y) {
    CDC2Mes &mes = Message(g_messages.window, MENU_SCRIPT_MES_GENERAL_2);
    mes.cursor_on = false;
    mes.SetMsgCursor(-1);
    return Drawn(g_messages.window, text, y);
}

Box MenuMessage(int message) {
    constexpr int kPreset = 10, kMiddle = 5; // CONST. (PushOk's)
    CDC2Mes      &mes = Message(g_messages.menu, kPreset);
    mes.cursor_on = false;
    mes.SetMsgCursor(-1);
    mes.MakeMsg(message);
    mes.SetAbsPos(kMiddle);
    mgTexManager.ReloadTexture(MenuArg.mes_tex_block, static_cast<sceVif1Packet *>(nullptr));
    mes.StepMsg();
    DrawKept(g_messages.menu);
    return {static_cast<float>(mes.text_x), static_cast<float>(mes.text_y), static_cast<float>(mes.text_w), static_cast<float>(mes.text_h)};
}

namespace {

// LOCAL, lifetime: process. The two pictures one box is drawn on, there from its draw to its read: over black and over white, so what is seen
// through it can be told from its own colours.
struct BoxPictures {
    gfx::TextureHandle on[2] = {gfx::kNullTexture, gfx::kNullTexture};
    int                rest = 0; // read: the frames till they go, as a frame that drew on them may be shown again (between two ticks)
};
BoxPictures g_box_pictures;

void LetBoxPicturesGo() {
    for (gfx::TextureHandle &each : g_box_pictures.on) {
        if (each != gfx::kNullTexture) {
            gfx::DestroyTexture(std::exchange(each, gfx::kNullTexture));
        }
    }
}

} // namespace

std::string BoxPictureLook() {
    const gfx::LogicalMapping screen = gfx::GetLogicalMapping(gfx::kMainTarget);
    return std::to_string(screen.pixel_width) + "x" + std::to_string(screen.pixel_height) + " " + ButtonGlyphsStyle();
}

bool BoxPictureDraw(const char *text) {
    if (!gfx::Recording() || g_box_pictures.rest > 0) {
        return false;
    }
    const gfx::TextureHandle     before = gfx::CurrentRenderTarget();
    const gfx::UiAnchorScope     unanchored(gfx::UiAnchor{});
    constexpr int                kTop = 160; // (well inside the picture, wherever: it is cut out of it)
    for (int i = 0; i < 2; ++i) {
        gfx::TextureHandle &to = g_box_pictures.on[i];
        if (to == gfx::kNullTexture) { // (a frame target: the letters are as large as this copy's screen has them)
            to = gfx::CreateRenderTarget(static_cast<std::uint32_t>(gfx::LogicalWidth()), static_cast<std::uint32_t>(gfx::LogicalHeight()), true, false, true);
        }
        if (to == gfx::kNullTexture) {
            LetBoxPicturesGo();
            gfx::SetRenderTarget(before);
            return false;
        }
        const std::uint8_t grey = i == 0 ? 0x00 : 0xFF;
        const std::uint8_t ground[4] = {grey, grey, grey, 0xFF};
        gfx::SetRenderTarget(to);
        gfx::Clear(true, ground, true, 1.0f);
        CDC2Mes &mes = Message(g_messages.picture, MENU_SCRIPT_MES_GENERAL_2);
        mes.cursor_on = false;
        mes.SetMsgCursor(-1);
        Drawn(g_messages.picture, text, kTop);
    }
    gfx::SetRenderTarget(before);
    return true;
}

void BoxPictureRest() {
    if (g_box_pictures.rest > 0 && !gfx::InFrame() && !gfx::Recording() && --g_box_pictures.rest == 0) {
        LetBoxPicturesGo();
    }
}

bool BoxPictureRead(BoxPicture &picture) {
    constexpr int kRest = 30;
    if (gfx::InFrame() || gfx::Recording() || g_box_pictures.on[0] == gfx::kNullTexture || g_box_pictures.rest > 0) {
        return false;
    }
    std::vector<std::uint8_t> black, white;
    std::uint32_t             w = 0, h = 0, white_w = 0, white_h = 0;
    if (!gfx::ReadbackTexture(g_box_pictures.on[0], black, w, h) || !gfx::ReadbackTexture(g_box_pictures.on[1], white, white_w, white_h) || w == 0 || h == 0 || w != white_w || h != white_h ||
        black[0] != 0 || white[0] != 0xFF) { // (its first corner is its ground once it is rendered)
        return false;
    }
    // What shows of the ground there: all of it 0, none of it 255.
    const auto covers = [&](std::uint32_t x, std::uint32_t y) {
        const std::size_t at = (static_cast<std::size_t>(y) * w + x) * 4;
        return std::clamp(255 - (white[at + 1] - black[at + 1]), 0, 255);
    };
    std::uint32_t left = w, right = 0, top = h, bottom = 0;
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            if (covers(x, y) > 2) {
                left = std::min(left, x), right = std::max(right, x + 1), top = std::min(top, y), bottom = std::max(bottom, y + 1);
            }
        }
    }
    g_box_pictures.rest = kRest;
    picture = {};
    if (left >= right) {
        return true; // (nothing drawn: the caller hears it as a box of no size)
    }
    picture.width = right - left;
    picture.height = bottom - top;
    picture.rgba.reserve(static_cast<std::size_t>(picture.width) * picture.height * 4);
    for (std::uint32_t y = top; y < bottom; ++y) {
        for (std::uint32_t x = left; x < right; ++x) {
            const int           cover = covers(x, y);
            const std::uint8_t *from = &black[(static_cast<std::size_t>(y) * w + x) * 4];
            for (int c = 0; c < 3; ++c) {
                picture.rgba.push_back(cover == 0 ? 0 : static_cast<std::uint8_t>(std::min(255, from[c] * 255 / cover)));
            }
            picture.rgba.push_back(static_cast<std::uint8_t>(cover)); // (a texture of the renderer: 0xFF is opaque, not the GS 0x80)
        }
    }
    return true;
}

Box ListWindow(float w, float h, int y, std::span<const ListLine> lines, int pointer, float margin) {
    // CONST. How far left of the window's text the game stands its pointer (SetGoalCursorXY: 40 and half a letter), how far left of its
    // line it stands here at rest (the pointer is 40 wide and swings 6 either way, ClsMes::DrawCursor: its tip ends before the word).
    constexpr int kPointerOfText = 47, kPointerOfLine = 42;
    HeldMessage  &held = g_messages.window;
    CDC2Mes      &mes = Message(held, MENU_SCRIPT_MES_GENERAL_2);
    std::string   text;
    for (const ListLine &line : lines) {
        text += (text.empty() ? "" : "\n") + line.text;
    }
    char laid[sizeof mes.str];
    std::snprintf(laid, sizeof laid, "%s", text.c_str());
    mes.cursor_on = pointer >= 0;
    mes.SetMsgCursor(pointer);
    mes.MakeMsg(laid);
    mes.StepMsg();
    for (int i = 0; margin > 0.0f && i < std::min(static_cast<int>(lines.size()), static_cast<int>(MES_LINE_MAX)); ++i) {
        w = std::max(w, lines[static_cast<std::size_t>(i)].x + static_cast<float>(mes.line_w[i]) + margin); // (the game's own measure of the line)
    }
    const int width = static_cast<int>(w), height = static_cast<int>(h);
    const int left = (mgScreenWidth - width) / 2;
    mes.SetPutPos(left, y, width, height);
    for (int i = 0; i < std::min(static_cast<int>(lines.size()), static_cast<int>(MES_LINE_MAX)); ++i) {
        const ListLine &line = lines[static_cast<std::size_t>(i)];
        mes.line_pos[i][0] = left + static_cast<int>(line.x);
        mes.line_pos[i][1] = y + static_cast<int>(line.y);
        mes.line_pos_on[i] = 1;
        mes.line_color[i] = 0;
        mes.line_shade[i] = line.dim ? MES_SHADE_DARK : MES_SHADE_NORMAL; // (by itself the game darkens every line its pointer is not on)
        if (i == pointer) { // (the pointer goes by the window's text place and its line's number: that place set so it comes out at the line)
            mes.abs_text_off_x = static_cast<int>(line.x) + kPointerOfText - kPointerOfLine;
            mes.abs_text_off_y = static_cast<int>(line.y) - mes.font_h * i;
        }
    }
    mgTexManager.ReloadTexture(MenuArg.mes_tex_block, static_cast<sceVif1Packet *>(nullptr));
    mes.StepMsg();
    DrawKept(held);
    return {static_cast<float>(left), static_cast<float>(y), static_cast<float>(width), static_cast<float>(height)};
}

// The line with its words laid out.
static ClsMes &SmallLaid(const char *text, SmallUse use) {
    SmallLine &line = g_small_lines[static_cast<int>(use)];
    if (!line.mes) { // (as InitDungeonMain makes DngMess, MsgTaskMan's)
        line.mes = std::make_unique<ClsMes>();
        line.mes->Preset(4);
        line.mes->SetWindowMode(MES_WIN_BOTTOM);
        line.mes->push_button = 0;
        line.mes->draw_speed_def = 0.0f;
        line.mes->draw_speed = 0.0f;
        line.mes->fade_speed = 0.0f;
    }
    ClsMes &mes = *line.mes;
    if (line.text != text) {
        line.text = text;
        mes.MakeMesWin(text, 1, 1);
    }
    return mes;
}

float SmallMessageWidth(const char *text, SmallUse use) {
    return static_cast<float>(SmallLaid(text, use).text_w);
}

Box SmallMessage(const char *text, int up, float fade, SmallUse use) {
    ClsMes &mes = SmallLaid(text, use);
    mes.texture_block = MenuArg.mes_tex_block;
    mes.alpha = static_cast<u8>(std::clamp(fade, 0.0f, 1.0f) * 0x80);
    mes.draw_off_y = static_cast<float>(-up);
    mgTexManager.ReloadTexture(MenuArg.mes_tex_block, static_cast<sceVif1Packet *>(nullptr));
    mes.Step();
    mes.DrawMesWin();
    return {static_cast<float>(mes.text_x), static_cast<float>(mes.text_y - up), static_cast<float>(mes.text_w), static_cast<float>(mes.text_h)};
}

Box DefeatMessage(int chr_no, int y, const char *name) {
    constexpr int kDefeatMessage = 60, kDefeatPreset = 4, kDefeatMode = 4; // (message.luau show_defeat_message)
    DefeatLine   &line = g_defeat_line;
    if (!line.mes) { // (as the event's window 1 is set up for it: its preset, its mode, the system messages: _MES_SET_BUFF kind 0)
        line.mes = std::make_unique<ClsMes>();
        line.mes->Preset(kDefeatPreset);
        line.mes->SetWindowMode(kDefeatMode);
        line.mes->push_button = 0;
        line.mes->draw_speed_def = 0.0f;
        line.mes->draw_speed = 0.0f;
        line.mes->fade_speed = 0.0f;
    }
    ClsMes &mes = *line.mes;
    const std::string words = name != nullptr && LanguageCode == LANG_ENGLISH ? std::string(name) + " was incapacitated." : std::string(); // (the message's own words)
    if (line.chr_no != chr_no || line.words != words) {
        line.chr_no = chr_no;
        line.words = words;
        mes.SetBuff(GetSysMesBuffer());
        mes.mes_no = -1;
        if (words.empty()) {
            mes.MakeMesWin(kDefeatMessage + chr_no);
        } else {
            mes.MakeMesWin(words.c_str(), 1, 1);
        }
    }
    mes.open = 1;
    RECT frame{};
    CalcWindowOutRectFromInRect(mes.window_mode, RECT{0, 0, mes.text_w, mes.text_h}, &frame);
    mes.abs_win.x = (mgScreenWidth - frame.width) / 2;
    mes.abs_win.y = y;
    mes.texture_block = MenuArg.mes_tex_block;
    mes.alpha = 0x80;
    mgTexManager.ReloadTexture(MenuArg.mes_tex_block, static_cast<sceVif1Packet *>(nullptr));
    mes.Step();
    mes.DrawMesWin();
    return {static_cast<float>(mes.abs_win.x), static_cast<float>(y), static_cast<float>(frame.width), static_cast<float>(frame.height)};
}

Box Question(const char *text, int choice, int y) {
    CDC2Mes &mes = Message(g_messages.question, MENU_SCRIPT_MES_YESNO);
    mes.cursor_on = true;
    mes.SetMsgCursor(choice);
    return Drawn(g_messages.question, text, y);
}

int QuestionLetters() {
    constexpr int kCodes = 0xF000; // CONST. From here a table entry is no letter (MES_CODE_*, the colours)
    if (!g_messages.question.mes) {
        return 0;
    }
    const CDC2Mes &mes = *g_messages.question.mes;
    return static_cast<int>(std::count_if(mes.tbl, mes.tbl + std::clamp(mes.tbl_num, 0, static_cast<int>(MES_WIN_TBL_MAX)),
                                          [](const auto &entry) { return (static_cast<int>(entry.code) & 0xFFFF) < kCodes; }));
}

std::string MenuHelpNow() {
    if (MenuDCMsg[0] == nullptr) {
        return "";
    }
    const CDC2Mes &mes = *MenuDCMsg[0];
    if (mes.mes_no >= 0) {
        return "msg:" + std::to_string(mes.mes_no);
    }
    return "words:" + std::string(mes.str, strnlen(mes.str, sizeof mes.str));
}

void MenuHelp(int message) {
    if (MenuDCMsg[0] != nullptr) {
        MenuDCMsg[0]->MakeMsg(message);
    }
}

void MenuHelp(const char *words) {
    if (MenuDCMsg[0] != nullptr) {
        char line[sizeof MenuDCMsg[0]->str];
        std::snprintf(line, sizeof line, "%s", words != nullptr ? words : "");
        MenuDCMsg[0]->MakeMsg(line);
    }
}

namespace {
// LOCAL, lifetime: process. This copy's own cover while an arrival is held, and its fade in after: never the scene's, which is the group's.
CFadeInOut g_arrival_black;
bool       g_arrival_held = false; // LOCAL, lifetime: process. (the same)
} // namespace

void ArrivalBlackSet(bool on) {
    constexpr int kIn = 30; // (EditInit's)
    if (on) {
        g_arrival_black.FadeOut(1, 0.0f, 0.0f, 0.0f);
        g_arrival_black.alpha = 128.0f;
    } else if (g_arrival_held) {
        g_arrival_black.FadeIn(kIn);
    }
    g_arrival_held = on;
}

ArrivalBlackOver::~ArrivalBlackOver() {
    if (g_arrival_held || g_arrival_black.alpha > 0.0f) {
        g_arrival_black.Draw();
        if (!g_arrival_held) {
            g_arrival_black.FadeStep();
        }
    }
}

void SaveNotice(const char *words) {
    CDC2Mes &mes = *MenuDCMsg[2];
    mes.MsgPreset(MENU_SCRIPT_MES_DEFAULT, LanguageCode);
    mes.SetAbsPos(5);
    mes.push_button = 0;
    mes.MakeMsg(-1); // (menu_save.cpp Text has why: built once, not with every step)
    char line[sizeof mes.str];
    std::snprintf(line, sizeof line, "%s", words);
    mes.ClsMes::MakeMesWin(line, 1, 1);
    mes.msg_change = false;
    MenuMesForm[2]->draw_flag = true;
}

float MenuHelpWidth(const char *line) {
    if (MenuDCMsg[0] == nullptr || line == nullptr) {
        return 0.0f;
    }
    char text[sizeof MenuDCMsg[0]->str];
    std::snprintf(text, sizeof text, "%s", line);
    return static_cast<float>(MenuDCMsg[0]->GetStringDrawWidthDC(text));
}

void Sound(Se sound) {
    const OwnUiSound own;
    switch (sound) {
        case Se::Cursor:
            MenuSePlay(SYSTEM_SE_CURSOR);
            return;
        case Se::Decide:
            MenuSePlay(SYSTEM_SE_DECIDE);
            return;
        case Se::Cancel:
            MenuSePlay(SYSTEM_SE_CANCEL);
            return;
        case Se::Refused:
            MenuSePlay(SYSTEM_SE_DENIED);
            return;
        case Se::Window:
            MenuSePlay(SYSTEM_SE_MESSAGE);
            return;
        case Se::PutDown:
            MenuSePlay(SYSTEM_SE_ITEM_MOVE);
            return;
    }
}

namespace {
// LOCAL, lifetime: process. The port's PC SETTINGS parts as its draw last handed them (the same functions every frame).
struct OptionsPartSet {
    OptionsPlatePart plate = nullptr;
    OptionsTextPart  text = nullptr;
    OptionsFillPart  fill = nullptr;
};
OptionsPartSet g_options_parts;
// CONST. The page's own ground (draw.cpp's Backdrop) and how much of it a dimmed row takes (of the GS's 128): the port's grey
// words (235 on the screen) fall to the dimmed grey 110 (mockup 7, frame 03: the title's dimmed plate words, measured).
constexpr int kGroundR = 18, kGroundG = 17, kGroundB = 16, kDimAlpha = 72;
} // namespace

void OptionsParts(OptionsPlatePart plate, OptionsTextPart text, OptionsFillPart fill) {
    if (plate != nullptr) {
        g_options_parts.plate = plate;
    }
    if (text != nullptr) {
        g_options_parts.text = text;
    }
    if (fill != nullptr) {
        g_options_parts.fill = fill;
    }
}

Box OptionsPlate(int x, int y, int w, int h, bool lit) {
    if (g_options_parts.plate == nullptr) {
        return {};
    }
    g_options_parts.plate(x, y, w, h, lit);
    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)};
}

Box OptionsText(const char *text, int x, int y, int width, bool gold, int size) {
    if (g_options_parts.text == nullptr) {
        return {};
    }
    g_options_parts.text(text, x, y, width, gold, size);
    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), static_cast<float>(size + 4)};
}

Box OptionsDim(int x, int y, int w, int h) {
    if (g_options_parts.fill == nullptr) {
        return {};
    }
    g_options_parts.fill(x, y, w, h, kDimAlpha, kGroundR, kGroundG, kGroundB);
    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)};
}

void HeroBanner(int chr_no) {
    if (chr_no < 0) {
        PortCancelQuickChangeBanner();
    } else {
        PortShowQuickChangeBanner(chr_no);
    }
}

namespace {
// CONST. The plate over the Items page (mockup send-items, A1): its place, its width, how much of it a name may take, its words' line and
// the buttons' places beside it. The plate is the menu's form "areaboard", its picture's part named as in menu0.cfg.
constexpr int   kPlateX = 52, kPlateY = 4, kPlateWide = 128, kPlateRoom = 112, kPlateWordsY = 6;
constexpr int   kButtonLeft = 0x02, kButtonRight = 0x03, kButtonLeftX = 31, kButtonRightX = 200, kButtonY = 22, kButtonWide = 45, kButtonHigh = 31;
constexpr char  kPlateForm[] = "areaboard";
constexpr char  kPlatePart[] = "\x8E\x9E\x8A\xD4\x94\xC2";
} // namespace

Box NamePlate(const char *name) {
    CMenuPosDataForm   *form = MenuPosData != nullptr ? MenuPosData->GetFormInfo(kPlateForm) : nullptr;
    MENUFORMPARTS_TYPE *part = form != nullptr ? form->GetPartInfo(const_cast<char *>(kPlatePart)) : nullptr;
    MENU_BASETEXINFO   *info = part != nullptr ? MenuPosData->GetTexGetInfo(part->tex_info_no) : nullptr;
    mgCDrawPrim        *prim = GetMenuPrim();
    if (part == nullptr || part->tex == nullptr || info == nullptr || prim == nullptr) {
        return {};
    }
    mgTexManager.ReloadTexture(part->tex->block, static_cast<sceVif1Packet *>(nullptr));
    const mgRect<int> &whole = info->rect;
    const int          left = kPlateWide / 2, right = kPlateWide - left;
    SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
    prim->Begin(MG_PRIM_SPRITE);
    prim->Texture(part->tex);
    prim->Color(0x80, 0x80, 0x80, 0x80);
    PrimQuad(prim, mgRect<int>(kPlateX, kPlateY, left, whole.bottom), mgRect<int>(whole.left, whole.top, left, whole.bottom));
    PrimQuad(prim, mgRect<int>(kPlateX + left, kPlateY, right, whole.bottom),
             mgRect<int>(whole.left + whole.right - right, whole.top, right, whole.bottom));
    prim->End();
    const TextSize size = TextWidth(name, TextSize::Message) <= kPlateRoom ? TextSize::Message : TextWidth(name, TextSize::Words) <= kPlateRoom ? TextSize::Words : TextSize::Name;
    Text(static_cast<float>(kPlateX) + (static_cast<float>(kPlateWide) - TextWidth(name, size)) / 2.0f, static_cast<float>(kPlateY + kPlateWordsY), name, kWhite, size);
    // the font's own pictures of the two buttons, larger than a line of text has them
    char sheet[] = "gaiji";
    SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
    prim->Begin(MG_PRIM_SPRITE);
    MySetTex(sheet, prim);
    prim->Color(0x80, 0x80, 0x80, 0x80);
    for (const auto &[button, x] : {std::pair{kButtonLeft, kButtonLeftX}, std::pair{kButtonRight, kButtonRightX}}) {
        const GAIJI_DATA &cell = GaijiDataTbl[button];
        PrimQuad(prim, mgRect<int>(x - kButtonWide / 2, kButtonY - kButtonHigh / 2, kButtonWide, kButtonHigh), mgRect<int>(cell.u, cell.v, cell.w, cell.h));
    }
    prim->End();
    return {static_cast<float>(kPlateX), static_cast<float>(kPlateY), static_cast<float>(kPlateWide), static_cast<float>(whole.bottom)};
}

const char *PlaceTitle(int map_no) {
    const char *title = map_no >= 0 ? GetMapTitle(map_no) : nullptr;
    return title != nullptr ? title : "";
}

// The icon sheets' file and the texture block the game enters it in for its own fill (LoadDungeonMain; the scenes' cast,
// event_func.cpp), free on a floor between its start and a scene: entered and deleted within the one call, as the game does.
constexpr char kIconSheets[] = "textures/img/allitem.json";
constexpr int  kIconSheetsBlock = 0x50;

// LOCAL, lifetime: process (the images are the game's main textures; their pointer is part of the record). The hero the two
// images were last filled for, by the game or the view: told at every fill (CoopSeamActiveIconsCopied).
struct HeldIcons {
    const mgCTexture *image = nullptr; // TEX_DummyIcon1 as it was at the last fill
    int               chr = -1;
};
HeldIcons g_held_icons;

bool StatusIconsCopied(mgCTexture *const *textures, int chr_no) {
    if (textures == nullptr || textures[0] == nullptr || textures[0] != TEX_DummyIcon1) {
        return false;
    }
    g_held_icons = {.image = textures[0], .chr = chr_no};
    return true;
}

int StatusIconsHero() {
    return TEX_DummyIcon1 != nullptr && g_held_icons.image == TEX_DummyIcon1 ? g_held_icons.chr : -1;
}

void StatusIcons(int chr_no) {
    // Read into the read's own storage, never the game's read buffer (a quick change's background reads may be using it).
    const dc2::io::FileRead read = dc2::io::ReadFile(kIconSheets);
    if (!read || TEX_DummyIcon1 == nullptr || TEX_DummyIcon2 == nullptr) {
        return;
    }
    // In none of the world's slots (DCO2-NEW-coop-s8-icon-slots): this copy alone fills, for its own view, and the sheets entered and
    // deleted in the world's next two slots left them free in the other order than on the other copies.
    BeginOwnTextures();
    mgTexManager.EnterIMGFile(read.Bytes().data(), kIconSheetsBlock, nullptr, nullptr);
    CopyActiveItemAndWeapon(chr_no, -1); // the menu's own fill of icon_dmy1 and 2 from the sheets
    mgTexManager.DeleteBlock(kIconSheetsBlock);
    EndOwnTextures();
}

namespace {

// CONST. The title atlas's plate: a 210 by 54 cell, the plate a texel inside it; the blank is the Extras cell (the port's
// DrawTitleLettering cuts it there), and the shadow the game draws 4 to the right and down at a third of the alpha.
constexpr int   kPlateW = 210, kPlateH = 54, kShadowOffset = 4, kDimGrey = 0x48, kLitGrey = 0x80;
// CONST. The port's lettering of the title plates (title_lettering.cpp kButton, kEm, kBaseline, kWidest; copies.tsv): its
// style, its em, its baseline in the cell and the widest a label is let be before it is narrowed.
constexpr dc2::text::LetteringStyle kButton = {
    .typeface = dc2::font::Typeface::Title, .rim = 0.5f, .shadow_x = 1.5f, .shadow_y = 0.75f, .shadow_floor = 0.65f, .fill = 217.0f, .dark = {13.0f, 13.0f, 13.0f}
};
constexpr float kEm = 1971.0f / 64.0f, kBaseline = 33.688f + 0.444f, kWidest = 166.0f;

const dc2::text::TitleLabel &GameLabel(TitleGameRow row) {
    // The port's table of the title atlas's cells, in its order: New Game, Continue, Install, Options, Extras, ...
    static_assert(static_cast<int>(TitleGameRow::kOptions) == 3);
    constexpr int kIndex[] = {0, 1, 4, 3};
    return dc2::text::TitleMenuLabels()[static_cast<std::size_t>(kIndex[static_cast<int>(row)])];
}

void PlateColour(mgCDrawPrim &prim, bool dim, float alpha) {
    const int grey = dim ? kDimGrey : kLitGrey;
    prim.Color(grey, grey, grey, static_cast<int>(alpha));
}

void PlateShadow(mgCDrawPrim &prim, float x, float y, mgRect<int> cell, float alpha) {
    prim.Color(0, 0, 0, static_cast<int>(alpha / 3.0f));
    PrimQuad(&prim, x + kShadowOffset, y + kShadowOffset, cell);
}

mgRect<int> CellOf(const dc2::text::TitleLabel &label) {
    return mgRect<int>(label.x, label.y, kPlateW, kPlateH);
}

} // namespace

namespace {
// LOCAL, lifetime: tick (set only inside one call of the plates seam). TitleModeDraw's open sprite batch, while view's rows draw into it.
mgCDrawPrim *g_title_batch = nullptr;
} // namespace

Box TitleGamePlate(float x, float y, TitleGameRow row, bool dim, float alpha) {
    mgCDrawPrim *prim = g_title_batch;
    if (prim == nullptr) {
        return {};
    }
    const mgRect<int> cell = CellOf(GameLabel(row));
    PlateShadow(*prim, x, y, cell, alpha);
    PlateColour(*prim, dim, alpha);
    PrimQuad(prim, x, y, cell);
    return {x, y, static_cast<float>(kPlateW), static_cast<float>(kPlateH)};
}

Box TitleWordsPlate(float x, float y, const char *words, bool dim, float alpha) {
    mgCDrawPrim *prim = g_title_batch;
    if (prim == nullptr || words == nullptr || *words == 0) {
        return {};
    }
    const dc2::text::TitleLabel &blank = GameLabel(TitleGameRow::kExtras);
    const int                    blank_y = blank.y + blank.plate_dy - 1;
    PlateShadow(*prim, x, y, CellOf(blank), alpha);
    PlateColour(*prim, dim, alpha);
    for (const dc2::text::TitlePlatePiece &piece : dc2::text::TitlePlatePieces(blank.x, blank_y, kPlateW, kPlateH)) {
        PrimQuad(prim, mgRect<float>(x + piece.dst_x, y + piece.dst_y, piece.dst_w, piece.dst_h),
                 mgRect<int>(static_cast<int>(piece.src_x), static_cast<int>(piece.src_y), static_cast<int>(piece.src_w),
                             static_cast<int>(piece.src_h)));
    }
    const float advance = dc2::text::LetteringAdvance(dc2::font::Typeface::Title, words);
    const float em_x = advance * kEm > kWidest ? kWidest / advance : kEm;
    dc2::text::DrawLettering(*prim, kButton, words, x + kPlateW / 2.0f - 0.5f, y + 1.0f + kBaseline, em_x, kEm, 1.0f, 1.0f,
                             dc2::text::LetteringAlign::InkCentre);
    return {x, y, static_cast<float>(kPlateW), static_cast<float>(kPlateH)};
}

namespace {
// CONST. CMenuCostumeSel::Draw's parts on its tile texture: the title, a tab (below), a line's bar, its two arrows; the
// shadow and the greys it draws them in; the title's place.
constexpr int kCostumeTitleU = 0, kCostumeTitleV = 0xEA, kCostumeTitleW = 0xC8, kCostumeTitleH = 0x16;
// The lobby's title, "Select Character": the title's own first word (its texels up to the clear ones before "Costume"), then the
// game's own "Character", the Character page's title (menu0.cfg's part mi_chr_ic, on the atlas "mnmain" the screen loads for its
// pointer). Both words are painted in one lettering at one size (a capital 14 texels high in each), so neither is scaled: the
// second's cell lies where its C stands on the C of "Costume" and its letters on the same line, 1.5 texels higher.
constexpr int   kSelectW = 72, kWordGap = 6;
constexpr int   kCharacterU = 32, kCharacterV = 184, kCharacterW = 112, kCharacterH = 24;
constexpr float kCharacterX = 77.0f, kCharacterY = -1.5f;
// A tab's plate is the screen's OK button's (its place 0, 0xD0): the same wood as the tabs' ("Hat" at 0, 0xB6), texel for texel in
// English, but its word stands clear of both ends in every language, where "Chapeau" and "Gorro" reach the first tab's end. Its
// left end, the two texels after it (stretched between the ends), its right end.
constexpr int kTabU = 0, kTabV = 0xD0, kTabW = 0x58, kTabH = 0x1A, kTabEdge = 6, kTabMiddle = 2;
constexpr int kBarU = 0, kBarV = 0, kBarW = 0xB0, kBarH = 0x20, kBarEdge = 8;
constexpr int kArrowW = 0x10, kArrowH = 0x16, kArrowV = 0x20, kLeftU = 0, kRightU = 0x10;
constexpr float kCostumeShadow = 4.0f, kCostumeTitleX = 24.0f, kCostumeTitleY = 24.0f;
constexpr int kOwnGrey = 0x80, kSelectedGrey = 0xA4, kShadowAlpha = 0x30;
constexpr int kLetterGrey = 150; // the lettering's light grey is above it in every colour (217), the wood's lightest edge (97) below

// LOCAL, lifetime: tick (set only inside one call of the costume draw seam). The screen, its batch and its model's load step.
struct CostumeHeld {
    CMenuCostumeSel *screen = nullptr;
    mgCDrawPrim     *prim = nullptr;
    int              load_phase = 0;
};
CostumeHeld g_costume;
// LOCAL, lifetime: process. The Select Costume screen as its last draw found it (CostumeLast).
CostumeState g_costume_last;

int GreyOf(Lit lit) {
    return lit == Lit::kSelected ? kSelectedGrey : lit == Lit::kDim ? kDimGrey : kOwnGrey;
}

// The screen's sprite batch on its tile texture, for one part: its shadow, then the part in its grey.
template <typename Draw> bool CostumeSprites(Lit lit, Draw draw) {
    if (g_costume.screen == nullptr || g_costume.screen->tile_tex == nullptr) {
        return false;
    }
    mgCDrawPrim *prim = g_costume.prim;
    mgTexManager.ReloadTexture(g_costume.screen->tile_tex->block, static_cast<sceVif1Packet *>(nullptr));
    SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
    prim->Begin(MG_PRIM_SPRITE);
    prim->Texture(g_costume.screen->tile_tex);
    prim->Color(0, 0, 0, kShadowAlpha);
    draw(*prim, kCostumeShadow);
    const int grey = GreyOf(lit);
    prim->Color(grey, grey, grey, 0x80);
    draw(*prim, 0.0f);
    prim->End();
    return true;
}

// A part stretched to w by its middle: its two ends of `edge` texels as they are, the middle drawn over the rest.
void Stretched(mgCDrawPrim &prim, float x, float y, float w, float h, int u, int v, int tw, int th, int edge) {
    const float end = std::min(static_cast<float>(edge), w / 2.0f);
    PrimQuad(&prim, mgRect<float>(x, y, end, h), mgRect<int>(u, v, edge, th));
    PrimQuad(&prim, mgRect<float>(x + end, y, w - 2.0f * end, h), mgRect<int>(u + edge, v, tw - 2 * edge, th));
    PrimQuad(&prim, mgRect<float>(x + w - end, y, end, h), mgRect<int>(u + tw - edge, v, edge, th));
}
} // namespace

namespace {
// The texels painted in a cell of a texture, each edge counted from the cell's (w 0: none, or no such cell to read).
mgRect<int> Painted(const mgCTexture *texture, int u, int v, int w, int h) {
    if (texture == nullptr || texture->image[0] == nullptr || texture->bpp != 32 || texture->width < u + w || texture->height < v + h) {
        return {0, 0, 0, 0};
    }
    const auto *texels = reinterpret_cast<const unsigned char *>(texture->image[0]);
    int         left = w, top = h, right = 0, bottom = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (texels[(static_cast<std::size_t>(v + y) * static_cast<std::size_t>(texture->width) + static_cast<std::size_t>(u + x)) * 4 + 3] != 0) {
                left = std::min(left, x), top = std::min(top, y), right = std::max(right, x + 1), bottom = std::max(bottom, y + 1);
            }
        }
    }
    return right == 0 ? mgRect<int>(0, 0, 0, 0) : mgRect<int>(left, top, right - left, bottom - top);
}

// Whether the two words are where the English sheets have them (PAL's and USA's): "Select" up to the gap, the gap clear, a word
// from the gap's end on, and "Character" its own width and height in its cell. Another language's sheets, or a changed one, are not.
bool SelectCharacterThere() {
    const mgCTexture *tiles = g_costume.screen->tile_tex, *atlas = g_costume.screen->cursor_tex;
    const mgRect<int> select = Painted(tiles, kCostumeTitleU, kCostumeTitleV, kSelectW + kWordGap, kCostumeTitleH);
    const mgRect<int> next = Painted(tiles, kCostumeTitleU + kSelectW, kCostumeTitleV, kCostumeTitleW - kSelectW, kCostumeTitleH);
    const mgRect<int> character = Painted(atlas, kCharacterU, kCharacterV, kCharacterW, kCharacterH);
    return select.left + select.right == kSelectW && next.right > 0 && next.left == kWordGap && character.left == 1 && character.top == 3 &&
           character.right == kCharacterW - 2 && character.bottom == 18;
}

// LOCAL, lifetime: process. Whether this copy said that the title stays the game's.
bool g_title_stays_said = false;
} // namespace

LobbyTitleShown LobbyTitle() {
    if (g_costume.screen == nullptr || g_costume.screen->tile_tex == nullptr) {
        return {};
    }
    const bool there = SelectCharacterThere();
    if (!there && !g_title_stays_said) {
        g_title_stays_said = true;
        coop::LogLine("view: the lobby's title stays the game's own: its sheets do not hold \"Select\" and \"Character\" where the English ones do\n");
    }
    if (!there) {
        return {CostumeTitle(), "Select Costume"};
    }
    mgCDrawPrim *prim = g_costume.prim;
    const auto   word = [&](mgCTexture *texture, float x, float y, mgRect<int> cell) {
        mgTexManager.ReloadTexture(texture->block, static_cast<sceVif1Packet *>(nullptr));
        PrimQuad(prim, texture, x, y, cell, kOwnGrey, kOwnGrey, kOwnGrey, kOwnGrey);
    };
    word(g_costume.screen->tile_tex, kCostumeTitleX, kCostumeTitleY, mgRect<int>(kCostumeTitleU, kCostumeTitleV, kSelectW, kCostumeTitleH));
    word(g_costume.screen->cursor_tex, kCostumeTitleX + kCharacterX, kCostumeTitleY + kCharacterY,
         mgRect<int>(kCharacterU, kCharacterV, kCharacterW, kCharacterH));
    return {{kCostumeTitleX, kCostumeTitleY + kCharacterY, kCharacterX + kCharacterW, static_cast<float>(kCharacterH)}, "Select Character"};
}

Box CostumeTitle() {
    CostumeSprites(Lit::kOwn, [](mgCDrawPrim &prim, float off) {
        if (off == 0.0f) {
            PrimQuad(&prim, kCostumeTitleX, kCostumeTitleY, mgRect<int>(kCostumeTitleU, kCostumeTitleV, kCostumeTitleW, kCostumeTitleH));
        }
    });
    return {kCostumeTitleX, kCostumeTitleY, static_cast<float>(kCostumeTitleW), static_cast<float>(kCostumeTitleH)};
}

namespace {
struct TabCells {
    mgRect<int> left, middle, right;
};
TabCells TabPlate() {
    return {{kTabU, kTabV, kTabEdge, kTabH}, {kTabU + kTabEdge, kTabV, kTabMiddle, kTabH}, {kTabU + kTabW - kTabEdge, kTabV, kTabEdge, kTabH}};
}
} // namespace

Box CostumeTab(float x, float y, float w, float h, Lit lit) {
    const TabCells plate = TabPlate();
    const bool     drawn = CostumeSprites(lit, [&](mgCDrawPrim &prim, float off) {
        PrimQuad(&prim, mgRect<float>(x + off, y + off, kTabEdge, h), plate.left);
        PrimQuad(&prim, mgRect<float>(x + off + kTabEdge, y + off, w - 2 * kTabEdge, h), plate.middle);
        PrimQuad(&prim, mgRect<float>(x + off + w - kTabEdge, y + off, kTabEdge, h), plate.right);
    });
    return drawn ? Box{x, y, w, h} : Box{};
}

namespace {
// CONST. The letters of a tab's word, in texels of its plate's cell (kTabH high). The game's own ("Hat", "Clothes", "Shoes") are pictures of whole
// words, so ours are the port's Title typeface fitted to its "Clothes" (fukusen 0x38, 0xB6): as tall and as wide, thickened to its stems by a second
// and a third drawing beside the first (a little room between the letters for it), its hard shadow, its line. Room left at each end of the plate, at least.
constexpr dc2::text::LetteringStyle kTabWords = {
    .typeface = dc2::font::Typeface::Title, .rim = 0.0f, .shadow_x = 0.0f, .shadow_y = 0.0f, .shadow_floor = 1.0f, .fill = 218.0f, .dark = {0.0f, 0.0f, 0.0f}};
constexpr float kTabEmX = 22.5f, kTabEmY = 25.1f, kTabBold = 0.85f, kTabBetween = 0.5f, kTabCast = 0.8f, kTabLine = 19.8f, kTabRoom = 6.0f;
} // namespace

Box CostumeTabWord(const Box &tab, const char *words, PlayerRgb colour, Lit lit) {
    if (words == nullptr || *words == 0 || tab.w <= 0.0f || tab.h <= 0.0f) {
        return {};
    }
    const float scale = tab.h / static_cast<float>(kTabH), bold = kTabBold * scale, cast = kTabCast * scale;
    const std::string_view text = words; // (our own words, plain letters: one character each)
    const float            between = kTabBetween * scale, apart = between * static_cast<float>(text.size() - 1);
    const float            advance = dc2::text::LetteringAdvance(dc2::font::Typeface::Title, text), room = tab.w - 2.0f * kTabRoom * scale - bold - apart;
    if (advance <= 0.0f || room <= 0.0f) {
        return {};
    }
    const float em_x = std::min(kTabEmX * scale, room / advance), em_y = kTabEmY * scale;
    const float w = advance * em_x + apart + bold, left = tab.x + (tab.w - w) / 2.0f, line = tab.y + kTabLine * scale;
    mgCDrawPrim prim;
    SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
    prim.Begin(MG_PRIM_SPRITE);
    bool       drawn = true;
    const auto letters = [&](float off) {
        float pen = left + off;
        for (std::size_t i = 0; i < text.size(); ++i) {
            const std::string_view letter = text.substr(i, 1);
            for (const float beside : {0.0f, 0.5f, 1.0f}) {
                drawn = (letter == " " || dc2::text::DrawLettering(prim, kTabWords, letter, pen + beside * bold, line + off, em_x, em_y, 1.0f, 1.0f)) && drawn;
            }
            pen += dc2::text::LetteringAdvance(dc2::font::Typeface::Title, letter) * em_x + between;
        }
    };
    prim.Color(0, 0, 0, 0x80);
    letters(cast);
    // (the painted letters' grey as the screen's own lights it, never past white, then the colour's share of it)
    const float tone = std::min(kTabWords.fill * static_cast<float>(GreyOf(lit)) / kOwnGrey, 255.0f) * kOwnGrey / kTabWords.fill;
    const auto  of = [&](int part) { return static_cast<int>(std::lround(tone * static_cast<float>(part) / 255.0f)); };
    prim.Color(of(colour.r), of(colour.g), of(colour.b), 0x80);
    letters(0.0f);
    prim.End();
    return drawn ? Box{left, line - em_y, w, em_y} : Box{};
}

int CostumeTabLettering() {
    const mgCTexture *tiles = g_costume.screen != nullptr ? g_costume.screen->tile_tex : nullptr;
    if (tiles == nullptr || tiles->image[0] == nullptr || tiles->bpp != 32 || tiles->width < kTabU + kTabW || tiles->height < kTabV + kTabH) {
        return -1;
    }
    const auto    *texels = reinterpret_cast<const unsigned char *>(tiles->image[0]);
    const TabCells plate = TabPlate();
    int            pale = 0;
    for (const mgRect<int> &cell : {plate.left, plate.middle, plate.right}) {
        for (int y = cell.top; y < cell.top + cell.bottom; ++y) {
            for (int x = cell.left; x < cell.left + cell.right; ++x) {
                const unsigned char *texel = texels + (static_cast<std::size_t>(y) * static_cast<std::size_t>(tiles->width) + static_cast<std::size_t>(x)) * 4;
                pale += texel[3] != 0 && std::min({texel[0], texel[1], texel[2]}) > kLetterGrey ? 1 : 0;
            }
        }
    }
    return pale;
}

Box CostumeBar(float x, float y, float w, float h, Lit lit) {
    const bool drawn = CostumeSprites(lit, [&](mgCDrawPrim &prim, float off) { Stretched(prim, x + off, y + off, w, h, kBarU, kBarV, kBarW, kBarH, kBarEdge); });
    return drawn ? Box{x, y, w, h} : Box{};
}

Box CostumeArrows(float left_x, float right_x, float middle_y, float wave, float scale, Lit lit) {
    const float w = kArrowW * scale, h = kArrowH * scale, left = left_x - wave, right = right_x + wave, y = middle_y - h / 2.0f;
    const bool  drawn = CostumeSprites(lit, [&](mgCDrawPrim &prim, float off) {
        PrimQuad(&prim, mgRect<float>(left + off * scale, y + off * scale, w, h), mgRect<int>(kLeftU, kArrowV, kArrowW, kArrowH));
        PrimQuad(&prim, mgRect<float>(right + off * scale, y + off * scale, w, h), mgRect<int>(kRightU, kArrowV, kArrowW, kArrowH));
    });
    return drawn ? Box{left, y, right + w - left, h} : Box{};
}

void CostumeArrowDown(float middle_x, float top, float scale, Lit lit) {
    constexpr float kAspect = 0.8f; // CONST. A unit's height by its width on the screen
    const float     w = static_cast<float>(kArrowH) * scale * kAspect, h = static_cast<float>(kArrowW) * scale / kAspect, x = middle_x - w / 2.0f;
    if (g_costume.screen == nullptr || g_costume.screen->tile_tex == nullptr) {
        return;
    }
    mgTexManager.ReloadTexture(g_costume.screen->tile_tex->block, static_cast<sceVif1Packet *>(nullptr));
    mgCDrawPrim prim;
    SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
    for (const float off : {kCostumeShadow * scale, 0.0f}) {
        prim.Begin(MG_PRIM_TRIANGLE_STRIP);
        prim.Texture(g_costume.screen->tile_tex);
        const int grey = off > 0.0f ? 0 : GreyOf(lit);
        prim.Color(grey, grey, grey, off > 0.0f ? kShadowAlpha : 0x80);
        for (const int down : {0, 1}) {
            for (const int across : {0, 1}) {
                prim.TextureCrd(kRightU + down * kArrowW, kArrowV + (1 - across) * kArrowH);
                prim.Vertex(x + w * static_cast<float>(across) + off, top + h * static_cast<float>(down) + off, 0.0f);
            }
        }
        prim.End();
    }
}

Box CostumeFrame(const Box &box) {
    constexpr int   kEdge = 8;
    constexpr float kSide = 6.0f, kHigh = 6.0f; // (a corner as drawn)
    CostumeSprites(Lit::kOwn, [&](mgCDrawPrim &prim, float off) {
        const float xs[] = {box.x, box.x + kSide, box.x + box.w - kSide, box.x + box.w}, ys[] = {box.y, box.y + kHigh, box.y + box.h - kHigh, box.y + box.h};
        const int   us[] = {kBarU, kBarU + kEdge, kBarU + kBarW - kEdge, kBarU + kBarW}, vs[] = {kBarV, kBarV + kEdge, kBarV + kBarH - kEdge, kBarV + kBarH};
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                PrimQuad(&prim, mgRect<float>(xs[c] + off, ys[r] + off, xs[c + 1] - xs[c], ys[r + 1] - ys[r]), mgRect<int>(us[c], vs[r], us[c + 1] - us[c], vs[r + 1] - vs[r]));
            }
        }
    });
    return box;
}

void ColourOutline(const Box &box, PlayerRgb colour) {
    constexpr float kAcross = 1.0667f, kDown = 1.3333f; // CONST. Three pixels of 1920 by 1080, in units
    mgCDrawPrim     prim;
    SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
    prim.TextureMapEnable(0);
    // (the box's four sides, so many lines inside it, as strips: a flat sprite by the 4:3 screen's side is drawn on to the window's)
    const auto around = [&](float in, float thick, PlayerRgb of, int alpha) {
        const float x = box.x + in * kAcross, y = box.y + in * kDown, w = box.w - 2.0f * in * kAcross, h = box.h - 2.0f * in * kDown;
        const float across = thick * kAcross, down = thick * kDown;
        for (const Box &side : {Box{x, y, w, down}, Box{x, y + h - down, w, down}, Box{x, y + down, across, h - 2.0f * down}, Box{x + w - across, y + down, across, h - 2.0f * down}}) {
            prim.Begin(MG_PRIM_TRIANGLE_STRIP);
            prim.Color(of.r, of.g, of.b, alpha);
            for (const float at_y : {side.y, side.y + side.h}) {
                prim.Vertex(side.x, at_y, 0.0f);
                prim.Vertex(side.x + side.w, at_y, 0.0f);
            }
            prim.End();
        }
    };
    around(1.0f, 0.67f, {0, 0, 0}, 0x60);
    around(0.0f, 1.0f, colour, 0x80);
}

CostumeState CostumeLast() {
    return g_costume_last;
}

CostumeState CostumeNow() {
    if (g_costume.screen == nullptr) {
        return {};
    }
    return {g_costume.screen->mode, g_costume.load_phase, g_costume.screen->load_wait, g_costume.screen->chara};
}

namespace {
constexpr int   kModelHeroes = 2;             // Maximilian and Monica, as core may_play.hpp (the game's USER_CHARA_MAX, _MONICA)
constexpr int   kModels = Character::kCount;  // ... and who is no hero, a monster's model each
constexpr int   kModelBlock = 3;              // the screen's texture block of its model; each further one's is the next (free: MenuCostumeInit; it has 16)
constexpr int   kRooms = kModels + 1;         // a room each, and one a hero is loaded in anew while it still stands
static_assert(kModelBlock + kRooms <= 16);
constexpr int   kMonsterBlocks = 0x6400;      // CONST. The memory the game's menus give a monster's model (menuchr.cpp monster_body_blocks; copies.tsv)
constexpr float kMonsterTall = 18.3f;         // CONST. The Badge Box's monsters all have a body of 5.8 (MonsterScaleCheck): the box's height in that (mockup 1228\6)
constexpr float kTallPerBodyHeight = 1.664f;  // CONST. A hero's height to the top of the hat in its body_height (the port's menu_world.cpp)
constexpr float kTallUnknown = 34.0f;         // ... for a model that has no body_height

// LOCAL, lifetime: process. The bodies and the memory of a hero the screen's own load is not for: the seven the game's menus have
// (MenuActionChara, MenuActionCharaBuffer). Made at the first lobby and kept.
struct HeroRoom {
    CActionChara parts[MENU_CHARA_LOAD_MAX];
    mgCMemory    memory[MENU_CHARA_LOAD_MAX];
    CActionChara &body() { // (the hero itself; the others hang on it)
        return *std::begin(parts);
    }
};
struct HeroModels {
    HeroRoom     *room[kRooms]{}; // (0: the screen's own, never made)
    int           at[kModelHeroes]{0, 1}; // the room each hero stands in (who is no hero has the room of its number), and the one that is free
    int           spare = kModels;
    bool          ready[kModels]{};
    int           monster[kModels]{};   // the monster in the room of one who is no hero (ready), or that would not load; kNoMonster: none (HeroModelsForget, at each opening)
    WornItems     worn[kModelHeroes]{}; // what each hero was last loaded in (HeroModelLoads)
    int           reads = 0;            // the one of those whose file is being read, beside the screen's own load (0: none)
    int           loading = -1;         // the hero whose load runs (-1: none), and the room it is loaded in
    int           into = 0;
    CActionChara *own[MENU_CHARA_LOAD_MAX]{}; // the screen's bodies while it does
    int           own_block = 0;
};
// LOCAL, lifetime: process. The heroes' models of this copy's lobby.
HeroModels g_heroes;

// The pictures of the models that stand there are hidden from one that loads in the room of that texture block (a room's block is the screen's by its place).
void HideStanding(const CMenuCostumeSel &screen, int block) {
    std::vector<int> blocks;
    for (int i = 0; i < kRooms; ++i) {
        if (const int each = screen.tex_block[kModelBlock + i]; each > 0 && each != block) {
            blocks.push_back(each);
        }
    }
    if (g_heroes.own_block != block && g_heroes.loading >= 0 && g_heroes.into != 0) {
        blocks.push_back(g_heroes.own_block);
    }
    HideModelBlocks(std::move(blocks));
}

int RoomOf(int number) {
    return number < kModelHeroes ? g_heroes.at[number] : number;
}

// A load that ended: the screen has its own bodies, texture block and hero again.
void HeroLoaded(CMenuCostumeSel &screen) {
    const int hero = std::exchange(g_heroes.loading, -1), room = g_heroes.into;
    // (the trail behind a swung weapon is one for the whole menu: the next load would take it from under this body)
    CActionChara &body = room != 0 ? g_heroes.room[room]->body() : *MenuActionChara[0];
    dc2::character::ReleaseResource(body, dc2::character::ResourceChannel::Sword, 0);
    body.sword_effect[0] = nullptr;
    if (room != 0) {
        std::copy(std::begin(g_heroes.own), std::end(g_heroes.own), MenuActionChara);
        screen.tex_block[kModelBlock] = g_heroes.own_block;
    }
    if (room != g_heroes.at[hero]) { // (it stands in its new clothes from here: the room it stood in is the free one)
        g_heroes.spare = std::exchange(g_heroes.at[hero], room);
    }
    HideModelBlocks({});
    screen.chara = USER_CHARA_MAX;
    screen.chara_data = GetUserDataMan()->GetCharaDataPtr(USER_CHARA_MAX);
    MenuLoadInfo.chara_no = USER_CHARA_MAX;
    g_heroes.ready[hero] = true;
}

// Each frame of the screen's, the lobby's or not: its load as it stands, and the heroes' step (the screen steps its own model).
void HeroModelsFrame(CMenuCostumeSel &screen, int load_phase) {
    if (g_heroes.loading >= 0 && load_phase >= 4) {
        HeroLoaded(screen);
    }
    for (int number = 0; number < kModels; ++number) {
        if (const int room = RoomOf(number); g_heroes.ready[number] && room != 0) {
            g_heroes.room[room]->body().Step();
        }
    }
}

// The memory of a room's part, at least so many blocks.
void RoomFor(HeroRoom &room, int part, int blocks) {
    mgCMemory &memory = room.memory[part];
    if (memory.stack_size < blocks) {
        memory.stSetBuffer(nullptr, 0);
        memory.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&memory, static_cast<std::size_t>(blocks) * sizeof(u_long128))), blocks);
    }
}

// The next monster to read: one on a card first; none (0) when each there is has its model, or could not be loaded.
int NextMonster(std::span<const int, kModels> monsters, std::span<const int> on_cards) {
    const auto wants = [&](int number) { return number >= kModelHeroes && number < kModels && monsters[number] != kNoMonster && g_heroes.monster[number] != monsters[number]; };
    if (const auto card = std::ranges::find_if(on_cards, wants); card != on_cards.end()) {
        return *card;
    }
    for (int number = kModelHeroes; number < kModels; ++number) {
        if (wants(number)) {
            return number;
        }
    }
    return 0;
}

// The Badge Box's load (CMenuMosSelect::CheckLoadBGMonster), into a room of ours: the screen, its own model and its keys go on meanwhile.
void MonsterBegin(CMenuCostumeSel &screen, int number, int monster) {
    g_heroes.monster[number] = monster;
    g_heroes.ready[number] = false;
    if (screen.tex_block[kModelBlock + number] <= 0) {
        return;
    }
    if (g_heroes.room[number] == nullptr) {
        g_heroes.room[number] = new HeroRoom;
    }
    RoomFor(*g_heroes.room[number], 0, kMonsterBlocks);
    MenuLoadInfo.mode = MENU_LOAD_MODE_MENU;
    MenuCharaLoadStack.stReset();
    MenuMonsterLoadBG(&MenuCharaLoadStack, MenuCharaBuild2, monster, 1);
    g_heroes.reads = MenuCharaBuild2[0]->reading != 0 ? number : 0;
}

void MonsterReads(CMenuCostumeSel &screen) {
    if (ReadBGSync() != 0) { // (still reading)
        return;
    }
    const int     number = std::exchange(g_heroes.reads, 0);
    CActionChara &body = g_heroes.room[number]->body();
    CActionChara *parts[MENU_CHARA_LOAD_MAX]{&body};
    const auto    began = std::chrono::steady_clock::now();
    HideStanding(screen, screen.tex_block[kModelBlock + number]);
    MenuMonsterLoadBGCheck(MenuCharaBuild2, parts, screen.tex_block[kModelBlock + number], -1);
    HideModelBlocks({});
    char stands[] = "\x97\xA7\x82\xBF"; // (CONST: the motion every body stands in)
    const float raw = body.GetBodyHeight();
    body.SetPosition(screen.chara_pos);
    body.SetMotion(stands, 0, 1);
    MonsterScaleCheck(&body);
    body.Show(1, 1);
    body.Step();
    g_heroes.ready[number] = true;
    coop::LogLine("view: the lobby's model of character %d: monster %d, body %.2f, %.1f ms of a frame\n", number, g_heroes.monster[number], raw,
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
}
} // namespace

void HeroModelsForget() {
    // (the bodies the pointers had are the last screen's: the new one has made its own)
    std::fill(std::begin(g_heroes.ready), std::end(g_heroes.ready), false);
    std::fill(std::begin(g_heroes.monster), std::end(g_heroes.monster), kNoMonster);
    g_heroes.at[0] = 0, g_heroes.at[1] = 1, g_heroes.spare = kModels;
    g_heroes.loading = -1, g_heroes.reads = 0;
    HideModelBlocks({});
}

void HeroModelsLoad(CMenuCostumeSel &screen, short *load_phase, std::span<const int, Character::kCount> monsters, std::span<const int> on_cards,
                    std::span<const WornItems, Character::kHeroes> worn) {
    if (*load_phase < 4 || g_heroes.loading >= 0) {
        return;
    }
    g_heroes.ready[0] = true; // (the screen takes keys once its own model is there)
    if (g_heroes.reads != 0) {
        MonsterReads(screen);
        return;
    }
    int hero = static_cast<int>(std::find(g_heroes.ready, g_heroes.ready + kModelHeroes, false) - g_heroes.ready);
    for (int each = 0; hero == kModelHeroes && each < kModelHeroes; ++each) { // (its clothes changed, or the host's word of them came after the load)
        hero = worn[each] != kWornUnknown && worn[each] != g_heroes.worn[each] ? each : hero;
    }
    if (hero == kModelHeroes) {
        if (const int number = NextMonster(monsters, on_cards); number != 0) {
            MonsterBegin(screen, number, monsters[number]);
        }
        return;
    }
    const int room = g_heroes.ready[hero] ? g_heroes.spare : g_heroes.at[hero]; // (one who stands there stands till it is there in the new ones)
    if (room != 0 && g_heroes.room[room] == nullptr) {
        g_heroes.room[room] = new HeroRoom;
    }
    for (int i = 0; room != 0 && i < MENU_CHARA_LOAD_MAX; ++i) { // (room 0 is the screen's own)
        g_heroes.room[room]->parts[i].Initialize(nullptr);
        g_heroes.own[i] = std::exchange(MenuActionChara[i], &g_heroes.room[room]->parts[i]);
        // As much as the game's own menu gives the part: the port counts a skin's memory a little short (Monica's boots did not load:
        // "model arena exhausted"), which its menu never meets, its parts having their fixed sizes (menuchr.cpp MenuMemoryAdjust).
        RoomFor(*g_heroes.room[room], i, MenuActionCharaBuffer[i].stack_size);
    }
    if (room != 0) {
        g_heroes.own_block = std::exchange(screen.tex_block[kModelBlock], screen.tex_block[kModelBlock + room]);
    }
    g_heroes.loading = hero, g_heroes.into = room;
    HideStanding(screen, screen.tex_block[kModelBlock]);
    // The screen's own load, as its Monica change begins it (CMenuCostumeSel::KeyStep's step 1, answer yes; copies.tsv).
    screen.chara = static_cast<s16>(hero);
    MenuLoadInfo.chara_no = static_cast<s8>(hero);
    screen.chara_data = GetUserDataMan()->GetCharaDataPtr(hero == 1 ? USER_CHARA_MONICA : USER_CHARA_MAX);
    MenuLoadInfo.mode = MENU_LOAD_MODE_MENU;
    MenuLoadInfo.load_all = true;
    MenuLoadInfo.load_phase = 0;
    MenuLoadInfo.request_phase = -1;
    *load_phase = 1;
}

void HeroModelLoads(int hero, const WornItems &worn) {
    if (hero >= 0 && hero < kModelHeroes) {
        g_heroes.worn[hero] = worn;
    }
}

bool HeroModelReady(int hero) {
    return hero >= 0 && hero < kModels && g_heroes.ready[hero];
}

void HeroModelsCut() {
    mgPortCutCameraInterpolation();
}

namespace {
// The screen's own bodies and texture block are set aside: a hero loads in a room of ours.
bool OwnAside() {
    return g_heroes.loading >= 0 && g_heroes.into != 0;
}

// A hero's body as it stands on the screen (nullptr: not there).
CActionChara *BodyOf(int hero) {
    if (!HeroModelReady(hero)) {
        return nullptr;
    }
    const int room = RoomOf(hero);
    return room != 0 ? &g_heroes.room[room]->body() : OwnAside() ? g_heroes.own[0] : MenuActionChara[0];
}

float TallOf(int hero, const CActionChara &body) {
    return hero >= kModelHeroes ? kMonsterTall : body.body_height >= 1.0f ? body.body_height * kTallPerBodyHeight : kTallUnknown;
}

// LOCAL, lifetime: tick. The place a hero is being drawn cut off at (HeroPart), as a scissor; nothing: none is.
std::optional<std::array<int, 4>> g_cut;
} // namespace

std::optional<HeroAim> HeroPoint(int hero, std::span<const char *const> parts) {
    CActionChara *const body = g_costume.screen != nullptr ? BodyOf(hero) : nullptr;
    if (body == nullptr || body->CObjectFrame::frame == nullptr) {
        return std::nullopt;
    }
    float view[4][4], stands[4]{};
    int   found = 0;
    HeroAim aim;
    g_costume.screen->camera.GetCameraMatrix(view);
    body->GetPosition(stands);
    for (const char *const part : parts) {
        mgCFrame *const frame = part != nullptr ? body->CObjectFrame::frame->SearchFrame(part) : nullptr;
        if (frame == nullptr) {
            continue;
        }
        float at[4]{};
        frame->GetWorldPosition0(at);
        aim.up += at[1] - stands[1];
        aim.right += (at[0] - stands[0]) * view[0][0] + (at[1] - stands[1]) * view[1][0] + (at[2] - stands[2]) * view[2][0];
        ++found;
    }
    if (found == 0) {
        return std::nullopt;
    }
    const float all = TallOf(hero, *body) * static_cast<float>(found);
    return HeroAim{aim.right / all, aim.up / all};
}

Box HeroPart(int hero, const Box &box, const Box &cut, float light) {
    int (&scissor)[4] = mgPortGs().scissor; // (as SetMenuScissor sets it, which cannot say a place left of the 4:3 screen)
    const auto kept = std::to_array(scissor);
    g_cut = std::array{static_cast<int>(std::lround(cut.x)), static_cast<int>(std::lround(cut.y)), static_cast<int>(std::lround(cut.x + cut.w)) - 1,
                       static_cast<int>(std::lround(cut.y + cut.h)) - 1};
    std::ranges::copy(*g_cut, scissor);
    const Box drawn = HeroModel(hero, box, light);
    g_cut.reset();
    std::ranges::copy(kept, scissor);
    return drawn;
}

// The outline's pass sets the whole screen (outline.cpp COutLineDraw::Draw): the cut is put back.
void OutlineCut(int *scissor) {
    if (g_cut) {
        std::ranges::copy(*g_cut, scissor);
    }
}

// A cut that reaches the 4:3 screen's side stops there, in a wider window too.
void CutStops(bool &carried) {
    carried = carried && !g_cut;
}

Box HeroModel(int hero, const Box &box, float light) {
    CMenuCostumeSel *screen = g_costume.screen;
    CActionChara    *body = screen != nullptr && box.drawn() ? BodyOf(hero) : nullptr;
    if (body == nullptr) {
        return {};
    }
    // The model stays where it is and the view is moved, as the Item page's is (menu_world.cpp ViewThroughMenuCamera): back until the hero is
    // as tall as the box, turned by the angle the box is seen at, so that the hero faces the player in every slot, its feet at the box's foot.
    float view[4][4], slot[4][4], at[4]{}, eye[4]{};
    screen->camera.GetCameraMatrix(view);
    screen->camera.GetPos(eye);
    body->SetRotation(0.0f, 0.1f, 0.0f); // (the screen's own way to stand it: a mouse's drag turns nobody's)
    body->GetPosition(at);
    const float projection = mgGetProjection(), aspect_y = mgRenderInfo.aspect[1][1];
    const float right = box.x + box.w / 2.0f - static_cast<float>(mgScreenWidth) / 2.0f, down = box.y + box.h - static_cast<float>(mgScreenHeight) / 2.0f;
    const float depth = TallOf(hero, *body) * projection * aspect_y / box.h;
    const float ahead = at[0] * view[0][2] + at[1] * view[1][2] + at[2] * view[2][2] + view[3][2] < 0.0f ? -1.0f : 1.0f;
    const float angle = std::atan2(right, projection) * ahead, c = std::cos(angle), s = std::sin(angle);
    for (int i = 0; i < 4; ++i) {
        slot[i][0] = view[i][0] * c + view[i][2] * s;
        slot[i][1] = view[i][1];
        slot[i][2] = view[i][2] * c - view[i][0] * s;
        slot[i][3] = view[i][3];
    }
    const float want[] = {right * depth / projection, down * depth / (projection * aspect_y), ahead * depth};
    for (int k = 0; k < 3; ++k) {
        slot[3][k] = want[k] - (at[0] * slot[0][k] + at[1] * slot[1][k] + at[2] * slot[2][k]);
    }
    mgSetViewMatrix(slot, eye);
    mgTexManager.ReloadTexture(RoomOf(hero) == 0 && OwnAside() ? g_heroes.own_block : screen->tex_block[kModelBlock + RoomOf(hero)], static_cast<sceVif1Packet *>(nullptr));
    float directions[4][4], colours[4][4], ambient[4];
    mgGetLight(directions, colours);
    mgGetAmbient(ambient);
    float dimmed[4][4], dim[4];
    for (int i = 0; i < 4; ++i) {
        dim[i] = i < 3 ? ambient[i] * light : ambient[i];
        for (int k = 0; k < 4; ++k) {
            dimmed[i][k] = k < 3 ? colours[i][k] * light : colours[i][k];
        }
    }
    mgSetLight(directions, dimmed);
    mgSetAmbient(dim);
    body->DrawDirect();
    mgSetLight(directions, colours);
    mgSetAmbient(ambient);
    mgSetViewMatrix(view, eye);
    return box;
}

namespace {
// CONST. The menu rows' lettering style (menu_label.cpp kStyles[0]; copies.tsv): lit grey on a dark violet rim, the rimmed
// letters again right and down as their shadow.
constexpr dc2::text::LetteringStyle kMenuWords = {
    .typeface = dc2::font::Typeface::Menu,  .rim = 1.3f, .shadow_x = 1.55f, .shadow_y = 1.5f, .shadow_floor = 0.75f, .fill = 217.0f, .dark = {29.0f, 24.0f, 34.0f}};
constexpr int kChosenGrey = 0xA0; // CONST. What the game draws the chosen row in (menudraw.cpp MoveMainMenuIconsCore): its grey comes out white
} // namespace

Box MenuRowWords(float pen_x, float base_y, const char *words, bool dim, bool chosen, int alpha) {
    if (words == nullptr || *words == 0 || alpha <= 0) {
        return {};
    }
    const dc2::text::MenuLabelGeometry geometry = dc2::text::MenuLabelGeometryOf(dc2::text::MenuLettering::Words);
    dc2::text::LetteringStyle          style = kMenuWords;
    if (dim) {
        style.fill = style.fill * kDimGrey / kLitGrey;
    }
    mgCDrawPrim prim;
    SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
    prim.Begin(MG_PRIM_SPRITE);
    const int grey = chosen ? kChosenGrey : kLitGrey;
    prim.Color(grey, grey, grey, std::min(alpha, kLitGrey));
    const bool drawn = dc2::text::DrawLettering(prim, style, words, pen_x, base_y, geometry.em, geometry.em, 1.0f, 1.0f);
    prim.End();
    if (!drawn) {
        return {};
    }
    const float w = dc2::text::LetteringAdvance(dc2::font::Typeface::Menu, words) * geometry.em;
    return {pen_x, base_y - geometry.baseline, w, geometry.em};
}

Box MenuRowLine() {
    // CONST. In the picture's texels (bg16, 704 by 416 over 704 by 480 of the menu's places: MenuMainFrameDraw). The line under the fourth row: its
    // dot's middle, the piece from left of the dot, and the bare piece that is drawn again to make it longer; where the dot's middle comes; where
    // the ring's edge cuts the line, and how far right a texel lower.
    constexpr float kDotU = 60.0f, kDotV = 223.0f, kPieceTo = 126.0f, kAgainFrom = 72.0f, kToU = 109.0f, kToV = 374.0f, kRingU = 211.0f, kRingLean = 0.69f;
    constexpr float kTall = 480.0f / 416.0f;
    struct Edge {
        float at, strength;
    };
    constexpr Edge kDown[] = {{-7.0f, 0.0f}, {-5.0f, 1.0f}, {5.0f, 1.0f}, {8.0f, 0.0f}};
    mgCTexture  *picture = mgTexManager.GetTexture("bg16", -1);
    const float *corner = GetMenuMainFrameLeftTopPos(0);
    if (picture == nullptr || corner == nullptr) {
        return {};
    }
    const float scale = 1.0f - corner[1] / 240.0f; // (MainFrameStepCore: the picture's top is 240 - 240 * its scale, 1.5 as it begins to open and 1 open)
    const float full = std::clamp((1.5f - scale) / 0.5f, 0.0f, 1.0f) * 128.0f;
    if (full < 1.0f) {
        return {};
    }
    mgTexManager.ReloadTexture(picture->block, static_cast<sceVif1Packet *>(nullptr));
    mgCDrawPrim prim;
    SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
    prim.Bilinear(1);
    prim.Shading(1); // (each corner its own strength)
    const auto corner_at = [&](float u, float v, float to_u, float to_v, float strength) {
        prim.Color(0x80, 0x80, 0x80, static_cast<int>(full * strength));
        prim.TextureCrd4(static_cast<int>(std::lround(u * 16.0f)), static_cast<int>(std::lround(v * 16.0f)));
        prim.Vertex(corner[0] + to_u * scale, corner[1] + to_v * kTall * scale, 0.0f);
    };
    const float joint = kToU + kPieceTo - kDotU;
    for (std::size_t band = 0; band + 1 < std::size(kDown); ++band) {
        const Edge ends[] = {kDown[band], kDown[band + 1]};
        prim.Begin(MG_PRIM_TRIANGLE_STRIP);
        prim.Texture(picture);
        for (const Edge &across : {Edge{-11.0f, 0.0f}, Edge{-6.0f, 1.0f}, Edge{kPieceTo - kDotU, 1.0f}}) {
            for (const Edge &down : ends) {
                corner_at(kDotU + across.at, kDotV + down.at, kToU + across.at, kToV + down.at, across.strength * down.strength);
            }
        }
        prim.End();
        prim.Begin(MG_PRIM_TRIANGLE_STRIP);
        prim.Texture(picture);
        for (const Edge &across : {Edge{0.0f, 1.0f}, Edge{kRingU - 1.0f - joint, 1.0f}, Edge{kRingU - joint, 0.0f}}) {
            for (const Edge &down : ends) {
                const float along = across.at > 0.0f ? across.at + kRingLean * down.at : 0.0f;
                corner_at(kAgainFrom + along, kDotV + down.at, joint + along, kToV + down.at, across.strength * down.strength);
            }
        }
        prim.End();
    }
    prim.Color(0x80, 0x80, 0x80, 0x80); // (as Ring: the game's next primitive starts with the last colour given)
    return {corner[0] + (kToU - 11.0f) * scale, corner[1] + (kToV - 7.0f) * kTall * scale, (kRingU - kToU + 11.0f) * scale, 15.0f * kTall * scale};
}

Across ScreenAcross() {
    const mgPortExtent shown = mgPortVisibleExtent();
    return {shown.left, shown.right};
}

namespace {

// Start and Select as clear as the other buttons, in our prompts and the game's own (recipes 2651, 2652). The game's font has them as a small
// button with its word beside it, 110 and 86 wide. For a controller's or a keyboard's own symbols the port paints the button's place alone,
// 24 by 16, and empties the word's: a tiny symbol with a wide gap after it. Here the symbol has the line's whole height, as Triangle has, and
// the text goes on right after it, on a sheet of four times the size (a symbol has 20 texels on the disc's: PS4's OPTIONS was a smear), with a
// light rim (PS3's and PS4's are dark with no mark of their own, and the game's windows are dark). The PS2's own symbols stay as they are.
// CONST. A button's row of the font's symbol table, where its symbol is painted on the sheet (over the PS2's small button, whose
// texels, x 14 to 38, it must cover), how far the text goes on after it, and where the PS2's word ends, which is emptied.
struct WideButton {
    const char *name;
    int         code;
    int         x, y, w, h;
    int         advance;
    int         word_end;
};
constexpr WideButton kWideButtons[] = {
    {"start", 0xFD01, 4, 155, 34, 20, 40, 110},
    {"select", 0xFD00, 13, 177, 25, 20, 28, 98},
};
constexpr std::string_view kButtonSheet = "gaiji";
constexpr std::uint32_t    kSheetTimes = 4;
constexpr std::uint8_t     kRimGrey = 205;

// A level of the sheet kSheetTimes as large, between its texels as the screen shows it.
std::vector<std::uint8_t> Larger(const std::vector<std::uint8_t> &from, int w, int h) {
    constexpr int             n = static_cast<int>(kSheetTimes), whole = 2 * n;
    std::vector<std::uint8_t> to(from.size() * kSheetTimes * kSheetTimes);
    std::uint8_t             *out = to.data();
    for (int y = 0; y < h * n; ++y) {
        const int           at_y = 2 * y + 1 - n, y0 = std::max(at_y, 0) / whole, y1 = std::min(y0 + 1, h - 1), part_y = std::max(at_y, 0) % whole;
        const std::uint8_t *above = &from[static_cast<std::size_t>(y0 * w) * 4], *below = &from[static_cast<std::size_t>(y1 * w) * 4];
        for (int x = 0; x < w * n; ++x) {
            const int at_x = 2 * x + 1 - n, x0 = std::max(at_x, 0) / whole, x1 = std::min(x0 + 1, w - 1), part_x = std::max(at_x, 0) % whole;
            for (int c = 0; c < 4; ++c) {
                const int up = above[x0 * 4 + c] * (whole - part_x) + above[x1 * 4 + c] * part_x;
                const int down = below[x0 * 4 + c] * (whole - part_x) + below[x1 * 4 + c] * part_x;
                *out++ = static_cast<std::uint8_t>((up * (whole - part_y) + down * part_y + whole * whole / 2) / (whole * whole));
            }
        }
    }
    return to;
}

// The rim of what stands in one button's place: every texel near the symbol, under it. First all around the symbol is emptied: made larger,
// the PS2's small button and its word reach a little past the texels the port paints over, and the rim would go around that too.
void Rim(const WideButton &button, float unit, std::vector<std::uint8_t> &level, int width) {
    const int  height = static_cast<int>(level.size()) / 4 / std::max(width, 1);
    const int  reach = static_cast<int>(0.75f * unit + 0.5f), edge = static_cast<int>(unit);
    const int  x0 = std::max(static_cast<int>(static_cast<float>(button.x) * unit) - edge, 0), y0 = std::max(static_cast<int>(static_cast<float>(button.y) * unit) - edge, 0);
    const int  x1 = std::min(static_cast<int>(static_cast<float>(button.x + button.w) * unit) + edge, width), y1 = std::min(static_cast<int>(static_cast<float>(button.y + button.h) * unit) + edge, height);
    const int  end = std::min(static_cast<int>(static_cast<float>(button.word_end) * unit), width);
    for (int y = y0; y < y1; ++y) {
        const bool beside = static_cast<float>(y) >= static_cast<float>(button.y) * unit && static_cast<float>(y) < static_cast<float>(button.y + button.h) * unit;
        for (int x = x0; x < end; ++x) {
            if (!beside || static_cast<float>(x) < static_cast<float>(button.x) * unit || static_cast<float>(x) >= static_cast<float>(button.x + button.w) * unit) {
                std::fill_n(&level[static_cast<std::size_t>(y * width + x) * 4], 4, std::uint8_t{0});
            }
        }
    }
    const auto before = level;
    const auto alpha = [&](int x, int y) { return static_cast<int>(before[static_cast<std::size_t>(y * width + x) * 4 + 3]); };
    for (int y = y0; reach > 0 && y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            int near_it = 0;
            for (int v = std::max(y - reach, y0); v <= std::min(y + reach, y1 - 1); ++v) {
                for (int u = std::max(x - reach, x0); u <= std::min(x + reach, x1 - 1); ++u) {
                    near_it = (u - x) * (u - x) + (v - y) * (v - y) <= reach * reach + 1 ? std::max(near_it, alpha(u, v)) : near_it;
                }
            }
            std::uint8_t *texel = &level[static_cast<std::size_t>(y * width + x) * 4];
            const int     own = texel[3], under = near_it * (255 - own) / 255, all = own + under;
            for (int c = 0; c < 3 && all > 0; ++c) {
                texel[c] = static_cast<std::uint8_t>((texel[c] * own + kRimGrey * under) / all);
            }
            texel[3] = static_cast<std::uint8_t>(all);
        }
    }
}

} // namespace

} // namespace coop::ui

void CoopSeamButtonCell(const char *name, int *x, int *y, int *w, int *h) {
    for (const coop::ui::WideButton &button : coop::ui::kWideButtons) {
        if (std::strcmp(button.name, name) == 0) {
            *x = button.x;
            *y = button.y;
            *w = button.w;
            *h = button.h;
        }
    }
}

void CoopSeamButtonSheet(std::string_view texture, std::vector<std::vector<std::uint8_t>> *levels, std::uint32_t *width, std::uint32_t *height) {
    if (texture != coop::ui::kButtonSheet || *width != 256) {
        return; // (a pack's sheet is large already)
    }
    for (std::size_t mip = 0; mip < levels->size(); ++mip) {
        std::vector<std::uint8_t> &level = (*levels)[mip];
        const int                  w = static_cast<int>(std::max(*width >> mip, 1u));
        level = coop::ui::Larger(level, w, static_cast<int>(level.size()) / 4 / w);
    }
    *width *= coop::ui::kSheetTimes;
    *height *= coop::ui::kSheetTimes;
}

void CoopSeamButtonRims(std::string_view texture, std::uint32_t scale, std::vector<std::vector<std::uint8_t>> *levels, std::uint32_t width) {
    if (texture != coop::ui::kButtonSheet) {
        return;
    }
    for (std::size_t mip = 0; mip < levels->size(); ++mip) {
        for (const coop::ui::WideButton &button : coop::ui::kWideButtons) {
            coop::ui::Rim(button, static_cast<float>(scale) / static_cast<float>(1u << mip), (*levels)[mip], static_cast<int>(std::max(width >> mip, 1u)));
        }
    }
}

int CoopSeamButtonWide(int code) {
    for (const coop::ui::WideButton &button : coop::ui::kWideButtons) {
        if (button.code == code) {
            return glyphs::CurrentStyle().empty() ? 0 : button.advance; // (no style: the PS2's own, with its word)
        }
    }
    return 0;
}

void CoopSeamTitleMenuPlates(mgCDrawPrim *prim, int x, int *row_num, int select, float menu_alpha, int omake_enabled, float *cursor_goal_y) {
    if (prim == nullptr || row_num == nullptr) {
        return;
    }
    coop::ui::g_title_batch = prim;
    coop::TitleRowsPlates(x, row_num, select, menu_alpha, omake_enabled, cursor_goal_y);
    coop::ui::g_title_batch = nullptr;
}

void CoopSeamMenuCharaMemory(const CActionChara *body, int part, mgCMemory **memory) {
    for (coop::ui::HeroRoom *room : coop::ui::g_heroes.room) {
        if (room != nullptr && body == &room->body()) {
            *memory = &room->memory[part];
        }
    }
}

void CoopSeamOutlineCut(int *scissor) {
    coop::ui::OutlineCut(scissor);
}

void CoopSeamCutStops(bool &carried) {
    coop::ui::CutStops(carried);
}

int CoopSeamCostumeDraw(CMenuCostumeSel *screen, mgCDrawPrim *prim, short load_phase) {
    if (screen != nullptr) {
        coop::ui::g_costume_last = {screen->mode, load_phase, screen->load_wait, screen->chara};
        coop::ui::HeroModelsFrame(*screen, load_phase);
    }
    if (screen == nullptr || prim == nullptr || !coop::LobbyScreenDraws()) {
        return 0;
    }
    // (in play the world was drawn before the page: what stands near this player's camera would cut the heroes, which are drawn with depth)
    constexpr std::uint8_t kNoColour[4] = {};
    gfx::Clear(false, kNoColour, true, 0.0f, nullptr);
    coop::ui::g_costume_last.lobby = true;
    coop::ui::g_costume = {screen, prim, load_phase};
    coop::LobbyScreenDraw();
    coop::ui::g_costume = {};
    return 1;
}

// A copy behind its group (PacedBehind: a join's replay, a load's, a held copy's) takes its frames undrawn, as DC1's does (its
// NetplayCatchingUp at its presentation; DCO-299): the game's draw code runs and records its list as ever, and nothing
// renders or shows it, so the replay is as fast as the game's own code and the window keeps what it had. No step reads a frame's
// picture but a photo's shot (photo.cpp DrawTakePhoto), whose frames come with `read`. What a list carries beside its picture
// must not go with it: its texture and mesh updates (DC1), and here the pictures it makes to keep (an item's 3D icon,
// item_icon3d.cpp Render; the ground an eye's animation is drawn on, mglib.cpp RegisteredFrameTarget; a fade's old screen,
// effectlist.cpp CaptureScreen), which no later frame makes again. So a list is let go only once the next one makes all it made;
// else it is rendered after all, a frame late, and still not shown.
namespace coop::ui {
namespace {

// What a list makes to keep: the picture, and the part of it one go draws (one stay on it as the target, or copies to it one
// after another): the hull of what it draws there, in the picture's own texels.
struct Kept {
    gfx::TextureHandle to = gfx::kNullTexture;
    float              x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
    bool               Holds(const Kept &part) const { return to == part.to && x0 <= part.x0 && y0 <= part.y0 && x1 >= part.x1 && y1 >= part.y1; }
};

// LOCAL, lifetime: link. The newest frame taken undrawn, until the next one says whether it can go.
struct Undrawn {
    gfx::DisplayListRef list;
    std::vector<Kept>   kept;
};
Undrawn g_undrawn;

std::vector<Kept> KeptBy(const gfx::DisplayList &list) {
    std::vector<Kept>  kept;
    gfx::TextureHandle target = gfx::kMainTarget;
    bool               going = false; // the go kept.back() stands for is still on
    const auto         makes = [&](gfx::TextureHandle to, float x0, float y0, float x1, float y1) {
        // (a target on the scene's own depth, the outline's and the lens flare's, is a scratch of its frame: none is kept)
        const auto info = gfx::GetTextureInfo(to);
        if (to == gfx::kMainTarget || !info || info->shares_main_depth) {
            return;
        }
        const Kept part{to, std::max(x0, 0.0f), std::max(y0, 0.0f), std::min(x1, static_cast<float>(info->width)), std::min(y1, static_cast<float>(info->height))};
        if (going && kept.back().to == to) {
            Kept &all = kept.back();
            all = {to, std::min(all.x0, part.x0), std::min(all.y0, part.y0), std::max(all.x1, part.x1), std::max(all.y1, part.y1)};
        } else {
            kept.push_back(part);
        }
        going = true;
    };
    constexpr float kAll = 1.0e9f;
    for (const gfx::detail::Entry &entry : list.entries) {
        if (const auto *to = std::get_if<gfx::detail::TargetEntry>(&entry)) {
            target = to->target;
            going = false;
        } else if (const auto *copy = std::get_if<gfx::detail::CopyEntry>(&entry)) {
            const gfx::Rect &at = copy->dst_rect;
            makes(copy->dst, static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.x + at.w), static_cast<float>(at.y + at.h));
        } else if (target == gfx::kMainTarget) {
            continue;
        } else if (const auto *clear = std::get_if<gfx::detail::ClearEntry>(&entry); clear != nullptr && clear->color) {
            const gfx::LogicalRect at = clear->has_rect ? clear->rect : gfx::LogicalRect{.x = 0.0f, .y = 0.0f, .w = kAll, .h = kAll};
            makes(target, at.x, at.y, at.x + at.w, at.y + at.h);
        } else if (const auto *draw = std::get_if<gfx::detail::Draw2DEntry>(&entry); draw != nullptr && !draw->vertices.empty()) {
            const auto [left, right] = std::ranges::minmax(draw->vertices, {}, &gfx::Vertex2D::x);
            const auto [top, bottom] = std::ranges::minmax(draw->vertices, {}, &gfx::Vertex2D::y);
            makes(target, left.x, top.y, right.x, bottom.y);
        } else if (std::holds_alternative<gfx::detail::MeshEntry>(entry)) {
            makes(target, 0.0f, 0.0f, kAll, kAll);
        }
    }
    return kept;
}

// Whether every picture a list made is made again, all of its part, by the next.
bool MadeAgain(const std::vector<Kept> &before, const std::vector<Kept> &now) {
    return std::ranges::all_of(before, [&](const Kept &made) { return std::ranges::any_of(now, [&](const Kept &part) { return part.Holds(made); }); });
}

void Render(const gfx::DisplayList &list) {
    dc2::presentation::BeforeCanonical();
    gfx::RenderList(list, 1.0f, gfx::RenderOptions{.canonical = true});
}

// The updates go to the card in pieces. The renderer keeps them in one open buffer till the next frame drawn (Kazarov renderer.cpp
// UploadCommands, Submit), so all of a catch-up's would go with its first picture, in one piece no other game on this card can come between.
// Reading a texture back sends what waits and waits for it (RunOneShot): one of our own, a single texel, at every kPieceBytes.
constexpr std::size_t kPieceBytes = 4u << 20;

// LOCAL, lifetime: process. The bytes given since the last piece went, the most one piece of this catch-up had, and the texel read to send one.
struct Pieces {
    std::size_t        bytes = 0, most = 0;
    gfx::TextureHandle texel = gfx::kNullTexture;
};
Pieces g_pieces;

void PieceGone() {
    g_pieces.most = std::max(g_pieces.most, g_pieces.bytes);
    g_pieces.bytes = 0;
}

void SendPiece(std::size_t bytes) {
    g_pieces.bytes += bytes;
    if (g_pieces.bytes < kPieceBytes) {
        return;
    }
    if (g_pieces.texel == gfx::kNullTexture || !gfx::GetTextureInfo(g_pieces.texel)) { // (none yet, or the renderer began again)
        g_pieces.texel = gfx::CreateTexture({.width = 1, .height = 1});
    }
    if (g_pieces.texel != gfx::kNullTexture) {
        std::vector<std::uint8_t> read;
        std::uint32_t             width = 0, height = 0;
        if (gfx::ReadbackTexture(g_pieces.texel, read, width, height)) {
            PieceGone();
        }
    }
}

void ApplyUpdates(const gfx::DisplayList &list) {
    COOP_ZONE("view: an undrawn frame's updates");
    std::size_t count = 0, bytes = 0;
    for (const gfx::detail::Entry &entry : list.entries) {
        if (const auto *texture = std::get_if<gfx::detail::UpdateTextureEntry>(&entry)) {
            gfx::UpdateTextureNow(texture->texture, texture->mip, texture->x, texture->y, texture->w, texture->h, texture->pixels.data());
            bytes += texture->pixels.size();
            ++count;
            SendPiece(texture->pixels.size());
        } else if (const auto *mesh = std::get_if<gfx::detail::UpdateMeshEntry>(&entry)) {
            gfx::UpdateMeshVertices(mesh->mesh, mesh->first, mesh->vertices);
            bytes += mesh->vertices.size() * sizeof(gfx::Vertex3D);
            ++count;
            SendPiece(mesh->vertices.size() * sizeof(gfx::Vertex3D));
        }
    }
    if (count > 0) { // (what waits for the card till the next frame drawn: measure\timeline.py)
        COOP_SAY("undrawn updates " + std::to_string(count) + " bytes " + std::to_string(bytes));
    }
}

// The frame before, its turn come: rendered when it made a picture this one does not, else its updates alone.
void EndUndrawn(const std::vector<Kept> &now) {
    if (!g_undrawn.list) {
        return;
    }
    if (MadeAgain(g_undrawn.kept, now)) {
        ApplyUpdates(*g_undrawn.list);
    } else {
        Render(*g_undrawn.list);
        PieceGone(); // (what waits goes with any frame drawn)
        coop::PaceFrame(true);
    }
    g_undrawn = {};
}

} // namespace
} // namespace coop::ui

void CoopSeamFrameList(std::shared_ptr<const gfx::DisplayList> *list, int read) {
    using namespace coop::ui;
    if (list == nullptr || !*list) {
        return;
    }
    const bool behind = coop::PacedBehind();
    if (behind || g_undrawn.list) {
        std::vector<Kept> kept = KeptBy(**list);
        EndUndrawn(kept);
        if (behind && read == 0) {
            g_undrawn = {std::move(*list), std::move(kept)};
            list->reset();
            return;
        }
    }
    PieceGone();
    if (!behind && g_pieces.most > 0) {
        coop::LogLine("view: caught up: its undrawn frames' updates went to the card in pieces of at most %zu bytes\n", g_pieces.most);
        g_pieces.most = 0;
    }
    coop::PaceFrame(true); // (the game renders it and shows it)
}

void CoopSeamLowEdge(int begins) {
    using namespace coop::ui;
    if (begins == 0) {
        LowEnd();
    } else {
        LowBegin(begins == 2 ? INFINITY : coop::LowFrom(gfx::LogicalHeight()), begins < 3 ? LowSide::kNone : static_cast<LowSide>(begins - 2));
    }
}

// CLockOnModel::Draw, locked on, once it has the corners' places: top_left the first corner's, bottom_right the last one's.
void CoopSeamLockOnCorners(CPreSprite *corners, int *top_left, int *bottom_right) {
    using namespace coop::ui;
    if (!g_lock_draw.on) { // the plain game
        return;
    }
    for (int axis = 0; axis < 2; ++axis) {
        top_left[axis] -= g_lock_draw.step * kCornersStep;
        bottom_right[axis] += g_lock_draw.step * kCornersStep;
    }
    if (g_lock_draw.name != nullptr) { // (two on one monster: each player's corners go on from their own of the tick before)
        gfx::Interp2D own = gfx::CurrentInterp2D();
        own.key = static_cast<gfx::InterpKey>(reinterpret_cast<std::uintptr_t>(g_lock_draw.name));
        gfx::SetInterp2D(own); // (Draw's own scope takes it out again)
        corners->Color(0x80, 0x80, 0x80, g_lock_draw.strength);
    }
    g_lock_draw.shown = LockCorners{true, top_left[0], top_left[1], bottom_right[0] + kCornerSide, bottom_right[1] + kCornerSide,
                                    CornersColour(), g_lock_draw.strength};
}
