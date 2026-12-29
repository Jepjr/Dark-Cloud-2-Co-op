// georama.cpp: a builder's own Georama editor on its copy's screen, and its own parts menu (players georama_own.hpp). Jep, 2026-12-19.
// The game's own editor and menu, drawn by the game's own draws: nothing of the layer's is drawn here.
// The parts menu (s9-georama-parts-menu; DC1's coop_georama_own.cpp ApplyPartsPoke, DCO-115, DCO-123): it opens, runs and is drawn on its
// builder's copy alone, as a walker's own menu is (menu.cpp), and the town walks on. What it does to the world (parts made and scrapped,
// the materials, what its open tells) and the part it takes are the player's acts, which every copy's step runs on one tick.
#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/builder_tools.hpp"
#include "coop/players/builder_view.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// How a part's model stands.
struct Stand {
    std::array<float, 4> at{}, turned{}, scale{};
};
// LOCAL, lifetime: floor. The town's own model this copy's own parts menu shows (the game's menu shows the part itself: it moves, turns
// and scales it): how it stands in the world, and how the menu has it. In the menu's parts it has the menu's, else the world's.
struct PartsShown {
    CMapParts *part = nullptr;
    int        map = -1; // the town it is of (a town's models go with it)
    Stand      world;
    Stand      menu;
};
PartsShown g_parts_shown;

Stand StandOf(CMapParts &part) {
    Stand stand;
    part.GetPosition(stand.at.data());
    part.GetRotation(stand.turned.data());
    part.GetScale(stand.scale.data());
    return stand;
}

void PutStand(CMapParts &part, Stand stand) {
    part.SetScale(stand.scale.data());
    part.SetRotation(stand.turned.data());
    part.SetPosition(stand.at.data());
}

CMapParts *ShownHere() {
    return g_parts_shown.map == GetMainMapNo() ? g_parts_shown.part : nullptr;
}

// What a player was told of the town's requests and conditions and of the floors' geostones.
struct Told {
    std::vector<bool>              requests;
    std::vector<bool>              conditions;
    std::vector<std::vector<bool>> floors; // a dungeon's
    bool                           told = false;
};
// LOCAL, lifetime: tick (the menu's open sets and takes it inside one call). ... before the open now running told it.
Told g_told;

Told ToldNow(int town) {
    Told       now;
    CSaveData *save = GetSaveData();
    if (CEditData *edit = save->GetEditData(town); edit != nullptr) {
        for (const s8 open : edit->analyze.data_open) {
            now.requests.push_back(open != 0);
        }
        for (const s8 open : edit->analyze.condition_open) {
            now.conditions.push_back(open != 0);
        }
    }
    now.told = save->GetBitFlag(0x21) != 0; // (the game's literal: MakeDownLoadAnaunce)
    for (int dungeon = 0; save->save_dungeon.GetFloorInfoPtr(dungeon, 0) != nullptr; ++dungeon) {
        now.floors.emplace_back();
        for (int no = 0; const DNG_FLOOR_SAVE *floor = save->save_dungeon.GetFloorInfoPtr(dungeon, no); ++no) {
            now.floors.back().push_back((floor->flag & DNG_FLOOR_FLAG_GEOSTONE_READ) != 0);
        }
    }
    return now;
}

// The places newly told of, kGeoBits an act. With no room for one (AskAct says so) the world is told at the next open.
void AskTold(PlayerNo owner, GeoStone which, int of, const std::vector<bool> &before, const std::vector<bool> &now) {
    for (std::size_t from = 0, group = 0; from < now.size(); from += kGeoBits, ++group) {
        int bits = 0;
        for (std::size_t at = from; at < std::min(from + kGeoBits, now.size()); ++at) {
            bits |= now[at] && !(at < before.size() && before[at]) ? 1 << (at - from) : 0;
        }
        if (bits != 0) {
            AskAct(owner, PlayerAct{ActKind::kGeoStone, ActPlace{ActPlaceKind::kNone, static_cast<int>(which) + 4 * static_cast<int>(group), 0},
                                    ActPlace{ActPlaceKind::kNone, of, 0}, ActPlace{ActPlaceKind::kNone, bits / 256, 0}, bits % 256});
        }
    }
}

