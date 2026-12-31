// camera.cpp: the player this copy draws and each seated player's camera (plan.md stage 6 task 8; design-principles B2). Jep,
// 2026-12-08. Nothing is drawn here. A copy steps the camera of each player seated on it (PlayerOwnFloorRow.camera, LOCAL):
// the game's own camera block and the camera's own Step run on the game's camera object with that player's image in it.
// Between those the object holds the image of the view, the one player whose camera, HUD and menus this copy draws, so the
// game's frame draws that player's. A camera reaches the step only as its player's PlayerInput.yaw (players\pads.cpp).
// Nothing of a camera rule is here: this file only says whose image the object holds.

#include <cstring>
#include <functional>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/chase.hpp"
#include "coop/players/entrance.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/scene_word.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/town_parts.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/sync-story/story_ready.hpp"
#include "coop/view/camera_behind.hpp"
#include "coop/view/door_fade.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

static_assert(sizeof(CCameraControl) == PlayerCamera::kImageBytes, "PlayerCamera's image is the game's control camera");

void Take(PlayerCamera &record, const CCameraControl *camera) {
    std::memcpy(record.image, static_cast<const void *>(camera), sizeof record.image);
    record.of = camera;
    record.yaw = camera->angle;
    record.eye = EyeOf(*camera);
}

void Put(const PlayerCamera &record, CCameraControl *camera) {
    std::memcpy(static_cast<void *>(camera), record.image, sizeof record.image);
}

// LOCAL, lifetime: process. Whether the scene's fade now is another player's door's, or runs out from one (CoopSeamTownFadeDraw).
struct DoorFade {
    bool hidden = false;
};
DoorFade g_door_fade;

// LOCAL, lifetime: process. Whose mark the town's last draw put over them, a bit by row (TownMarksDrawn).
struct MarksDrawn {
    unsigned rows = 0;
};
MarksDrawn g_marks_drawn;

// LOCAL, lifetime: process. The game's view statics (CoopSeamViewStatic): where each is, and its bytes as they were when it
// was registered (what a player who never ran with it holds). The list only grows; a player's values are in its
// PlayerViewStatics in this order. Never summed or carried: a copy's own view.
struct ViewStatic {
    unsigned char             *address = nullptr;
    std::size_t                size = 0;
    const char                *name = "";
    std::vector<unsigned char> first;
};
// LOCAL, lifetime: process. The list of them.
std::vector<ViewStatic> g_view_statics;

// LOCAL, lifetime: process. Camera passes whose block named another object than the one exchanged (0 expected).
struct CameraFaults {
    long object_differs = 0;
};
CameraFaults g_camera_faults;

// The player's values, complete: a static registered since they were last exchanged is added as it was registered.
void Complete(PlayerViewStatics &own) {
    std::size_t at = 0;
    for (const ViewStatic &field : g_view_statics) {
        if (at == own.bytes.size()) {
            own.bytes.insert(own.bytes.end(), field.first.begin(), field.first.end());
        }
        at += field.size;
    }
}

void TakeStatics(PlayerViewStatics &own) {
    own.bytes.clear();
    for (const ViewStatic &field : g_view_statics) {
        own.bytes.insert(own.bytes.end(), field.address, field.address + field.size);
    }
    own.held = true;
}

void PutStatics(PlayerViewStatics &own) {
    Complete(own);
    std::size_t at = 0;
    for (const ViewStatic &field : g_view_statics) {
        std::memcpy(field.address, own.bytes.data() + at, field.size);
        at += field.size;
    }
}

// The view statics are exchanged as the swap set exchanges its resident's values (swap::Hold, Keep): the globals hold the
// values of the player put in last outside a pass (the view's: StaticsOfView), and what code outside a pass writes there (the
// view's own menu's open, its frames and its close, the view's HUD) is that player's, taken into its record before a pass
// puts another player's over them. Put over instead, every such write was lost at the next pass, the first world frame
// beside an own menu: the menu's storage, its end code and results (DCO2-NEW-coop-s7-menuarg-view).
void TakeWhatIsIn() {
    for (PlayerNo player : AllPlayers()) {
        PlayerViewStatics &own = OwnFloorRow(player).view_statics;
        if (own.in) {
            own.in = false;
            TakeStatics(own);
        }
    }
}

void StaticsIn(PlayerNo player) {
    TakeWhatIsIn();
    const std::optional<PlayerNo> view = ViewPlayer();
    if (view && !OwnFloorRow(*view).view_statics.held) { // (before any pass the globals are the view's: kept before another's go in)
        TakeStatics(OwnFloorRow(*view).view_statics);
    }
    PlayerViewStatics &own = OwnFloorRow(player).view_statics;
    if (!own.held) {
        TakeStatics(own);
    } else {
        PutStatics(own);
    }
}

// The view's values back in the globals after a pass of another player's (nothing before the view's first pass here).
void StaticsOfView() {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (view && OwnFloorRow(*view).view_statics.held) {
        PutStatics(OwnFloorRow(*view).view_statics);
        OwnFloorRow(*view).view_statics.in = true;
    }
}

