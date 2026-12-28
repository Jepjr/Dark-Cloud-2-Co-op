// own_sound.cpp: what each copy hears of a player's own things (view.hpp BeginOwnSound; DC1 coop_audio.hpp:10-12, :44-48 and
// SoundOwner; design-principles B1, B2; DCO2-NEW-coop-s7-sound-owner). Jep, 2026-12-14. Nothing here draws.
// Sound is presentation, as in DC1: what a copy hears is its own, so long as nothing the step reads changes with it. DC2's
// scripts read the scene's music volume (event_func.cpp's volume and relative volume: GetVolBGM, SetVolBGM), so that volume
// is the world's (state world_parts.cpp sums it, part "music"), and a copy's own quieting of the music is a scale over it at
// the mixer, never a write to it. Three things here:
// 1. A player's own menu runs the game's music lines on its copy alone: each menu close's put-back of the open's volume
//    (menumain.cpp MenuMainExit's SetVolBGM), Spectrumise's and the inventions' fades (menusys.cpp FadeOutMenuBGMVol,
//    FadeInMenuBGMVol, StepMenuBGM), the aquarium's lower volume and its quiet environment sound (menuaqua.cpp SetVolfBGM,
//    menucommon.cpp StopEnvSoundMenu). Inside a part of the player's own, the scene's music volume fields (the music's vol
//    and volf, the environment sound's volf and vol) hold the player's own (taken from the world's at its menu's first part,
//    dropped at its close) and its sound ids none (-1: the game's own sndSetSeVol and sndSetSeVolf write no mixer for them),
//    so the game's lines run as they are on the player's values (game-routines-first); the world's wait outside the part,
//    untouched, and a world script that sets the volume while the menu is open stands on every copy. What the owner hears is
//    its menu's change as a scale over the world's: its own volume over the world's when it was taken, on the music's and the
//    environment's driver ports (CoopSeamPortVolume, at both of the game's writes of a port's volume, CSound::SetVol and the
//    song start CSound::SQ_Play: the game's volume times the scale, DC1's SoundCoopMusicScale). While its menu's manual movie
//    shows, the owner hears none of the world's music or environment: the game stops both for the movie (menuop.cpp
//    ManualMusicStop), which in an own menu leaves the world's music be (CoopSeamManualMusic), so its owner's copy quiets them
//    instead (DC1's per-copy music volume, DCO-330/614/922; the own-menu-music ledger's named leftover).
// 2. A stream a part opens is the player's own channel (CoopSeamStreamChannel): the game's one stream channel, 1, is the
//    world's script voice (event_func.cpp, snd_mngr.cpp), which a message window reads (nd_meswin.cpp) and which, linked,
//    moves in the step's ticks on every copy (state/step_time.hpp); the inventions' create jingle (inventmn.cpp) opened,
//    played and closed it on the menu's copy alone.
// 3. A menu sound of the game's system set played in a player's pass is that player's: heard on the copies that seat it only
//    (DC1 SoundOwner menu_only, coop_audio.cpp MenuSound: the menu's own sounds and the lock-on; drift-players U12). Here: the
//    cursor, decide, page, an item's move, return and discard, cancel, equip, window, denied and number sounds, the lock-on
//    and its release. Every other system sound (a pickup, a recovery, a level up, an idea, the message window's) stays every
//    copy's, as DC1's does, and so does every sound while an event or a sub game is taken (a script's _SYS_SE_PLAY): they go
//    with what every copy shows.
// 4. A friend's Ridepod's line (players ridepod_voice.hpp) is placed where it stands, and kept out of this copy's pad.
// 5. A fallen player's call for help is its hero's hurt voice (HelpVoice): the sound the game's damage routine plays from the hero's own
//    bank for every hero (actionchara.cpp:3145). DC1 plays the member's attack shout, which it finds by one number for every member; DC2's
//    attack sounds are keyed in each hero's motions (character.cpp SePlay), no number of theirs is every hero's.
// 6. A menu with a song of its own (a shop's page: menushop.cpp loads it as the scene's music and puts the scene's back) has the scene's second
//    music for it (CScene::bgm[1], port 11, which the game never uses): inside its parts that one is the active one, so the page's own lines
//    load and play it there, and the world's song goes on where it is, unheard on this copy until the menu closes (OwnMenuSong; own-event.md).
// 7. The low-life beep is each player's own, on its own life (CoopSeamLowLife; DC1 coop_audio.cpp PartnerWeaponWarning).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <utility>