// A number to 14999 in an act's two slots.
ActPlace Low(int number, int hero = 0) {
    return ActPlace{ActPlaceKind::kNone, number % 100, hero};
}
ActPlace High(int number) {
    return ActPlace{ActPlaceKind::kNone, number / 100, 0};
}

} // namespace

void PartsShownIn() {
    if (CMapParts *part = ShownHere(); part != nullptr) {
        g_parts_shown.world = StandOf(*part);
        PutStand(*part, g_parts_shown.menu);
    }
}

void PartsShownOut() {
    if (CMapParts *part = ShownHere(); part != nullptr) {
        g_parts_shown.menu = StandOf(*part);
        PutStand(*part, g_parts_shown.world);
    }
}

void PartsShownEnd() {
    g_parts_shown = PartsShown{};
}

void ResetPartsShown(PlayerNo) {
    PartsShownEnd();
}

PlayerAct PartsAnswer(bool closed) {
    if (!closed) {
        return PlayerAct{ActKind::kPartsAnswer, {}, {}, ActPlace{ActPlaceKind::kNone, MENU_END_NONE, 0}, kPartNone};
    }
    const int *const result = MenuArg.result;
    if (MenuArg.end_code == EDIT_MODE_PAINT) {
        const auto colour = [](int value) {
            const int of = std::clamp(value, 0, 255);
            return ActPlace{ActPlaceKind::kNone, of % kActColour, of / kActColour};
        };
        int paint = 0;
        while (paint < kPartNone && GetPenkiItemNo(paint) != result[3]) {
            paint = GetPenkiItemNo(paint) < 0 ? kPartNone : paint + 1;
        }
        return PlayerAct{ActKind::kPartsPaint, colour(result[0]), colour(result[1]), colour(result[2]), paint};
    }
    const bool place = MenuArg.end_code == EDIT_MODE_PLACE && result[0] >= 0 && result[0] < kPartNone;
    const int  count = place ? std::clamp<int>(result[1], 0, 9999) : 0;
    return PlayerAct{ActKind::kPartsAnswer, Low(count), High(count), ActPlace{ActPlaceKind::kNone, std::clamp<int>(MenuArg.end_code, 0, 99), 0},
                     place ? static_cast<int>(result[0]) : kPartNone};
}

} // namespace coop

using namespace coop;