// LOCAL, lifetime: process. The town's passes logged for the first three ticks of each player after a sub game started
// (s9-fishing-own's diagnosis, a test's own: nothing of the step reads it): the sub game's branch, each control pass's entry.
struct SubGameSays {
    int branch = 0;
    int control[kMaxPlayers]{};
};
SubGameSays g_sub_game_says;

// LOCAL, lifetime: process. The camera object as its last Step left it while nobody seated here has a body in the place (who comes into a running scene,
// till its body is in): a pass of another's puts that one's image in, and the place's own, which a scene's script moves, comes back from here (CameraOfView).
struct PlaceCamera {
    PlayerCamera image;
};
PlaceCamera g_place_camera;

// LOCAL, lifetime: process. A test's choice of the player this copy draws (SetViewChoice), else nothing.
struct ViewChoice {
    std::optional<PlayerNo> player;
};
ViewChoice g_view_choice;

} // namespace

void KeepOwnView() {
    TakeWhatIsIn();
}

void OwnViewBack() {
    StaticsOfView();
    mgPortCutInterpolation(); // (the next frame drawn whole: the last one drawn is of another state; DC1's apply is a cut)
}

void SetViewChoice(std::optional<PlayerNo> player) {
    g_view_choice.player = player;
}

bool SeatedMember(PlayerNo player) {
    return BodyOf(player) != nullptr && OwnRow(player).seat.has_value();
}

// The player this copy draws: the lowest member of the place seated on this PC (until split screen, stage 12, gives every
// seated player a view). Nothing: no member is seated here.
std::optional<PlayerNo> ViewPlayer() {
    if (g_view_choice.player && SeatedMember(*g_view_choice.player)) {
        return g_view_choice.player;
    }
    for (PlayerNo player : AllPlayers()) {
        if (SeatedMember(player)) {
            return player;
        }
    }
    return std::nullopt;
}

std::optional<ViewNo> View() {
    const std::optional<PlayerNo> player = ViewPlayer();
    return player ? std::optional<ViewNo>(ViewNo(*player)) : std::nullopt;
}

bool IsView(PlayerNo player) {
    return ViewPlayer() == player;
}

// Around a seated player's camera pass: In puts the player's image in the camera object (its first pass in the place starts
// from the object as it is), Out takes what the pass left. Nothing happens for no player (the plain game) or no camera.
void CameraIn(std::optional<PlayerNo> player, CCameraControl *camera) {
    if (!player || camera == nullptr) {
        return;
    }
    PlayerCamera &record = OwnFloorRow(*player).camera;
    if (record.of != camera) {
        Take(record, camera);
    } else {
        Put(record, camera);
    }
    StaticsIn(*player);
}

void CameraOut(std::optional<PlayerNo> player, CCameraControl *camera) {
    if (player && camera != nullptr) {
        Take(OwnFloorRow(*player).camera, camera);
        TakeStatics(OwnFloorRow(*player).view_statics);
    }
}

namespace {

// Whether a seated player's camera runs on its own input (OwnCamera): over a link, where the step's input is the lockstep's.
// Alone the step's input is the seat's read of the tick itself.
bool OwnCameraOn() {
    return LockstepInputsOn();
}

} // namespace

// The camera's own angle back in the object after a pass that put the player's PlayerInput.yaw there for the step (the key
// pass, the town's control pass): the image a seated player's pass leaves is the camera's, never the step's (OwnCamera keeps
// it current). A player seated elsewhere: its record here is drawn by nobody, and its next pass puts its yaw in first.
void OwnAngleBack(std::optional<PlayerNo> player, CCameraControl *camera) {
    if (player && camera != nullptr && OwnCameraOn() && SeatedMember(*player) && OwnFloorRow(*player).camera.of == camera) {
        camera->angle = OwnFloorRow(*player).camera.yaw;
    }
}

