// sound_device.cpp: sound_device.hpp. Jep, 2026-12-28.
#include "coop/split/sound_device.hpp"

#include <algorithm>

namespace coop::split {

bool ControllersSpeaker(const std::string &name) {
    std::string low = name;
    std::transform(low.begin(), low.end(), low.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return low.contains("controller") || low.contains("dualsense") || low.contains("dualshock");
}

std::optional<std::string> OwnControllersSpeaker(const std::vector<PadThere> &there, const std::vector<SpeakerThere> &speakers) {
    for (const PadThere &pad : there) {
        const auto its = !pad.playstation || !pad.own || pad.container.empty()
                             ? speakers.end()
                             : std::find_if(speakers.begin(), speakers.end(), [&](const SpeakerThere &speaker) { return speaker.container == pad.container; });
        if (its != speakers.end() && std::count_if(speakers.begin(), speakers.end(), [&](const SpeakerThere &speaker) { return speaker.name == its->name; }) == 1) {
            return its->name; // (the game finds it by its name: one that two devices have is no answer)
        }
    }
    const auto with_one = std::count_if(there.begin(), there.end(), [](const PadThere &pad) { return pad.playstation; });
    const bool own = std::any_of(there.begin(), there.end(), [](const PadThere &pad) { return pad.playstation && pad.own; });
    return with_one == 1 && own ? std::optional<std::string>("") : std::nullopt;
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
