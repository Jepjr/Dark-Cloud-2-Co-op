// georama.cpp: a builder's own Georama editor on its copy's screen, and its own parts menu (players georama_own.hpp). Jep, 2026-12-19.
// The game's own editor and menu, drawn by the game's own draws: nothing of the layer's is drawn here.
// The parts menu (s9-georama-parts-menu; DC1's coop_georama_own.cpp ApplyPartsPoke, DCO-115, DCO-123): it opens, runs and is drawn on its
// builder's copy alone, as a walker's own menu is (menu.cpp), and the town walks on. What it does to the world (parts made and scrapped,
// the materials, what its open tells) and the part it takes are the player's acts, which every copy's step runs on one tick.
#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include "coop/players/bodies.hpp"
#include "coop/players/builder_view.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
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

// LOCAL, lifetime: process. Where the game keeps its cursor models: a brush's colour, the brush, the shovel, the pick (CoopSeamEditCursor).
// ... and its pointer, the cone, which no step touches.
struct EditCursors {
    std::array<void *, 4> at{};
    void                 *cone = nullptr;
};
EditCursors g_cursors;

// LOCAL, lifetime: tick. What this copy's screen shows, put by for the step pass of a builder it does not draw: the cursor models, which that
// pass finds missing, as the game allows for each, and the bytes of the town's message window.
struct LooksAside {
    bool                                            by = false;
    std::array<void *, 4>                           cursors{};
    ClsMes                                         *window = nullptr;
    std::array<unsigned char, sizeof(ClsMes)>       words{};
};
LooksAside g_aside;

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

// The game's editor has one brush, one shovel, one pick and one window for its words, and steps, moves, colours and opens them as it builds:
// another builder's step left them on this copy's screen (its paint on your brush, its dig in your shovel, twice the speed, "cannot be put
// here" for a put that was not yours). They are the drawn player's. (The brush's splash is made at the brush, so another's is not shown.)
void BuilderLooksIn(PlayerNo player) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (g_aside.by || !view || *view == player) {
        return;
    }
    g_aside.by = true;
    for (std::size_t which = 0; which < g_cursors.at.size(); ++which) {
        if (void *const at = g_cursors.at[which]; at != nullptr) {
            void *const none = nullptr;
            std::memcpy(&g_aside.cursors[which], at, sizeof none);
            std::memcpy(at, &none, sizeof none);
        }
    }
    CScene *const scene = GetMainScene();
    g_aside.window = scene != nullptr ? scene->GetMessage(1) : nullptr; // (the game's literal: OpenSystemMes)
    if (g_aside.window != nullptr) {
        std::memcpy(g_aside.words.data(), static_cast<const void *>(g_aside.window), g_aside.words.size());
    }
}

void BuilderLooksOut() {
    if (!g_aside.by) {
        return;
    }
    g_aside.by = false;
    for (std::size_t which = 0; which < g_cursors.at.size(); ++which) {
        if (void *const at = g_cursors.at[which]; at != nullptr) {
            std::memcpy(at, &g_aside.cursors[which], sizeof(void *));
        }
    }
    if (g_aside.window != nullptr) {
        std::memcpy(static_cast<void *>(g_aside.window), g_aside.words.data(), g_aside.words.size());
    }
}

const std::vector<HandDrawn> &HandsDrawn() {
    return g_hands;
}

} // namespace coop

void CoopSeamEditCursor(int which, void *at, int size) {
    if (which >= 0 && which < static_cast<int>(g_cursors.at.size()) && size == static_cast<int>(sizeof(void *))) {
        g_cursors.at[static_cast<std::size_t>(which)] = at;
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

// EditDrawCore, on a builder's screen, before the game's draw of its own cursor: the pointer of every other builder here whose hands are empty, the
// game's cone by the game's own DrawEditCursor in a view pass of that builder's (mockup georama-pointer; DC1's rule: builders' screens only). Each
// pointer is in its player's colour on every screen, by the light on the model; the drawn player's stays on it, for the game's draw that follows.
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
    const PointersSeen seen = SeenPointers(*view, InPlace, Builds, Points);
    for (const PlayerNo player : AllPlayers()) {
        if (seen.shown[player.row()]) {
            light(player);
            BesideViewPass(player, [&](PlayerNo builder) {
                const EditorIn in(builder);
                DrawEditCursor(scene);
            });
        }
    }
    light(*view);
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
        DrawBuilderProjection(*view);
        draw();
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
