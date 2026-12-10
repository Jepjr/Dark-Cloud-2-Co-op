// sound_board.hpp: the copies that play into one audio output (the same speakers), and which of them plays what (plan.md stage 11;
// s11-split-sound). Jep, 2026-12-21. DC1's coop_audioboard.cpp (DCO-335) with its rules of coop_audio.cpp (StepMusicDirector, LoopHere):
// a named shared record an output, a slot a copy. Audio facts only: a copy reads the others' slots, writes its own, and decides what
// its own mixer plays; nothing of it is a game's state. A board that cannot be opened is a copy alone (it plays everything). No game in it.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "coop/core/max_players.hpp"

namespace coop::split {

inline constexpr int kBoardLoops = 12;

// A background loop a copy's game keeps running: which (the same number for the same sound on every copy; 0: none), the level its
// own camera gives it (0 to 127), and whether this copy plays it now.
struct BoardLoop {
    std::int32_t key = 0;
    std::int32_t level = 0;
    std::int32_t playing = 0;
};
// A copy's music: its track (-1 none), whether it plays, the battle music's share (0 to 100), a boss's floor.
struct BoardMusic {
    std::int32_t track = -1;
    std::int32_t playing = 0;
    std::int32_t battle = 0;
    std::int32_t boss = 0;
};
// What a copy says of itself, whole, each frame.
struct BoardWord {
    std::int32_t                       player = 0; // its player's number, 0 in no session
    std::int32_t                       order = 0;  // the pane's view, or which copy on the PC it is: who goes first with no player
    std::int32_t                       heard = 0;  // the player whose music it says is heard (0: none yet)
    float                              volume = 1.0f; // its own master volume
    // Whether what its mixer plays can be heard now: its sounds and loops, and its music. Not in its player's pause (its sounds are
    // faded), in a load (nothing renders), under its player's own movie (its music is at 0). One that cannot be heard plays nothing
    // for the others.
    std::int32_t                       sounds = 1;
    std::int32_t                       songs = 1;
    BoardMusic                         music;
    std::array<BoardLoop, kBoardLoops> loops{};
};

// What a copy says of its mixer, from what the mixer itself does. Its sounds: `core` is the volume of their core now, `goal` the one a
// fade takes it to: on its way to nothing it counts as there. Its songs: `scale` its own player's menu's over its music, `plays` whether
// a sequence plays at a volume, `held` whether a pause stopped one that did (silence of its own, no song asked, is not held).
bool SoundsHeard(float core, float goal);
bool SongsHeard(float scale, bool plays, bool held);
// What it says while a linked load of its runs: whose it is stays, so it is a member of its output all along and the music comes back
// after its hold and crossfade; of what it plays, nothing.
BoardWord WordInLoad(const BoardWord &last);
// What it says as a mode ends (a town, a floor, the title). In a linked load: WordInLoad's. Else its session, if it was in one, went
// with the mode: no player and no song; a copy in none keeps its word on its song (a New Game's load plays the title's on).
BoardWord WordAtModeEnd(const BoardWord &last, bool loading);
// Whether a copy in no session keeps its music silent: beside any copy in one, and beside an earlier one in none whose music is heard.
bool MusicWaits(const BoardWord &mine, const std::vector<BoardWord> &beside);

class SoundBoard {
public:
    // The board of an output (its name, any text), with this process's slot taken; nothing when it cannot be had.
    static std::unique_ptr<SoundBoard> Open(const std::string &output);
    ~SoundBoard(); // (its slot let go)
    void Say(const BoardWord &word);
    // The other copies whose process still runs, as each last said (one being written is read again next time: its last whole word stands).
    std::vector<BoardWord> Words();

    struct Shared; // (sound_board.cpp's: the mapping's layout)

private:
    SoundBoard() = default;
    static constexpr int kSlots = kMaxPlayers * 2; // (room for a copy that ended and has not been cleared yet)

    void                         *mapping_ = nullptr;
    Shared                       *shared_ = nullptr;
    int                           mine_ = -1;
    std::array<BoardWord, kSlots>     last_{};
    std::array<std::uint32_t, kSlots> last_pid_{};
};

// The music's rule (DC1 MusicPick): whose copy's music the output plays, of the members in player order: a boss's floor, else the
// loudest battle, else the track most of them play, else the first. 0 with no member. *fight: a boss or a battle decided it.
int MusicPick(const std::vector<BoardWord> &members, bool *fight);

// The one music of the output as this copy hears it (DC1 StepMusicDirector). Step, once a frame, `ticks` 60ths of a second after the last,
// among the members whose music can be heard: when the one heard no longer can, the next is whole in that frame (as for one that has gone).
class MusicDirector {
public:
    void  Step(int self, const std::vector<BoardWord> &members, float ticks);
    void  Alone();  // alone on its output: at once whole
    void  Silent(); // in no session, another copy of the output in one: at once nothing
    int   heard() const { return heard_; }
    float gain() const { return gain_; }

private:
    int   heard_ = 0;
    int   candidate_ = 0;
    float held_ = 0.0f;
    float gain_ = 1.0f;
    bool  shared_ = false;
};

// Whether this copy plays the loop (DC1 LoopHere): the copy that hears it loudest, the one playing it kept until another is a fifth
// louder, a tie to the lower player. One whose sounds cannot be heard hears it at nothing.
bool LoopHere(int self, const BoardLoop &mine, const std::vector<BoardWord> &members);
// A loop's gain a step nearer its answer: a quarter of a second end to end.
float LoopRamp(float gain, bool here, float ticks);

} // namespace coop::split
