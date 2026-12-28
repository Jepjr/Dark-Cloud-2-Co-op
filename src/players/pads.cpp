// pads.cpp: one PlayerInput per player per frame (plan.md stage 6 task 5). Jep, 2026-12-08.
// The game reads both ports in CGamePad::UpDate (the frame's end, mainloop.cpp) and then, since its boot's DebugKeyLock(1),
// makes the second port read as idle (key_lock2): the lock is the retail debug pad's. The seam sits before that lock, so each
// player's seat is read as the game read it (repeat and stick-as-pad applied), and the game's own readers of the second pad (the
// debug keys) read it at rest after: the lock, and while anyone plays PortsPastFirstAtRest, lock or not. Every player in the
// place, its resident too, gets its GamePad__2 and PadCtrl at its first pass after a read, by one rule: the game's GamePad__2
// as the frame left it with the player's own pad in the first port, and the player's own PadCtrl (its copy, as its last pass
// left it) rebuilt over that by the game's own CPadControl::Update (not GamePad__2 itself, so the menu pointer and the mouse
// latch stay this copy's). The resident's go in by swap::Hold.
#include "coop/players/pads.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <iterator>

#include "coop/core/stands.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/entrance.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/place_lead.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/records.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/trade.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

// The game reads two pad ports a copy (CGamePad::pad); a copy seats players on them (a seat past them reads nothing). The 2+2
// bar (dc2-answers: two PCs, two pads each) reads them.
constexpr int kPorts = static_cast<int>(sizeof(CGamePad::pad) / sizeof(CGamePad::pad[0]));
static_assert(kPorts == 2, "the game's two pad ports a copy");

PlayerStick StickOf(const PAD_STATUS &status) {
    return PlayerStick{status.left_x, status.left_y, status.right_x, status.right_y};
}

// The seat's eye view's own reads of the PC (PlayerEyeView), at its pad read: its port's look stick, and on the PC's first port
// (the port binds keyboard and mouse there) the keyboard's movement and the mouse's look. The game latches the mouse with
// the frame's pad read (CPadControl::Update, after this seam); each latch is taken once, at the first read after it, so a
// tick's look is every motion latched since the last one taken. The twin one-pad seats every player on the first port.
PlayerEyeView EyeViewOf(int port, PlayerOwnRow &own) {
    PlayerEyeView       eye;
    const InputPadState look = InputGetLookPad(port);
    eye.look_lx = look.left_x;
    eye.look_ly = look.left_y;
    if (port != 0) {
        return eye;
    }
    const InputKeyboardMovement walk = InputGetKeyboardMovement();
    eye.walk_x = walk.x;
    eye.walk_y = walk.y;
    if (const InputMouseLook &mouse = InputGetMouseLook(); mouse.read != own.mouse_read) {
        own.mouse_read = mouse.read;
        eye.look_yaw = mouse.yaw;
        eye.look_pitch = mouse.pitch;
    }
    return eye;
}

void PutInput(PAD_STATUS &status, int buttons, const PlayerStick &stick) {
    status.button = buttons;
    status.left_x = stick.lx;
    status.left_y = stick.ly;
    status.right_x = stick.rx;
    status.right_y = stick.ry;
}

// Between two passes the game's globals hold the holder's values (swap_set.hpp: what the game does outside a pass is the
// holder's), and from the read on so does its pad: the first port is the holder's own PlayerInput, never this copy's first
// pad (s6-review R3). The game's own readers outside a pass (an event's keys, the town's doors, Spheda's shot, the sub game,
// the debug keys) then act on the input the step has for the player they act for: over a link the same on every copy, with
// the holder seated anywhere. A player's own menu and pause read their seat themselves (view\menu.cpp RealPadIn). Nothing
// in no place or with no holder (single player: the plain game). Twin raw-pad-outside: the port as this copy read it.
// On a copy cut off the holder may be a player who is apart: its body stays, its pad rests, and a floor list nobody took had nobody to
// answer it. The port is then its own group's (OutsidePlayer; DC1 DCO-57: a menu of their own, answered by their own controller).
void HolderInputIn(CGamePad &pad) {
    const std::optional<PlayerNo> player = OutsidePlayer();
    if (!player || CurrentPlace() == Place::kNone || SwitchOn(TestSwitch::kRawPadOutside)) {
        return;
    }
    const PlayerInput &input = TickRow(*player).pad; // (not read: a pad at rest, as the step has it)
    PutInput(pad.pad[0], input.buttons, input.stick);
    PutInput(pad.previous_pad[0], input.previous, input.stick_before);
}

