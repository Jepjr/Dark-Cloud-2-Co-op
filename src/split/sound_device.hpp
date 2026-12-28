// sound_device.hpp: which of this PC's sound devices a copy plays on. Jep, 2026-12-28. DC1's coop_audioboard.cpp (PadSpeaker, DeviceStep;
// DCO-359). SDL moves a stream opened on the default to every new default, a controller's own small speaker too, which Windows makes the
// default as the controller is plugged in. No game and no SDL in it: names in, a name out (view\sound_device.cpp opens it).
#pragma once

#include <string>
#include <vector>

namespace coop::split {

// Whether a device of this name is a controller's own speaker (DC1's three words).
bool ControllersSpeaker(const std::string &name);

// A controller on this PC: whether it is a PlayStation one, which has a speaker and touch effects behind a sound device of its own, and
// whether it is this pane's player's.
struct PadThere {
    bool playstation = false;
    bool own = false;
};
// Whether a split screen's pane may use the controller's sound device it finds. Nothing says which controller a device belongs to, so only
// when its own player's controller is the only one there that has one (DC1's DCO-497: a game drives its own player's controller only).
bool OwnControllersSpeaker(const std::vector<PadThere> &there);

class SoundDevice {
public:
    // The device to play on: "" the system's default, followed as it changes, else that one whatever the default is. now: the default's
    // name; there: every device's; first_pane: what the first of a split window's other panes plays on, "" none. A default that is a
    // controller's speaker is not followed while the one before it is there; it is played on when it was the default from the start.
    std::string Choose(const std::string &now, const std::vector<std::string> &there, const std::string &first_pane);

private:
    std::string good_; // the last default that was no controller's speaker
};

} // namespace coop::split