namespace coop {
namespace {

// LOCAL, lifetime: tick. The hands the town's last draw on this copy drew (HandsDrawn): a copy's own picture.
std::vector<HandDrawn> g_hands;

struct ToolPaint { // a material of a player's tool: as the game has it, and in that player's colour
    mgMaterial *at = nullptr;
    mgMaterial  plain{}, own{};
};
// LOCAL, lifetime: process (made again at each town's start, by CoopSeamEditCursor). Where the game keeps its tools' models, each player's own
// of them and the block those lie in; and where it keeps its pointer, the cone, which no step touches.
struct EditCursors {
    BuilderTools                                    tools;
    std::array<std::vector<ToolPaint>, kMaxPlayers> paints; // (each player's, by row: all but its brush's bristles)
    mgCMemory    memory;
    int          quadwords = 0; // (the block's; 0: none yet)
    void        *cone = nullptr;
};
EditCursors   g_cursors;
constexpr int kToolQuadwords = 0x800 * kMaxPlayers; // (three models are 1134 for each further player)

// LOCAL, lifetime: tick. For the step pass of a builder: its tools in, and, when this copy's screen is not its own, the bytes of the town's
// message window put by.
struct LooksAside {
    std::optional<ToolsIn>                    tools;
    bool                                      by = false;
    ClsMes                                   *window = nullptr;
    std::array<unsigned char, sizeof(ClsMes)> words{};
};
LooksAside g_aside;

template <class Of> Of ToolNow(std::size_t which) {
    Of tool{};
    if (g_cursors.tools.at[which] != nullptr) {
        std::memcpy(&tool, g_cursors.tools.at[which], sizeof tool);
    }
    return tool;
}

// The pictures on the tools in each player's colour, in a table of view's own, never in the game's pool, whose order is the
// state's on every copy (ui_native.cpp PlayerFrame): each made once, for every town's tools are the same file's.
struct ToolPictures {
    static constexpr int kSlots = 32 * kMaxPlayers, kBlocks = 256; // (each in the game's own block's number, by which a draw is put in order)
    struct One {
        std::vector<u_long128> pixels;
        mgCTexture            *texture = nullptr;
    };
    mgCMemory                  memory;
    mgCTextureManager          manager;
    std::map<std::string, One> made;
};
std::unique_ptr<ToolPictures> g_tool_pictures; // LOCAL, lifetime: process. Made at the first town.

ToolPictures &Pictures() {
    if (g_tool_pictures == nullptr) {
        g_tool_pictures = std::make_unique<ToolPictures>();
        constexpr std::size_t bytes = ToolPictures::kBlocks * sizeof(mgCTextureBlock) +
                                      ToolPictures::kSlots * (sizeof(mgCTexture) + sizeof(mgTEXTURE_HASH) + sizeof(mgCTexture *) + sizeof(mgTEXTURE_HASH *)) + 1024;
        constexpr std::size_t quadwords = (bytes + sizeof(u_long128) - 1) / sizeof(u_long128);
        g_tool_pictures->memory.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&g_tool_pictures->memory, quadwords * sizeof(u_long128))),
                                            static_cast<int>(quadwords));
        g_tool_pictures->manager.SetTableBuffer(ToolPictures::kSlots, ToolPictures::kBlocks, &g_tool_pictures->memory);
        g_tool_pictures->manager.Initialize(0, -1);
    }
    return *g_tool_pictures;
}

// The picture with its coloured texels in the player's colour (ToolColourOf). One this cannot read (said) stays as it is.
mgCTexture *PictureOf(PlayerNo player, mgCTexture *game, const std::string &name) {
    if (game == nullptr || game->image[0] == nullptr || game->bpp != 32 || game->block < 0 || game->block >= ToolPictures::kBlocks) {
        LogLine("view: georama: the tool picture %s stays as it is (bpp %d)\n", name.c_str(), game != nullptr ? static_cast<int>(game->bpp) : -1);
        return game;
    }
    ToolPictures::One &one = Pictures().made[name];
    if (one.texture != nullptr) {
        return one.texture;
    }
    const std::size_t bytes = static_cast<std::size_t>(game->width) * static_cast<std::size_t>(game->height) * 4;
    one.pixels.assign((bytes + sizeof(u_long128) - 1) / sizeof(u_long128), u_long128{});
    std::memcpy(static_cast<void *>(one.pixels.data()), game->image[0], bytes);
    auto *const texels = reinterpret_cast<unsigned char *>(one.pixels.data());
    const auto  colour = [&](std::size_t at) {
        return ToolColour{static_cast<float>(texels[at]), static_cast<float>(texels[at + 1]), static_cast<float>(texels[at + 2])};
    };
    float brightest = 0.0f;
    for (std::size_t at = 0; at < bytes; at += 4) {
        brightest = IsColoured(colour(at)) ? std::max(brightest, Strongest(colour(at))) : brightest;
    }
    for (std::size_t at = 0; at < bytes; at += 4) {
        const ToolColour own = ToolColourOf(colour(at), brightest, PlayerColour(player));
        texels[at] = static_cast<unsigned char>(own.r + 0.5f);
        texels[at + 1] = static_cast<unsigned char>(own.g + 0.5f);
        texels[at + 2] = static_cast<unsigned char>(own.b + 0.5f);
    }
    std::string entered = "coop_" + name;
    u_long128  *images[MG_TEXTURE_LEVEL_MAX] = {one.pixels.data()};
    one.texture = Pictures().manager.EnterTexture(game->block, entered.data(), images, game->width, game->height, 32, nullptr, game->tex1_bits, 0);
    if (one.texture == nullptr) {
        return game;
    }
    one.texture->clamp_bits = game->clamp_bits;
    return one.texture;
}

