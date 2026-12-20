// shot.cpp: a Spheda shot beside the floor's own frame, and what each copy shows of it (players\shot.hpp; s10-spheda). Jep, 2026-12-20.
// The shot's tick is the game's own (RunMainEvent, its script and all), once a tick in its player's pass with that player's camera and
// its own screen fade in, as the fishing's tick runs (camera.cpp CoopSeamTownSubGame). Then the floor's field frame runs for everyone
// else. The copy that shows the player who shoots draws the game's own screen; another copy draws its own player's camera, HUD and
// fades, with the swing and the ball in the world and none of the shot's panel, sprites or windows.
#include <utility>

#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/players.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: tick (the floor's draw begins and ends inside one frame). What this copy's draw has set aside: whether the shot's
// values are in for it, and the shot's panel and shot line left out of it (what they held).
struct ShotDraw {
    bool in = false;
    bool left_out = false;
    int  panel = 0, line = 0;
    ShotShown last = ShotShown::kNone;
};
ShotDraw g_shot_draw;

// The ball's mark as the player this copy shows found it (each member's step of Spheda writes the one mark).
struct Mark {
    int   asked = 0;
    float at[4]{};
    float angle = 0.0f;
};

bool Unseen() {
    const std::optional<PlayerNo> shooter = ShooterNow(), view = ViewPlayer();
    return shooter && view && *view != *shooter;
}

} // namespace

void ResetShotDraw() {
    const ShotShown last = g_shot_draw.last; // (the frame drawn last, until the next one)
    g_shot_draw = ShotDraw{};
    g_shot_draw.last = last;
}

ShotShown ShotShownHere() {
    return g_shot_draw.last;
}

} // namespace coop

using namespace coop;

// MainKeyCore, before the game's own Spheda step: the same step for each member in its pass, its own camera in (a shot's camera starts
// as a copy of it), lowest first, until one starts a shot: that one's own from there. The tick goes on for the others; the game's own
// line after this finds its step run already (CoopSeamSphidaAside). Beside a shot none is stepped: its event steps the gauge. The twin
// spheda-holds-floor: a step for each member but the holder, and a shot is the floor's, as before.
int CoopSeamPlayerSphidaStep(CSphida *sphida) {
    if (!OwnShots()) {
        return SphidaStepBeside(sphida);
    }
    if (ShooterNow()) {
        if (AskedNow().event) { // (one asked in no player's pass)
            KeepAsked(std::nullopt);
        }
        return 0;
    }
    AskKept();
    if (sphida == nullptr) {
        return 0;
    }
    CCameraControl *camera = TownControlCamera(GetMainScene()); // (the place's: a floor's too)
    Mark            mark;
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, camera);
            if (sphida->Step() != 0 && player) {
                BeginShot(*player);
            }
            CameraOut(player, camera);
            if (player && IsView(*player)) {
                mark.asked = sphida->red_mark.draw_request;
                mark.angle = sphida->red_mark.angle;
                sphida->red_mark.GetPosition(mark.at);
            }
        },
        [](PlayerNo) { return !ShooterNow() && !AnyEvent(); });
    CameraOfView(camera);
    sphida->red_mark.SetPosition(mark.at);
    sphida->red_mark.angle = mark.angle;
    sphida->red_mark.draw_request = ShooterNow() ? 0 : mark.asked;
    return 0;
}

int CoopSeamSphidaAside() {
    return (OwnShots() && !InPass()) || EventScriptOf() ? 1 : 0; // (nor in a player's own event, whose tick would step it once more)
}

// Each player's own event (event_slot.hpp) has its tick here too, once, in its player's pass, with its camera and its screen's fade in.
static void OwnEventTicks(int (*once)()) {
    CCameraControl *camera = TownControlCamera(GetMainScene());
    for (PlayerNo player : AllPlayers()) {
        if (!HasEvent(player) || !BeginOwnPass(player)) {
            continue;
        }
        CameraIn(player, camera);
        const OwnFadeSwap fade = BeginOwnFade(player, OwnFadeFrom::kClear);
        TickEvent(player, once);
        EndOwnFade(fade);
        CameraOut(player, camera);
        EndOwnPass();
    }
    CameraOfView(camera);
}

