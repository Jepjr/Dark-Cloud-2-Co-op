// georama_own.cpp: each player's own Georama editor (georama_own.hpp). Jep, 2026-12-19.
// DC1's answer, followed: src/coop/coop_georama_own.cpp:130-287, each builder's cursor, camera, focus and menu saved and loaded around
// its step. Here the swap set does that for every static of the editor; this file adds what DC2 keeps outside the editor: the town's
// loop mode (editloop.cpp, which the walk reads: DC1's game kept the two apart), the scene's active camera and the map's focused part.
// Nothing of a rule is here: the game's own editor runs for each builder, once a tick, in its pass.
#include "coop/players/georama_own.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <type_traits>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/back_to_build.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/parts_held.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

static_assert(EDIT_PLACE_ANIME_MAX == kPlaceAnimes); // (place_anime.hpp)
constexpr int kEditCamera = 3; // (the game's number of it: editloop.cpp, AssignCamera(3, EditCamera))

// PER_ACTOR, lifetime: floor. The passing player's editor, where the game keeps it outside editmode.cpp (the swap line "georama
// builder"; all zeros: it walks). The same on every copy: written in the step's passes alone.
struct Builder {
    int mode = 0;          // the loop mode it builds in (EDIT_LOOP_EDIT, EDIT_LOOP_EDIT_PRE_MENU, EDIT_LOOP_EDIT_MENU); 0: it walks
    int before_camera = 0; // the scene's camera before, as its editor has it
    int focus = 0;         // the placed part its editor shows flashing (CEditMap::focus_parts)
    int map = 0;           // the town it builds
    int menu = 0;          // its parts menu is the one the town opens or has open
    int locked = 0;        // the wait for the event after its build locked its control (EditModeChg)
    PartInHand hand;       // the part it has in hand, and since when (parts_held.hpp)
    EditorNote kept;       // its editor before it met its friends, to be opened again so by the town's next turn (AskEditorBack)
    int        asked = 0;  // ... non-zero: it is asked
};
static_assert(std::is_trivially_copyable_v<Builder>);
Builder g_builder;

// LOCAL, lifetime: floor. The projection each builder's editor set in its last step, for a draw of it (a copy's own: the world's is
// put back after the step, and the camera item's zoom is in it); 0: none yet.
struct BuilderViews {
    float projection[kMaxPlayers]{};
};
BuilderViews g_builder_views;

// LOCAL, lifetime: process (EditLoop hands it each frame). The game's own run of the parts menu's answer (TownEditMenuClose).
void (*g_parts_answer)() = nullptr;
// LOCAL, lifetime: process (EditLoop hands it each frame). The game's own end of the mode, once the walk is back: the town saved, what the
// build changed compared, its event asked (TownEditEnd). For a builder who leaves with the mode open (LeaveEditor).
void (*g_mode_end)(int &) = nullptr;

// CONST: the place of a game's own array, handed in by EditLoop each frame, the same on every copy of a build. What it holds is the game's, in the state as
// its other statics are: the town's requests as they were met when the build under way began (beforeAnalyze: KeepEditAnalyze writes it, the mode's end compares it).
int          *g_met_before = nullptr;
constexpr int kRequests = 16; // (editloop.cpp's own count of them)

// CONST: the view's, handed in at the copy's start (ViewStart) and the same on every copy of a build; nothing before it.
BuilderLooks g_looks;

Builder BuilderOf(PlayerNo player) {
    Builder builder;
    if (const unsigned char *at = swap::ValueAt(player, &g_builder); at != nullptr) {
        std::memcpy(&builder, at, sizeof builder);
    }
    return builder;
}

bool InEditor(int loop_mode) {
    return loop_mode == EDIT_LOOP_EDIT || loop_mode == EDIT_LOOP_EDIT_PRE_MENU || loop_mode == EDIT_LOOP_EDIT_MENU;
}

