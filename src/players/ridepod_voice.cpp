// ridepod_voice.cpp: each player's own Ridepod voice (ridepod_voice.hpp). Jep, 2026-12-20.
#include "coop/players/ridepod_voice.hpp"

#include <cstring>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/core/stream_channels.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/state/world_hold.hpp"

namespace coop {
namespace {

// SHARED, lifetime: tick (a voice's routine begins and ends inside one pass). Whose voice runs now, the same on every copy as the passes
// are: the passing player's, or the one a call between passes is for.
struct RidepodTurn {
    std::optional<PlayerNo> player;
    std::optional<PlayerNo> called;
};
RidepodTurn g_ridepod_turn;

// SHARED, lifetime: floor; sum: none (written as a state is taken, read as it is put). Where each player's line was as the state
// was taken, in frames of its track, and whether it had ended.
struct RidepodStreams {
    long long at[kMaxPlayers]{};
    bool      ended[kMaxPlayers]{};
};
RidepodStreams g_ridepod_streams;

// Whether each player has its own voice here: on a floor with players in (the line is bound), without the twin.
bool OwnVoices() {
    return swap::Has(&VoiceUnit) && !SwitchOn(TestSwitch::kRidepodVoiceShared);
}

// The player's record as it is now, between passes.
CRoboVoiceSystem *RecordOf(PlayerNo player) {
    if (!OwnVoices()) {
        return nullptr;
    }
    return swap::Live(player) ? &VoiceUnit : reinterpret_cast<CRoboVoiceSystem *>(swap::StagedCopy(player, &VoiceUnit));
}

void CloseStream(PlayerNo player) {
    EzBgmChannel(RidepodStreamOf(player)).Stop();
    EzBgmChannel(RidepodStreamOf(player)).Close();
}

// The player's line opened again by the game's own steps, from its open to the step the record is at, then on to where it was.
// Those steps draw no random number; they run on a copy, so the record stays as the state has it. The loop ends: each step goes one on,
// OPEN to PLAY, as StreamOpenState, which two of them ask, always answers 0 in the port (ezbgm.cpp), also for a file that cannot be opened.
void OpenAgain(PlayerNo player, const CRoboVoiceSystem &record) {
    CRoboVoiceSystem voice = record;
    voice.status = ROBO_VOICE_OPEN;
    voice.pause_time = 0;
    g_ridepod_turn.called = player;
    while (voice.status != record.status && voice.status < ROBO_VOICE_PLAY) {
        voice.Step();
    }
    g_ridepod_turn.called.reset();
    if (record.status != ROBO_VOICE_PLAY) {
        return;
    }
    audio::StreamChannel &stream = EzBgmChannel(RidepodStreamOf(player));
    const int             rate = audio::DefaultMixer().Rate();
    const int             tick = rate / ClockTickRate(); // (a step's tick at a time, as it was played: the same part of a frame)
    const long long       at = g_ridepod_streams.at[player.row()];
    const bool            ended = g_ridepod_streams.ended[player.row()];
    while (stream.State() == audio::StreamState::Playing && (ended || stream.Position() < at)) {
        stream.Advance(tick, rate);
    }
    if (state::StreamHeld(RidepodStreamOf(player))) {
        stream.Stop();
    }
    LogLine("players: the line %d of player %d's Ridepod goes on from frame %lld of it (asked %lld)\n", record.voice_no, player.number(),
            static_cast<long long>(stream.Position()), at);
}

} // namespace

void BeginRidepodVoice() {
    g_ridepod_turn.player = !OwnVoices() ? std::nullopt : g_ridepod_turn.called ? g_ridepod_turn.called : PassingPlayer();
}

void EndRidepodVoice() {
    g_ridepod_turn.player.reset();
}

std::optional<PlayerNo> RidepodVoiceNow() {
    return g_ridepod_turn.player;
}

void StopRidepodVoice(PlayerNo player) {
    CRoboVoiceSystem *record = InPlace(player) ? RecordOf(player) : nullptr;
    if (record == nullptr) {
        return;
    }
    g_ridepod_turn.called = player;
    record->StopVoice(10); // (the game's own hold after a stop)
    g_ridepod_turn.called.reset();
}

void StopRidepodVoices() {
    for (PlayerNo player : AllPlayers()) {
        StopRidepodVoice(player);
    }
}

void NewRidepodVoice(PlayerNo player) {
    if (unsigned char *copy = OwnVoices() ? swap::StagedCopy(player, &VoiceUnit) : nullptr) {
        const CRoboVoiceSystem none{};
        std::memcpy(copy, &none, sizeof none);
    }
}

void NoteRidepodStreams() {
    for (PlayerNo player : AllPlayers()) {
        const audio::StreamChannel &stream = EzBgmChannel(RidepodStreamOf(player));
        g_ridepod_streams.at[player.row()] = stream.Position();
        g_ridepod_streams.ended[player.row()] = stream.State() == audio::StreamState::Ended;
    }
}

void OpenRidepodStreams() {
    for (PlayerNo player : AllPlayers()) {
        CloseStream(player);
        const CRoboVoiceSystem *record = InPlace(player) ? RecordOf(player) : nullptr;
        if (record != nullptr && record->stream_open != 0) {
            OpenAgain(player, *record);
        }
    }
}

void ResetRidepodTurn(PlayerNo player) {
    if (g_ridepod_turn.player == player || g_ridepod_turn.called == player) {
        g_ridepod_turn = RidepodTurn{};
    }
}

void ResetRidepodStream(PlayerNo player) {
    CloseStream(player);
    g_ridepod_streams.at[player.row()] = 0;
    g_ridepod_streams.ended[player.row()] = false;
}

} // namespace coop