#include "coop/core/stream_channels.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/ridepod_voice.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/sound_share.hpp"
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: process. By the player's row, where the banks its own event's script loads lie on the copies that seat it
// (CoopSeamEventSoundLoad); emptied at each load.
struct EventSounds {
    alignas(64) u_long128 bytes[EVENT_SND_BUFFER_SIZE];
    mgCMemory memory;
};
EventSounds g_event_sounds[kMaxPlayers];

constexpr int kDriverPorts = 16;    // the driver's ports (sound.cpp MIDI_PORT_COUNT; the mixer's)

// The music volume a menu's lines read and write: the scene's active music (BGM_INFO vol, volf) and its environment sound
// (env_bgm_volf, env_bgm_vol).
struct MusicVolume {
    int   vol = 127;
    float volf = 1.0f;
    float env_volf = 1.0f;
    float env_vol = 0.0f;
};

MusicVolume VolumeOf(CScene &scene) {
    const CScene::BGM_INFO *bgm = scene.GetActiveBgmInfo();
    return MusicVolume{bgm->vol, bgm->volf, scene.env_bgm_volf, scene.env_bgm_vol};
}

void PutVolume(CScene &scene, const MusicVolume &volume) {
    CScene::BGM_INFO *bgm = scene.GetActiveBgmInfo();
    bgm->vol = volume.vol;
    bgm->volf = volume.volf;
    scene.env_bgm_volf = volume.env_volf;
    scene.env_bgm_vol = volume.env_vol;
}

// A player's own music on this copy: as its menu's lines left it, the world's when it was taken, and whether its menu's movie
// showed at its last part's end.
struct OwnMusic {
    bool        taken = false;
    MusicVolume own;
    MusicVolume at_open;
    bool        movie = false;
    bool        song = false; // its menu has a song of its own, the scene's second music
};
// LOCAL, lifetime: floor (a place's start drops it; within one, it is taken at the first part of a player's own menu and
// dropped at its close). Each player's own music on this copy.
struct OwnMusics {
    OwnMusic rows[kMaxPlayers];
};
OwnMusics g_own_music;

// LOCAL, lifetime: tick (a part begins and ends inside one frame). The part whose music is in the scene now: its player, the
// scene, the world's fields and sound ids it holds meanwhile.
struct MusicPart {
    std::optional<PlayerNo> player;
    CScene                 *scene = nullptr;
    MusicVolume             world;
    s32                     snd_id = -1;
    s32                     env_id = -1;
};
MusicPart g_music_part;

// LOCAL, lifetime: process. What this copy hears of the music: each driver port's volume as the game last set it (-1: not
// yet; CoopSeamPortVolume sees every set from the start), and the scales over the music's and the environment's ports.
struct Heard {
    int   game[kDriverPorts] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    float music = 1.0f;
    float env = 1.0f;
};
Heard g_heard;

// The driver port a game port's sounds play on (snd_mngr.cpp sndInitPort's table: the music's sequences on its sq_port), -1.
int DriverPortOf(int game_port) {
    const sndPortInfo &info = PortInfo[game_port];
    const int          port = info.sq_port >= 0 ? info.sq_port : info.port;
    return port >= 0 && port < kDriverPorts ? port : -1;
}

float ScaleOf(int port) {
    if (port < 0) {
        return 1.0f;
    }
    if (port == DriverPortOf(SND_PORT_BGM)) {
        return g_heard.music;
    }
    return port == DriverPortOf(SND_PORT_ENV) ? g_heard.env : 1.0f;
}

int Scaled(int port, int volume) {
    const float scale = ScaleOf(port) * SharedPortGain(port); // (this copy's own, and the output's one music: sound_share.cpp)
    return scale >= 1.0f ? volume : static_cast<int>(std::lround(static_cast<float>(volume) * scale));
}

float Ratio(float own, float world) {
    return world > 0.0f ? std::clamp(own / world, 0.0f, 1.0f) : 1.0f;
}