// While anyone plays, the game's readers of the pad ports past the first (CGamePad::On2, Down2, the stick's 2s: the retail debug
// pad's keys, no rule of play) read them at rest, as the game's own lock leaves them after this seam (CGamePad::UpDate,
// key_lock2): a seat there is a player's pad, whose input the step has in the player's row, and a copy's own port is no input
// the other copies have. The port's debug mode lifts the lock (DebugKeyLock(0) at the title). The seats are read first, and a
// seat's buttons before come from its own last read, never the port's (DCO2-NEW-coop-s7-p2-attack). Nobody in: the plain
// game's ports. Twin raw-second-port: the ports as this copy read them.
void PortsPastFirstAtRest(CGamePad &pad) {
    if (!roster::LowestIn() || SwitchOn(TestSwitch::kRawSecondPort)) {
        return;
    }
    for (int port = 1; port < kPorts; ++port) {
        PutInput(pad.pad[port], 0, PlayerStick{});
        PutInput(pad.previous_pad[port], 0, PlayerStick{});
    }
}

int Push(std::uint8_t x, std::uint8_t y) {
    return std::max(std::abs(int{x} - int{kInputAxisCentre}), std::abs(int{y} - int{kInputAxisCentre}));
}

// LOCAL, lifetime: process. Whether pad 0 read every open pad when it was last said (-1: never said): a line in the copy's log
// at each change.
struct PadsSaid {
    int merged = -1;
};
PadsSaid g_pads_said;

// SHARED, lifetime: session (from link's first frame taken to its close). Who is in this copy's group, as the member table has it at the
// frame taken last, the same on every copy of that group; nothing unlinked.
struct LinkGroup {
    std::optional<std::uint32_t> players; // as bits
};
LinkGroup g_link_group;

} // namespace

std::optional<PlayerNo> OutsidePlayer() {
    const std::optional<HolderNo> holds = swap::Holder();
    const std::optional<PlayerNo> holder = holds ? std::optional<PlayerNo>(holds->player()) : std::nullopt;
    if (SwitchOn(TestSwitch::kCutHolderPad)) {
        return holder;
    }
    return lead::Outside(holder, g_link_group.players, InPlace, loan::LentBits());
}

void SetLinkGroup(std::optional<std::uint32_t> players) {
    g_link_group.players = players;
}

bool InLinkGroup(PlayerNo player) {
    return !g_link_group.players || (*g_link_group.players & 1u << player.row()) != 0;
}

void ResetLinkGroup(PlayerNo player) {
    if (g_link_group.players) {
        *g_link_group.players &= ~(1u << player.row());
        if (*g_link_group.players == 0) {
            g_link_group.players.reset();
        }
    }
}

void PadAfterHolderPass() {
    const std::optional<PlayerNo> player = OutsidePlayer();
    if (!player || swap::Holds(*player) || !TickRow(*player).pad_image) {
        return;
    }
    const auto *image = reinterpret_cast<const CGamePad *>(swap::StagedCopy(*player, &GamePad__2));
    GamePad__2.pad[0] = image->pad[0]; // (the first port alone: a lock or a repeat the pass set in the game's pad stays)
    GamePad__2.previous_pad[0] = image->previous_pad[0];
    std::memcpy(static_cast<void *>(&PadCtrl), swap::StagedCopy(*player, &PadCtrl), sizeof PadCtrl);
}

// Whether this copy has handed a pad past its first to a player (a player seated on a later port, DC1's PadsHandedOut): then
// each pad is its own player's. Else (nobody in: the title, the lobby; or this copy's players all on the first) pad 0 reads every
// open pad, as the plain game's one player holds whichever pad it likes (DCO2-NEW-coop-s7-pad-playtest). Twin pads-one-each.
// LOCAL, lifetime: process. The second port is a player's past the first on this PC (the lobby's local seats), whose game is another copy.
bool g_second_port_kept = false;

void SetSecondPortKept(bool kept) {
    g_second_port_kept = kept;
}

bool PadsHandedOut() {
    if (SwitchOn(TestSwitch::kPadsOneEach)) {
        return true;
    }
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<Seat> &seat = OwnRow(player).seat; seat && seat->pad_index() != 0) {
            return true;
        }
    }
    return false;
}

