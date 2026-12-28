// sound_share.hpp: which of the copies that play into one audio output plays each sound (view's own; debug\notes\split-sound.md; DC1
// DCO-335). Jep, 2026-12-21. Alone on its output a copy plays everything, as the plain game: every answer here is then "as asked".
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"

namespace coop {

// This copy's gain over a sequence port of the driver (the music's 0, 2 and 3, the surroundings' 1); 1 for any other.
float SharedPortGain(int driver_port);
// Whether another copy of this output plays this one sound (sndSePlaySeID's), its place as CoopSeamSoundPlacing noted it. owner: the
// player whose sound it is by the caller's word; help: a fallen player's call, owner's: never from its own copy.
bool SoundElsewhere(unsigned int snd_id, int se_no, std::optional<PlayerNo> owner, bool help);
// A stream of the driver as the game last set it, and whether this copy plays it.
void SharedStream(int channel, int *left, int *right);

// The driver ports' volumes (own_sound.cpp): as the game last set one (256 whole, -1 not yet), and it put again at this copy's scales.
int  GamePortVolume(int driver_port);
void PutPortVolume(int driver_port);
// The scale this copy plays its surroundings at now, its player's own menu's (HeardMusicScale's other: view.hpp).
float HeardEnvScale();

// This copy's sound on the device it should come out of (sound_device.cpp): looked at again; the device's name, "" no sound open.
void        SoundDeviceStep();
std::string SoundDeviceName();

// The row's words (testhooks sound_row.cpp): kept only once it asked. Each sound past the seam into the mixer, or left to another copy.
void                     WatchSounds();
std::vector<std::string> TakeSoundWords();
std::string              SoundShareState(); // this frame's gains, ports, loops

} // namespace coop