// A player's tools, each material as it is and in its colour. The brush's bristles (its coloured part and what hangs on it) show the paint.
void PaintsOf(PlayerNo player) {
    std::vector<ToolPaint> &paints = g_cursors.paints[static_cast<std::size_t>(player.row())];
    const ToolSet          &own = g_cursors.tools.own[static_cast<std::size_t>(player.row())];
    paints.clear();
    for (std::size_t which = 1; which < kToolPointers; ++which) {
        mgCFrame *const root = own[which] != nullptr ? static_cast<CCharacter2 *>(own[which])->GetFrame() : nullptr;
        for (int at = 0; root != nullptr && root->frame_list != nullptr && at < root->frame_num; ++at) {
            mgCFrame *const frame = root->frame_list[at];
            bool            bristles = false;
            for (const mgCFrame *up = frame; up != nullptr; up = up->parent) {
                bristles = bristles || up == own[0];
            }
            if (frame == nullptr || frame->visual == nullptr || bristles) {
                continue;
            }
            mgMaterial *const materials = frame->visual->GetpMaterial();
            for (int no = 0; materials != nullptr && no < frame->visual->GetMaterialNum(); ++no) {
                ToolPaint paint{&materials[no], materials[no], materials[no]};
                const ToolColour flat{materials[no].diffuse[0], materials[no].diffuse[1], materials[no].diffuse[2]};
                const ToolColour tinted = ToolColourOf(flat, Strongest(flat), PlayerColour(player));
                if (IsColoured(flat)) { // (at the strength it had: a material's light is 128 as painted)
                    const float strength = Strongest(flat) / 255.0f;
                    paint.own.diffuse[0] = tinted.r * strength;
                    paint.own.diffuse[1] = tinted.g * strength;
                    paint.own.diffuse[2] = tinted.b * strength;
                }
                if (materials[no].texture != nullptr) {
                    paint.own.texture = PictureOf(player, materials[no].texture,
                                                  std::to_string(which) + "_" + std::to_string(at) + "_" + std::to_string(no) + "_" + std::to_string(player.number()));
                }
                if (player.row() == 0) {
                    LogLine("view: georama: tool %d part %d material %d: %.0f %.0f %.0f, picture %dx%d\n", static_cast<int>(which), at, no, flat.r, flat.g, flat.b,
                            materials[no].texture != nullptr ? static_cast<int>(materials[no].texture->width) : 0,
                            materials[no].texture != nullptr ? static_cast<int>(materials[no].texture->height) : 0);
                }
                paints.push_back(paint);
            }
        }
    }
}

// The player's tools in its colour, or as the game has them: a draw records what the materials hold as it is made.
void Tint(PlayerNo player, bool own) {
    for (const ToolPaint &paint : g_cursors.paints[static_cast<std::size_t>(player.row())]) {
        *paint.at = own ? paint.own : paint.plain;
    }
}