// An editor's static of the passing player's (a line of the swap set), or nullptr.
int *EditorInt(PlayerNo player, const char *name) {
    return reinterpret_cast<int *>(swap::LiveNamed(player, name));
}

// The free ones of a part: those held in stock that the town still takes (the game's UndoPlaceParts reckons the same).
int FreeOf(CEditMap &map, int part) {
    const CEditPartsInfo *info = map.GetePartsInfoAtID(part);
    return info != nullptr ? std::min<int>(info->max_num - map.GetePlacePartsAtInfoID(part, nullptr, 0), GetSaveData()->GetBuildPartsNum(part)) : 0;
}

// What each builder here has in hand; the passing player's as its record is.
Hands HandsNow(PlayerNo passing) {
    Hands hands{};
    for (PlayerNo each : AllPlayers()) {
        hands[static_cast<std::size_t>(each.row())] = each == passing ? g_builder.hand : Builds(each) ? BuilderOf(each).hand : PartInHand{};
    }
    return hands;
}

// The passing builder's last put can be undone while that part still stands where it went down: with another builder it may have been taken up
// since, and another's part may be in its place on the map's list.
void UndoStands(PlayerNo player, CEditMap &map) {
    auto *const undo = reinterpret_cast<UNDO_DATA *>(swap::LiveNamed(player, "UndoData"));
    if (undo == nullptr || undo->info_id < 0 || undo->parts_no < 0) { // (nothing to undo, or a river's piece, which is undone by its place)
        return;
    }
    CEditParts *const part = map.GetePlaceParts(undo->parts_no);
    sceVu0FVECTOR     at{};
    if (part != nullptr) {
        part->GetPosition(at);
    }
    if (part == nullptr || part->state != EDIT_PARTS_STATE_PLACED || part->GetInfoID() != undo->info_id || at[0] != undo->pos[0] || at[2] != undo->pos[2]) {
        undo->info_id = undo->parts_no = -1;
    }
}

// The town's requests met now, a bit each.
unsigned RequestsMet() {
    CEditData *const edit = GetSaveData()->GetEditData(GetMainMapNo());
    unsigned         met = 0;
    for (int i = 0; edit != nullptr && i < kRequests; ++i) {
        met |= edit->GetAnalyzeFlag(GetMainMapNo(), i) != 0 ? 1u << i : 0u;
    }
    return met;
}

bool AnotherBuilds(std::optional<PlayerNo> player) {
    for (PlayerNo each : AllPlayers()) {
        if (each != player && Builds(each)) {
            return true;
        }
    }
    return false;
}

// Another player has the mode open in this town: a builder here, or one only elsewhere (cut off), whose editor is kept for its return. The town
// kept for the event after a build (KeepEditAnalyze) is theirs too: the end of the last of them tells what changed since.
bool AnotherEditorOpen(std::optional<PlayerNo> player) {
    for (PlayerNo each : AllPlayers()) {
        const Builder beside = each != player && OwnEditors() ? BuilderOf(each) : Builder{};
        if (beside.mode != 0 && beside.map == GetMainMapNo()) {
            return true;
        }
        if (each != player && HouseWindowOpen(each)) { // (who lives in a house counts for it too)
            return true;
        }
    }
    return false;
}

} // namespace

CEditMap *EditMapOf(CScene *scene) {
    CMap *map = scene != nullptr ? scene->GetMap(scene->active_map) : nullptr;
    return map != nullptr && std::strcmp(map->Iam(), "CEditMap") == 0 ? static_cast<CEditMap *>(map) : nullptr;
}

void HouseWindowTold(PlayerNo player) {
    if (AnotherEditorOpen(player)) {
        KeepEditAnalyze();
    }
}

void HouseWindowCut(PlayerNo player) {
    if (g_mode_end == nullptr || InInterior() != 0 || EditMapOf(PlaceScene()) == nullptr || AnotherEditorOpen(player)) {
        return;
    }
    int event = -1;
    g_mode_end(event);
}

void SetBuilderLooks(BuilderLooks looks) {
    g_looks = looks;
}