// The game's volume of a port times its scale, into the mixer (the port's volume as the game's own writes put it).
void Apply(int port) {
    if (port >= 0 && g_heard.game[port] >= 0) {
        audio::DefaultMixer().SetVolume(port, Scaled(port, g_heard.game[port]));
    }
}

// The scales from every player's own music on this copy (the quietest: one speaker), the ports set again when one moved.
void Rescale() {
    float music = 1.0f;
    float env = 1.0f;
    for (const OwnMusic &row : g_own_music.rows) {
        if (!row.taken) {
            continue;
        }
        if (row.movie) {
            music = 0.0f;
            env = 0.0f;
            continue;
        }
        music = row.song ? 0.0f : std::min(music, Ratio(static_cast<float>(row.own.vol) * row.own.volf, static_cast<float>(row.at_open.vol) * row.at_open.volf));
        env = std::min(env, Ratio(row.own.env_volf, row.at_open.env_volf));
    }
    if (music == g_heard.music && env == g_heard.env) {
        return;
    }
    g_heard.music = music;
    g_heard.env = env;
    Apply(DriverPortOf(SND_PORT_BGM));
    Apply(DriverPortOf(SND_PORT_ENV));
}

// The world's fields and sound ids back in the scene, the part's own kept in its row (or dropped: the part's record reset).
void MusicOut(bool keep) {
    CScene   &scene = *g_music_part.scene;
    OwnMusic &row = g_own_music.rows[g_music_part.player->row()];
    scene.bgm_no = 0; // (the world's own is the active one)
    if (keep) {
        row.own = VolumeOf(scene);
        row.movie = audio::DefaultMixer().IsPlaying(kMoviePortAudioPort); // (only its menu runs a movie in its part)
    }
    PutVolume(scene, g_music_part.world);
    scene.GetActiveBgmInfo()->snd_id = g_music_part.snd_id;
    scene.se_env_id = g_music_part.env_id;
    g_music_part = MusicPart{};
}

// LOCAL, lifetime: tick. The part whose sounds run now (its streams are its own): its player.
struct SoundPart {
    std::optional<PlayerNo> player;
    bool                    ui = false; // a window of ours sounds: this copy's alone (ui_native.cpp Sound)
    std::optional<PlayerNo> hurt; // (whose low-life warning runs: inside its one call of the game's lines)
    std::optional<PlayerNo> caller; // (whose voice HelpVoice is playing: inside its one call of the game's sound routine)
};
SoundPart g_sound_part;

// LOCAL, lifetime: process. The menu sounds of each player's passes this copy played or left out (a row's numbers).
struct PassSounds {
    PassSoundsSeen rows[kMaxPlayers];
};
PassSounds g_pass_sounds;

void SaySound(PlayerNo player, int se_no, bool played) {
    PassSoundsSeen &seen = g_pass_sounds.rows[player.row()];
    ++(played ? seen.played : seen.left);
    seen.last_se = se_no;
}

// A menu sound of the system set (DC1's MenuSound: the menu's own sounds, cursor to refuse, and the lock-on).
bool MenuSound(int se_no) {
    switch (se_no) {
        case SYSTEM_SE_CURSOR:
        case SYSTEM_SE_DECIDE:
        case SYSTEM_SE_PAGE:
        case SYSTEM_SE_ITEM_MOVE:
        case SYSTEM_SE_ITEM_RETURN:
        case SYSTEM_SE_CANCEL:
        case SYSTEM_SE_ITEM_DISCARD:
        case SYSTEM_SE_EQUIP:
        case SYSTEM_SE_WINDOW:
        case SYSTEM_SE_DENIED:
        case SYSTEM_SE_NUMBER:
        case SYSTEM_SE_LOCK_ON:
        case SYSTEM_SE_LOCK_OFF:
            return true;
        default:
            return false;
    }
}

constexpr int   kHurtVoice = 0x24;              // the hero's hurt voice in its own bank (actionchara.cpp:3145)
constexpr float kNear = 160.0f, kFar = 1200.0f; // a body's sounds (character.cpp's own sndGetVolPan)
constexpr int   kFullVolume = 0x7FFF;           // (the game's own for a Ridepod's line: dng_object.cpp ROBO_VOICE_STANDBY)

