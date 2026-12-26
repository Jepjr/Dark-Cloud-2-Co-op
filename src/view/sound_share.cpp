// sound_share.cpp: sound_share.hpp. Jep, 2026-12-21. DC1's coop_audio.cpp (SplitHears, SplitFlat, NearestPlayer, PlacedVolPan, LoopHere,
// StepMusicDirector, CoopAudioStep's first player's volume) on DC2's sounds; the board and the game-free rules are split\sound_board.hpp.
// Reads the step's bodies and places, writes only this copy's mixer: a gain, or a key-on not sent. Never a scene's volume, a sequence's
// state or a stream's: scripts read those (event_func.cpp's volume and state, nd_meswin.cpp's voice). What is whose: debug\notes\split-sound.md.
// One rule: a copy that cannot be heard (its player's pause, a load, its player's own movie: split::BoardWord sounds, songs) plays
// nothing for the others; the next that can takes it at once, and it goes back after.
// Twins: split-sound-all (every copy plays everything, as before), split-music-each (each copy its own music), split-pause-holds (a copy
// that cannot be heard keeps what it has).
#include "coop/view/sound_share.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <span>
#include <string_view>
#include <utility>

#include <SDL3/SDL_audio.h>

#include "coop/core/log_line.hpp"
#include "coop/core/stream_channels.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/sound_board.hpp"
#include "coop/view/copy_number.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

constexpr int kMusicPorts[] = {0, 2, 3}; // the driver's sequence ports: the scene's music, an event's (a floor's battle music), the second music's
constexpr int kEnvPort = 1;
constexpr int kSoundCore = 1; // the core a pause fades (nowload.cpp PauseFrame's SeCoreVol)
constexpr int kLoopKept = 20; // frames a loop's record stands after the game last set it (DC1 kLoopKeepSteps)
constexpr int kLoopRecords = split::kBoardLoops;
constexpr int kSongPorts[] = {SND_PORT_BGM, SND_PORT_EVENT, SND_PORT_BGM2}; // the game's ports of those
constexpr int kLookFrames = 60; // the output's name is looked up again (the default device may change)

struct Loop {
    split::BoardLoop at;
    float            gain = -1.0f; // (-1: its first answer is taken at once)
    int              age = 0;
};
// The last sound the game placed (sndGetVolPan) and the one it is about to play there (sndSePlayVPf).
struct Placed {
    bool  there = false;
    float pos[4] = {}, near_dist = 0.0f, far_dist = 0.0f, vol = 0.0f, pan = 0.0f;
};
struct Stream {
    bool set = false;
    int  left = 0, right = 0;
    bool here = true;
};
// LOCAL, lifetime: process. This copy's sound: whom it shares its output with, and what it plays. Nothing of the step reads it.
struct Share {
    std::string                        output;
    int                                look = 0;
    std::unique_ptr<split::SoundBoard> board;
    std::vector<split::BoardWord>      members; // the output's copies in a session, this one among them, in player order; under two: alone
    int                                self = 0;
    split::BoardWord                   mine; // as this copy last said it
    bool                               loading = false; // a linked load runs: its frames, if it draws any, render no sound
    const split::Ring                 *ring = nullptr;  // the window's when the output's name was last looked up
    bool                               waits = false; // in no session while a copy of its output goes first: its music and surroundings are silent, its sounds are nobody else's
    bool                               looked = false;
    split::MusicDirector               music;
    std::array<Loop, kLoopRecords>     loops{};
    float                              volume = -1.0f, own_volume = -1.0f; // the master volume last put here, and what its own setting was
    float                              mic[4] = {}; // the listener as the game last set it (sndSetMicPos)
    Placed                             placed;
    unsigned int                       next_id = ~0u; // (the one about to play)
    int                                next_se = -1;
    bool                               next_placed = false;
    CLoopSeMngr                       *in_loops = nullptr; // (its Step runs)
    bool                               touched = false;    // the loops with no volume of their own may stand at a gain
    bool                               asking = false; // (our own question of the game's routine)
    int                                movie = 0;      // a movie plays: 1 this copy's own (a menu's), 2 the world's
    std::array<Stream, kStreamChannels> streams{};
    bool                               watched = false;
    std::vector<std::string>           words;
    std::string                        said;
};
Share g_share;

