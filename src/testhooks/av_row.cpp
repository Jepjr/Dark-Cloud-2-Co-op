// av_row.cpp: the voice row (debug\test\tests\test_link.py test_link_voice_floor; s7-av-frames, step_time.hpp). Jep, 2026-12-09.
// Test hook only: with neither switch set nothing here runs.
//   DC2_ROW_PLAYER_CLOCK=<c> copy c runs as a player's windowed copy from the frame before the link opens: the platform clock
//                            paced by the wall (bounded, a late frame caught up with several ticks) and the game's windowed audio
//                            start (main.cpp: AudioInit(false); with DC2_AUDIO=off, as every test copy, no device renders)
//   DC2_ROW_VOICE=<t>        from row tick t every copy plays the robot's voice line "sound/8520030.wav" on stream channel 1 with
//                            the calls of dng_object.cpp's ROBO_VOICE_* steps, one a frame, and reads its state each frame as
//                            the robot's wait and an event script's STREAM_GET_STATUS do
// Lines (DC2_ROW_LOG): "row: voice clock copy=<c> bounded" once, "row: voice open tick=<t>", "row: voice playing tick=<t>",
// "row: voice end tick=<t> frame=<f>" (the first frame end its state reads END; f the link's next frame).
#include <cstdio>
#include <cstdlib>
#include <string>

#include "coop/link/link.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

constexpr int kVoiceChannel = 1; // ROBO_VOICE_STREAM_CHANNEL, EVENT_STREAM_CHANNEL

enum class Voice { kNone, kOpen, kOpening, kStandBy, kPlay, kEnded };

// LOCAL, lifetime: process. The row's own bookkeeping: what it read of its environment and where the voice is.
struct AvRow {
    bool       configured = false;
    int        clock_copy = 0;      // DC2_ROW_PLAYER_CLOCK
    long long  voice_tick = -1;     // DC2_ROW_VOICE
    bool       clock_set = false;
    Voice      voice = Voice::kNone;
    char       file[18] = "sound/8520030.wav"; // the robot's voice 30 (StreamOpenFast takes a char *)
    std::FILE *log = stderr;
};
AvRow g_av_row;

void Say(const std::string &line) {
    std::fprintf(g_av_row.log, "%s\n", line.c_str());
    std::fflush(g_av_row.log);
}

void Configure() {
    if (g_av_row.configured) {
        return;
    }
    g_av_row.configured = true;
    if (const char *clock = std::getenv("DC2_ROW_PLAYER_CLOCK"); clock != nullptr) {
        g_av_row.clock_copy = std::atoi(clock);
    }
    if (const char *voice = std::getenv("DC2_ROW_VOICE"); voice != nullptr) {
        g_av_row.voice_tick = std::atoll(voice);
        g_av_row.voice = Voice::kOpen;
    }
    if (const char *log = std::getenv("DC2_ROW_LOG"); log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_av_row.log = file;
        }
    }
}

// The voice's next step (dng_object.cpp, ROBO_VOICE_OPEN .. ROBO_VOICE_PLAY), one a frame as the robot runs them.
void VoiceFrame(long long row_tick) {
    switch (g_av_row.voice) {
        case Voice::kOpen:
            CSnd.StreamOpenFast(kVoiceChannel, g_av_row.file);
            g_av_row.voice = Voice::kOpening;
            Say("row: voice open tick=" + std::to_string(row_tick));
            return;
        case Voice::kOpening:
            if (CSnd.StreamOpenState() == 0) {
                CSnd.StreamStandBy(kVoiceChannel);
                g_av_row.voice = Voice::kStandBy;
            }
            return;
        case Voice::kStandBy:
            if (CSnd.StreamOpenState() == 0) {
                CSnd.StreamSetVol(kVoiceChannel, 0x7FFF, 0x7FFF);
                CSnd.StreamPlay(kVoiceChannel);
                g_av_row.voice = Voice::kPlay;
                Say("row: voice playing tick=" + std::to_string(row_tick));
            }
            return;
        case Voice::kPlay:
            if (CSnd.StreamGetState(kVoiceChannel) == SND_STREAM_STATE_END) {
                CSnd.StreamClose(kVoiceChannel);
                g_av_row.voice = Voice::kEnded;
                const coop::link::Now now = coop::link::Status();
                Say("row: voice end tick=" + std::to_string(row_tick) + " frame=" + std::to_string(now.linked ? static_cast<long long>(now.next) : -1LL));
            }
            return;
        default:
            return;
    }
}

} // namespace

void coop::testhooks::AvRowFrame(long long row_tick) {
    Configure();
    // One frame before the link opens (LinkRowFrame opens it at -1, after this): the copy becomes a windowed player's.
    if (!g_av_row.clock_set && g_av_row.clock_copy != 0 && g_av_row.clock_copy == ThisCopy() && row_tick >= -1) {
        g_av_row.clock_set = true;
        ClockSetUnbounded(false);
        AudioShutdown();
        AudioInit(false);
        Say("row: voice clock copy=" + std::to_string(g_av_row.clock_copy) + " bounded");
    }
    if (g_av_row.voice_tick >= 0 && row_tick >= g_av_row.voice_tick) {
        VoiceFrame(row_tick);
    }
}