namespace {

// The own-write guard over a seated player's camera block (DC2_OWN_GUARD, own_part.cpp OwnGuardBegin; design-principles E4):
// the block runs on the copies that seat the player alone, so it may change nothing the step sums. ViewWrites compares the
// swap set alone, so it could not see the follow camera's cross-fade of the scene's fade (DCO2-NEW-coop-s7-own-camera-fade).
// Made before the block's OwnCamera, so it compares after the camera's own values are back.
class ViewPassGuard {
public:
    explicit ViewPassGuard(PlayerNo player) { OwnGuardBegin(player, "view pass"); }
    ~ViewPassGuard() { OwnGuardEnd("view pass"); }
    ViewPassGuard(const ViewPassGuard &) = delete;
    ViewPassGuard &operator=(const ViewPassGuard &) = delete;
};

// Around a seated player's camera block, inside its step pass (DC1 DCO-267, DCO-377: NetplayCameraPad, the copy's own player's
// camera on its own controller as read now; DCO2-NEW-coop-s7-camera-own-pad): the game's pad (GamePad__2, PadCtrl) is the
// player's seat's read of this tick on this copy (players\pads.cpp: at rest in its own menu, as the step's), not the tick's
// input the lockstep agreed, which that copy read its delay of frames before; and the object's angle is the camera's own, not
// the step's yaw the pass put there. So the camera turns at the frame the stick moves. A read is taken once: another block
// in the same read (a catch-up's replay of frames) sees the pad at rest (new in DC2: DC1's camera ran once a link tick). The
// step's pad and yaw are back as the block ends; the block writes only the camera and the view statics (ViewWrites), so
// nothing of it reaches the step. The stick's yaw the step turns the walk by is the image's at the read (PlayerInput.yaw:
// DC1's steer row), the camera this copy draws for the player (DCO-666: one camera for the drawing and the stick).
class OwnCamera {
public:
    OwnCamera(PlayerNo player, CCameraControl *camera) : player_(player), camera_(camera) {
        if (camera == nullptr || !OwnCameraOn()) {
            return;
        }
        on_ = true;
        now_ = GamePad__2.pad[0];
        before_ = GamePad__2.previous_pad[0];
        std::memcpy(control_, static_cast<const void *>(&PadCtrl), sizeof control_);
        PlayerOwnRow &own = OwnRow(player);
        PlayerInput   input = own.camera_pad;
        if (own.camera_pad_taken) {
            input.buttons = input.previous = 0;
            input.stick = input.stick_before = PlayerStick{};
        }
        own.camera_pad_taken = true;
        if (input.read) { // (PadCtrl from a copy of the game's pad, so the mouse's latch and the menu pointer stay as the frame left
                          // them; the copy is made and freed as an object, it holds a vector: the first port's two statuses go in)
            CGamePad image = GamePad__2;
            PutStatus(image.pad[0], input.buttons, input.stick);
            PutStatus(image.previous_pad[0], input.previous, input.stick_before);
            PadCtrl.Update(&image);
            GamePad__2.pad[0] = image.pad[0];
            GamePad__2.previous_pad[0] = image.previous_pad[0];
        }
        if (const PlayerCamera &record = OwnFloorRow(player).camera; record.of == camera) {
            step_yaw_ = camera->angle;
            camera->angle = record.yaw;
        }
    }
    ~OwnCamera() {
        if (!on_) {
            return;
        }
        if (PlayerCamera &record = OwnFloorRow(player_).camera; record.of == camera_) {
            record.yaw = camera_->angle;
            camera_->angle = step_yaw_;
        }
        GamePad__2.pad[0] = now_;
        GamePad__2.previous_pad[0] = before_;
        std::memcpy(static_cast<void *>(&PadCtrl), control_, sizeof control_);
    }
    OwnCamera(const OwnCamera &) = delete;
    OwnCamera &operator=(const OwnCamera &) = delete;

private:
    static void PutStatus(PAD_STATUS &status, int buttons, const PlayerStick &stick) {
        status.button = buttons;
        status.left_x = stick.lx;
        status.left_y = stick.ly;
        status.right_x = stick.rx;
        status.right_y = stick.ry;
    }

    PlayerNo        player_;
    CCameraControl *camera_;
    bool            on_ = false;
    float           step_yaw_ = 0.0f;
    PAD_STATUS      now_{};    // the step's first port, put back
    PAD_STATUS      before_{};
    unsigned char   control_[sizeof(CPadControl)]{};
};

// Whether this copy shows a scene everyone sees, by the scene's own camera: the town and the floor are then hidden by whose scene it is, as single
// player hides them by its one player. A player's own event is that one's, on its copy (EventIn: its values are in for the draw).
bool ShowsScene(CActionChara &own) {
    return !EventIn() && SceneShown() && !SceneLooksAt(own);
}

} // namespace

// After the passes: the camera object holds the view's image.
void CameraOfView(CCameraControl *camera) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (view && camera != nullptr && OwnFloorRow(*view).camera.of == camera) {
        Put(OwnFloorRow(*view).camera, camera);
        StaticsOfView();
    } else if (!view && camera != nullptr && g_place_camera.image.of == camera) {
        Put(g_place_camera.image, camera);
    }
}

// Around every step pass of the player's (players SetPassStatics: the cuts' and an own pass, which run the game's routines for
// it outside its camera passes): its view statics in for it, and the view's back after.
void ViewStaticsIn(PlayerNo player) {
    StaticsIn(player);
}

void ViewStaticsOut(PlayerNo player) {
    TakeStatics(OwnFloorRow(player).view_statics);
    StaticsOfView();
}

// Behind the body at once, by the camera's own calls as the game's _RESET_CAMERA makes them (event_func.cpp), in the player's own image.
void ViewCameraBehind(PlayerNo player, const float *pos, float yaw) {
    CCameraControl *const camera = CurrentPlace() == Place::kDungeon ? &MainCamera : TownControlCamera(GetMainScene());
    if (camera == nullptr || !SeatedMember(player)) { // (a house's fixed cameras go by where the player stands)
        return;
    }
    if (CurrentPlace() == Place::kTown && SceneShown() && !EventIn()) { // (a town's scene is seen by this very object, where its script put it: the player's from here on)
        Take(OwnFloorRow(player).camera, camera);
        LogLine("view: player %d comes into a scene: its camera is the scene's", player.number());
        return;
    }
    constexpr float kTurnedAbout = 3.1415927f;
    CameraIn(player, camera);
    const float was = camera->angle;
    StandBehind(*camera, pos, mgAngleLimit(yaw + kTurnedAbout));
    LogLine("view: the camera goes behind player %d, who stands turned %.4f (it looked %.4f, now %.4f)", player.number(), static_cast<double>(yaw),
            static_cast<double>(was), static_cast<double>(camera->angle));
    CameraOut(player, camera);
    CameraOfView(camera);
}