bool OwnEditors() {
    return CurrentPlace() == Place::kTown && Resident() && ResidentHolds();
}

bool Builds(PlayerNo player) {
    return OwnEditors() && InPlace(player) && BuilderOf(player).mode != 0;
}

std::optional<float> BuilderYaw(PlayerNo player) {
    const unsigned char *const camera = Builds(player) ? swap::NamedValue(player, "georama camera") : nullptr;
    if (camera == nullptr) {
        return std::nullopt;
    }
    return reinterpret_cast<const CCameraControl *>(camera)->angle;
}

bool AnyoneBuilds() {
    return InEditor(PortTownLoopMode) || AnotherBuilds(std::nullopt);
}

std::optional<PlayerNo> PartsMenuOf() {
    for (PlayerNo player : AllPlayers()) {
        if (Builds(player) && BuilderOf(player).menu != 0) {
            return player;
        }
    }
    return std::nullopt;
}

bool OwnPartsMenu(PlayerNo player) {
    return OwnEditors() && !EveryMemberHeld(player);
}

bool InPartsMenu(PlayerNo player) {
    return Builds(player) && BuilderOf(player).mode == EDIT_LOOP_EDIT_MENU && BuilderOf(player).menu == 0;
}

int PartsInHandBeside(PlayerNo player, int part) {
    int hands = 0;
    for (PlayerNo each : AllPlayers()) {
        hands += each != player && Builds(each) && BuilderOf(each).hand.part == part + 1 ? 1 : 0;
    }
    return hands;
}

void TakePartsMenu() {
    g_builder.menu = 1;
}

BuilderPass::BuilderPass(std::optional<PlayerNo> player, bool draw) : player_(OwnEditors() ? player : std::nullopt), draw_(draw) {
    CScene *scene = PlaceScene();
    if (!player_ || scene == nullptr) {
        player_.reset();
        return;
    }
    editor_.emplace(player_);
    if (!draw_ && g_looks.in != nullptr) {
        g_looks.in(*player_);
        looks_ = true;
    }
    CEditMap *map = EditMapOf(scene);
    mode_ = PortTownLoopMode;
    active_ = scene->active_camera;
    before_ = scene->before_camera;
    focus_ = map != nullptr ? map->focus_parts : -1;
    projection_ = mgGetProjection();
    if (g_builder.mode == 0) {
        return;
    }
    // (a draw beside its own parts menu: the town as the wait before the menu shows it)
    PortTownLoopMode = draw_ && g_builder.mode == EDIT_LOOP_EDIT_MENU ? static_cast<int>(EDIT_LOOP_EDIT_PRE_MENU) : g_builder.mode;
    scene->active_camera = kEditCamera;
    scene->before_camera = g_builder.before_camera;
    if (map != nullptr) {
        map->focus_parts = g_builder.focus;
        if (!draw_) {
            UndoStands(*player_, *map);
        }
        int *const part = EditorInt(*player_, "PartsInfoID"), *const left = EditorInt(*player_, "RemainPartsNum");
        if (part != nullptr && left != nullptr && *part >= 0) { // (as many as it may put down, for this pass)
            part_ = *part;
            stock_ = GetSaveData()->GetBuildPartsNum(*part);
            cut_ = std::max(*left - MayPut(HandsNow(*player_), *player_, *part, FreeOf(*map, *part)), 0);
            *left -= cut_;
            if (*left == 0 && !draw_) { // (none left for it: its hand is empty, as after its last one)
                *part = -1;
            }
        }
    }
}