void BuildPadImages() {
    if (!swap::Has(&GamePad__2) || !swap::Has(&PadCtrl)) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (!InPlace(player) || TickRow(player).pad_image) {
            continue;
        }
        TickRow(player).pad_image = true;
        PlayerInput input = TickRow(player).pad;
        if (entrance::WalksOn(player)) { // (it still walks in on this floor: at rest, on every copy)
            input.buttons = input.previous = 0;
            input.stick = input.stick_before = PlayerStick{};
        }
        CGamePad image = GamePad__2;
        PutInput(image.pad[0], input.buttons, input.stick);
        PutInput(image.previous_pad[0], input.previous, input.stick_before);
        CPadControl control = PadCtrl; // then the player's own over it
        std::memcpy(static_cast<void *>(&control), swap::StagedCopy(player, &PadCtrl), sizeof control);
        control.Update(&image);
        std::memcpy(swap::StagedCopy(player, &GamePad__2), static_cast<const void *>(&image), sizeof image);
        std::memcpy(swap::StagedCopy(player, &PadCtrl), static_cast<const void *>(&control), sizeof control);
    }
}

} // namespace coop

using namespace coop;

// Kazarov opens the PC's pads in the order SDL lists them (the first is pad 0, with the keyboard and mouse; the next is pad 1,
// the game's second port: the retail debug pad, read at rest), so a lone player holding any pad but the first opened (Playtest
// 1: an Azeron keypad listed before the Xbox pad in hand) played nothing on any screen. While no pad is handed out, pad 0's
// view takes every other pad: buttons added, each stick from the pad that pushes it furthest (DC1 coop-padpick). Every reader
// of pad 0 takes it: the game's first port (its title, menus, the lobby's rows, play), the port's own screens, the eye view.
void CoopSeamPadView(int pad, InputPadState *view) {
    if (pad != 0 || view == nullptr) {
        return;
    }
    const bool merged = !PadsHandedOut();
    if (g_pads_said.merged != (merged ? 1 : 0)) {
        g_pads_said.merged = merged ? 1 : 0;
        coop::LogLine(merged ? "pads: every controller plays this copy's player (no pad handed to a player past the first)\n"
                             : "pads: one controller a player (a pad past the first is a player's)\n");
    }
    if (!merged) {
        return;
    }
    for (int more = g_second_port_kept ? 2 : 1; more < kInputPadCount; ++more) {
        const InputPadState &held = InputGetPad(more);
        view->buttons |= held.buttons;
        if (Push(held.left_x, held.left_y) > Push(view->left_x, view->left_y)) {
            view->left_x = view->look_left_x = held.left_x;
            view->left_y = view->look_left_y = held.left_y;
            view->keyboard_left = false;
        }
        if (Push(held.right_x, held.right_y) > Push(view->right_x, view->right_y)) {
            view->right_x = held.right_x;
            view->right_y = held.right_y;
        }
    }
}