CCameraControl *TownControlCamera(CScene *scene) {
    mgCCamera *camera = scene != nullptr ? scene->GetCamera(scene->active_camera) : nullptr;
    return camera != nullptr && camera->Iam() == CAMERA_KIND_CONTROL ? static_cast<CCameraControl *>(camera) : nullptr;
}

} // namespace coop

using namespace coop;

// The camera object moved one frame (the game's own Step, for the view's image in it): every other seated player's image
// moves the same way, by the same Step on the same object, and the object gets the view's image back.
void CoopSeamCameraStepped(mgCCamera *camera) {
    const std::optional<PlayerNo> view = ViewPlayer();
    g_place_camera.image.of = nullptr;
    if (!view && camera != nullptr && camera->Iam() == CAMERA_KIND_CONTROL) {
        Take(g_place_camera.image, static_cast<const CCameraControl *>(camera));
    }
    if (!view || camera == nullptr || OwnFloorRow(*view).camera.of != camera) {
        return;
    }
    auto *object = static_cast<CCameraControl *>(camera); // (an image is only ever taken of a control camera)
    Take(OwnFloorRow(*view).camera, object);
    for (PlayerNo player : AllPlayers()) {
        PlayerCamera &record = OwnFloorRow(player).camera;
        if (player == *view || !SeatedMember(player) || record.of != camera) {
            continue;
        }
        Put(record, object);
        object->Step(1);
        Take(record, object);
    }
    Put(OwnFloorRow(*view).camera, object);
}

// The camera block names its object itself: the passes exchange the object they are handed, so the two must be one. A
// difference is counted (this copy's own check; steplint holds the block's writes to it to the passes view answers).
void CoopSeamViewCamera(void *address, int size, const char *) {
    static_cast<void>(size);
    const std::optional<PlayerNo> player = PassingPlayer();
    if (player && OwnFloorRow(*player).camera.of != nullptr && OwnFloorRow(*player).camera.of != address) {
        ++g_camera_faults.object_differs;
    }
}

void CoopSeamViewStatic(void *address, int size, const char *name) {
    for (const ViewStatic &field : g_view_statics) {
        if (field.address == address) {
            return;
        }
    }
    auto *at = static_cast<unsigned char *>(address);
    g_view_statics.push_back(ViewStatic{at, static_cast<std::size_t>(size), name, std::vector<unsigned char>(at, at + size)});
}

// Each seated player's own camera: the game's camera block with the player's actor and camera in. A camera is its copy's
// own (which players are seated here is LOCAL), so the block is view code inside the step's pass: it runs under the write
// guard (it may write the camera and view statics only), and what it answers never reaches the step: with a player in the
// place the answer is 1 on every copy. With no player it is the block's own (0: the game's block left MainKeyCore).
int CoopSeamPlayerCameraPass(int (*pass)(CActionChara *, CCameraControl *), CCameraControl *camera) {
    if (InPass()) { // inside the player's key pass, which put its camera in: the block alone, for a player seated here
        const std::optional<PlayerNo> player = PassingPlayer();
        if (!player) {
            return pass(PassBody(), camera);
        }
        if (SeatedMember(*player)) {
            const ViewPassGuard summed(*player);
            const OwnCamera     own(*player, camera);
            const ViewWrites    guard;
            pass(PassBody(), camera);
        }
        return 1;
    }
    int answer = 1;
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            if (!player) {
                answer = pass(PassBody(), camera);
                return;
            }
            CameraIn(player, camera);
            {
                const ViewPassGuard summed(*player);
                const OwnCamera     own(*player, camera);
                const ViewWrites    guard;
                pass(PassBody(), camera);
            }
            CameraOut(player, camera);
        },
        SeatedMember);
    CameraOfView(camera);
    return answer;
}