BuilderPass::~BuilderPass() {
    if (looks_) {
        g_looks.out();
    }
    CScene *scene = PlaceScene();
    if (!player_ || scene == nullptr) {
        return;
    }
    const bool built = g_builder.mode != 0, builds = InEditor(PortTownLoopMode);
    if (!built && !builds) {
        return;
    }
    int *const part = EditorInt(*player_, "PartsInfoID"), *const remain = EditorInt(*player_, "RemainPartsNum");
    if (cut_ > 0 && part != nullptr && remain != nullptr && *part == part_) {
        *remain += cut_; // (the pass's cut back: another builder's hand may be empty by the next)
    }
    CEditMap *map = EditMapOf(scene);
    if (builds && !draw_) {
        g_builder.mode = PortTownLoopMode;
        g_builder.before_camera = scene->before_camera;
        g_builder.focus = map != nullptr ? map->focus_parts : -1;
        g_builder.map = GetMainMapNo();
        if (part != nullptr && remain != nullptr) {
            const int  now = map != nullptr ? *part : -1;
            const bool put = now >= 0 && now == part_ && GetSaveData()->GetBuildPartsNum(now) < stock_;
            g_builder.hand = HandAfter(HandsNow(*player_), *player_, now, put, now >= 0 ? FreeOf(*map, now) : 0);
            if (now >= 0 && g_builder.hand.part == 0) { // (the last free one went down, or another builder took it first)
                *part = -1;
                *remain = 0;
            }
        }
        if (built) {
            g_builder_views.projection[player_->row()] = mgGetProjection();
        }
        if (g_builder.mode == EDIT_LOOP_EDIT) {
            g_builder.menu = 0; // (its parts menu closed)
        }
    } else if (!draw_) {
        g_builder.mode = g_builder.menu = 0;
        g_builder.hand = PartInHand{};
        g_builder_views.projection[player_->row()] = 0.0f;
        if (AnotherEditorOpen(player_)) {
            KeepEditAnalyze(); // (what this build changed is told by its own end: the one still building starts from here)
        }
    }
    const int left = PortTownLoopMode; // (the game's one parts menu holds the town, its close lets it walk on; a builder's own never holds it)
    PortTownLoopMode = left == EDIT_LOOP_EDIT_MENU && g_builder.menu != 0 ? left : mode_ == EDIT_LOOP_EDIT_MENU ? static_cast<int>(EDIT_LOOP_WALK) : mode_;
    scene->active_camera = active_;
    scene->before_camera = before_;
    if (map != nullptr) {
        map->focus_parts = focus_;
    }
    mgSetProjection(projection_);
}

