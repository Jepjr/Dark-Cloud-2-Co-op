// shot.cpp: a Spheda shot is its player's alone (shot.hpp; s10-spheda). Jep, 2026-12-20.
// DC1's answer, followed: the player's own loop values held beside the world's and put in around its own step (coop_fishing.cpp; here
// as georama_own.cpp's BuilderPass holds a builder's loop mode). DC2 differs: a shot is an event script, and the game has one.
#include "coop/players/shot.hpp"

#include <algorithm>
#include <array>
#include <iterator>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/body_files.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/taker.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

// The course's scene characters (minigame.luau set_up_sphida_course: two balls, the pin's two parts) and the shot's own (d01.luau
// sphida_shot: the cup's effect); the body's weapon (the scene's third slot), which the shot's script hides.
constexpr int kBalls[] = {8, 9}, kCourse[] = {8, 9, 10, 11}, kCupEffect = 12, kWeapon = 2;
constexpr int kKeptMost = 8;

// What a shot has of its own and the floor has one of.
struct LoopValues {
    int   mode = 0, active_camera = 0, before_camera = 0;
    s8    bar_show = 0, bar_show_old = 0;
    float bar_rate = 0.0f, bar_speed = 0.0f;
};

struct KeptEvent {
    int event = -1;
    int player = 0; // its number (0: nobody's, the floor's own)
};

// SHARED, lifetime: floor. The shot that runs: its player, its own loop values, the projection its script set, where the course stood
// as it began (a shot called off never happened), and the events kept until it is over. Written by the step's passes alone, the same on
// every copy. Summed: the world part "shot"; sum: carried.
struct ShotHeld {
    std::optional<PlayerNo>          of;
    std::optional<PlayerNo>          bar_of; // whose status bar is its own: the shooter's, until it has slid back in after the shot
    LoopValues                       own;
    float                            projection = 0.0f;
    float                            ball[4]{};
    int                              ball_col = 0, par = 0, boxes = 0;
    std::array<KeptEvent, kKeptMost> kept{};
    int                              kept_count = 0;
};
ShotHeld g_shot;

// SHARED, lifetime: tick. The world's values while the shot's are in the globals (a pass, or a draw on this copy, which puts them back
// as it found them), and whether they are.
struct ShotIn {
    bool       in = false;
    bool       bar_only = false; // only the status bar: the shot is over, its player's bar still slides in
    LoopValues world;
    float      projection = 0.0f;
};
ShotIn g_shot_in;

LoopValues Now() {
    const CScene          &scene = *DngMainScene;
    const DNG_BATTLE_AREA &area = *BattleAreaScene;
    return {DngStatus.mode, scene.active_camera, scene.before_camera, area.statusbar_show, area.statusbar_show_old, area.statusbar_rate, area.statusbar_speed};
}

void PutBar(const LoopValues &values) {
    BattleAreaScene->statusbar_show = values.bar_show;
    BattleAreaScene->statusbar_show_old = values.bar_show_old;
    BattleAreaScene->statusbar_rate = values.bar_rate;
    BattleAreaScene->statusbar_speed = values.bar_speed;
}

void Put(const LoopValues &values) {
    DngStatus.mode = values.mode;
    DngMainScene->active_camera = values.active_camera;
    DngMainScene->before_camera = values.before_camera;
    PutBar(values);
}

void In() {
    g_shot_in = ShotIn{true, false, Now(), mgGetProjection()};
    Put(g_shot.own);
}

void Out() {
    Put(g_shot_in.world);
    mgSetProjection(g_shot_in.projection);
    g_shot_in = ShotIn{};
}

int BoxesHere() {
    int boxes = 0;
    for (int i = 0; TreasureBoxMan != nullptr && i < TREASURE_BOX_MAX; ++i) {
        boxes += TreasureBoxMan->box[i].state != TREASURE_BOX_STATE_NONE ? 1 : 0;
    }
    return boxes;
}

void ShotPart(state::Fields &fields) {
    const int of = g_shot.of ? g_shot.of->number() : 0, bar = g_shot.bar_of ? g_shot.bar_of->number() : 0;
    fields.Field("of", &of, sizeof of);
    fields.Field("bar_of", &bar, sizeof bar);
    fields.Field("mode", &g_shot.own.mode, sizeof g_shot.own.mode);
    for (const KeptEvent &kept : g_shot.kept) {
        fields.Field("kept", &kept, sizeof kept);
    }
}

} // namespace

std::optional<PlayerNo> ShooterNow() {
    return g_shot.of;
}

bool Shoots(PlayerNo player) {
    return g_shot.of == player;
}

mgCCamera *ShotCamera() {
    return g_shot.of && DngMainScene != nullptr ? DngMainScene->GetCamera(g_shot.own.active_camera) : nullptr;
}