// The town's start, the game's own tools loaded: the first player has those, each other one a copy by the game's own Copy, its brush's coloured part
// found as LoadEditCursor finds it. No room (said): that player has the game's own too.
void MakeTools() {
    ToolSet game{};
    for (std::size_t which = 0; which < kToolPointers; ++which) {
        game[which] = ToolNow<void *>(which);
    }
    if (g_cursors.quadwords == 0) {
        g_cursors.memory.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&g_cursors.memory, static_cast<std::size_t>(kToolQuadwords) * sizeof(u_long128))),
                                     kToolQuadwords);
        g_cursors.quadwords = kToolQuadwords;
    }
    g_cursors.memory.stReset();
    bool all = true;
    for (const PlayerNo player : AllPlayers()) {
        ToolSet &own = g_cursors.tools.own[static_cast<std::size_t>(player.row())];
        own = game;
        for (std::size_t which = 1; which < kToolPointers && player.row() > 0; ++which) {
            auto *const model = static_cast<CCharacter2 *>(game[which]);
            if (model == nullptr || model->GetFrame() == nullptr) {
                continue;
            }
            auto *const copy = dc2::memory::NewObject<CCharacter2>(g_cursors.memory);
            if (copy == nullptr || !model->Copy(*copy, &g_cursors.memory)) {
                all = false;
                continue;
            }
            own[which] = copy;
            if (which == 1 && game[0] != nullptr) {
                char part[] = "hake_1"; // (the game's literal: LoadEditCursor)
                own[0] = copy->GetFrame()->SearchFrame(part);
            }
        }
    }
    for (const PlayerNo player : AllPlayers()) {
        PaintsOf(player);
    }
    LogLine("view: georama: tools for %d players%s (%d of %d quadwords)\n", kMaxPlayers, all ? "" : ", NOT all: no room or no copy", g_cursors.memory.stGetUsed(),
            kToolQuadwords);
}

// The game's own draw of the cursor of the player whose view pass this is: the cone, the tool or none, its brush in the colour of its paint.
void DrawCursorOf(PlayerNo player, CScene *scene) {
    if (const unsigned char *const paint = swap::NamedValue(player, "PaintColor"); paint != nullptr) {
        if (auto *const brush = ToolNow<mgCFrame *>(0); brush != nullptr && brush->attr != nullptr) {
            float colour[4]{};
            std::memcpy(colour, paint, sizeof colour);
            const BrushLight light = BrushLightOf(colour);
            std::copy(std::begin(light.rgb), std::end(light.rgb), brush->attr->color);
        }
    }
    if (scene != nullptr) {
        DrawEditCursor(scene);
    }
}

// In a view pass of the builder's: the game's own draw of its part in hand at its cursor, with its editor in.
void DrawHandBeside(PlayerNo builder) {
    const Hand hand = HandOf(builder);
    if (hand.part < 0) {
        return;
    }
    const EditorIn in(builder);
    DrawEditCursorParts(GetMainScene());
    if (HandOf(builder).pulse == hand.pulse) {
        return; // (the game drew none: its part is being put down, or its cursor takes parts up)
    }
    g_hands.push_back(HandDrawn{builder, hand.part, hand.at[0], hand.at[2], false});
}

} // namespace

// The game's editor has one brush, one shovel, one hammer and one window for its words, and steps, moves, colours and opens them as it builds:
// another builder's step left them on this copy's screen (its paint on your brush, its dig in your shovel, twice the speed, "cannot be put
// here" for a put that was not yours). Each builder's tools are its own, on every copy: the game's lines never find them missing, for some do more
// than draw (StartEditModeFromMenu keeps the paint picked only where there is a brush). The window is the drawn player's.
void BuilderLooksIn(PlayerNo player) {
    if (g_aside.tools) {
        return;
    }
    g_aside.tools.emplace(g_cursors.tools, player);
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view || *view == player) {
        return;
    }
    // (the paint's splash is made at the brush, which the builder's own screen put at its cursor as it drew it)
    if (const unsigned char *const at = swap::NamedValue(player, "eCurNowPos"); at != nullptr) {
        if (auto *const brush = ToolNow<CCharacter2 *>(1); brush != nullptr) {
            float place[4]{};
            std::memcpy(place, at, sizeof place);
            brush->SetPosition(place);
        }
    }
    g_aside.by = true;
    CScene *const scene = GetMainScene();
    g_aside.window = scene != nullptr ? scene->GetMessage(1) : nullptr; // (the game's literal: OpenSystemMes)
    if (g_aside.window != nullptr) {
        std::memcpy(g_aside.words.data(), static_cast<const void *>(g_aside.window), g_aside.words.size());
    }
}