// Each player's own part of MainKeyCore, with its actor and its own camera in (every member's: a player seated elsewhere has
// its record here too, so its eye view never moves the camera this copy draws from).
int CoopSeamPlayerKeyPass(int (*pass)(CBattleCharaInfo *, CCameraControl *), CCameraControl *camera) {
    int answer = 1;
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, camera);
            // The step turns the stick by the player's PlayerInput.yaw (the same on every copy), never by this copy's image.
            if (player && camera != nullptr && TickRow(*player).pad.read) {
                camera->angle = TickRow(*player).pad.yaw;
            }
            // Its own menu's close's end of its eye view (own_part.cpp CoopSeamMenuEyeView), the game's own, as the key pass
            // itself runs it, before the pass reads the eye view: on every copy at the same tick. The close's look at the weapons first, as there.
            if (player && TakeEyeEnd(*player)) {
                CheckWeaponEnable();
                ResetEyeView(MainChara__2);
            }
            const entrance::ControlWaits waits(player); // (it still walks in on this floor)
            const int went = pass(GetBattleCharaInfo(), camera);
            OwnAngleBack(player, camera);
            CameraOut(player, camera);
            if (!player || IsResident(*player)) {
                answer = went;
            }
        },
        [](PlayerNo player) { // (a player whose pad asked for a menu this tick: the game's block left before it)
            return !TickRow(player).asked_menu && !HasEvent(player) && !Fishes(player);
        });
    CameraOfView(camera);
    return answer;
}

// A town's walk by the pad, the game's block, once for each member "only" names, with its actor, its pad and its own camera in.
static void EachWalks(const std::function<void(std::optional<PlayerNo>)> &block, const std::function<bool(PlayerNo)> &only) {
    CCameraControl *camera = TownControlCamera(GetMainScene());
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, camera);
            if (player && camera != nullptr && TickRow(*player).pad.read) { // (the step's angle is the player's, never the image's)
                camera->angle = TickRow(*player).pad.yaw;
            }
            block(player);
            OwnAngleBack(player, camera);
            CameraOut(player, camera);
        },
        only);
    CameraOfView(camera);
}

// The town's control of the player (the game's EditControl with its lock check, moved unchanged into a function): once for
// each member with its actor, its pad and its own camera in, as the dungeon's key pass.
void CoopSeamTownControlPass(void (*pass)()) {
    EachWalks(
        [&](std::optional<PlayerNo> player) {
            if (player && FirstFisher() && g_sub_game_says.control[player->row()] < 3) {
                coop::LogLine("players: town control pass: player %d enters with player %d's sub game running (lock %d, mode %d)\n", player->number(),
                              FirstFisher()->number(), PortTownLockChara, static_cast<int>(PortTownLoopMode));
                ++g_sub_game_says.control[player->row()];
            }
            pass();
        },
        [](PlayerNo player) { return !Builds(player) && !Fishes(player) && !HasEvent(player); }); // (a talk's script moves its player; a builder's pad is its editor's: players georama_own.cpp;
                                                                          // a fisher's is its sub game's: CoopSeamTownSubGame)
}

// CharaControl (pbuggy.cpp), first: the buggy chase's control, the game's own, once for each member, as the town's (players chase.hpp).
int CoopSeamChaseControl(void (*control)(CScene *, CPadControl *), CScene *scene, CPadControl *pad, const int *status) {
    if (!ChaseForAll() || InPass()) {
        return 0;
    }
    int ran = 0;
    EachWalks(
        [&](std::optional<PlayerNo> player) {
            if (player) { // (nobody here: the game's own lines)
                {
                    const ChaseBodyIn in(*player);
                    control(scene, pad);
                }
                ChaseControlled(*player, *status);
                ran = 1;
            }
        },
        [](PlayerNo) { return true; });
    return ran;
}

// EditLoop's walk in Palm Brinks (the game's block, moved unchanged into a function): the lines that read a part of the town, the one it waits at, the
// square's event and the slope's camera, once for each player in the place, with its actor and its own camera in (s10-part-each; players
// town_parts.hpp). It asked player 1 alone: who came to a part first otherwise found no ground there, and it took away the one another stood on. In a
// scene the walk is the game's one player's, as the scene is. Who stands at a line whose part is still being read is put back a step; a press of any
// player's waits it out for all, as the game's: a talk or a menu reads into the same buffer. The plain game or no player here:
// the game's block alone.
void CoopSeamTownWalk(void (*walk)(CCharacter2 *&chara, int &wait_for_map, int &next_sub_map, int &game_progress, float &distance, float *position, float *ground_position, float *line_start,
                                       float *line_end, float *closest, CCameraControl *&camera, CameraCtrlParam *&camera_param, CameraCtrlParam *&default_param),
                      void (*read)(int), int &now_load, CCharacter2 *&chara, int &wait_for_map, int &next_sub_map, int &game_progress, float &distance, float *position, float *ground_position,
                      float *line_start, float *line_end, float *closest, CCameraControl *&camera, CameraCtrlParam *&camera_param, CameraCtrlParam *&default_param) {
    const auto run = [&] {
        walk(chara, wait_for_map, next_sub_map, game_progress, distance, position, ground_position, line_start, line_end, closest, camera, camera_param, default_param);
    };
    if (!Resident()) {
        run();
        return;
    }
    CScene *const         scene = GetMainScene();
    CCameraControl *const seen = TownControlCamera(scene);
    const bool            in_scene = PortTownControlMode == EDIT_CONTROL_EVENT;
    bool                  waits = false;
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, seen);
            waits = waits || PadCtrl.Btn(PAD_BTN_CONFIRM) != 0 || PadCtrl.Btn(PAD_BTN_MENU) != 0; // (one that begins in this step too)
            wait_for_map = 0;
            if (player) {
                PartWalk own(*player, now_load);
                run(); // (in its own talk too: the game asks the lines in any event, and a script may move who talks)
                if (!HasEvent(*player)) { // (nobody is put back against a script)
                    own.Ends(wait_for_map != 0);
                }
            }
            CameraOut(player, seen);
        },
        [&](PlayerNo player) { return !in_scene || IsResident(player); }, false);
    CameraOfView(seen);
    chara = scene->GetCharacter(scene->player_chara);
    wait_for_map = waits ? 1 : 0;
    PartsStep(read);
}