void RunPartsAct(PlayerNo player, const PlayerAct &act, bool &refused) {
    CSaveData        *save = GetSaveData();
    CUserDataManager *user = GetUserDataMan();
    if (save == nullptr || user == nullptr) {
        return;
    }
    const int number = act.a.no + 100 * act.b.no; // (kParts, kPartsAnswer: a count; kPay: an item)
    switch (act.kind) {
        case ActKind::kParts:
            refused = act.c.no != 0 && save->GetBuildPartsNum(act.quantity) - PartsInHandBeside(player, act.quantity) < number;
            if (refused) { // (another builder put them down or has them in hand: the world's stands)
                LogLine("players: parts menu: player %d scraps %d of part %d, fewer free: nothing\n", player.number(), number, act.quantity);
                return;
            }
            save->AddBuildPartsNum(act.quantity, act.c.no != 0 ? -number : number);
            return;
        case ActKind::kPay:
            if (act.a.hero == 0) {
                user->DeleteItem(number, act.quantity + 256 * act.c.no);
            } else if (!refused) {
                user->GetItemNotOver(number, act.quantity + 256 * act.c.no);
            }
            return;
        case ActKind::kGeoStone: {
            const int  group = act.a.no / 4, bits = act.quantity + 256 * act.c.no;
            CEditData *edit = save->GetEditData(act.b.no);
            for (int bit = 0; bit < kGeoBits; ++bit) {
                const int at = group * kGeoBits + bit;
                if ((bits & (1 << bit)) == 0) {
                    continue;
                }
                switch (static_cast<GeoStone>(act.a.no % 4)) {
                    case GeoStone::kRequest:
                        if (edit != nullptr && at < EDIT_ANALYZE_DATA_MAX) {
                            edit->analyze.data_open[at] = 1;
                        }
                        break;
                    case GeoStone::kCondition:
                        if (edit != nullptr && at < EDIT_ANALYZE_CONDITION_MAX) {
                            edit->analyze.condition_open[at] = 1;
                        }
                        break;
                    case GeoStone::kTold: save->SetBitFlag(0x21, 1); break; // (the game's literal: MakeDownLoadAnaunce)
                    case GeoStone::kFloor:
                        if (DNG_FLOOR_SAVE *floor = save->save_dungeon.GetFloorInfoPtr(act.b.no, at); floor != nullptr) {
                            floor->flag |= DNG_FLOOR_FLAG_GEOSTONE_READ;
                        }
                        break;
                }
            }
            return;
        }
        case ActKind::kPartsAnswer:
        case ActKind::kPartsPaint: {
            if (!InPartsMenu(player) || g_parts_answer == nullptr) {
                return; // (its town went from under it, or the menu was ended and answered already)
            }
            int code = act.c.no, answer[4]{act.quantity == kPartNone ? -1 : act.quantity, number, 0, 0};
            if (act.kind == ActKind::kPartsPaint) {
                const auto colour = [](const ActPlace &place) { return place.no + kActColour * place.hero; };
                code = EDIT_MODE_PAINT;
                answer[0] = colour(act.a);
                answer[1] = colour(act.b);
                answer[2] = colour(act.c);
                answer[3] = act.quantity == kPartNone ? -1 : GetPenkiItemNo(act.quantity);
            }
            // The game's own lines for a closed parts menu read its MenuArg: the answer is in it for them, and what it held goes back.
            const int code_kept = MenuArg.end_code;
            int       kept[std::size(answer)];
            std::copy_n(MenuArg.result, std::size(answer), kept);
            MenuArg.end_code = code;
            std::copy_n(answer, std::size(answer), MenuArg.result);
            {
                const BuilderPass in(player);
                g_parts_answer();
            }
            MenuArg.end_code = code_kept;
            std::copy_n(kept, std::size(answer), MenuArg.result);
            return;
        }
        default: return;
    }
}

void BindBuilder() {
    swap::Bind(&g_builder, sizeof g_builder, "georama builder");
    CScene    *scene = PlaceScene();
    mgCCamera *camera = scene != nullptr ? scene->GetCamera(kEditCamera) : nullptr;
    if (camera != nullptr && camera->Iam() == CAMERA_KIND_CONTROL) {
        swap::BindAddress(camera, sizeof(CCameraControl), "georama camera");
    }
}

void ResetBuilder() {
    g_builder = Builder{};
}

// The leave step (start.cpp's first line, while the leaver's editor is here still): a builder who leaves the session never comes to the end of
// its mode, so the game's own lines of that end run here, once, as the last editor open in this town goes; with another open, that one's
// end tells it. One only cut off or in another place is not here: its editor is kept (bodies.cpp StepOut).
void LeaveEditor(PlayerNo player) {
    const Builder builder = OwnEditors() ? BuilderOf(player) : Builder{};
    if (g_mode_end == nullptr || builder.mode == 0 || builder.map != GetMainMapNo() || InInterior() != 0 || EditMapOf(PlaceScene()) == nullptr ||
        AnotherEditorOpen(player)) {
        return;
    }
    int event = -1;
    g_mode_end(event);
    LogLine("players: player %d left with the Georama mode open: its end is told, event %d\n", player.number(), event);
}

