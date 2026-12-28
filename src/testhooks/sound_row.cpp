// sound_row.cpp: what this copy's mixer was asked to play (debug\test\tests\test_split_sound.py; s11-split-sound). Jep, 2026-12-21.
// DC2_ROW_SOUND=1: each frame, "row: sound <played|loop|left> port=<p> bank=<b> se=<n> voice=<v> vol=<0-127> placed=<0|1> pass=<player>
// step=<the place's step> tick=<t>" for every sound past the seam into the mixer or left to another copy of the output, and "row: sound
// state shared=<n> waits=<0|1> heard=<player> gain=<g> track=<its scene's song> ports=<port>:<volume, 256 whole>:<plays>,... voice=<v> core=<0's volume>:<1's>
// loop=<key>:<level>:<gain>... tick=<t>" (view sound_share.cpp). The mixer renders in the step's ticks with the device off, so the numbers are what players would hear.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/view/sound_share.hpp"

namespace {
// LOCAL, lifetime: process. The row's own: nothing of the step reads it.
struct SoundRow {
    bool       configured = false;
    std::FILE *log = nullptr;
};
SoundRow g_sound_row;

} // namespace

void coop::testhooks::SoundRowFrame(long long frame) {
    SoundRow &row = g_sound_row;
    if (!row.configured) {
        row.configured = true;
        const char *log = std::getenv("DC2_ROW_LOG");
        if (std::getenv("DC2_ROW_SOUND") != nullptr && log != nullptr) {
            row.log = std::fopen(log, "a");
            WatchSounds();
        }
    }
    if (row.log == nullptr || frame < 0) {
        return;
    }
    for (const std::string &word : TakeSoundWords()) {
        std::fprintf(row.log, "row: %s tick=%lld\n", word.c_str(), frame);
    }
    std::fprintf(row.log, "row: %s tick=%lld\n", SoundShareState().c_str(), frame);
    std::fflush(row.log);
}