// A friend's Ridepod's line as loud as it is near this copy's camera, on its side (the mixer's pan law: the near side whole, the far one
// falling in a line). A player's own is flat and whole, as the game has it.
void PlaceRidepodLine(PlayerNo rider) {
    CActionChara *body = BodyOf(rider);
    if (body == nullptr || OwnRow(rider).seat.has_value()) {
        return;
    }
    sceVu0FVECTOR pos{};
    body->GetPosition(pos);
    float vol = 0.0f;
    float pan = 0.0f;
    sndGetVolPan(&vol, &pan, pos, kNear, kFar);
    vol = std::clamp(vol, 0.0f, 1.0f) * static_cast<float>(kFullVolume);
    pan = std::clamp(pan, -1.0f, 1.0f);
    CSnd.StreamSetVol(RidepodStreamOf(rider), static_cast<int>(vol * (1.0f - std::max(pan, 0.0f))),
                      static_cast<int>(vol * (1.0f + std::min(pan, 0.0f))));
}

} // namespace

PassSoundsSeen PassSoundsOf(PlayerNo player) {
    return g_pass_sounds.rows[player.row()];
}

void HelpVoice(PlayerNo caller) {
    bool hears = false;
    for (PlayerNo player : AllPlayers()) {
        hears = hears || (player != caller && OwnRow(player).seat.has_value() && InPlace(player));
    }
    const CActionChara *body = BodyOf(caller);
    if (!hears || body == nullptr) {
        return;
    }
    const auto bank = static_cast<unsigned int>(body->sound_info.se_bank);
    if (sndGetSeDefVol(bank, kHurtVoice) <= 0) {
        coop::LogLine("view: player %d's call for help: its hero's bank %08x has no sound %d\n", caller.number(), bank, kHurtVoice);
        return;
    }
    g_sound_part.caller = caller;
    sndSePlay(bank, kHurtVoice, 0);
    g_sound_part.caller.reset();
}

void BeginOwnSound(PlayerNo player) {
    g_sound_part = SoundPart{player};
    CScene *scene = GetMainScene();
    if (g_music_part.player || scene == nullptr) {
        return;
    }
    OwnMusic &row = g_own_music.rows[player.row()];
    if (!row.taken) {
        row = OwnMusic{true, VolumeOf(*scene), VolumeOf(*scene), false, row.song};
    }
    CScene::BGM_INFO *bgm = scene->GetActiveBgmInfo();
    g_music_part = MusicPart{player, scene, VolumeOf(*scene), bgm->snd_id, scene->se_env_id};
    PutVolume(*scene, row.own); // the player's own in; the world's waits in the part
    bgm->snd_id = -1;
    scene->se_env_id = -1;
    if (row.song) {
        scene->bgm_no = 1;
    }
}

void OwnMenuSong(PlayerNo player) {
    CScene *const scene = GetMainScene();
    if (scene == nullptr) {
        return;
    }
    scene->bgm[1].Init();
    scene->bgm[1].vol = scene->bgm[1].play_no = 0;
    scene->bgm[1].volf = 1.0f;
    g_own_music.rows[player.row()].song = true;
}

void EndOwnSound() {
    g_sound_part = SoundPart{};
    if (!g_music_part.player) {
        return;
    }
    MusicOut(true);
    Rescale();
}

// The player's own menu closed (menu.cpp CloseMenu), or the player left: its own music goes, and this copy hears the world's.
void DropOwnMusic(PlayerNo player) {
    if (std::exchange(g_own_music.rows[player.row()], OwnMusic{}).song) {
        sndInitPort(SND_PORT_BGM2); // (a page that ended before its own stop)
        if (CScene *const scene = GetMainScene(); scene != nullptr) {
            scene->bgm[1].Init();
        }
    }
    Rescale();
}

// The record registry's line for g_own_music (start.cpp): a place's start loads its own music, so a menu's is none.
void ResetOwnMusic(PlayerNo player) {
    DropOwnMusic(player);
}

// The record registry's lines for g_music_part and g_sound_part (start.cpp): a part begins and ends in one frame; one reset
// inside it puts the world's values back.
void ResetMusicPart(PlayerNo player) {
    if (g_music_part.player == player) {
        MusicOut(false);
    }
}

