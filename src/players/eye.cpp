// eye.cpp: the eye view's own reads of the PC, in the world's step (s7-eye-view; design-principles B1, B2). Jep, 2026-12-10.
// The port walks the first-person view by keyboard and turns it by mouse and look stick through its own reads of the PC
// (first_person_walk.cpp, cameracontrol.cpp, editctrl.cpp), beside the pad the step's passes hand each player. Inside the
// world's step those reads read the copy's own devices, so a copy moved a player's body and turned its view's angles from
// its own keyboard, mouse and stick, on that copy alone (DCO2-NEW-coop-s7-eye-view). Here each read answers the step's input
// of the player it acts for: in a member's pass the member's, between passes the holder's (the game's globals hold the
// holder's values there, swap_set.hpp), the device's own with nobody in (the plain game). The input is the player's seat's,
// taken at its pad read (pads.cpp) and carried with its pad over a link.
// The floor's eye step (CCameraControl::Step past the camera's frame: the walk and the mouse turn) ran in the draw: it runs in
// each member's key pass instead, after the game's eye camera placed that member's view.
// Nothing of an eye rule is here: this file only says whose input the game's reads get and where its step runs.
#include <cstdint>
#include <optional>

#include "coop/core/switches.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

// The step's input the game's reads of the PC act for now: the passing member's in its pass, between passes that of whose pad is read there (pads.hpp OutsidePlayer);
// nothing (the device's) with nobody in the place, in the plain game's one pass, or with the twin eye-own-devices.
const PlayerInput *EyeInputNow() {
    if (SwitchOn(TestSwitch::kEyeOwnDevices) || CurrentPlace() == Place::kNone) {
        return nullptr;
    }
    std::optional<PlayerNo> player;
    if (InPass()) {
        player = PassingPlayer();
    } else {
        player = OutsidePlayer();
    }
    return player ? &TickRow(*player).pad : nullptr; // (a row not read: its eye at rest)
}

// Whether the floor's eye step is the key passes' (a member of the place runs it in its own): always while the place has a
// member, the twin too (it changes only whose input the reads get).
bool EyeStepInPasses() {
    return Resident().has_value();
}

} // namespace
} // namespace coop

using namespace coop;

InputKeyboardMovement CoopSeamKeyboardMovement(InputKeyboardMovement device) {
    const PlayerInput *input = EyeInputNow();
    return input != nullptr ? InputKeyboardMovement{input->eye_view.walk_x, input->eye_view.walk_y} : device;
}

// The read's count is the world's steps since the place started (the same on every copy, a late or returning one too): the routines' once-a-read gates (their consumed counts, the
// walk's "the next read" check) keep each member's in its own swap fields, so each runs once a tick for each member.
InputMouseLook CoopSeamMouseLook(const InputMouseLook &device) {
    const PlayerInput *input = EyeInputNow();
    if (input == nullptr) {
        return device;
    }
    InputMouseLook look;
    look.yaw = input->eye_view.look_yaw;
    look.pitch = input->eye_view.look_pitch;
    look.read = PlaceSteps();
    return look; // (the wheel's zoom is the follow camera's, a copy's own: never the eye view's)
}

InputPadState CoopSeamLookPad(InputPadState device) {
    if (const PlayerInput *input = EyeInputNow()) {
        device.left_x = static_cast<std::uint8_t>(input->eye_view.look_lx);
        device.left_y = static_cast<std::uint8_t>(input->eye_view.look_ly);
    }
    return device;
}

int CoopSeamEyeStepDraw(CCameraControl *camera) {
    static_cast<void>(camera);
    return EyeStepInPasses() && !InPass() ? 1 : 0;
}

// The camera's own Step for one frame, for the passing member: past the eye camera, which set the eye and its view in both
// the camera's current and next pose, the frame's move changes nothing, and the eye step runs on the member's camera with its
// actor in. A copy's draw moves its view's camera by its own Step after (CoopSeamEyeStepDraw keeps the eye step out there).
void CoopSeamPlayerEyeStep(CCameraControl *camera) {
    if (camera != nullptr && InPass() && PassingPlayer() && EyeStepInPasses()) {
        camera->Step(1);
    }
}