void BuilderLooksOut() {
    if (g_aside.by && g_aside.window != nullptr) {
        std::memcpy(static_cast<void *>(g_aside.window), g_aside.words.data(), g_aside.words.size());
    }
    g_aside.by = false;
    g_aside.tools.reset();
}

const std::vector<HandDrawn> &HandsDrawn() {
    return g_hands;
}

} // namespace coop

void CoopSeamEditCursor(int which, void *at, int size) {
    if (which >= 0 && which < static_cast<int>(kToolPointers) && size == static_cast<int>(sizeof(void *))) {
        g_cursors.tools.at[static_cast<std::size_t>(which)] = at;
        if (which + 1 == static_cast<int>(kToolPointers)) { // (the last of them)
            MakeTools();
        }
    } else if (which == 4 && size == static_cast<int>(sizeof(void *))) {
        g_cursors.cone = at;
    }
}

int CoopSeamPlaceEffectsKept() {
    return g_aside.by ? 1 : 0;
}

// EditLoop's draw, after its own part in hand (the drawn player's, when it builds): every other builder's part in hand in this town, at
// its cursor, by the game's own DrawEditCursorParts in a view pass of that builder's (DCO-374/641, DC1's DrawOneHand). A scene shows
// what the game shows: none while the town's control is not the player's.
void CoopSeamTownEditHands(CScene *scene) {
    if (!OwnEditors() || PortTownControlMode != EDIT_CONTROL_PLAYER || scene == nullptr) {
        return;
    }
    const std::optional<PlayerNo> view = ViewPlayer();
    if (view && IsEditMode() != 0) {
        if (const Hand own = HandOf(*view); own.part >= 0) {
            g_hands.push_back(HandDrawn{*view, own.part, own.at[0], own.at[2], true});
        }
    }
    if (IsEditMode() == 0 && AnyoneBuilds()) {
        EditPEffectStep(); // (the game steps the sparkles with its editor open alone: a walker's copy kept each one as it began, to go off later)
    }
    for (PlayerNo player : AllPlayers()) {
        if (player != view && Builds(player)) {
            BesideViewPass(player, DrawHandBeside);
        }
    }
}

// EditDrawCore, on a builder's screen (its view pass; its own editor in): the walk's own draw of the shadows and the bodies, for the walkers and the
// townsfolk (DC1's CoopGeoramaDrawWalker, CoopGeoramaDrawVillagers). The town steps them for every copy; the game only leaves them out of the
// mode's picture. A townsperson is not drawn past 800 from the camera (scenevillager.cpp StepVillager), and the editor's stands 850 away as it
// opens: for this draw they have no such distance, as the game has it for a character of SCENE_CHARA_NO_DIST.
void CoopSeamTownBodiesSeen(void (*draw)(mgCTextureManager *, mgCTexture *&, CCharacter2 *&), mgCTextureManager *tex_manager, mgCTexture *&screen, CCharacter2 *&chara) {
    const std::optional<PlayerNo> view = ViewPassPlayer();
    CScene *const                 scene = GetMainScene();
    if (!view || scene == nullptr || IsEditMode() == 0 || !Builds(*view)) {
        return;
    }
    const BuilderSees sees = SeenByBuilder(*view, InPlace, Builds);
    if (!sees.people) {
        return;
    }
    std::vector<std::pair<CCharacter2 *, float>> far;
    for (int slot = 0; slot < static_cast<int>(std::size(scene->chara)); ++slot) {
        if (CCharacter2 *const one = scene->GetCharacter(slot); one != nullptr && one->GetFarDist() > 0.0f) {
            far.emplace_back(one, one->GetFarDist());
            one->SetFarDist(-1.0f);
        }
    }
    BodiesInView(sees.walker, [&] { draw(tex_manager, screen, chara); });
    for (const auto &[one, dist] : far) {
        one->SetFarDist(dist);
    }
}

