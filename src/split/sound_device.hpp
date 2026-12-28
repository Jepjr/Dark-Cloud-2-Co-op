// sound_device.hpp: which of this PC's sound devices a copy plays on. Jep, 2026-12-28. DC1's coop_audioboard.cpp (PadSpeaker, DeviceStep;
// DCO-359). SDL moves a stream opened on the default to every new default, a controller's own small speaker too, which Windows makes the
// default as the controller is plugged in. No game and no SDL in it: names in, a name out (view\sound_device.cpp opens it).
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace coop::split {

// Whether a device of this name is a controller's own speaker (DC1's three words).
bool ControllersSpeaker(const std::string &name);

// A controller on this PC: whether it is a PlayStation one, which has a speaker and touch effects behind a sound device of its own, whether it is
// this copy's player's, and Windows' id of the device in the player's hands (present\pad_speaker.hpp), "" not known.
struct PadThere {
    bool        playstation = false;
    bool        own = false;
    std::string container;
};
// A sound device by its name, and the same id.
struct SpeakerThere {
    std::string name;
    std::string container;
};
// The sound device of this copy's own player's controller, with more than one player on the PC (DC1's DCO-497: a game drives its own player's controller
// only): the one built into it, by its name. Where Windows names none (a controller that is not on a cable, a program that stands in for its speaker):
// "", the first there is, when that controller is the only one there that has one. Nothing: none may be used.
std::optional<std::string> OwnControllersSpeaker(const std::vector<PadThere> &there, const std::vector<SpeakerThere> &speakers);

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