bool Shared() {
    return g_share.members.size() > 1 && !SwitchOn(TestSwitch::kSplitSoundAll);
}

bool Waits() {
    return g_share.waits && !SwitchOn(TestSwitch::kSplitSoundAll);
}

// Whether that player's copy plays into this output and its sounds can be heard now.
bool Heard(PlayerNo player) {
    return std::any_of(g_share.members.begin(), g_share.members.end(),
                       [&](const split::BoardWord &m) { return m.player == player.number() && m.sounds != 0; });
}

bool Mine(PlayerNo player) {
    return player.number() == g_share.self;
}

// The first player heard on this output in this copy's place, leaving one out; nothing when none is.
std::optional<PlayerNo> FirstHere(std::optional<PlayerNo> but = std::nullopt) {
    for (PlayerNo player : AllPlayers()) {
        if (player != but && Heard(player) && InPlace(player)) {
            return player;
        }
    }
    return std::nullopt;
}

// The nearest one to a place, by its body (a tie: the lower player).
std::optional<PlayerNo> NearestHere(const float *at) {
    std::optional<PlayerNo> best;
    float                   nearest = 0.0f;
    for (PlayerNo player : AllPlayers()) {
        CActionChara *body = Heard(player) && InPlace(player) ? BodyOf(player) : nullptr;
        if (body == nullptr) {
            continue;
        }
        float pos[4] = {}, to[4] = {at[0], at[1], at[2], 1.0f};
        body->GetPosition(pos);
        const float far = mgDistVector(pos, to);
        if (!best || far < nearest) {
            best = player;
            nearest = far;
        }
    }
    return best ? best : FirstHere();
}

// Whose hero's own bank it is (a bank of the character port, bodies' sound_info), or nothing.
std::optional<PlayerNo> OwnerOfBank(unsigned int snd_id) {
    if (((snd_id >> 24) & 0xFF) != SND_PORT_CHARA) {
        return std::nullopt;
    }
    for (PlayerNo player : AllPlayers()) {
        const CActionChara *body = InPlace(player) ? BodyOf(player) : nullptr;
        if (body != nullptr && ((static_cast<unsigned int>(body->sound_info.se_bank) ^ snd_id) & 0xFFFF0000u) == 0) {
            return player;
        }
    }
    return std::nullopt;
}

bool Scene() {
    return EventRuns() || EventTakerNow().has_value();
}

// The copy a world's sound with no place of its own is played by: its owner's, else the first here. Nobody heard of the output here
// (this copy between two places, or paused alone in its own): its own.
bool FlatHere(std::optional<PlayerNo> owner) {
    if (owner && !Scene() && Heard(*owner)) {
        return Mine(*owner);
    }
    const std::optional<PlayerNo> first = FirstHere();
    return !first || Mine(*first);
}

