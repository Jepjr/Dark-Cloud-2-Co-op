// sound_out.cpp: this copy's sound in linked play, output only (view.hpp SoundOut*; state/step_time.hpp). Jep, 2026-12-09.
// Linked, the mixer renders in the step's ticks on the game thread (state StepTimeFrame); this copy's device plays what they made
// from a ring, and nothing of it reaches the step (DC1 DCO-949: a copy's own sound never writes memory the step or a scene reads).
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace {

constexpr std::uint64_t kRingFrames = 1u << 14; // stereo frames the ring holds: 341 ms at the mixer's 48 kHz
constexpr std::uint64_t kStartFrames = 2400;    // the device starts (and starts again after running dry) from 50 ms held
constexpr std::uint64_t kMostFrames = 6400;     // past 133 ms held (a copy that caught up, a paused device) the oldest go

// LOCAL, lifetime: link. What the platform did before the link (whether this copy's mixer rendered from the platform clock's
// ticks: a headless copy), and whether this copy's device plays the ring.
struct SoundOut {
    bool on = false;
    bool was_tick = false; // AudioUsesTickClock() before the link: AudioInit(true) gives it back
    bool device = false;
};
SoundOut g_out;

// LOCAL, lifetime: link. The sound this copy's device plays. One writer (the game thread, SoundOutPush) and one reader (the
// device's thread, Play). Counts are stereo frames since the link opened.
struct Ring {
    std::array<float, kRingFrames * 2> samples{};
    std::atomic<std::uint64_t>         written{0};
    std::atomic<std::uint64_t>         read{0};
    bool                               playing = false; // the device's thread only: it plays, or waits for kStartFrames
};
Ring g_ring;

// The device's thread (platform AudioOutputStart's pull): the ring's oldest frames, silence when it ran dry. Never the mixer.
void Play(void *, float *out, int frames) {
    const std::uint64_t written = g_ring.written.load(std::memory_order_acquire);
    std::uint64_t       read = g_ring.read.load(std::memory_order_relaxed);
    std::uint64_t       held = written - read;
    if (!g_ring.playing && held >= kStartFrames) {
        g_ring.playing = true;
    }
    if (g_ring.playing && held > kMostFrames) {
        read = written - kStartFrames;
        held = kStartFrames;
    }
    const auto n = g_ring.playing ? static_cast<int>(std::min<std::uint64_t>(held, static_cast<std::uint64_t>(frames))) : 0;
    for (int i = 0; i < n; ++i) {
        const std::uint64_t at = ((read + static_cast<std::uint64_t>(i)) & (kRingFrames - 1)) * 2;
        out[i * 2] = g_ring.samples[at];
        out[i * 2 + 1] = g_ring.samples[at + 1];
    }
    std::fill(out + n * 2, out + frames * 2, 0.0f);
    if (n < frames) {
        g_ring.playing = false; // ran dry: wait for kStartFrames again rather than play crumbs
    }
    g_ring.read.store(read + static_cast<std::uint64_t>(n), std::memory_order_release);
}

} // namespace

void coop::SoundOutStart() {
    if (g_out.on) {
        return;
    }
    g_out = SoundOut{};
    g_out.on = true;
    g_out.was_tick = AudioUsesTickClock();
    AudioShutdown(); // every other render of the mixer off: the platform's tick hook, the device's thread, a capture
    g_ring.written.store(0, std::memory_order_relaxed);
    g_ring.read.store(0, std::memory_order_relaxed);
    g_ring.playing = false;
    // The device, when this copy plays sound (not DC2_AUDIO=off, a device there), plays the ring (platform/audio.hpp).
    g_out.device = AudioOutputStart(audio::DefaultMixer().Rate(), Play, nullptr);
}

// The game thread: frames the step's tick rendered, into the ring (when it is full the newest go: the device skips forward).
void coop::SoundOutPush(const float *samples, int frames) {
    if (!g_out.device) {
        return;
    }
    const std::uint64_t read = g_ring.read.load(std::memory_order_acquire);
    const std::uint64_t written = g_ring.written.load(std::memory_order_relaxed);
    const std::uint64_t room = kRingFrames - (written - read);
    const auto          n = static_cast<int>(std::min<std::uint64_t>(room, static_cast<std::uint64_t>(frames)));
    for (int i = 0; i < n; ++i) {
        const std::uint64_t at = ((written + static_cast<std::uint64_t>(i)) & (kRingFrames - 1)) * 2;
        g_ring.samples[at] = samples[i * 2];
        g_ring.samples[at + 1] = samples[i * 2 + 1];
    }
    g_ring.written.store(written + static_cast<std::uint64_t>(n), std::memory_order_release);
}

// This copy's audio as before the link (main.cpp's start: AudioInit(headless)).
void coop::SoundOutEnd() {
    if (!g_out.on) {
        return;
    }
    AudioShutdown();
    AudioInit(g_out.was_tick);
    g_out = SoundOut{};
}
