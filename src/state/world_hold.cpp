// world_hold.cpp: the world's hold and the pause's world acts at its frames (world_hold.hpp). Jep, 2026-12-10.
#include "coop/state/world_hold.hpp"

#include "coop/core/stream_channels.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/game_api.hpp"

namespace coop::state {
namespace {

// SHARED, lifetime: link (from its open to its close; summed in the part "hold"; sum: carried). The world's hold as the frames decided it, the
// same on every copy: whether it holds, whether the pause's world acts stand, and what they found, to put back at their end
// (the count's flag, which voice streams were playing: a bit each, by channel). Every field is written only at a frame the link takes, from that
// frame's input, so every copy writes the same.
struct Hold {
    bool held = false;
    bool paused = false;
    int  count_was = 0;
    unsigned streams = 0;
};
Hold g_hold;

// The channels of the world's voices: the game's own, 1, then each player's Ridepod's (core stream_channels.hpp).
constexpr int kWorldStream = 1;
constexpr int kVoiceStreamsEnd = kFirstRidepodStream + kMaxPlayers;

// `act` on each voice stream the pause stopped.
template <class Fn> void EachHeldStream(Fn &&act) {
    for (int channel = kWorldStream; channel < kVoiceStreamsEnd; ++channel) {
        if (StreamHeld(channel)) {
            act(channel);
        }
    }
}

// The pause's world acts, as PauseFrame runs them at its first frames (the count, the sequences, the voice streams: a stream
// only when it plays, as the game's own check; a Ridepod's is its rider's, so each is asked), and as PauseEnd puts them back.
void PauseActs() {
    g_hold.count_was = GetPlayTimeCountFlag();
    PlayTimeCount(0);
    sndPortSqPause(SND_PORT_EVENT);
    sndPortSqPause(SND_PORT_BGM);
    g_hold.streams = 0;
    for (int channel = kWorldStream; channel < kVoiceStreamsEnd; ++channel) {
        g_hold.streams |= (CSnd.StreamGetState(channel) & SND_STREAM_STATE_PLAYING) != 0 ? 1u << channel : 0u;
    }
    EachHeldStream([](int channel) { CSnd.StreamPause(channel); });
}

void PauseActsBack() {
    EachHeldStream([](int channel) { CSnd.StreamRePlay(channel); });
    sndPortSqReplay(SND_PORT_EVENT);
    sndPortSqReplay(SND_PORT_BGM);
    PlayTimeCount(g_hold.count_was);
    g_hold.streams = 0;
}

} // namespace

void HoldWorld(bool held, bool paused) {
    paused = held && paused;
    if (paused != g_hold.paused) {
        if (paused) {
            PauseActs();
        } else {
            PauseActsBack();
        }
        g_hold.paused = paused;
    }
    g_hold.held = held;
}

bool StreamHeld(int channel) {
    return (g_hold.streams >> channel & 1u) != 0;
}

bool WorldHeld() {
    return g_hold.held;
}

void HoldReset() {
    if (g_hold.paused) {
        PauseActsBack();
    }
    g_hold = Hold{};
}

void HoldTaken() {
    if (g_hold.paused) {
        sndPortSqPause(SND_PORT_EVENT);
        sndPortSqPause(SND_PORT_BGM);
        EachHeldStream([](int channel) { CSnd.StreamPause(channel); });
    }
}

void HoldPart(Fields &fields) {
    const int held = g_hold.held ? 1 : 0;
    const int paused = g_hold.paused ? 1 : 0;
    fields.Field("held", &held, sizeof held);
    fields.Field("paused", &paused, sizeof paused);
    fields.Field("count_was", &g_hold.count_was, sizeof g_hold.count_was);
    fields.Field("streams", &g_hold.streams, sizeof g_hold.streams);
}

} // namespace coop::state