void CoopSeamDngShot(int (*once)()) {
    if (AnyEvent()) {
        OwnEventTicks(once);
    }
    const std::optional<PlayerNo> shooter = ShooterNow();
    if (!shooter) {
        return;
    }
    if (EventTakerNow() != shooter) {
        CallShotOff("has no event any more");
        return;
    }
    CCameraControl *camera = TownControlCamera(GetMainScene());
    AsShooter([&] {
        CameraIn(shooter, camera);
        const OwnFadeSwap fade = BeginOwnFade(*shooter, OwnFadeFrom::kClear);
        ShotTick(once);
        EndOwnFade(fade);
        CameraOut(shooter, camera);
        return 0;
    });
    CameraOfView(camera);
}

void CoopSeamDngStatusBar(void (*once)(DNG_BATTLE_AREA *), DNG_BATTLE_AREA *area) {
    ShotBarStep([&] { once(area); });
    EventBarsStep([&] { once(area); });
}

void CoopSeamShotDraw(int begins) {
    const std::optional<PlayerNo> view = ViewPlayer();
    CSphida *const                sphida = GetSphidaPtr();
    if (begins == 0) {
        if (g_shot_draw.in) {
            ShotViewOut();
        }
        EventViewOut();
        if (g_shot_draw.left_out && sphida != nullptr) {
            sphida->status_flag = g_shot_draw.panel;
            sphida->mm_line_flag = g_shot_draw.line;
        }
        g_shot_draw.last = g_shot_draw.left_out ? ShotShown::kLeftOut : g_shot_draw.in && ShooterNow() ? ShotShown::kShown : ShotShown::kNone;
        ResetShotDraw();
        if (view && OwnShots()) {
            DrawLeftFade(*view); // (the shot's own cross-fade, over its player's screen)
        }
        return;
    }
    if (!view) {
        return;
    }
    StepUnseenCameras(*view);
    if (EventViewIn(*view)) { // (the whole screen is its player's event's: the camera, the windows, the characters)
        return;
    }
    g_shot_draw.in = ShotViewIn(*view);
    if (Unseen() && sphida != nullptr) {
        g_shot_draw.left_out = true;
        g_shot_draw.panel = std::exchange(sphida->status_flag, 0);
        g_shot_draw.line = std::exchange(sphida->mm_line_flag, 0);
        if (mgCCamera *camera = ShotCamera(); camera != nullptr) {
            camera->Step(1); // (the shot's camera moves once a frame on every copy, as where the draw shows it)
        }
    }
}

int CoopSeamShotUnseen() {
    return Unseen() ? 1 : 0;
}

void CoopSeamShotWindow(void (*draw)()) {
    const std::optional<PlayerNo> view = ViewPlayer();
    const bool                    left_out = AnyEvent() && !(view && HasEvent(*view)); // (the window is an own event's of another player)
    if (!Unseen() && !left_out) {
        draw();
    }
}

// Spheda's own draw (its panel, the map its player scrolls by its pad) reads "the player" and the pad: the shooter's, on its copy.
void CoopSeamSphidaDraw(void (*draw)(CSphida *), CSphida *sphida) {
    const std::optional<PlayerNo> view = ViewPlayer();
    const bool                    in = view && Shoots(*view) && MemberViewEnter(*view);
    draw(sphida);
    if (in) {
        MemberViewLeave(*view);
    }
}

// Whether what asks (the mouse's camera, the quick panel) asks for a player whose shot runs: its keys and its camera are the shot's.
int CoopSeamShotKeys() {
    const std::optional<PlayerNo> player = InPass() ? PassingPlayer() : ViewPassPlayer() ? ViewPassPlayer() : ViewPlayer();
    return player && (Shoots(*player) || HasEvent(*player)) ? 1 : 0;
}