// EditDrawCore, on a builder's screen, before the game's draw of its own cursor: the cursor of every other builder here, by the game's own
// DrawEditCursor in a view pass of that builder's: its cone, or the tool it works with, in that builder's motion and paint (geo-tools-seen; DC1's rule:
// builders' screens only). Each cone is in its player's colour on every screen (mockup georama-pointer), by the light on the model, and each tool, by its
// materials (Tint), but for the brush's bristles, which show the paint. The drawn player's stay so for the game's draw that follows. Alone: the game's own.
void CoopSeamTownEditPointers(CScene *scene) {
    const std::optional<PlayerNo> view = ViewPassPlayer();
    mgCFrame                     *cone = nullptr;
    if (g_cursors.cone != nullptr) {
        std::memcpy(&cone, g_cursors.cone, sizeof cone);
    }
    if (!view || scene == nullptr || cone == nullptr || IsEditMode() == 0) {
        return;
    }
    const bool company = NotAlone(*view);
    const auto light = [&](PlayerNo player) {
        const ConeLight of = PointerLight(player, company);
        mgCFrameAttr    attr;
        std::copy(std::begin(of.rgb), std::end(of.rgb), attr.color);
        attr.color[3] = 128.0f; // (the game's: LoadEditCursor)
        cone->SetAttrParam(attr, 1, MG_FRAME_ATTR_COLOR);
    };
    const CursorsSeen seen = SeenCursors(*view, InPlace, Builds, EditorOpen);
    for (const PlayerNo player : AllPlayers()) {
        if (seen.shown[player.row()]) {
            light(player);
            BesideViewPass(player, [&](PlayerNo builder) {
                const EditorIn in(builder);
                const ToolsIn  tools(g_cursors.tools, builder);
                Tint(builder, company);
                DrawCursorOf(builder, scene);
                Tint(builder, false);
            });
        }
    }
    light(*view);
    DrawCursorOf(*view, nullptr);
    Tint(*view, company); // (off again as the draw ends: CoopSeamTownEditDraw)
}

// EditLoop's draw of the town (EditDraw's call, in a function): while the player this copy draws builds, with its editor in (its
// mode, edit camera, cursor, part in hand), as a view pass: under the write guard. A scene is drawn as the world has it.
void CoopSeamTownEditDraw(void (*draw)()) {
    GameFramePartMark(GameFramePart::kMenus);
    g_hands.clear();
    const std::optional<PlayerNo> view = ViewPlayer();
    if (view && EventViewIn(*view)) { // (its own talk: the event's camera, windows and screen)
        draw();
        EventViewOut();
        GameFramePartMark(GameFramePart::kDraw);
        return;
    }
    if (!view || !Builds(*view) || PortTownControlMode != EDIT_CONTROL_PLAYER || !MemberViewEnter(*view)) {
        if (view) {
            CatchWindowIn(*view); // (the fish it holds up: its words are its own)
        }
        draw();
        CatchWindowOut();
        GameFramePartMark(GameFramePart::kDraw);
        return;
    }
    {
        const BuilderPass in(view, true);
        const ToolsIn     tools(g_cursors.tools, *view);
        DrawBuilderProjection(*view);
        draw();
        Tint(*view, false);
    }
    MemberViewLeave(*view);
    GameFramePartMark(GameFramePart::kDraw);
}