// EditLoop's player branch while a sub game runs (s9-fishing-own; DC1 DCO-02: each player fishes for itself, the others go on).
// The game ran the sub game's tick there instead of the town's branch (its doors, its walk, its talk), so one player's fishing
// stood everyone. Here the tick (the game's line, moved unchanged into a function) runs once for each who fishes, in its pass with that player's
// own camera in, as the control pass runs a walk (the fishing turns and walks by it); then the town's branch (the game's block,
// moved unchanged into a function) runs as with nobody fishing, for everyone else: its passes leave the fisher out (Fishes),
// and in theirs no sub game runs (players taker.cpp CoopSeamSubGameOf). A door that takes the town elsewhere ends the
// fishing by the game's own exit, in the fisher's pass (its rod and float stood in a town no longer drawn). The plain game or no
// taker: the tick alone.
void CoopSeamTownSubGame(void (*sub)(), void (*town)(int &, int &, int &, int &, CCharacter2 *&), int &event_result, int &reset_event, int &open_menu,
                         int &menu_mode, CCharacter2 *&chara) {
    const std::vector<PlayerNo> fishers = Fishers();
    if (g_sub_game_says.branch < 3) {
        coop::LogLine("players: town sub game branch: %zu fish, the first player %d, loop mode %d\n", fishers.size(), fishers.empty() ? 0 : fishers.front().number(),
                      static_cast<int>(PortTownLoopMode));
        ++g_sub_game_says.branch;
    }
    if (fishers.empty()) {
        sub();
        return;
    }
    CCameraControl *camera = TownControlCamera(GetMainScene());
    for (const PlayerNo fisher : fishers) {
        AsFisher(fisher, [&] {
            CameraIn(fisher, camera);
            if (camera != nullptr && TickRow(fisher).pad.read) { // (the step's angle is the player's, never the image's)
                camera->angle = TickRow(fisher).pad.yaw;
            }
            sub();
            OwnAngleBack(fisher, camera);
            CameraOut(fisher, camera);
        });
    }
    CameraOfView(camera);
    town(event_result, reset_event, open_menu, menu_mode, chara);
    if (const std::optional<PlayerNo> goer = DoorGoer(event_result)) {
        for (const PlayerNo fisher : Fishers()) {
            coop::LogLine("players: player %d's fishing ends: player %d's door takes the town elsewhere\n", fisher.number(), goer->number());
            AsFisher(fisher, [] { sgExitSubGame(); });
        }
    }
}

// EditLoop's turn into the Georama mode and out of it (the game's block, moved unchanged into a function): once for each member
// with its pad, its own editor and its own walking camera in (the editor starts from that camera's angle, the step's, and leaves
// the camera where the editor's was). change_mode: an event asked the mode: for the player whose event it was, else the
// resident. A player whose pad asked a menu this tick turns nothing, as in the game.
void CoopSeamTownEditSwitch(void (*turn)(int &, int &, CCharacter2 *&, CCameraControl *&, CCameraControl *&, float &, int &, int &, int &, int &), int &open_menu, int &change_mode, CCharacter2 *&chara, CCameraControl *&edit_camera, CCameraControl *&walk_camera, float &camera_angle,
                            int &debug_move, int &edit_enabled, int &main_map_no, int &change_event) {
    if (!OwnEditors()) {
        turn(open_menu, change_mode, chara, edit_camera, walk_camera, camera_angle, debug_move, edit_enabled, main_map_no, change_event);
        return;
    }
    const std::optional<PlayerNo> event = TakeEditor();
    CCameraControl               *camera = TownControlCamera(GetMainScene());
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, camera);
            const float own = camera != nullptr ? camera->angle : 0.0f; // (its angle as the control pass just turned it)
            if (player && camera != nullptr && TickRow(*player).pad.read) {
                camera->angle = TickRow(*player).pad.yaw;
            }
            int        open = player && TickRow(*player).asked_menu ? 1 : 0;
            int        change = change_mode != 0 && player && (event ? *player == *event : IsResident(*player)) ? 1 : 0;
            const bool built = player && Builds(*player);
            change = player && !built && EditorAsked(*player) ? 1 : change; // (its editor, open before it met its friends: town-build-meets)
            {
                const BuilderPass in(player);
                turn(open, change, chara, edit_camera, walk_camera, camera_angle, debug_move, edit_enabled, main_map_no, change_event);
                if (player) {
                    EditorTurned(*player);
                }
            }
            if (!built || Builds(*player)) { // (out of the editor the camera stands as the editor's did: that angle is its own now)
                if (player && camera != nullptr && !LockstepInputsOn()) {
                    camera->angle = own; // (no link: the pad's yaw is of the tick's start, the turn since is in the camera alone)
                }
                OwnAngleBack(player, camera);
            }
            CameraOut(player, camera);
        },
        [](PlayerNo) { return true; });
    CameraOfView(camera);
}

