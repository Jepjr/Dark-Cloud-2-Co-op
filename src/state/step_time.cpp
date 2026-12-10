// step_time.cpp: the step's time in linked play is the world's frames (step_time.hpp). Jep, 2026-12-09.
#include "coop/state/step_time.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "coop/seam/coop_seam.hpp"
#include "coop/state/game_api.hpp"

namespace coop::state {
namespace {

constexpr int kChunkFrames = 1024; // the mixer renders a tick in chunks of this many stereo frames

// SHARED, lifetime: link. The step's time: on from the link's open on every copy, its ticks run by the same frames everywhere
// (the world's, and an event movie's inside one), so every field is the same on every copy. The tick callback is the game's
// VSync routine (OnVerticalBlank, the platform clock's at the open), the same on every copy. The movie's start is written where a
// movie starts its clock: the step's (an event's movie) on every copy; an own menu's movie (the options' manual) writes it on
// its copy alone, and no step reads it then (the next event movie writes it again everywhere).
struct StepTime {
    bool              on = false;
    ClockTickCallback callback = nullptr;
    double            fraction = 0.0; // the mixer's part of a frame owed (48 kHz over 60 ticks: none)
    long long         ticks = 0;      // the step's ticks since the link opened
    long long         movie_start = 0;
};
StepTime g_time;

// CONST. How many times as fast a movie's clock runs, linked or alone: 1, but in a row (MovieSpeedForTest, before the row's first frame).
int g_movie_speed = 1;

// One step tick, as the platform's pump runs one: the tick callback, then the mixer by one tick of frames (audio_init.cpp's
// RenderTicks' budget, the remainder kept), each chunk to `out` (this copy's sound, output only) when there is one.
void Tick(void (*out)(const float *, int)) {
    if (g_time.callback != nullptr) {
        g_time.callback(0);
    }
    ++g_time.ticks;
    audio::Mixer &mixer = audio::DefaultMixer();
    const double  budget = g_time.fraction + static_cast<double>(mixer.Rate()) / ClockTickRate();
    int           frames = static_cast<int>(budget);
    g_time.fraction = budget - static_cast<double>(frames);
    std::array<float, kChunkFrames * 2> samples{};
    while (frames > 0) {
        const int count = std::min(frames, kChunkFrames);
        mixer.Render(samples.data(), count);
        if (out != nullptr) {
            out(samples.data(), count);
        }
        frames -= count;
    }
}

} // namespace

void MovieSpeedForTest(int times) {
    g_movie_speed = std::max(times, 1);
}

void StepTimeStart() {
    if (g_time.on) {
        return;
    }
    g_time = StepTime{};
    g_time.on = true;
    g_time.callback = ClockGetTickCallback();
    ClockSetTickCallback(nullptr); // the platform's ticks pace and present; the step's are the frames' (StepTimeFrame)
}

void StepTimeFrame(int ticks, void (*out)(const float *, int)) {
    if (!g_time.on) {
        return;
    }
    for (int i = 0; i < ticks; ++i) {
        Tick(out);
    }
}

void StepTimeEnd() {
    if (!g_time.on) {
        return;
    }
    ClockSetTickCallback(g_time.callback);
    g_time = StepTime{};
}

} // namespace coop::state

using namespace coop::state;

// EzBgmStep (ezbgm.cpp), first: linked, a stream moves only in the step's ticks (the mixer's render above), never one tick a
// sound step besides (the fallback for a copy whose mixer nothing renders: a windowed copy with sound off).
int CoopSeamStepAudio() {
    return g_time.on ? 1 : 0;
}

// MovieStartClock (movie.cpp), told: a movie's clock starts (Play, and each loop's start again).
void CoopSeamMovieStart() {
    g_time.movie_start = g_time.ticks;
}

// MoviePump (movie.cpp): the movie's time, in 90 kHz units. Linked, the step's ticks since its clock started (the port's tick
// formula), never the wall's; else the port's own `elapsed`.
void CoopSeamMovieClock(void (*once)(std::int64_t), std::int64_t elapsed) {
    if (g_time.on) {
        once(std::llround(static_cast<double>((g_time.ticks - g_time.movie_start) * g_movie_speed) * 90000.0 / ClockTickRate()));
        return;
    }
    once(elapsed * g_movie_speed);
}