void ResetSoundPart(PlayerNo player) {
    if (g_sound_part.player == player) {
        g_sound_part = SoundPart{};
    }
}

float HeardMusicScale() {
    return g_heard.music;
}

float HeardEnvScale() {
    return g_heard.env;
}

int GamePortVolume(int driver_port) {
    return driver_port >= 0 && driver_port < kDriverPorts ? g_heard.game[driver_port] : -1;
}

void PutPortVolume(int driver_port) {
    Apply(driver_port);
}

OwnUiSound::OwnUiSound() {
    g_sound_part.ui = true;
}

OwnUiSound::~OwnUiSound() {
    g_sound_part.ui = false;
}

int PlayedMusicVolume() {
    const int port = DriverPortOf(SND_PORT_BGM);
    return port >= 0 ? audio::DefaultMixer().Volume(port) : -1;
}

} // namespace coop

// CSound::SetVol and CSound::SQ_Play (sound.cpp), first: a port's volume into the mixer, in its units (256 whole), the game's
// two writes of it. Kept as the game's; the music's and the environment's ports are played at it times this copy's scale.
void CoopSeamPortVolume(int port, int *volume) {
    if (port < 0 || port >= coop::kDriverPorts || volume == nullptr) {
        return;
    }
    coop::g_heard.game[port] = *volume;
    *volume = coop::Scaled(port, *volume);
}

// CShopMenu::KeyStep (menushop.cpp), at its page's end, after its song is stopped and before the scene's is put back and the sounds are stepped once more:
// 1 in a player's own menu, whose scene's song never stopped.
int CoopSeamShopSongOver() {
    return coop::g_music_part.player && coop::g_own_music.rows[coop::g_music_part.player->row()].song ? 1 : 0;
}

// CSound's stream calls (sound.cpp), first: a stream a part of a player's own runs is the player's own channel (a channel the
// game never opens), so the world's channel, the script voice's, stays as the world left it on every copy.
// A Ridepod's voice runs on its rider's channel, whoever's part it runs in (players ridepod_voice.hpp); a town's own talk's on its player's,
// so two talks speak at once and neither ends the other's line (players taker.hpp TalkVoiceNow).
void CoopSeamStreamChannel(int *channel) {
    if (const std::optional<coop::PlayerNo> rider = coop::RidepodVoiceNow(); channel != nullptr && rider) {
        *channel = coop::RidepodStreamOf(*rider);
        return;
    }
    if (channel != nullptr && coop::g_sound_part.player) {
        *channel = coop::OwnStreamOf(*coop::g_sound_part.player);
        return;
    }
    if (const std::optional<coop::PlayerNo> talks = coop::TalkVoiceNow(); channel != nullptr && *channel == coop::kWorldStream && talks) {
        *channel = coop::TalkStreamOf(*talks);
    }
}

// CRoboVoiceSystem::StopVoice and Step (dng_object.cpp), around their work, told: its streams are the rider's channel meanwhile, and a
// friend's line that plays is placed after each step.
void CoopSeamRidepodVoice(int on) {
    if (on != 0) {
        coop::BeginRidepodVoice();
        return;
    }
    if (const std::optional<coop::PlayerNo> rider = coop::RidepodVoiceNow(); rider && coop::PassingPlayer() == rider && VoiceUnit.status == ROBO_VOICE_PLAY) {
        coop::PlaceRidepodLine(*rider);
    }
    coop::EndRidepodVoice();
}

// RouteSlot (ezbgm.cpp), first: a friend's Ridepod's line is not this copy's player's, so it does not come out of its pad.
int CoopSeamPadSpeakerOff() {
    const std::optional<coop::PlayerNo> rider = coop::RidepodVoiceNow();
    return rider && !coop::OwnRow(*rider).seat.has_value() ? 1 : 0;
}

// The pause's two sounds (PauseFrame, PauseEnd: nowload.cpp), around each, told: the pause is this copy's player's own act, so they are
// this copy's alone, whether the pause is a player's own or the game's.
void CoopSeamPauseSays(int on) {
    coop::g_sound_part.ui = on != 0;
}

