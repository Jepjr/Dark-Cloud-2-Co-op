// sound_row.cpp: what this copy's mixer was asked to play (debug\test\tests\test_split_sound.py; s11-split-sound). Jep, 2026-12-21.
// DC2_ROW_SOUND=1: each frame, "row: sound <played|loop|left> port=<p> bank=<b> se=<n> voice=<v> vol=<0-127> placed=<0|1> pass=<player>
// step=<the place's step> tick=<t>" for every sound past the seam into the mixer or left to another copy of the output, and "row: sound
// state shared=<n> waits=<0|1> heard=<player> gain=<g> track=<its scene's song> ports=<port>:<volume, 256 whole>:<plays>,... voice=<v> core=<0's volume>:<1's>
// loop=<key>:<level>:<gain>... tick=<t>" (view sound_share.cpp). The mixer renders in the step's ticks with the device off, so the numbers are what players would hear.
// DC2_ROW_SOUND_ASK=<from>:<to>:<every>: in those ticks every copy asks the game's own routines for three sounds of the world, in no
// player's pass: a flat one (SYSTEM_SE_RECOVER) and one placed at each of player 1's and 2's bodies (SYSTEM_SE_PARAM_UP, _COMPLETE).
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

#include "coop/players/players.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/view/sound_share.hpp"

namespace {
// LOCAL, lifetime: process. The row's own: nothing of the step reads it.
struct SoundRow {
    bool       configured = false;
    std::FILE *log = nullptr;
    int        from = 0, to = 0, every = 0; // DC2_ROW_SOUND_ASK
};
SoundRow g_sound_row;

void Ask() {
    sndSePlay(SystemSND_ID, SYSTEM_SE_RECOVER, 0);
    int se_no = SYSTEM_SE_PARAM_UP;
    for (const int number : {1, 2}) {
        const std::optional<coop::PlayerNo> player = coop::PlayerNo::FromNumber(number);
        CActionChara                       *body = player ? coop::BodyOf(*player) : nullptr;
        if (body != nullptr) {
            float at[4] = {}, vol = 0.0f, pan = 0.0f;
            body->GetPosition(at);
            sndGetVolPan(&vol, &pan, at, 160.0f, 1200.0f); // (a body's sounds: character.cpp)
            sndSePlayVPf(SystemSND_ID, se_no, vol, pan, 0);
        }
        se_no = SYSTEM_SE_COMPLETE;
    }
}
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
        if (const char *ask = std::getenv("DC2_ROW_SOUND_ASK"); ask != nullptr) {
            std::sscanf(ask, "%d:%d:%d", &row.from, &row.to, &row.every);
        }
    }
    if (row.log == nullptr || frame < 0) {
        return;
    }
    if (row.every > 0 && frame >= row.from && frame < row.to && (frame - row.from) % row.every == 0) {
        Ask();
    }
    for (const std::string &word : TakeSoundWords()) {
        std::fprintf(row.log, "row: %s tick=%lld\n", word.c_str(), frame);
    }
    std::fprintf(row.log, "row: %s tick=%lld\n", SoundShareState().c_str(), frame);
    std::fflush(row.log);
}
