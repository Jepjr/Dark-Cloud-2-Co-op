// world_parts.cpp: the world's named checksum parts (checksum.hpp AddWorldPart; design-principles B1 "summed means carried").
// Jep, 2026-12-09. The parts the moments' hash proved equal between two copies on M1a and M4 (src\testhooks\moment.cpp), each
// a part of its own, so a differing frame names what differs: the world's random state, the save image (what a joiner is
// carried), every character's body, every monster, the mode. Values only: an address in carried state is never summed (the
// photos' image pointers), and a copy's own options in the save (each player's: B2) are left out but fast_time, which the step
// reads and is the session's (players\pads.cpp; message_speed is each player's own: DCO2-NEW-coop-s7-host-settings). The players' own parts are their modules' (swap, roster, trade, takes).
#include <cstddef>
#include <cstdint>

#include "coop/core/switches.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/state/step_live.hpp"
#include "coop/state/world_hold.hpp"

namespace coop::state {
namespace {

// The port's retail generator's outputs depend only on the state's low 31 bits (moment.cpp: the same mask).
constexpr std::uint32_t kRandBits = 0x7FFFFFFFu;

void RandomPart(Fields &fields) {
    const std::uint32_t state = RandWorldState() & kRandBits;
    fields.Field("world", &state, sizeof state);
}

// The save image: every byte but the photos' image pointers (an address into the save's own photo_work) and the options,
// of which the session's (fast_time) is summed alone.
void SavePart(Fields &fields) {
    CSaveData *save = GetSaveData();
    if (save == nullptr) {
        return;
    }
    const auto *base = reinterpret_cast<const unsigned char *>(save);
    const auto  offset = [&](const void *at) { return static_cast<std::size_t>(static_cast<const unsigned char *>(at) - base); };
    std::size_t from = 0;
    const auto  upto = [&](std::size_t at, std::size_t skip, const char *name) {
        if (at > from) {
            fields.Field(name, base + from, at - from);
        }
        from = at + skip;
    };
    const std::size_t config = offset(&save->config);
    bool              config_done = false;
    for (const USER_PICTURE_INFO &photo : save->user_data.invent_data.photo) {
        const std::size_t at = offset(&photo.image);
        if (!config_done && config < at) {
            upto(config, sizeof save->config, "image");
            config_done = true;
        }
        upto(at, sizeof photo.image, "image");
    }
    if (!config_done) {
        upto(config, sizeof save->config, "image");
    }
    upto(sizeof(CSaveData), 0, "image");
    fields.Field("fast_time", &save->config.fast_time, sizeof save->config.fast_time);
}

void Body(Fields &fields, CCharacter2 *chara) {
    float position[4]{};
    float rotation[4]{};
    chara->GetPosition(position);
    chara->GetRotation(rotation);
    fields.Field("position", position, sizeof position);
    fields.Field("rotation", rotation, sizeof rotation);
    fields.Field("velocity", &chara->velocity, sizeof chara->velocity);
}

void CharactersPart(Fields &fields) {
    CScene *scene = GetMainScene();
    if (scene == nullptr) {
        return;
    }
    for (int slot = 0; slot < 128; ++slot) {
        CCharacter2 *chara = scene->IsActive(SCENE_DATA_CHARA, slot) ? scene->GetCharacter(slot) : nullptr;
        if (chara != nullptr) {
            fields.Field("slot", &slot, sizeof slot);
            Body(fields, chara);
        }
    }
    // The villagers' table is the town's alone. A floor's start leaves the last town's in it (CScene::Initialize clears none of it, LoadVillager
    // does), no load of a floor makes it and no anchor carries it, so there it is each copy's own past, and nothing on a floor reads it into the
    // world (s10-floor-meets-again). Twin villagers-on-floor: summed there too, as before.
    if (PortLoopNo == LOOP_DUNGEON && !coop::SwitchOn(coop::TestSwitch::kVillagersOnFloor)) {
        return;
    }
    for (int i = 0; i < scene->villager_mngr.data_num; ++i) { // (a photo's pose: a draw once set it on one copy; its motion told a frame later)
        const CVillagerData *villager = scene->villager_mngr.GetData(i);
        if (villager != nullptr && villager->vlgr_id >= 0) {
            fields.Field("posing", &villager->ex_mode, sizeof villager->ex_mode);
            fields.Field("pose step", &villager->ex_step, sizeof villager->ex_step);
            fields.Field("pose time", &villager->ex_time, sizeof villager->ex_time);
        }
    }
}

void MonstersPart(Fields &fields) {
    if (PortLoopNo != LOOP_DUNGEON || ActiveMonster == nullptr) {
        return;
    }
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *monster = ActiveMonster->GetActiveMonster(i);
        if (monster == nullptr || monster->state == ACTIVE_MONSTER_NONE) {
            continue;
        }
        fields.Field("index", &i, sizeof i);
        Body(fields, monster);
        fields.Field("life", &monster->life, sizeof monster->life);
        fields.Field("state", &monster->state, sizeof monster->state);
        fields.Field("now_status", &monster->now_status, sizeof monster->now_status);
        fields.Field("prog_no", &monster->prog_no, sizeof monster->prog_no);
        fields.Field("damage_time", &monster->damage_time, sizeof monster->damage_time);
        fields.Field("target_dist", &monster->target_dist, sizeof monster->target_dist);
    }
}

// The mode: the game's loop, the dungeon's mode and its floor's timer and flags (the world's frame rate is the link's part
// "rate": while a menu runs at its own pace mgFrameRate is that copy's menu's).
void ModePart(Fields &fields) {
    const int loop = PortLoopNo;
    fields.Field("loop", &loop, sizeof loop);
    if (loop != LOOP_DUNGEON) {
        return;
    }
    const int mode = DngStatus.mode;
    fields.Field("dungeon_mode", &mode, sizeof mode);
    if (BattleAreaScene != nullptr) {
        fields.Field("timer", &BattleAreaScene->timer, sizeof BattleAreaScene->timer);
        fields.Field("pause_flag", &BattleAreaScene->pause_flag, sizeof BattleAreaScene->pause_flag);
        fields.Field("floor_status", &BattleAreaScene->floor_status, sizeof BattleAreaScene->floor_status);
    }
}

// The retail debug mode's flag (DebugFlag, mainloop.hpp), outside the save: the step's debug keys read it (the floor's and the
// town's debug moves and exits, dng_main.cpp and editloop.cpp), and the keys that set it read the step's pads (s7-debug-state).
// The session's, so summed: a copy whose flag differs runs another step. Carried by the moment (testhooks\moment.cpp's debug).
void DebugPart(Fields &fields) {
    const int flag = DebugFlag;
    fields.Field("flag", &flag, sizeof flag);
}

// The scene's music volume, which the scripts read (event_func.cpp's volume and relative volume: GetVolBGM, SetVolBGM), so the
// world's: a copy's own quieting of what it hears is a scale at its mixer, never this (view own_sound.cpp;
// DCO2-NEW-coop-s7-sound-owner). Its volf and the environment sound's volume only set the mixer (SetVolfBGM, SetEnvBGMVol,
// PlayEnvBGM): heard, not read, so not summed.
void MusicPart(Fields &fields) {
    CScene *scene = GetMainScene();
    if (scene == nullptr) {
        return;
    }
    const CScene::BGM_INFO *bgm = scene->GetActiveBgmInfo();
    fields.Field("vol", &bgm->vol, sizeof bgm->vol);
}

// The scene's fade (MainScene.fade, the game's one screen fade, effectlist.hpp CFadeInOut): the world's step reads it (the
// town's door and house-door events wait on its end, editevent.cpp; the buggy's, pbuggy.cpp; a town request's quick change
// its cross-fade) and steps it. A player's own menu fades a fade of its own (view own_effects.cpp BeginOwnFade;
// DCO2-NEW-coop-s7-own-fade), and a seated player's fixed camera change cross-fades a fade of its own (view camera.cpp
// CoopSeamFixCameraFade; DCO2-NEW-coop-s7-own-camera-fade). Summed: what the step reads of it and what moves it (FadeStep): its
// mode, end and alpha, and while it runs its speed, its cross flag (a town request's quick change reads it) and, in a
// cross-fade, its kind (FadeStep's end reads it); otherwise they are the last fade's, read by no step. Not summed, as no anchor
// carries them and no area start resets them all (design-principles B1, summed means carried): its colour and the cross-fade's
// rate (the draw's alone). Its capture texture is an address.
void SceneFadePart(Fields &fields) {
    CScene *scene = GetMainScene();
    if (scene == nullptr) {
        return;
    }
    const CFadeInOut &fade = scene->fade;
    fields.Field("mode", &fade.mode, sizeof fade.mode);
    fields.Field("end", &fade.end, sizeof fade.end);
    fields.Field("alpha", &fade.alpha, sizeof fade.alpha);
    if (fade.mode != FADE_MODE_NONE) {
        fields.Field("speed", &fade.speed, sizeof fade.speed);
        fields.Field("cross", &fade.cross, sizeof fade.cross);
        if (fade.cross != 0) {
            fields.Field("cross_type", &fade.cross_type, sizeof fade.cross_type);
        }
    }
    fields.Field("blur_alpha", &fade.blur_alpha, sizeof fade.blur_alpha); // (scripts set it on every copy; an area start clears it)
}

// The countdown of the place's event while it runs (EdEventInfo, the moon's: d06b03.luau:163; its monster's step reads it, moon.luau:114, and
// ends the game at 0). The game counts it in its draw (event_func.cpp:3050), so a draw too many on one copy moved that copy's alone, and nothing
// said so until the moon fell there. Not running it is the last one's, read by nothing; an area start clears it (EdEventMapInit).
void CountdownPart(Fields &fields) {
    if (EdEventInfo.stopwatch_start == 0) {
        return;
    }
    fields.Field("start", &EdEventInfo.stopwatch_start, sizeof EdEventInfo.stopwatch_start);
    fields.Field("left", &EdEventInfo.stopwatch_limit, sizeof EdEventInfo.stopwatch_limit);
}

} // namespace

void WorldPartsStart() {
    AddWorldPart("random", RandomPart);
    AddWorldPart("save", SavePart);
    AddWorldPart("characters", CharactersPart);
    AddWorldPart("monsters", MonstersPart);
    AddWorldPart("mode", ModePart);
    AddWorldPart("hold", HoldPart); // the world's hold (world_hold.hpp)
    AddWorldPart("fades", FadesPart); // the script fade-outs the step runs (step_live.hpp)
    AddWorldPart("debug", DebugPart); // the retail debug mode's flag (DCO2-NEW-coop-s7-debug-state)
    AddWorldPart("music", MusicPart); // the music volume the scripts read (DCO2-NEW-coop-s7-sound-owner)
    AddWorldPart("screen", SceneFadePart); // the scene's fade, the screen's, which the step reads (DCO2-NEW-coop-s7-own-fade)
    AddWorldPart("countdown", CountdownPart); // the event's countdown (DCO2-NEW-coop-s11-boss-return)
}

} // namespace coop::state