namespace coop {

void PutFrameInputs(const FrameInputs &inputs) {
    for (PlayerNo player : AllPlayers()) {
        if (!inputs.given[player.row()]) {
            continue;
        }
        PlayerTickRow &row = TickRow(player);
        row.pad = inputs.pad[player.row()];
        if (SwitchOn(TestSwitch::kTradeRequestPhase)) { // the twin: the frame's word is its tick's alone, as before
            row.trade = inputs.trade[player.row()];
        } else {
            if (!inputs.again) {
                trade::Heard(player, inputs.trade[player.row()]); // kept until a step decides it, whatever phase the steps skip
            }
            row.trade = PlayerTradeInput{}; // (a read's word goes with the frame's input: link.cpp FromRow)
        }
        row.held = inputs.held[player.row()];
        OwnRow(player).replayed = inputs.replayed[player.row()];
        // (the twin asks-seat-only: the asks the read handed on stay, as before; a frame put in again is not heard twice)
        if (!SwitchOn(TestSwitch::kAsksSeatOnly) && (!inputs.again || SwitchOn(TestSwitch::kAsksFrameOnly))) {
            KeepAsks(player, inputs.asks[player.row()]); // kept until a step takes each, whatever the frames' steps skip
        }
        row.pad_image = false;
    }
    HolderInputIn(GamePad__2);
}

// The camera the place's step turns the left stick by: HumanMoveIF's action_info.camera (RunScript: the scene's "MainCam") in a
// dungeon, CharaControl's in a town (its active control camera).
static mgCCameraFollow *StepCamera() {
    CScene *scene = PlaceScene();
    if (scene == nullptr) {
        return nullptr;
    }
    if (CurrentPlace() == Place::kDungeon) {
        char name[] = "MainCam";
        return static_cast<mgCCameraFollow *>(scene->GetCamera(scene->GetCameraID(name)));
    }
    mgCCamera *camera = scene->GetCamera(scene->active_camera);
    return camera != nullptr && camera->Iam() == CAMERA_KIND_CONTROL ? static_cast<CCameraControl *>(camera) : nullptr;
}

float *swap::StepCameraAngle() {
    mgCCameraFollow *camera = StepCamera();
    return camera != nullptr ? &camera->angle : nullptr;
}

std::optional<float> DrawnCameraYaw() {
    const float *angle = swap::StepCameraAngle();
    return angle != nullptr ? std::optional<float>(*angle) : std::nullopt;
}

const void *StepCameraObject() {
    return StepCamera();
}

PlayerEye EyeOf(const mgCCamera &camera) {
    return PlayerEye{{camera.pos[0], camera.pos[1], camera.pos[2]}, {camera.ref[0], camera.ref[1], camera.ref[2]}};
}


bool swap::PlayerYaw(PlayerNo player, float &yaw) {
    const PlayerInput &input = TickRow(player).pad;
    if (!input.read) {
        return false;
    }
    yaw = input.yaw;
    return true;
}

// The game's one eye_reverse (its save's options), which its eye views read the stick by (dng_main EyeCamera, editctrl's).
signed char *swap::EyeReverseOption() {
    CSaveData *save = GetSaveData();
    return save != nullptr ? &save->GetConfig()->eye_reverse : nullptr;
}

bool swap::PlayerEyeReverse(PlayerNo player, signed char &eye_reverse) {
    const PlayerInput &input = TickRow(player).pad;
    if (!input.read || SwitchOn(TestSwitch::kOneEyeReverse)) { // (the twin: every player's eye view reads this copy's one)
        return false;
    }
    eye_reverse = input.eye_reverse;
    return true;
}

// The session's options (design-principles B1, B2; DCO2-NEW-coop-s7-host-settings, DC1's DCO-147 and DCO-212): the step reads two
// of the game's options (its save's SV_CONFIG_OPTION). fast_time, the world clock's pace (DngStep's TimeStep, the town EditLoop's
// time_rate), is the session's: one value on every copy, the session setting Time Speed (session_settings.cpp), held here and put
// into the save's options at the pad read and again as the game's frame starts (CoopSeamFrameStart, before any step of it), so
// every copy's step reads the session's. A change of it in this copy's save is the leader's ask only when the session's leader
// (the lowest player in) made it in its own menu on this copy: the ask goes to every copy's step as the leader's command and is
// in force there from its tick (SetSessionTimeSpeed); until then, and for any other change (a joiner's own save, another player's
// menu), the session's is put back at the same read, so the step never sees it. message_speed, how fast a message window shows
// its text (ClsMes::GetDrawSpeedDef), is each player's own (DC1's DCO-212): the step reads a window by its sayer's word
// (text_windows.cpp), so each copy reveals its own at its own player's speed and the sayer's paces its talk. A player's other
// options are its own too: eye_reverse goes in its PlayerInput (above), the map's size is a view static (view\menu.cpp), and a
// join keeps them (state\anchor.cpp). With nobody in (the plain game) nothing here runs.
namespace {

// SHARED, lifetime: session (set to {} while nobody is in). The session's Time Speed: taken at its first tick from the save it
// plays (the save a joiner is carried), then changed only by the leader's command (SetSessionTimeSpeed). Summed in the save (the
// moment's save part); sum: carried.
struct SessionOptions {
    bool         held = false;
    std::int32_t fast_time = 0;
};
SessionOptions g_session_options;

// LOCAL, lifetime: session. The Time Speed this copy's leader last asked (-1: none since its last put): the ask goes once for a
// change, not again at each read the change is put back at.
struct TimeAsked {
    int value = -1;
};
TimeAsked g_time_asked;

// SHARED, lifetime: session (the twin message-speed-session's alone: unused without it). Message Speed the session's, as before
// this fix: taken at the session's first read, then changed only by the leader's own menu here, any other change put back.
struct TwinSpeed {
    bool         held = false;
    std::int32_t value = 0;
};
TwinSpeed g_twin_speed;

void TwinMessageSpeed(std::int32_t &message_speed, bool leader_menu_here) {
    if (!g_twin_speed.held || leader_menu_here) {
        g_twin_speed = TwinSpeed{true, message_speed};
    }
    message_speed = g_twin_speed.value;
}

// LOCAL, lifetime: session (set at each tick's read). Whether the tick read last was read while a player's own menu was open on
// this copy: then the world beside it runs at the menu's pace (one step in two of its frames), and a read before the step
// has taken that tick's input belongs to it, also the read just after the menu's close.
struct OpenTick {
    bool beside_menu = false;
};
OpenTick g_open_tick;

// SHARED, lifetime: link. Whether the tick rows' inputs are the lockstep's (every copy of a session has its link open from its
// first frame): then a player's own asks go with its frame's input, and the read hands none (players.hpp PlayerAsks).
struct LockstepInputs {
    bool on = false;
};
LockstepInputs g_lockstep_inputs;

// LOCAL, lifetime: link (set at its open, none at its close). The link's work at each frame's start (SetFrameStartHook: its
// frame clock's move for a shrink's room, s7-input-delay), before the frame's step.
struct FrameStartHook {
    void (*run)() = nullptr;
};
FrameStartHook g_frame_start_hook;

} // namespace

void SetFrameStartHook(void (*hook)()) {
    g_frame_start_hook.run = hook;
}

void SetLockstepInputs(bool on) {
    g_lockstep_inputs.on = on;
    for (PlayerNo player : AllPlayers()) { // (a link that ends in a replay leaves its players at their own seats again)
        OwnRow(player).replayed = false;
    }
}

bool LockstepInputsOn() {
    return g_lockstep_inputs.on;
}

void SetSessionTimeSpeed(int fast_time) {
    g_session_options = SessionOptions{true, fast_time};
    g_time_asked = TimeAsked{};
    if (CSaveData *save = GetSaveData(); save != nullptr && roster::LowestIn() && !SwitchOn(TestSwitch::kOwnSessionOptions)) {
        save->GetConfig()->fast_time = fast_time;
    }
}

void SessionTimeSpeedEnded() {
    g_session_options = {};
    g_time_asked = TimeAsked{};
}

void ModeExitPad() {
    if (!SwitchOn(TestSwitch::kModeExitPressKept)) {
        PadCtrl.Update(&GamePad__2);
    }
}

void ResetSessionReads() {
    SessionTimeSpeedEnded();
    g_twin_speed = TwinSpeed{};
    g_open_tick = OpenTick{};
}

int SessionTimeSpeed() {
    if (g_session_options.held) {
        return g_session_options.fast_time;
    }
    const CSaveData *save = GetSaveData();
    return save != nullptr ? save->config.fast_time : 0;
}

// The session's leader changed Time Speed in this copy's save with its own menu open here (its Options page): the change is its
// command (kSetting), asked once, in force on every copy from its tick (DC1 kCmdSetting, DCO-194). Asked at the frame's start
// and at the pad read, each before the session's is put back: a menu writes its change during the frame, after the read, and
// the next frame's start would otherwise put the session's over it unseen. The twin time-speed-local: the leader's copy alone
// takes it, as before.
void AskLeaderTimeSpeed(SV_CONFIG_OPTION &config) {
    const std::optional<PlayerNo> leader = SessionLeader();
    if (!leader || !OwnRow(*leader).menu.open) {
        g_time_asked = TimeAsked{}; // (its menu closed: a change asked and not taken may be asked again)
        return;
    }
    if (config.fast_time == g_session_options.fast_time) {
        return;
    }
    if (SwitchOn(TestSwitch::kTimeSpeedLocal)) {
        g_session_options.fast_time = config.fast_time;
        return;
    }
    if (config.fast_time != g_time_asked.value) {
        g_time_asked.value = config.fast_time;
        ChangeSessionSetting(*leader, SessionSetting::kTimeSpeed, config.fast_time);
    }
}

void PutSessionOptions(std::optional<PlayerNo> leader_menu_here) {
    CSaveData *save = GetSaveData();
    if (!roster::LowestIn() || save == nullptr) {
        g_session_options = {};
        g_time_asked = TimeAsked{};
        g_twin_speed = TwinSpeed{};
        return;
    }
    SV_CONFIG_OPTION &config = *save->GetConfig();
    if (SwitchOn(TestSwitch::kOwnSessionOptions)) { // the twin: the step reads this copy's own, as the plain game
        return;
    }
    if (SwitchOn(TestSwitch::kMessageSpeedSession)) { // the twin: Message Speed the session's (the leader's), as before
        TwinMessageSpeed(config.message_speed, leader_menu_here.has_value());
    }
    if (!g_session_options.held) {
        g_session_options = SessionOptions{true, config.fast_time};
    } else {
        AskLeaderTimeSpeed(config);
    }
    config.fast_time = g_session_options.fast_time;
}

} // namespace coop