// The town's own event's step (CEditEvent::Step: the walk to a door, its opening, a chest, a book): once a tick, for the player
// whose press began it, with its actor and its own camera in (the step turns the camera behind its player: DC1's coop-doorcam,
// where another's door turned yours). With no taker, the game's line as it is (the holder's, or the plain game). DC1 runs a
// door as its opener's too (coop_worlds.cpp:12371). Before, it ran in no pass: player 2's press walked player 1 to the door.
// The scene's fade's draw (two of the town's frame ends): a door's black is its opener's (DC1: "the fade drawn out of sight").
// It steps alike on every copy; a copy that draws another player leaves its draw out until it is clear again. A scene that
// starts meanwhile is everyone's.
void CoopSeamTownFadeDraw(void (*once)()) {
    CScene                       *scene = GetMainScene();
    const std::optional<PlayerNo> taker = TownEventTakerNow(), view = ViewPlayer();
    if (view && EventViewIn(*view)) { // (its own talk's fade; the town's is not its screen's now)
        once();
        EventViewOut();
        return;
    }
    const ui::ArrivalBlackOver black; // (over whatever fade the place has, as this returns)
    g_door_fade.hidden = DoorFadeHidden(g_door_fade.hidden, taker, view, SceneShown(), scene->fade.alpha <= 0.0f);
    if (!g_door_fade.hidden) {
        once();
    }
}

// The draw alone reads what comes of it (map.cpp PreDraw: in_screen; dng_event.cpp's two draws), as it does this copy's camera: nothing
// the step or the sums take. In a split screen each pane's copy hides by its own player.
void CoopSeamDrawWalker(float *at) {
    const std::optional<PlayerNo> view = ViewPlayer();
    CActionChara                 *body = view ? BodyOf(*view) : nullptr;
    if (body == nullptr) {
        return;
    }
    if (ShowsScene(*body)) { // (nobody's: the game's own stays)
        const std::optional<PlayerNo> whose = EventTakerNow();
        body = whose ? BodyOf(*whose) : nullptr;
    }
    if (body != nullptr) {
        body->GetPosition(at);
    }
}

// The game's own lines for each body here: this copy's player's fades within the 25 the game gives "the player", anybody else's within what it gives
// the town's own people (scenevillager.cpp a villager's near distance). Each copy fades by its own camera; the step asks none of it (state step_live.cpp).
void CoopSeamTownBodyFade(void (*draw)(CCharacter2 *&), CCharacter2 *&chara) {
    constexpr float kTownsfolkNear = 15.0f;
    EachMemberDraw(
        [&](std::optional<PlayerNo> player) {
            draw(chara);
            if (player && !IsView(*player) && chara != nullptr) {
                chara->SetNearDist(kTownsfolkNear);
            }
        },
        [](PlayerNo) { return true; });
}

// A fisher's "!" at a bite is a mark of the scene's slot, and the scene's own draw of those sees the place's first player in it: here each other's,
// by the same routine, the scene's own characters' (drawn already) left out.
static void DrawBite(CScene &scene) {
    std::vector<int> drawn;
    for (int slot = 0; slot < SCENE_CHARA_SLOT_NUM; ++slot) {
        if (slot != scene.player_chara && (scene.chara[slot].status & SCENE_CHARA_EXCLAMATION) != 0) {
            drawn.push_back(slot);
            scene.chara[slot].status &= ~SCENE_CHARA_EXCLAMATION;
        }
    }
    scene.DrawExclamationMark(RedBicMark);
    for (const int slot : drawn) {
        scene.chara[slot].status |= SCENE_CHARA_EXCLAMATION;
    }
}

// Everybody's mark over their own head on every screen (DC1 coop_town.cpp CoopTownDrawPartnerMark), by what their own walk found there. This copy's
// player's last: the picture behind its menu leaves out the last one drawn (menu_world.cpp). While a scene everyone sees is shown: whose scene it is,
// as the game does with its one player.
void CoopSeamTownMarks(void (*draw)(CCharacter2 *&, int &), CCharacter2 *&chara, int &event_no) {
    g_marks_drawn = MarksDrawn{};
    if (PlainGame()) {
        draw(chara, event_no);
        return;
    }
    const bool scene = SceneShown() && !EventIn();
    const auto over = [&](std::optional<PlayerNo> player) {
        event_no = 0;
        if (player && !IsResident(*player)) {
            DrawBite(*GetMainScene());
        }
        draw(chara, event_no);
        g_marks_drawn.rows |= player && (event_no & 3) != 0 ? 1u << player->row() : 0u;
    };
    const std::optional<PlayerNo> whose = EventTakerNow();
    const auto shown = [&](PlayerNo player) { return !AsideInScene(player) && (!scene || (whose ? player == *whose : IsResident(player))); };
    EachMemberDraw(over, [&](PlayerNo player) { return shown(player) && !IsView(player); });
    EachMemberDraw(over, [&](PlayerNo player) { return shown(player) && IsView(player); });
}