void BeginShot(PlayerNo player) {
    const LoopValues shot = Now();
    const CSphida   &sphida = *GetSphidaPtr();
    g_shot.of = g_shot.bar_of = player;
    g_shot.own = shot;
    g_shot.projection = mgGetProjection();
    std::copy(std::begin(sphida.ball_pos), std::end(sphida.ball_pos), g_shot.ball);
    g_shot.ball_col = sphida.ball_col;
    g_shot.par = sphida.par_count;
    g_shot.boxes = BoxesHere();
    DngStatus.mode = DNG_STATUS_FIELD; // (a shot starts from the field alone: sphida.cpp Step; its camera is the field's, 0)
    DngMainScene->active_camera = DngMainScene->before_camera = 0;
    if (!SwitchOn(TestSwitch::kEventFilesInFrame)) { // (the one bank its script enters, with its models: sphida_shot)
        ReadBanksAhead({"snd2/mon/en_900.sound.json"}, "a Spheda shot's");
    }
    LogLine("players: player %d's Spheda shot begins, its own: the floor goes on", player.number());
}

void ShotPassIn(PlayerNo player) {
    if (Shoots(player) && !g_shot_in.in) {
        In();
    }
}

void ShotPassOut(PlayerNo player) {
    if (!g_shot_in.in || (g_shot.of && !Shoots(player))) {
        return;
    }
    g_shot.own = Now();
    const int  mode = g_shot.own.mode, camera = g_shot.own.active_camera, before = g_shot.own.before_camera;
    g_shot.projection = mgGetProjection();
    Out();
    if (mode == DNG_STATUS_EVENT) {
        return;
    }
    g_shot.of.reset();
    if (mode != DNG_STATUS_FIELD) { // (the event's menu, or its way out: the whole floor's, as any event's)
        DngStatus.mode = mode;
        DngMainScene->active_camera = camera;
        DngMainScene->before_camera = before;
    }
    LogLine("players: player %d's Spheda shot is over (mode %d)", player.number(), mode);
}

void ShotTick(int (*run)()) {
    const CBattleCharaInfo *const info = GetBattleCharaInfo();
    if (info != nullptr && const_cast<CBattleCharaInfo *>(info)->GetNowHp_i() <= 0) {
        CallShotOff("has fallen");
        return;
    }
    run();
    if (CSphida *sphida = GetSphidaPtr(); sphida != nullptr) {
        sphida->red_mark.draw_request = 0; // (the event's own step of Spheda asks the ball's mark, which the field's draw would show)
    }
}

void CallShotOff(const char *why) {
    if (!g_shot.of) {
        return;
    }
    const PlayerNo player = *g_shot.of;
    LogLine("players: player %d's Spheda shot is called off: it %s", player.number(), why);
    // The script ends as the game ends one that asks no more (event.cpp EventLoop), and what it had set up goes as its own end lets it go
    // (d01.luau finish_sphida_shot): the panel, the cup's effect, its motions on the body, the hidden weapon.
    EventScript.end = 1;
    EdEventInfo.request = EVENT_REQUEST_NONE;
    EdEventInfo.command_mode = EVENT_COMMAND_RUN;
    EdEventEnd();
    if (ClsMes *window = GetEventMessage(0); window != nullptr) {
        window->mes_no = -1;
        window->open = 0;
    }
    CScene *const scene = DngMainScene;
    if (CCharacter2 *effect = scene->GetCharacter(kCupEffect); effect != nullptr) {
        if (const int block = scene->GetCharaTexb(kCupEffect); block >= 0) {
            mgTexManager.DeleteBlock(block);
        }
        scene->DeleteChara(kCupEffect);
    }
    if (PassingPlayer() == player) { // (its body is in: a leaver's goes as a whole)
        if (CCharacter2 *body = scene->GetCharacter(scene->player_chara); body != nullptr) {
            body->DeleteExtMotion();
        }
        if (CCharacter2 *weapon = scene->GetCharacter(kWeapon); weapon != nullptr) {
            weapon->Show(1);
        }
    }
    if (CSphida *sphida = GetSphidaPtr(); sphida != nullptr) {
        sphida->status_flag = sphida->minimap_flag = sphida->mm_line_flag = 0;
        sphida->red_mark.draw_request = 0;
        const bool cup = sphida->play_flag != 0 && BoxesHere() > g_shot.boxes; // (its prize stands on the floor already: the hole is done)
        if (cup) {
            for (int slot : kCourse) {
                scene->DeleteChara(slot);
            }
            sphida->play_flag = 0;
        } else if (sphida->play_flag != 0) { // (the shot never happened: the ball where it lay, for whoever plays next)
            std::copy(std::begin(g_shot.ball), std::end(g_shot.ball), sphida->ball_pos);
            sphida->ball_col = g_shot.ball_col;
            sphida->par_count = g_shot.par;
            for (int slot : kCourse) {
                scene->SetActive(SCENE_DATA_CHARA, slot);
            }
            scene->ResetActive(SCENE_DATA_CHARA, kBalls[sphida->ball_col == 0 ? 0 : 1]);
            for (int slot : kBalls) {
                if (CCharacter2 *ball = scene->GetCharacter(slot); ball != nullptr) {
                    ball->SetPosition(g_shot.ball);
                }
            }
        }
    }
    UseUpEvent();
    if (g_shot_in.in) { // (inside its pass: the pass's end puts the world's values back)
        DngStatus.mode = DNG_STATUS_FIELD;
        DngMainScene->active_camera = 0;
    } else {
        g_shot.of.reset();
    }
    g_shot.bar_of.reset();
}