std::string OutputName() {
    if (const split::Pane &pane = split::ThisPane(); pane.ring != nullptr) {
        const char *session = std::getenv("DC2_SPLIT"); // (present\split_view.cpp: the ring's name)
        return std::string("window:") + (session != nullptr ? session : "");
    }
    if (!AudioOutputRunning()) {
        return "";
    }
    const char *driver = SDL_GetCurrentAudioDriver();
    if (driver == nullptr || std::string_view(driver) == "dummy" || std::string_view(driver) == "disk") {
        return "";
    }
    const char *device = SDL_GetAudioDeviceName(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
    return std::string("device:") + (device != nullptr ? device : "default") + "|" + std::to_string(CopyFolderWord());
}

split::BoardMusic MusicNow() {
    split::BoardMusic music;
    CScene           *scene = GetMainScene();
    if (scene == nullptr) {
        return music;
    }
    const CScene::BGM_INFO *bgm = scene->GetActiveBgmInfo();
    music.track = bgm->load_no >= 0 ? bgm->load_no * 100 + std::max(bgm->play_no, 0) : -1;
    music.playing = bgm->port >= 0 && bgm->port < SND_PORT_NUM && audio::DefaultMixer().IsPlaying(PortInfo[bgm->port].sq_port) ? 1 : 0;
    if (CurrentPlace() == Place::kDungeon && BattleAreaScene != nullptr) {
        music.battle = static_cast<int>(std::clamp(BattleAreaScene->battle_bgm_vol, 0.0f, 1.0f) * 100.0f);
        music.boss = BattleAreaScene->boss_map != 0 ? 1 : 0;
    }
    return music;
}

// A loop's record, found or made (the oldest gives way).
Loop &RecordOf(std::int32_t key) {
    Loop *oldest = &g_share.loops[0];
    for (Loop &loop : g_share.loops) {
        if (loop.at.key == key) {
            return loop;
        }
        if (loop.at.key == 0 || (oldest->at.key != 0 && loop.age > oldest->age)) {
            oldest = &loop;
        }
    }
    *oldest = Loop{};
    oldest->at.key = key;
    return *oldest;
}

// The gain of a loop this copy's game keeps at a level now. owner: whose it is, when it has no place.
float LoopGain(std::int32_t key, int level, bool flat, std::optional<PlayerNo> owner) {
    Loop &loop = RecordOf(key);
    loop.at.level = level;
    loop.age = 0;
    const bool here = !Shared() ? true : flat ? FlatHere(owner) : split::LoopHere(g_share.self, loop.at, g_share.members);
    loop.at.playing = here ? 1 : 0;
    if (loop.gain < 0.0f || !Shared()) {
        loop.gain = here ? 1.0f : 0.0f;
    }
    return loop.gain;
}

std::int32_t EnvKey() {
    const CScene *scene = GetMainScene();
    return scene == nullptr ? 0 : (SND_PORT_ENV << 24) | ((scene->se_env_no & 0xFFF) << 12) | (scene->env_bgm_no & 0xFFF);
}

bool EnvLoops() {
    const CScene *scene = GetMainScene();
    return scene != nullptr && scene->env_bgm_no >= 0;
}

// Whether this copy plays the stream (the menus' own channels: only their player's copy has them).
bool StreamHere(int channel) {
    if (channel != 1 && (channel < kFirstRidepodStream || channel >= kFirstRidepodStream + kMaxPlayers)) {
        return true;
    }
    if (CurrentPlace() == Place::kTown && channel != kWorldStream) { // (a talk's: its player's copy's alone, until the talk is the place's)
        const std::optional<PlayerNo> talks = PlayerNo::FromRow(channel - kFirstRidepodStream);
        return talks && HasEvent(*talks) ? OwnRow(*talks).seat.has_value() : !Shared() || FlatHere(std::nullopt);
    }
    if (!Shared()) {
        return true;
    }
    return FlatHere(channel == 1 ? std::nullopt : PlayerNo::FromRow(channel - kFirstRidepodStream));
}

bool MovieHere() {
    return g_share.movie != 2 || (Waits() ? false : !Shared() || FlatHere(std::nullopt));
}

void Note(const char *what, unsigned int snd_id, int se_no, int vol, int voice) {
    if (!g_share.watched) {
        return;
    }
    const std::optional<PlayerNo> pass = PassingPlayer();
    char                          line[160];
    std::snprintf(line, sizeof line, "sound %s port=%u bank=%u se=%d voice=%d vol=%d placed=%d pass=%d step=%lu", what, (snd_id >> 24) & 0xFF,
                  (snd_id >> 16) & 0xFF, se_no, voice, vol, g_share.next_placed ? 1 : 0, pass ? pass->number() : 0, PlaceSteps());
    g_share.words.emplace_back(line);
}

// This copy's word to the board and the others' from it.
void ReadBoard() {
    Share &s = g_share;
    if (s.look-- <= 0 || split::ThisPane().ring != s.ring) {
        s.look = kLookFrames;
        s.ring = split::ThisPane().ring;
        if (std::string name = OutputName(); name != s.output) {
            s.output = std::move(name);
            s.board.reset();
            s.board = s.output.empty() ? nullptr : split::SoundBoard::Open(s.output);
        }
    }
    s.members.clear();
    s.waits = false;
    const std::optional<PlayerNo> view = ViewPlayer();
    s.self = view ? view->number() : s.loading ? s.mine.player : 0; // (a load's new place has no bodies yet: it is that player's all along)
    if (s.board == nullptr) {
        return;
    }
    const split::Pane &pane = split::ThisPane();
    split::BoardWord   mine;
    mine.player = s.self;
    mine.order = pane.ring != nullptr ? pane.view : CopyNumberNow();
    mine.heard = s.music.heard();
    mine.volume = SettingsGet().master_volume;
    mine.music = MusicNow();
    for (int i = 0; i < kLoopRecords; i++) {
        mine.loops[i] = s.loops[i].at;
    }
    if (!SwitchOn(TestSwitch::kSplitPauseHolds)) {
        const bool plays = std::any_of(std::begin(kMusicPorts), std::end(kMusicPorts),
                                       [](int port) { return GamePortVolume(port) > 0 && audio::DefaultMixer().IsPlaying(port); });
        const bool held = std::any_of(std::begin(kSongPorts), std::end(kSongPorts), [](int port) {
            return PortInfo[port].sq_state == SND_SQ_STATE_PAUSE || PortInfo[port].sq_state == SND_SQ_STATE_PORT_PAUSE;
        });
        mine.sounds = split::SoundsHeard(audio::DefaultMixer().CoreVolume(kSoundCore), sndGetMasterVol(kSoundCore)) ? 1 : 0;
        mine.songs = split::SongsHeard(HeardMusicScale(), plays, held) ? 1 : 0;
    }
    if (s.loading && !SwitchOn(TestSwitch::kSplitPauseHolds)) {
        mine = split::WordInLoad(mine);
    }
    s.board->Say(mine);
    s.mine = mine;
    float volume = mine.volume;
    int   first = mine.order;
    const std::vector<split::BoardWord> beside = s.board->Words();
    s.waits = split::MusicWaits(mine, beside);
    for (const split::BoardWord &word : beside) {
        if (pane.ring != nullptr && word.order < first) { // every pane plays at the first pane's volume (DC1 SplitSessionVolume)
            first = word.order;
            volume = word.volume;
        }
        if (s.self != 0 && word.player != 0 && word.player != s.self) {
            s.members.push_back(word);
        }
    }
    if (s.self != 0) {
        s.members.push_back(mine);
        std::sort(s.members.begin(), s.members.end(), [](const auto &a, const auto &b) { return a.player < b.player; });
    }
    if (pane.ring != nullptr && (volume != s.volume || mine.volume != s.own_volume)) {
        s.volume = volume;
        s.own_volume = mine.volume;
        audio::DefaultMixer().SetMasterGain(volume);
    }
}

void SayGroup() {
    std::string line = "output '" + g_share.output + "' players";
    for (const split::BoardWord &member : g_share.members) {
        line += " " + std::to_string(member.player) + (member.sounds != 0 ? "" : " (not heard)");
    }
    line += g_share.waits ? " (in no session: no music or surroundings beside them)" : "";
    if (line != g_share.said) {
        g_share.said = line;
        LogLine("sound: player %d: %s\n", g_share.self, line.c_str());
    }
}

} // namespace

