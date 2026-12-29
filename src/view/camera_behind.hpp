// camera_behind.hpp: a player's own camera behind its body at once, by the camera's own calls as the game's _RESET_CAMERA makes them
// (event_func.cpp). Jep, 2026-12-29; DCO2-NEW-coop-fight-chapters-2-camera.
// Let go of for it, as there: a camera the player's stick holds takes its angle from where it stands, so the one given it was lost.
#pragma once

namespace coop {

template <typename Camera>
void StandBehind(Camera &camera, const float *pos, float angle) {
    const bool held = camera.control_on;
    camera.ControlOff();
    camera.FollowOn();
    camera.SetFollow(pos[0], pos[1], pos[2]);
    camera.SetAngleSoon(angle);
    camera.Step(-1);
    camera.Step(1);
    if (held) {
        camera.ControlOn();
    }
}

} // namespace coop