// EditLoop's wait before the parts menu, each builder's in its pass. A builder's menu is its own (OwnPartsMenu): its record is in the menu
// on every copy, and the copy that draws it opens the game's menu there, as a walker's own menu opens (menu.cpp). The game's one menu (a
// lone member): until one's opens, a second builder's waits; it holds the town on every copy, as the game's
// does, so a player's own menu open here ends first, by the game's own exit (as a hero change ends it). On a tick a player's pad asks a
// menu none opens: that menu opens on its copy alone.
void CoopSeamTownEditPreMenu(void (*pre)(int &, int &), int &open_menu, int &menu_mode) {
    if (!OwnEditors()) {
        pre(open_menu, menu_mode);
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (TickRow(player).asked_menu) {
            return;
        }
    }
    int open = 0, mode = menu_mode;
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            if (open != 0) {
                return;
            }
            const BuilderPass in(player);
            pre(open, mode);
            if (open != 0 && player && OwnPartsMenu(*player)) {
                PortTownLoopMode = EDIT_LOOP_EDIT_MENU; // (its record's, at this pass's end)
                open = 0;
            } else if (open != 0 && player) {
                TakePartsMenu();
            }
        },
        Builds);
    if (open != 0) {
        ShutOwnMenu([] { MenuMainExit(); });
        open_menu = open;
        menu_mode = mode;
    } else if (open_menu == 0 && OpenPartsMenu()) {
        open_menu = 1;
        menu_mode = EDIT_LOOP_EDIT_MENU;
    }
}

// The parts menu's writes of the world, in a builder's own menu (ActOwner): each is told as it is made, as the player's act, and stays the
// menu's view on this copy until every copy's step has run it (acts_view.cpp). In the game's one menu they are the world's at once.
void CoopSeamPartsMade(int part, int count) {
    if (const std::optional<PlayerNo> owner = ActOwner(); owner && part >= 0 && part <= 255) {
        const int many = std::min(count < 0 ? -count : count, 9999);
        AskAct(*owner, PlayerAct{ActKind::kParts, Low(many), High(many), ActPlace{ActPlaceKind::kNone, count < 0 ? 1 : 0, 0}, part});
    }
}

void CoopSeamPartsPaid(int item_no, int count, int back) {
    if (const std::optional<PlayerNo> owner = ActOwner(); owner && item_no > 0 && count > 0) {
        AskAct(*owner, PlayerAct{ActKind::kPay, Low(item_no, back), High(item_no), ActPlace{ActPlaceKind::kNone, count / 256, 0}, count % 256});
    }
}

void CoopSeamPartsTold(int town, int done) {
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    if (done == 0) {
        g_told = ToldNow(town);
        return;
    }
    const Told before = std::exchange(g_told, Told{}), now = ToldNow(town);
    AskTold(*owner, GeoStone::kRequest, town, before.requests, now.requests);
    AskTold(*owner, GeoStone::kCondition, town, before.conditions, now.conditions);
    AskTold(*owner, GeoStone::kTold, town, {before.told}, {now.told});
    for (std::size_t dungeon = 0; dungeon < now.floors.size() && dungeon < before.floors.size(); ++dungeon) {
        AskTold(*owner, GeoStone::kFloor, static_cast<int>(dungeon), before.floors[dungeon], now.floors[dungeon]);
    }
}

// The menu turns to another part's model: the one it had stands in the world again, and how this one stands is kept.
void CoopSeamPartsShown(CMapParts *part) {
    if (!MenuOwner()) {
        return;
    }
    if (CMapParts *had = ShownHere(); had != nullptr) {
        PutStand(*had, g_parts_shown.world);
    }
    PartsShownEnd();
    if (part != nullptr) {
        g_parts_shown.part = part;
        g_parts_shown.map = GetMainMapNo();
        g_parts_shown.world = g_parts_shown.menu = StandOf(*part);
    }
}

// The menu's list of the parts held: what the other builders have in hand is theirs.
int CoopSeamPartsNoneLeft(int part, int owned) {
    const std::optional<PlayerNo> player = PassingPlayer();
    return OwnEditors() && player && owned > 0 && owned <= PartsInHandBeside(*player, part) ? 1 : 0;
}

void CoopSeamPartsLeft(int part, int &count) {
    if (const std::optional<PlayerNo> player = PassingPlayer(); OwnEditors() && player) {
        count -= PartsInHandBeside(*player, part);
    }
}