void SoundShareLoads(bool loading) {
    Share &s = g_share;
    s.loading = loading;
    if (!loading || s.board == nullptr || SwitchOn(TestSwitch::kSplitPauseHolds)) { // (over: its next frame says so, the first that sounds)
        return;
    }
    s.mine = split::WordInLoad(s.mine);
    if (Shared() && !SwitchOn(TestSwitch::kSplitMusicEach)) { // (a door's or a floor's load may draw no frame: its music is given up here)
        for (split::BoardWord &member : s.members) {
            member = member.player == s.self ? s.mine : member;
        }
        s.music.Step(s.self, s.members, 0.0f);
        s.mine.heard = s.music.heard();
    }
    s.board->Say(s.mine);
}

void SoundShareModeOver() {
    Share &s = g_share;
    if (s.board == nullptr) {
        return;
    }
    s.mine = split::WordAtModeEnd(s.mine, s.loading);
    s.board->Say(s.mine);
}

void SoundShareFrame() {
    Share      &s = g_share;
    const bool  was = Shared() || Waits();
    const auto  count = s.members.size();
    ReadBoard();
    SayGroup();
    const float ticks = std::max(mgGetNowFrameRate(), 1.0f);
    if (SwitchOn(TestSwitch::kSplitMusicEach) || (!Shared() && !Waits())) {
        s.music.Alone();
    } else if (Waits()) {
        s.music.Silent();
    } else {
        s.music.Step(s.self, s.members, ticks);
    }
    if (!was && !Shared() && !Waits()) {
        for (Loop &loop : s.loops) {
            loop = Loop{};
        }
        return; // (alone, and was: nothing of the mixer is touched)
    }
    if (s.members.size() < count) { // (a copy has gone: what it played is taken over whole, at the game's next set of it)
        for (Loop &loop : s.loops) {
            loop.gain = loop.at.playing != 0 ? 1.0f : -1.0f;
        }
    }
    if (EnvLoops()) {
        LoopGain(EnvKey(), static_cast<int>(static_cast<float>(std::max(GamePortVolume(kEnvPort), 0) * 127 / audio::kFullPortVolume) * HeardEnvScale()),
                 false, std::nullopt);
    }
    for (Loop &loop : s.loops) {
        if (loop.at.key == 0) {
            continue;
        }
        if (!WorldHeld() && ++loop.age > kLoopKept) { // (held, the game sets none of them, and they sound on)
            loop = Loop{};
        } else if (loop.gain >= 0.0f) {
            loop.gain = split::LoopRamp(loop.gain, loop.at.playing != 0, ticks);
        }
    }
    for (const int port : kMusicPorts) {
        PutPortVolume(port);
    }
    PutPortVolume(kEnvPort);
    for (int channel = 0; channel < kStreamChannels; channel++) {
        if (Stream &stream = s.streams[channel]; stream.set && stream.here != StreamHere(channel)) {
            CSnd.StreamSetVol(channel, stream.left, stream.right);
        }
    }
    if (s.movie != 0) {
        if (audio::DefaultMixer().IsPlaying(kMoviePortAudioPort)) {
            audio::DefaultMixer().SetVolume(kMoviePortAudioPort, MovieHere() ? audio::kFullPortVolume : 0);
        } else {
            s.movie = 0;
        }
    }
}