unsigned coop::TownMarksDrawn() {
    return g_marks_drawn.rows;
}

void CoopSeamTownEventStep(void (*once)(int &), int &event_result) {
    const std::optional<PlayerNo> taker = TownEventTakerNow();
    const auto                    step = [once](int &result) { // (a door whose question is up stands: sync-story, s9-ready-box)
        if (!sync::StoryDoorHeld(result)) {
            once(result);
        } else {
            ForgetDoorPresses();
        }
    };
    if (!taker || InPass()) {
        step(event_result);
    } else {
        CCameraControl *camera = TownControlCamera(GetMainScene());
        EachMemberPass(
            [&](std::optional<PlayerNo> player) {
                CameraIn(player, camera);
                step(event_result);
                CameraOut(player, camera);
            },
            [taker](PlayerNo player) { return player == *taker; });
        CameraOfView(camera);
    }
    if (event_result < 0) { // (the game's EDIT_EVENT_RESULT_IDLE: no event runs)
        TownEventIdle();
    }
}

// The town's camera routine (CameraControl): the eye view's start and end, its eye camera and the camera item's loop are the
// world's (the eye view hides the body, its heading turns the keyboard walk), so it runs for every member in its control pass,
// with its own camera in, as the dungeon's key pass runs the eye view's (DCO2-NEW-coop-s7-eye-view: it ran only for a member
// seated here, under the write guard, so the eye view began on that copy alone). Its follow camera is the seated player's
// own: CoopSeamTownFollowCamera.
void CoopSeamTownCameraPass(void (*pass)(CScene *, CPadControl *), CScene *scene, CPadControl *pad) {
    if (InPass()) { // inside the player's control pass, which put its camera in
        pass(scene, pad);
        return;
    }
    CCameraControl *camera = TownControlCamera(scene);
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, camera);
            pass(scene, pad);
            CameraOut(player, camera);
        },
        [](PlayerNo) { return true; });
    CameraOfView(camera);
}

// The town's follow camera: view code inside the step's pass, for a player seated here, under the write guard (as the
// dungeon's camera block); the plain game's as it is.
void CoopSeamTownFollowCamera(void (*follow)(CScene *, CPadControl *), CScene *scene, CPadControl *pad) {
    const std::optional<PlayerNo> player = InPass() ? PassingPlayer() : std::nullopt;
    if (!player) {
        follow(scene, pad);
    } else if (SeatedMember(*player)) {
        const ViewPassGuard summed(*player);
        const OwnCamera     own(*player, TownControlCamera(scene));
        const ViewWrites    guard;
        follow(scene, pad);
    }
}

// EditCameraControl's cross-fade at a fixed camera's change (FixCameraFade: CrossFade(10, 0.8) and CaptureScreen, the game's
// two lines; DCO2-NEW-coop-s7-own-camera-fade; DC1 DCO-223: a fade a player's own code sets going is its own, drawn on its own
// screen). Whether the camera changes is a copy's own: the town follow camera runs for the players seated on this copy
// (CoopSeamTownFollowCamera), and the fishing and buggy loops move the camera by this copy's own record of it (outside a pass,
// the object holds the image of the view: this file's header), so the change comes on one copy alone. On the scene's fade it
// parted the world's: a town request's quick change reads its cross-fade (editloop.cpp TownMenuRequest). So in co-op it never
// runs on the world's fade: in a player's pass on that player's own fade, outside a pass (a sub game whose taker left runs
// with none, players taker.cpp) on the drawn player's, whose image the camera object holds; begun clear (a cross-fade over the
// screen the world's shows), left running outside a menu until it ends (own_effects.cpp: stepped and drawn beside the world's,
// CoopSeamTownOwnFadeStep and Draw). For a player not seated here, or a pass of no player, it runs on nothing: no screen of
// this copy shows that camera. Only the plain game (no resident: single player) runs the lines as they are.
void CoopSeamFixCameraFade(void (*fade)(CScene *), CScene *scene) {
    if (!Resident()) {
        fade(scene);
        return;
    }
    const std::optional<PlayerNo> player = InPass() ? PassingPlayer() : ViewPlayer();
    if (!player || !SeatedMember(*player)) {
        return;
    }
    const OwnFadeSwap swap = BeginOwnFade(*player, OwnFadeFrom::kClear);
    fade(scene);
    EndOwnFade(swap);
}

// EditLoop's scene fade step (once a world frame, in no pass) and draw: the own fades left running beside them.
void CoopSeamTownOwnFadeStep() {
    StepLeftFades();
}

void CoopSeamTownOwnFadeDraw() {
    if (const std::optional<PlayerNo> view = ViewPlayer(); view) {
        DrawLeftFade(*view);
    }
}