// _SND_LOAD_SOUND (event_func.cpp), before it empties the port: the bank of a player's own event is that one's copy's alone, as its sounds are, in
// memory of its own. Right for one player a copy alone: two whom one copy seats (a split screen) still share the one port, which the later empties, so
// the first one's event falls silent (the ledger's open line on port 8). The number the script
// keeps is the same on every copy: a port emptied first gives its first bank (snd_mngr.cpp SoundLoadBundleData). Port 4 has the floor's battle
// theme: the place's, as ever.
int CoopSeamEventSoundLoad(int port, unsigned int *pack, int *sound_id) {
    const std::optional<coop::PlayerNo> player = coop::EventScriptOf();
    if (!player || port == SND_PORT_EVENT) {
        return 0;
    }
    if (coop::OwnRow(*player).seat) {
        coop::EventSounds &own = coop::g_event_sounds[player->row()];
        sndInitPort(port);
        own.memory.stSetBuffer(own.bytes, EVENT_SND_BUFFER_SIZE);
        own.memory.stReset();
        sndLoadSound(port, pack, &own.memory);
    }
    *sound_id = (port & 255) << 24;
    EdEventInfo.snd_id[port] = *sound_id;
    EdEventInfo.last_snd_id = *sound_id;
    return 1;
}

// StatusWarningSnd (dng_event.cpp): the low-life beep. The game's lines ran once a step, outside the players' passes, on the floor's holder's life, and
// every copy played that beep. Each member's own pass runs them on its own life and count (the swap set's "StatusWarningSnd counter"), and its own
// copy plays its beep (CoopSeamSoundLeftOut).
void CoopSeamLowLife(void (*warning)()) {
    coop::EachMemberPass([&](std::optional<coop::PlayerNo> player) {
        if (!player) {
            warning(); // (the plain game)
            return;
        }
        coop::g_sound_part.hurt = player;
        warning();
        coop::g_sound_part.hurt.reset();
    }, [](coop::PlayerNo) { return true; });
}

// sndSePlaySeID (snd_mngr.cpp), first: 1 leaves the sound out on this copy. A menu sound of the system set played in a player's
// pass is that player's: played on the copies that seat it (its own part's run on its copy alone, and the plain game, play it
// as ever).
int CoopSeamSoundLeftOut(unsigned int snd_id, int se_no) {
    if (coop::TalkEnds()) {
        return 1; // (its rest is unseen and unheard: talk_end.ipp)
    }
    if (coop::g_sound_part.caller) { // (said here: the game's own sound routine has it)
        coop::LogLine("view: the game plays sound %d of bank %08x: player %d's call for help\n", se_no, snd_id, coop::g_sound_part.caller->number());
    }
    if (const std::optional<coop::PlayerNo> hurt = coop::g_sound_part.hurt) {
        return coop::OwnRow(*hurt).seat ? 0 : 1; // (its own copy's, in a split screen each half's)
    }
    if (coop::g_sound_part.player || coop::g_sound_part.ui) {
        return 0; // (this copy's alone)
    }
    if (const std::optional<coop::PlayerNo> player = coop::EventScriptOf()) {
        return coop::OwnRow(*player).seat ? 0 : 1; // (its own event's script: its player's copy alone)
    }
    const auto shared = [&] { return coop::SoundElsewhere(snd_id, se_no, coop::g_sound_part.caller, coop::g_sound_part.caller.has_value()) ? 1 : 0; };
    if (snd_id != SystemSND_ID || !coop::MenuSound(se_no)) {
        return shared();
    }
    const std::optional<coop::PlayerNo> player = coop::PassingPlayer();
    const bool scene = coop::EventTakerNow().has_value() && !(coop::ShooterNow() && player && !coop::Shoots(*player)); // (beside a Spheda shot: its own)
    if (!player && !scene && !coop::SubGameTakerNow() && !coop::EventRuns()) {
        return 0; // (no player's step made it: this copy's own menus and windows)
    }
    if (!player || scene || coop::SubGameTakerNow()) {
        return shared(); // (an event's or a sub game's sounds, a script's _SYS_SE_PLAY among them, go with a scene every copy runs)
    }
    const bool left = !coop::OwnRow(*player).seat.has_value();
    coop::SaySound(*player, se_no, !left);
    if (left) {
        coop::LogLine("players: sound %d of player %d's pass left out on this copy\n", se_no, player->number());
    }
    return left ? 1 : 0;
}