float SharedPortGain(int driver_port) {
    if (std::find(std::begin(kMusicPorts), std::end(kMusicPorts), driver_port) != std::end(kMusicPorts)) {
        return g_share.music.gain();
    }
    if (driver_port == kEnvPort && Waits()) {
        return 0.0f; // (with its music: the title's song is its scene's surroundings, title.cpp TitleModeInit)
    }
    if (driver_port != kEnvPort || !Shared() || !EnvLoops()) {
        return 1.0f;
    }
    for (const Loop &loop : g_share.loops) {
        if (loop.at.key == EnvKey() && loop.gain >= 0.0f) {
            return loop.gain;
        }
    }
    return 0.0f; // (its first answer comes with this frame's end)
}

bool SoundElsewhere(unsigned int snd_id, int se_no, std::optional<PlayerNo> owner, bool help) {
    Share     &s = g_share;
    const bool placed = s.next_id == snd_id && s.next_se == se_no;
    s.next_id = ~0u;
    s.next_se = -1;
    s.next_placed = placed;
    const int port = static_cast<int>((snd_id >> 24) & 0xFF);
    if (!Shared() || s.in_loops != nullptr || port == SND_PORT_OB) {
        return false; // (a loop runs everywhere, at its gain)
    }
    const sndBankInfo *bank = port < SND_PORT_NUM ? PortInfo[port].GetBank(static_cast<int>((snd_id >> 16) & 0xFF)) : nullptr;
    const auto         se = bank != nullptr ? bank->GetSe(se_no) : std::nullopt;
    if (se && se->type == SND_SE_TYPE_SQ) {
        return false; // (a sequence's state is the scripts': it plays, its port at 0)
    }
    bool here = false;
    const std::optional<PlayerNo> pass = owner ? owner : PassingPlayer() ? PassingPlayer() : OwnerOfBank(snd_id);
    if (help) {
        const std::optional<PlayerNo> first = FirstHere(owner);
        here = !first || Mine(*first);
    } else if (Scene() || (pass && Heard(*pass))) {
        here = FlatHere(pass);
    } else if (placed) {
        here = NearestHere(s.placed.pos).value_or(*PlayerNo::FromNumber(s.self)) == *PlayerNo::FromNumber(s.self);
    } else if (float at[4] = {}; port == SND_PORT_ENEMY && nowMonster != nullptr) {
        nowMonster->GetPosition(at);
        here = NearestHere(at).value_or(*PlayerNo::FromNumber(s.self)) == *PlayerNo::FromNumber(s.self);
    } else {
        here = FlatHere(std::nullopt);
    }
    if (!here) {
        Note("left", snd_id, se_no, -1, 0);
    }
    return !here;
}