std::optional<PlayerAct> KeptEditorOf(PlayerNo player) {
    const Builder              builder = Builds(player) ? BuilderOf(player) : Builder{};
    const std::optional<float> angle = BuilderYaw(player);
    const auto                 read = [&](const char *name, auto &to) {
        const unsigned char *const at = swap::NamedValue(player, name);
        if (at != nullptr) {
            std::memcpy(&to, at, sizeof to);
        }
        return at != nullptr;
    };
    float at[4]{}, colour[4]{}, distance = 0.0f;
    int   part = -1, turn = 0, paint = -1, mode = 0, magnet = 0;
    if (builder.mode == 0 || builder.map != GetMainMapNo() || !angle || !read("eCurPos", at) || !read("PaintColor", colour) || !read("eCameraDist", distance) ||
        !read("PartsInfoID", part) || !read("eCurRot", turn) || !read("PaintItemNo", paint) || !read("EditModeNo", mode) || !read("MagnetEnable", magnet)) {
        return std::nullopt;
    }
    EditorNote note;
    std::copy_n(at, 3, note.at);
    note.angle = *angle;
    note.distance = distance;
    note.part = static_cast<std::int16_t>(part);
    note.turn = static_cast<std::int16_t>(turn);
    note.paint = static_cast<std::int16_t>(paint);
    for (int i = 0; i < 3; ++i) { // (the game keeps a paint's 0 to 255 over 128: editmode.cpp ConvColor)
        note.colour[i] = static_cast<std::int16_t>(std::clamp(static_cast<int>(colour[i] * 128.0f + 0.5f), 0, 255));
    }
    unsigned before = 0;
    for (int i = 0; g_met_before != nullptr && i < kRequests; ++i) {
        before |= g_met_before[i] != 0 ? 1u << i : 0u;
    }
    note.met = static_cast<std::uint16_t>(g_met_before != nullptr ? RequestsMet() & ~before : 0u);
    note.mode = static_cast<std::uint8_t>(mode);
    note.magnet = magnet != 0 ? 1 : 0;
    note.map = static_cast<std::uint8_t>(builder.map);
    PlayerAct act;
    act.kind = ActKind::kEditor;
    std::memcpy(act.note.data(), &note, sizeof note);
    return act;
}

bool EditorMidWork(PlayerNo player) {
    int                        lock = 0;
    const unsigned char *const at = Builds(player) ? swap::NamedValue(player, "CursorLockCnt") : nullptr;
    if (at != nullptr) {
        std::memcpy(&lock, at, sizeof lock);
    }
    return lock > 0;
}

bool EditorIsOfHere(const PlayerAct &act) {
    const std::optional<EditorNote> note = ReadEditorNote(act.note);
    return note && OwnEditors() && InInterior() == 0 && EditMapOf(PlaceScene()) != nullptr && note->map == GetMainMapNo();
}

bool EditorMayOpen() { // (what bars the game's own turn, TownEditSwitch: seen before the ask, as the ask has one turn. The wait after a build locks the walk too)
    return PortTownLockChara == 0 && SubGameRunning() == 0 && PortTownControlMode == EDIT_CONTROL_PLAYER;
}

void AskEditorBack(PlayerNo player, const PlayerAct &act) {
    if (!EditorIsOfHere(act)) {
        LogLine("players: acts: player %d's Georama editor is of another town: it stays closed\n", player.number());
        return;
    }
    g_builder.kept = *ReadEditorNote(act.note);
    g_builder.asked = 1;
}

bool EditorAsked(PlayerNo player) {
    return BuilderOf(player).asked != 0;
}

