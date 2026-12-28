// sound_device.cpp: sound_device.hpp. Jep, 2026-12-28.
#include "coop/split/sound_device.hpp"

#include <algorithm>

namespace coop::split {

bool ControllersSpeaker(const std::string &name) {
    std::string low = name;
    std::transform(low.begin(), low.end(), low.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return low.contains("controller") || low.contains("dualsense") || low.contains("dualshock");
}

bool OwnControllersSpeaker(const std::vector<PadThere> &there) {
    const auto with_one = std::count_if(there.begin(), there.end(), [](const PadThere &pad) { return pad.playstation; });
    return with_one == 1 && std::any_of(there.begin(), there.end(), [](const PadThere &pad) { return pad.playstation && pad.own; });
}

std::string SoundDevice::Choose(const std::string &now, const std::vector<std::string> &there, const std::string &first_pane) {
    if (!ControllersSpeaker(now)) {
        good_ = now.empty() ? good_ : now;
        return "";
    }
    const auto        is_there = [&](const std::string &name) { return !name.empty() && std::find(there.begin(), there.end(), name) != there.end(); };
    const std::string keep = is_there(first_pane) ? first_pane : is_there(good_) ? good_ : "";
    return keep == now ? "" : keep;
}

} // namespace coop::split