void ShotLeaves(PlayerNo player) {
    if (!Shoots(player) || DngMainScene == nullptr) {
        return;
    }
    const bool pass = BeginOwnPass(player);
    CallShotOff("has left");
    if (pass) {
        EndOwnPass();
    }
}

bool ShotViewIn(PlayerNo player) {
    if (g_shot_in.in) {
        return false;
    }
    if (Shoots(player)) {
        In();
        mgSetProjection(g_shot.projection);
        return true;
    }
    if (g_shot.bar_of == player) {
        g_shot_in = ShotIn{true, true, Now(), mgGetProjection()};
        PutBar(g_shot.own);
        return true;
    }
    return false;
}

void ShotViewOut() {
    Out();
}

void ShotBarStep(const std::function<void()> &once) {
    once();
    if (!g_shot.bar_of) {
        return;
    }
    const LoopValues world = Now();
    PutBar(g_shot.own);
    once();
    const LoopValues own = Now();
    g_shot.own.bar_show = own.bar_show;
    g_shot.own.bar_show_old = own.bar_show_old;
    g_shot.own.bar_rate = own.bar_rate;
    PutBar(world);
    if (!g_shot.of && (own.bar_rate >= 1.0f || world.bar_show == 0)) { // (in again, or another event hides everyone's)
        g_shot.bar_of.reset();
    }
}

void KeepAsked(std::optional<PlayerNo> player) {
    const KeptEvent asked{DngMainScene->event_run != 0 ? DngMainScene->event_no : BattleAreaScene->script.event_no, player ? player->number() : 0};
    DngMainScene->event_run = 0;
    BattleAreaScene->script.event_no = -1;
    for (int i = 0; i < g_shot.kept_count; ++i) {
        if (g_shot.kept[i].event == asked.event && g_shot.kept[i].player == asked.player) {
            return;
        }
    }
    if (g_shot.kept_count == kKeptMost) {
        LogLine("players: event %d of player %d is lost: %d are kept already", asked.event, asked.player, kKeptMost);
        return;
    }
    g_shot.kept[g_shot.kept_count++] = asked;
    LogLine("players: event %d of player %d waits for player %d's shot to end", asked.event, asked.player, g_shot.of ? g_shot.of->number() : 0);
}

void AskKept() {
    while (!g_shot.of && g_shot.kept_count > 0 && !AskedNow().event) {
        const KeptEvent kept = g_shot.kept[0];
        std::move(g_shot.kept.begin() + 1, g_shot.kept.end(), g_shot.kept.begin());
        g_shot.kept.back() = KeptEvent{};
        --g_shot.kept_count;
        const std::optional<PlayerNo> player = PlayerNo::FromNumber(kept.player);
        if (kept.player != 0 && (!player || !InPlace(*player))) {
            continue; // (its player went: the event with it)
        }
        LogLine("players: event %d of player %d, kept for a shot's end, is asked", kept.event, kept.player);
        if (player) {
            AskFloorEvent(*player, kept.event);
        } else {
            BattleAreaScene->script.event_no = static_cast<s16>(kept.event);
        }
    }
}

void QuietEventCheck(void (*check)()) {
    // The game looks at no press while its player is in the eye view (dng_main.cpp IsEventRun), after what it checks for everyone: the
    // healing spring, a monster's own event, the floor cleared. So with that value in, nothing a press asks is taken up, half or whole.
    const int eye = DngStatus.eye_view;
    DngStatus.eye_view = 1;
    check();
    DngStatus.eye_view = eye;
}

void ResetShotHeld() {
    g_shot = ShotHeld{};
}

void ResetShotIn() {
    g_shot_in = ShotIn{};
}

void ShotStart() {
    state::AddWorldPart("shot", ShotPart);
}

} // namespace coop