void EditorTurned(PlayerNo player) {
    if (std::exchange(g_builder.asked, 0) == 0) {
        return;
    }
    const EditorNote note = std::exchange(g_builder.kept, EditorNote{});
    CScene *const    scene = PlaceScene();
    CEditMap *const  map = EditMapOf(scene);
    if (map == nullptr || !InEditor(PortTownLoopMode)) {
        LogLine("players: player %d's Georama editor does not open where it stands: it walks\n", player.number());
        return;
    }
    const auto put = [&](const char *name, const auto &value) {
        if (unsigned char *const at = swap::LiveNamed(player, name); at != nullptr) {
            std::memcpy(at, &value, sizeof value);
        }
    };
    for (const char *const name : {"eCurPos", "eCurNowPos", "ePartsCurPos", "ePartsCurNowPos"}) { // (as StartEditMode sets them, one place in all four)
        put(name, note.at);
    }
    put("eCameraDist", note.distance);
    put("eCurRot", static_cast<int>(note.turn));
    put("MagnetEnable", static_cast<int>(note.magnet));
    // The tool and the part in hand by the lines a closed parts menu goes by. None of the part left (another took it meanwhile): an empty hand.
    const bool paints = note.mode == EDIT_MODE_PAINT || note.mode == EDIT_MODE_REPAINT;
    const int  left = note.part >= 0 ? std::max(FreeOf(*map, note.part), 0) : 0;
    int        params[4] = {note.colour[0], note.colour[1], note.colour[2], note.paint};
    if (!paints) {
        params[0] = left > 0 ? note.part : -1;
        params[1] = left;
    }
    StartEditModeFromMenu(scene, paints || note.mode == EDIT_MODE_REMOVE ? note.mode : static_cast<int>(EDIT_MODE_PLACE), params);
    PortTownLoopMode = EDIT_LOOP_EDIT;
    if (mgCCamera *const camera = scene->GetCamera(kEditCamera); camera != nullptr && camera->Iam() == CAMERA_KIND_CONTROL) {
        static_cast<CCameraControl *>(camera)->SetAngle(note.angle);
        camera->Step(-1);
    }
    if (g_met_before != nullptr && !AnotherEditorOpen(player)) { // (what its own building met is told at this mode's end, as if it had never closed)
        for (int i = 0; i < kRequests; ++i) {
            g_met_before[i] = (note.met >> i & 1) != 0 ? 0 : g_met_before[i];
        }
    }
    LogLine("players: player %d's Georama editor is open again as it was: part %d, %d of it, cursor %.0f, %.0f\n", player.number(), paints ? -1 : params[0], left, note.at[0], note.at[2]);
}

void DrawBuilderProjection(PlayerNo player) {
    if (const float own = g_builder_views.projection[player.row()]; own > 0.0f) {
        mgSetProjection(own);
    }
}

// The player's editor is open on this town (or waits before its parts menu): the game's IsEditMode in its pass.
static bool EditorOpen(PlayerNo player) {
    const Builder builder = Builds(player) ? BuilderOf(player) : Builder{};
    return (builder.mode == EDIT_LOOP_EDIT || builder.mode == EDIT_LOOP_EDIT_PRE_MENU) && builder.map == GetMainMapNo() && EditMapOf(PlaceScene()) != nullptr;
}

bool Points(PlayerNo player) {
    const unsigned char *const tool = swap::NamedValue(player, "EditModeNo"), *const river = swap::NamedValue(player, "PlaceRiverCnt");
    if (!EditorOpen(player) || HandOf(player).part >= 0 || tool == nullptr || river == nullptr) {
        return false;
    }
    int mode = 0, laying = 0;
    std::memcpy(&mode, tool, sizeof mode);
    std::memcpy(&laying, river, sizeof laying);
    return mode == EDIT_MODE_NONE || (mode == EDIT_MODE_PLACE && laying <= 0);
}

Hand HandOf(PlayerNo player) {
    Hand hand;
    if (!EditorOpen(player)) {
        return hand;
    }
    const unsigned char *part = swap::NamedValue(player, "PartsInfoID"), *at = swap::NamedValue(player, "ePartsCurNowPos");
    if (part != nullptr && at != nullptr) {
        std::memcpy(&hand.part, part, sizeof hand.part);
        std::memcpy(hand.at, at, sizeof hand.at);
    }
    if (const unsigned char *pulse = swap::NamedValue(player, "DrawEditCursorParts cnt"); pulse != nullptr) {
        std::memcpy(&hand.pulse, pulse, sizeof hand.pulse);
    }
    return hand;
}