void SharedStream(int channel, int *left, int *right) {
    if (channel < 0 || channel >= kStreamChannels) {
        return;
    }
    const bool here = StreamHere(channel);
    g_share.streams[channel] = Stream{true, *left, *right, here};
    if (!here) {
        *left = 0;
        *right = 0;
    }
}

void WatchSounds() {
    g_share.watched = true;
}

std::vector<std::string> TakeSoundWords() {
    return std::exchange(g_share.words, {});
}

std::string SoundShareState() {
    const Share &s = g_share;
    char         line[320];
    auto        &mixer = audio::DefaultMixer();
    std::snprintf(line, sizeof line, "sound state shared=%zu waits=%d heard=%d gain=%.3f track=%d ports=0:%d:%d,1:%d:%d,2:%d:%d,3:%d:%d voice=%d core=%.2f:%.2f", s.members.size(),
                  s.waits ? 1 : 0, s.music.heard(), s.music.gain(), MusicNow().track, mixer.Volume(0), mixer.IsPlaying(0) ? 1 : 0, mixer.Volume(1),
                  mixer.IsPlaying(1) ? 1 : 0, mixer.Volume(2), mixer.IsPlaying(2) ? 1 : 0, mixer.Volume(3), mixer.IsPlaying(3) ? 1 : 0,
                  s.streams[1].set ? (s.streams[1].here ? s.streams[1].left : 0) : -1, mixer.CoreVolume(0), mixer.CoreVolume(1));
    std::string out = line;
    for (const Loop &loop : s.loops) {
        if (loop.at.key != 0) {
            std::snprintf(line, sizeof line, " loop=%x:%d:%.2f", static_cast<unsigned>(loop.at.key), loop.at.level, loop.gain);
            out += line;
        }
    }
    return out;
}

} // namespace coop

// sndSetMicPos (snd_mngr.cpp), told: where this copy listens from.
void CoopSeamSoundListener(const float *position) {
    std::copy(position, position + 4, coop::g_share.mic);
}

// sndGetVolPan (snd_mngr.cpp), last, told: a sound's place, and the volume and side the game made of it.
void CoopSeamSoundPlaced(float vol, float pan, const float *pos, float near_dist, float far_dist) {
    if (coop::g_share.asking) {
        return;
    }
    coop::Placed &placed = coop::g_share.placed;
    placed = coop::Placed{true, {pos[0], pos[1], pos[2], 1.0f}, near_dist, far_dist, vol, pan};
}