using namespace coop;

// The game's frame starts: the session's options go in again, so nothing that ran between the read and this frame (the
// frame's end, the port's pause and autosave, a mode's change) reaches its step with a copy's own; the leader's own menu change
// first becomes its ask (AskLeaderTimeSpeed). Nothing is decided here.
void CoopSeamFrameStart() {
    stands::FrameStart();
    if (g_frame_start_hook.run != nullptr) {
        g_frame_start_hook.run(); // (the link's, first: a move of its frame clock counts nothing of this frame's work)
    }
    CSaveData *save = GetSaveData();
    if (!g_session_options.held || save == nullptr || !roster::LowestIn() || SwitchOn(TestSwitch::kOwnSessionOptions)) {
        return;
    }
    AskLeaderTimeSpeed(*save->GetConfig());
    save->GetConfig()->fast_time = g_session_options.fast_time;
}

// A pad read is a tick's: the world's step takes one tick's input in each of its frames, on every copy (plan.md K10, setup-
// decisions 90: the lockstep counts the world's frames). Beside a player's own menu the copy runs the menu's frames at the
// menu's own pace and the world's frame once in each of its own (view\menu.cpp), so the frame loop reads the pads twice for
// each world step. A read after which the world has not stepped yet is then no tick of its own: it belongs to the tick the
// step will take, every press in it kept (the buttons held at any of its reads, the edges from the buttons before the tick),
// so no press falls between two world steps and every copy's step takes one tick's input a step. Outside an own menu (the
// game's own menu or pause holding the world, a load) every read is a tick, as the game reads its pad. The twin
// tick-each-frame: every read starts a tick (a press read on a frame of the menu alone is gone at the step).
void CoopSeamPadRead(CGamePad *pad) {
    if (pad != &GamePad__2) {
        return;
    }
    bool own_menu = false;
    for (PlayerNo player : AllPlayers()) {
        own_menu = own_menu || (OwnRow(player).menu.open && !SwitchOn(TestSwitch::kMenuHoldsWorld));
    }
    const bool same_tick = !TickStepped() && (own_menu || g_open_tick.beside_menu) && !SwitchOn(TestSwitch::kTickEachFrame);
    if (!same_tick) {
        StartLifetime(Lifetime::kTick); // the read starts the tick: every record of a tick's lifetime, every player's, to {}
        TickRead();
        const unsigned lent = loan::LentBits();
        loan::Step(); // the tick's loans, before any pass of it
        if (loan::LentBits() != lent) {
            FollowLeader(); // (a loan's start or end changes whose person is the story's: the leader's)
        }
        g_open_tick.beside_menu = own_menu;
    }
    const std::optional<PlayerNo> leader = SessionLeader();
    PutSessionOptions(leader && OwnRow(*leader).menu.open ? leader : std::nullopt);
    const bool one_pad = SwitchOn(TestSwitch::kOnePad); // the twin: every player reads the first seat's pad
    const float *angle = swap::StepCameraAngle();
    // A seated player's own camera record of that object (view\camera.cpp keeps it) gives the player's own angle; the twin
    // one-yaw gives every player the camera object's, the view's.
    const void *camera = SwitchOn(TestSwitch::kOneYaw) ? nullptr : StepCameraObject();
    const signed char *copy_eye_reverse = swap::EyeReverseOption(); // this copy's options: its own players' unless they have theirs
    // The camera a seated player's copy shows the place by (PlayerInput.eye): the place's active camera (the scripts'
    // GetActiveCamera: the event scene's, which is the place's), the player's own image of it when the player has one of that
    // object (view\camera.cpp: its own control camera), else the object as this copy steps it (an event's camera).
    CScene    *scene = PlaceScene();
    mgCCamera *shown = scene != nullptr ? scene->GetCamera(scene->active_camera) : nullptr;
    for (PlayerNo player : AllPlayers()) {
        PlayerInput                input;
        const std::optional<Seat> &seat = OwnRow(player).seat;
        const int                  port = seat ? (one_pad ? 0 : seat->pad_index()) : -1;
        if (roster::In(player) && port >= 0 && port < kPorts) {
            input.read = true;
            input.buttons = pad->pad[port].button;
            input.previous = pad->previous_pad[port].button;
            input.stick = StickOf(pad->pad[port]);
            input.stick_before = StickOf(pad->previous_pad[port]);
            const PlayerCamera &own = OwnFloorRow(player).camera;
            input.yaw = camera != nullptr && own.of == camera ? own.yaw : angle != nullptr ? *angle : 0.0f;
            input.yaw = BuilderYaw(player).value_or(input.yaw); // (a builder's: its edit camera's, the view its stick is moved in)
            input.eye_reverse = OwnRow(player).options.eye_reverse.value_or(copy_eye_reverse != nullptr ? *copy_eye_reverse : 0);
            mgCCamera *const event = EventCameraOf(player); // (its own event's: event_slot.hpp)
            mgCCamera *const seen = Shoots(player) ? ShotCamera() : event != nullptr ? event : shown; // (a Spheda shot's event camera: shot.hpp)
            input.eye = seen == nullptr ? PlayerEye{} : own.of == seen ? own.eye : EyeOf(*seen);
            input.eye_view = EyeViewOf(port, OwnRow(player));
            input.pose = OwnRow(player).pose; // (what its copy's last draw found, as its shot: photo.cpp)
        }
        OwnRow(player).pose = -1;
        // A player in its own menu or pause on this copy: its seat's read is the menu's, and the step is handed a pad at rest
        // (as every other copy then sees it). The twin menu-holds-world leaves it out with the rest.
        PlayerMenu &menu = OwnRow(player).menu;
        // The buttons before are the seat's own read before this one: between two reads the port holds whatever image was
        // put in it last (a pass's, the frame's own readers'), never reliably this seat's.
        if (const PlayerInput &last = menu.pad; input.read && last.read) {
            input.previous = last.buttons;
            input.stick_before = last.stick;
        }
        menu.pad = input;
        PlayerTradeBox &box = OwnRow(player).trade;
        // Its presses wait for its trade box (view\trade.cpp, once a frame of the world's): beside a player's own menu a
        // copy reads the pads on the menu's frames too, and a press first read on one the box does not follow is still the
        // box's (the asker's Circle, the asked's Yes/No). Twin box-last-read: the box reads the last read's alone, as before.
        if (input.read) {
            box.presses |= input.buttons & ~input.previous;
            OwnRow(player).ready.presses |= input.buttons & ~input.previous; // (the ready question's box: view\ready_box.cpp)
            OwnRow(player).along.presses |= input.buttons & ~input.previous; // (the come-along question: view\along_box.cpp)
            OwnRow(player).give.presses |= input.buttons & ~input.previous; // (an item asked of it: view\items_page.cpp)
            OwnRow(player).down.presses |= input.buttons & ~input.previous;   // (a fallen player's box, and the question beside it:
            OwnRow(player).revive.presses |= input.buttons & ~input.previous; //  view\down_box.cpp)
        }
        // A player whose trade ask stands waits for the answer standing, as the asked does in its question (DC1 DCO-156,
        // DCO-454: a player waiting on a request with a Cancel stays put until it is answered or taken back): the step is
        // handed a pad at rest, and the Circle that takes the ask back is read from the seat's own read (menu.pad: view\
        // trade.cpp). The ask is the trade's, the same on every copy. Twin asker-plays-on: it plays on, as before.
        const bool asking = trade::AskOf(player).has_value() && !SwitchOn(TestSwitch::kAskerPlaysOn);
        // A key down as such a window closes is the window's until it is let go, or the Cross that answered would open the door in front as
        // the step's pad comes back (DC1 coop_worlds.cpp NetplayTakeAnswerPress, "never on to the game"). Twin box-key-goes-on.
        if (int &keys = OwnRow(player).box_keys; input.read) {
            keys = box.question || asking || OwnRow(player).ready.up || OwnRow(player).along.up || OwnRow(player).give.up ||
                           OwnRow(player).down.up || OwnRow(player).revive.up
                       ? input.buttons
                       : keys & input.buttons;
            if (!SwitchOn(TestSwitch::kBoxKeyGoesOn)) {
                input.buttons &= ~keys;
                input.previous &= ~keys;
            }
        }
        if (input.read && (menu.open || menu.paused || box.question || asking || OwnRow(player).ready.up || OwnRow(player).along.up ||
                           OwnRow(player).give.up || OwnRow(player).down.up || OwnRow(player).revive.up)) {
            input.buttons = 0;
            input.stick = PlayerStick{};
            input.eye_view = PlayerEyeView{};
        }
        // Its own camera's pad (view\camera.cpp OwnCamera): this read, the tick's presses kept as the step's are while no camera
        // block has taken the read before.
        PlayerInput camera_pad = input;
        if (const PlayerInput &last = OwnRow(player).camera_pad; input.read && same_tick && last.read && !OwnRow(player).camera_pad_taken) {
            camera_pad.previous = last.previous;
            camera_pad.stick_before = last.stick_before;
            camera_pad.buttons |= last.buttons;
        }
        OwnRow(player).camera_pad = camera_pad;
        OwnRow(player).camera_pad_taken = false;
        PlayerTickRow &row = TickRow(player); // a new read: its image is not made yet
        if (same_tick && row.pad.read) { // the tick's own buttons before stay; every button held at one of its reads is in
            input.previous = row.pad.previous;
            input.stick_before = row.pad.stick_before;
            input.buttons |= row.pad.buttons;
            input.pose = input.pose >= 0 ? input.pose : row.pad.pose; // (no draw between two reads of a tick: the first has it)
            input.eye_view.look_yaw += row.pad.eye_view.look_yaw; // (the mouse's motion at each of the tick's reads is the tick's)
            input.eye_view.look_pitch += row.pad.eye_view.look_pitch;
        }
        row.pad = input;
        row.pad_image = false;
        if (input.read) { // what holds it, as its seat's copy has it now (over a link the frame's input carries it: PutFrameInputs)
            row.held = PlayerHeld{menu.open, menu.paused, OwnRow(player).asked && !SwitchOn(TestSwitch::kQuestionRuns)};
        }
        if (!same_tick) {
            row.asked_menu = false;
        }
        HandShot(player); // the shot its seat's copy made since the last read, as its input (photo.cpp)
        // What its own parts here asked since the last read (its trade box's word, its quick-loadout panel's slot and its
        // menu's close's hero, one a tick; its menu's refreshes; its pause's event skip), as its input, kept by the step until
        // taken (KeepAsks). Over a link the lockstep takes them with its frame's input instead
        // (link.cpp TakeOwnAsks), never at a read of a loop of a menu alone; the twin asks-seat-only: here, as before.
        if (!g_lockstep_inputs.on || SwitchOn(TestSwitch::kAsksSeatOnly)) {
            if (box.said.what != TradeSay::kNone && row.trade.what == TradeSay::kNone) {
                row.trade = box.said;
                box.said = PlayerTradeInput{};
            }
            PlayerOwnRow &own = OwnRow(player); // (as link.cpp TakeOwnAsks takes them for a frame's input)
            PlayerAsks    asks;
            asks.refresh = std::min(own.refresh, PlayerAsks::kMaxRefreshes);
            asks.loadout = own.loadout;
            asks.active = own.active;
            asks.skip = own.skip;
            asks.eye_end = own.eye_end;
            asks.acts = own.acts;
            asks.fishing = own.fishing;
            HandShown(own.shown, asks.shown); // (its copy's words on its windows: as many as a tick holds, the rest at the next)
            asks.mods = mods::TakeSaid(player);
            asks.settings = own.settings;
            own.settings = PlayerSettings{};
            own.refresh = 0;
            own.loadout = PlayerLoadout{};
            own.active = -1;
            own.skip = false;
            own.eye_end = false;
            own.acts = PlayerActs{};
            own.fishing = PlayerFishing{};
            KeepAsks(player, asks);
            HandPictures(player, own.pictures); // (over a link its input carries them: link_words.ipp)
        }
    }
    PortsPastFirstAtRest(*pad);
    HolderInputIn(*pad);
}