void BuilderGoes(PlayerNo player) {
    const Builder builder = BuilderOf(player);
    if ((builder.locked == 0 && builder.hand.part == 0) || !BeginOwnPass(player)) {
        return;
    }
    if (builder.locked != 0) {
        PortTownLockChara = std::max(PortTownLockChara - 1, 0);
        g_builder.locked = 0;
    }
    g_builder.hand.order = 0; // (what it held is free while it is away: back with its editor open, it comes after who holds one by then)
    EndOwnPass();
}

void ResetBuilderView(PlayerNo player) {
    g_builder_views.projection[player.row()] = 0.0f;
}

} // namespace coop

using namespace coop;

// EditLoop's editor step (the game's lines, moved unchanged into a function): once for each builder in its pass, then its edit
// camera's frame, which EditStep gives the scene's active camera (the walkers' here). A builder whose town is gone (a story took
// everyone through a door or to another map) walks again. What a builder put down, took up or painted is in the town's record at
// once (the game's own EditDataSave): another player may save meanwhile, and the parts held are paid already; the game saves it as
// the mode ends or its menu opens, and nobody could save the game before that.
void CoopSeamTownEdit(void (*edit)()) {
    if (!OwnEditors()) {
        edit();
        return;
    }
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            if (!player) {
                edit();
                return;
            }
            CScene *scene = PlaceScene();
            if (InInterior() != 0 || EditMapOf(scene) == nullptr || GetMainMapNo() != g_builder.map) {
                g_builder.mode = g_builder.menu = 0;
                g_builder.hand = PartInHand{};
                EditModeControlUnLock();
                return;
            }
            const BuilderPass in(player);
            CSaveData        *save = GetSaveData();
            std::remove_reference_t<decltype(save->build_parts_num)> held;
            std::copy(std::begin(save->build_parts_num), std::end(save->build_parts_num), std::begin(held));
            const bool free = PortEditCursorLock <= 0;
            // (the step's angle is the player's, never this copy's camera's: its cursor and a wall part's first direction turn by the view
            // it saw as it moved its stick, which came with it; DC1 DCO-217, SteerAngle. The camera's own is back before its frame)
            mgCCamera *const camera = scene->GetCamera(kEditCamera);
            auto *const      steer = camera != nullptr && camera->Iam() == CAMERA_KIND_CONTROL && TickRow(*player).pad.read ?
                                        static_cast<CCameraControl *>(camera) : nullptr;
            const float angle = steer != nullptr ? steer->angle : 0.0f;
            if (steer != nullptr) {
                steer->angle = TickRow(*player).pad.yaw;
            }
            edit();
            if (steer != nullptr) {
                steer->angle = angle;
            }
            if (camera != nullptr) {
                camera->Step(1);
            }
            if (!std::equal(std::begin(held), std::end(held), std::begin(save->build_parts_num)) || (free && PortEditCursorLock > 0)) {
                EditDataSave();
            }
        },
        Builds);
}

// The town as it stands before a build (KeepEditAnalyze), which its end compares for the event after it: with another building
// already, the one kept stays (a second builder's would hide what the first changed).
void CoopSeamTownEditKeep(void (*once)()) {
    if (!AnotherEditorOpen(PassingPlayer())) {
        once();
    }
}

void CoopSeamTownEditAnswer(void (*once)()) {
    g_parts_answer = once;
}

void CoopSeamTownEditEnds(void (*end)(int &)) {
    g_mode_end = end;
}

void CoopSeamTownEditMet(int *before) {
    g_met_before = before;
}

// The control's lock for the wait after a build (EditModeChg), and its end, which comes in no pass: the builder's, both. Asked in no pass it is
// for a builder who left (LeaveEditor): nobody's control waits, as nobody's end would give it back.
void CoopSeamTownEditLock(void (*once)(), int lock) {
    if (!OwnEditors()) {
        once();
        return;
    }
    if (lock != 0) {
        if (PassingPlayer()) {
            once();
            g_builder.locked = 1;
        }
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (InPlace(player) && BuilderOf(player).locked != 0 && BeginOwnPass(player)) {
            once();
            g_builder.locked = 0;
            EndOwnPass();
        }
    }
}
