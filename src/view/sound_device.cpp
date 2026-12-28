// sound_device.cpp: this copy's sound on the device split\sound_device.hpp chooses. Jep, 2026-12-28. DC1's coop_audioboard.cpp (DeviceStep;
// DCO-359) with its recipe K018's AudioOutputUseDevice here, by one seam: Kazarov's stream is opened as ever, on the default, and changed
// for one on the chosen device with the same feed. SDL moves a stream on the default by itself (SDL_audio.c SDL_DefaultAudioDeviceChanged).
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>

#include <string>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"
#include "coop/split/sound_device.hpp"
#include "coop/view/sound_share.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: process. This copy's sound output: nothing of it reaches the step.
struct Output {
    split::SoundDevice      rule;
    SDL_AudioStream       **stream = nullptr; // Kazarov's own (audio.cpp g_stream; null in it: no sound open)
    SDL_AudioStreamCallback feed = nullptr;
    std::string             own;     // the device the stream was opened on, "" the default
    std::string             refused; // one that would not open: not tried again until another is chosen
    std::string             plays;   // the name it plays on
};
Output g_output;

std::string NameOf(SDL_AudioDeviceID device) {
    const char *name = SDL_GetAudioDeviceName(device);
    return name != nullptr ? name : "";
}

// What the first of the window's other panes plays on, "" outside a split window or in its first pane.
std::string FirstPanePlays() {
    const split::Pane &pane = split::ThisPane();
    for (int v = 0; pane.ring != nullptr && v < pane.view; v++) {
        if (const std::uint32_t pid = pane.ring->Pid(v); pid != 0 && !split::Ended(pid)) {
            return pane.ring->Sound(v);
        }
    }
    return "";
}

// The stream on another device: the new one opens silent, the old one goes (two would pull the one mix at once), then it sounds.
bool PlayOn(SDL_AudioDeviceID device) {
    Output       &o = g_output;
    SDL_AudioSpec spec{};
    SDL_GetAudioStreamFormat(*o.stream, &spec, nullptr);
    const bool       paused = SDL_AudioStreamDevicePaused(*o.stream);
    SDL_AudioStream *fresh = SDL_OpenAudioDeviceStream(device, &spec, o.feed, nullptr);
    if (fresh == nullptr) {
        return false;
    }
    SDL_DestroyAudioStream(*o.stream);
    *o.stream = fresh;
    if (!paused) {
        SDL_ResumeAudioStreamDevice(fresh);
    }
    return true;
}

} // namespace

void SoundDeviceStep() {
    Output &o = g_output;
    if (o.stream == nullptr || *o.stream == nullptr) {
        return;
    }
    int                            count = 0;
    SDL_AudioDeviceID             *ids = SDL_GetAudioPlaybackDevices(&count);
    std::vector<SDL_AudioDeviceID> devices(ids, ids + (ids != nullptr ? count : 0));
    SDL_free(ids);
    std::vector<std::string> names;
    for (const SDL_AudioDeviceID id : devices) {
        names.push_back(NameOf(id));
    }
    const std::string now = NameOf(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
    const std::string want = o.rule.Choose(now, names, FirstPanePlays());
    if (want != o.refused) {
        o.refused.clear();
    }
    if (want != o.own && (want.empty() || want != o.refused)) {
        SDL_AudioDeviceID device = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
        for (std::size_t i = 0; !want.empty() && i < names.size(); i++) {
            device = names[i] == want ? devices[i] : device;
        }
        if (PlayOn(device)) {
            o.own = want;
        } else {
            o.refused = want;
            LogLine("sound: '%s' could not be opened: %s", want.c_str(), SDL_GetError());
        }
    }
    if (const std::string &plays = o.own.empty() ? now : o.own; plays != o.plays) {
        o.plays = plays;
        LogLine("sound: plays on '%s' (this PC's default is '%s')", plays.c_str(), now.c_str());
    }
    if (const split::Pane &pane = split::ThisPane(); pane.ring != nullptr && pane.ring->Sound(pane.view) != o.plays) {
        pane.ring->SaySound(pane.view, o.plays);
    }
}

std::string SoundDeviceName() { return g_output.plays; }

} // namespace coop

// AudioOutputStart (Kazarov's audio.cpp), its stream just opened on the default and not yet sounding.
void CoopSeamSoundOpened(SDL_AudioStream **stream, void (*feed)(void *, SDL_AudioStream *, int, int)) {
    coop::Output &o = coop::g_output;
    o.stream = stream;
    o.feed = feed;
    o.own.clear();
    o.refused.clear();
    coop::SoundDeviceStep();
}