// sndSePlayVPf (snd_mngr.cpp), first: a placed sound. Beside another copy of this output it is as loud as from this copy's player's
// body, on the side its camera has it (DC1 PlacedVolPan): the game's own routine asked of a place that far off in the same direction. A
// scene's stays its camera's.
void CoopSeamSoundPlacing(unsigned int snd_id, int se_no, float *vol, float pan) {
    using namespace coop;
    Share &s = g_share;
    if (!s.placed.there || s.placed.vol != *vol || s.placed.pan != pan) {
        return; // (not the sound the game placed last)
    }
    s.next_id = snd_id;
    s.next_se = se_no;
    const std::optional<PlayerNo> self = PlayerNo::FromNumber(s.self);
    CActionChara                 *body = Shared() && self && InPlace(*self) && !Scene() ? BodyOf(*self) : nullptr;
    if (body == nullptr) {
        return;
    }
    float stands[4] = {}, there[4] = {};
    body->GetPosition(stands);
    const float from_mic = mgDistVector(s.placed.pos, s.mic);
    if (from_mic <= 0.0f) {
        return;
    }
    const float scale = mgDistVector(s.placed.pos, stands) / from_mic;
    for (int i = 0; i < 3; i++) {
        there[i] = s.mic[i] + (s.placed.pos[i] - s.mic[i]) * std::max(scale, 0.001f);
    }
    there[3] = 1.0f;
    float side = 0.0f;
    s.asking = true;
    sndGetVolPan(vol, &side, there, s.placed.near_dist, s.placed.far_dist);
    s.asking = false;
}

// CLoopSeMngr::Step (snd_mngr.cpp), around its work (1, then 0), told: the sounds started in it are loops. A loop with no volume of
// its own is never set again by the game, so beside another copy it is here, each step, at this copy's gain.
void CoopSeamLoopSounds(CLoopSeMngr *loops, int on) {
    using namespace coop;
    g_share.in_loops = on != 0 ? loops : nullptr;
    const bool shares = Shared();
    if (on == 0 || (!shares && !g_share.touched)) {
        return;
    }
    g_share.touched = shares; // (alone again: once more, whole)
    for (const SND_LOOP_SE_SEQ &entry : loops->Entries()) {
        if (static_cast<int>(entry.se_id) >= 0 && entry.count > 0 && entry.vol < 0.0f) {
            sndSetSeVol(entry.se_id, sndGetSeNo(entry.se_id), -1, entry.voice);
        }
    }
}

// sndSePlaySeID and sndSetSeVol (snd_mngr.cpp), after the sequences' part: the volume of a sound going to the mixer; a loop's times
// this copy's gain. (A loop: a map source's, port OB, or one of CLoopSeMngr's.)
void CoopSeamLoopVolume(unsigned int snd_id, int se_no, int *vol, int voice, int starts) {
    using namespace coop;
    const int  port = static_cast<int>((snd_id >> 24) & 0xFF);
    const bool source = port == SND_PORT_OB;
    if ((source || g_share.in_loops != nullptr) && Shared()) {
        const std::int32_t key = ((port & 0x7F) << 24) | ((se_no & 0xFF) << 16) | (voice & 0xFFFF);
        const std::optional<PlayerNo> owner = OwnerOfBank(snd_id);
        bool flat = false;
        for (const SND_LOOP_SE_SEQ &entry : source ? std::span<SND_LOOP_SE_SEQ>{} : g_share.in_loops->Entries()) {
            flat = flat || (entry.se_id == sndCreateID(snd_id, se_no) && entry.voice == voice && entry.vol < 0.0f);
        }
        *vol = static_cast<int>(static_cast<float>(*vol) * LoopGain(key, *vol, flat, owner) + 0.5f);
    }
    if (starts != 0) {
        Note(source || g_share.in_loops != nullptr ? "loop" : "played", snd_id, se_no, *vol, voice);
    }
}

// CSound::StreamSetVol (sound.cpp), first, after its channel: a stream another copy of this output plays runs here at 0.
void CoopSeamStreamVolume(int channel, int *left, int *right) {
    coop::SharedStream(channel, left, right);
}

// MovieStartAudio (movie.cpp), before it plays: a story's movie sounds on one copy of the output, a menu's own on its player's.
void CoopSeamMovieSound() {
    using namespace coop;
    g_share.movie = MenuOwner() ? 1 : 2;
    if (!MovieHere()) {
        audio::DefaultMixer().SetVolume(kMoviePortAudioPort, 0);
    }
}
