// ridepod_voice.hpp: the Ridepod's voice belongs to the player who rides it (s12-ridepod-voice-own). Jep, 2026-12-20.
// DC1's answer, DCO-375 and DCO-285: each player's body has its own voice, all heard together, and a friend's is placed where it stands.
//   - The game's one voice record (dng_main.cpp VoiceUnit) is a line of the swap set: each player's own, stepped in its own pass, so it
//     reads its own Ridepod's energy and the monsters round it, and a menu, a change or a shot of one player stops that player's alone.
//   - Its line plays on the player's own stream channel (stream_channels.hpp), so two lines play at once and an event's voice is none's.
//   - A friend's line is placed by its Ridepod as the game places a body's sounds, and never comes out of this copy's pad (view own_sound.cpp).
//   - What ends every player's: an event's start and the way out of a floor. What ends one's: its leave, its way out of the place.
// The twin ridepod-voice-shared: one record and one channel for everyone, as before.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

namespace coop {

// Around the game's voice routine (view own_sound.cpp CoopSeamRidepodVoice), and whose voice runs in it: nothing between them, and nothing
// in the plain game.
void                    BeginRidepodVoice();
void                    EndRidepodVoice();
std::optional<PlayerNo> RidepodVoiceNow();
// The game's own StopVoice on the player's record, and on everyone's. Between passes; nothing on no floor.
void StopRidepodVoice(PlayerNo player);
void StopRidepodVoices();
// A player's record as it comes to stand on the floor: no voice runs (its copy was taken from the resident's).
void NewRidepodVoice(PlayerNo player);
// A state put: no sound is in the state, so the giver notes where each line is before the take, and the taker opens each again there.
void NoteRidepodStreams();
void OpenRidepodStreams();
// The record registry's lines (start.cpp).
void ResetRidepodTurn(PlayerNo player);
void ResetRidepodStream(PlayerNo player);

} // namespace coop