// A script's read of the active camera (event_func.cpp _GET_CAMERA_POS, ref 0: its eye; _GET_CAMERA_REF, ref 1: the point it
// looks at), after the game's own read put this copy's camera in vector. Scripts run in the world's step, and a copy's camera
// is its own (design-principles B2): each copy's camera follows the player it shows, so a script that turned a body to the
// camera or stopped the random circle's coin facing it parted the copies (s7-event-12294: player 2's random circle, the coin
// stopped at another angle on each copy; the geostone stands its reader on the camera's side, a cheer turns to it). The
// fishing cast's read is the same kind (fishing.cpp SelectCastingPoint, in its taker's pass: a camera within 30 of the hero
// forbids the cast, and the taker's camera record moves by its own copy's follow step there alone; DCO2-NEW-coop-s7-step-devread). So the
// read answers the camera the step has of the player whose values the globals hold: the passing player's (an event runs in
// its taker's pass), else that of whose pad is read there (OutsidePlayer), its PlayerInput.eye, the same on every copy (the copy that plays it too: as the stick's
// yaw, it is the read's, the input's delay older than the camera shown). Nobody in, or no input read for that player: this
// copy's own camera, as the game reads it. Twin script-camera-own: this copy's own camera, as before.
void CoopSeamScriptCameraRead(float *vector, int ref) {
    if (vector == nullptr || SwitchOn(TestSwitch::kScriptCameraOwn)) {
        return;
    }
    const std::optional<PlayerNo> player = InPass() ? PassingPlayer() : OutsidePlayer();
    if (!player || !TickRow(*player).pad.read) {
        return;
    }
    const PlayerEye &eye = TickRow(*player).pad.eye;
    std::memcpy(vector, ref != 0 ? eye.ref : eye.pos, sizeof eye.pos);
}
