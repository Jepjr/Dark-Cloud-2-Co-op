// shot.cpp: the players' own events beside the floor's own frame, Spheda's among them, and what each copy shows of them (players\shot.hpp,
// event_slot.hpp; s10-spheda, s10-spheda-two). Jep, 2026-12-25.
// An event's tick is the game's own (RunMainEvent, its script and all), once a tick in its player's pass with that player's camera and
// its own screen fade in, as the fishing's tick runs (camera.cpp CoopSeamTownSubGame). Then the floor's field frame runs for everyone
// else. The copy that shows a player who shoots draws the game's own screen; another copy draws its own player's camera, HUD and
// fades, with the swing and every ball in the world and none of the shot's panel, sprites or windows.
#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/players.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: tick (the floor's draw begins and ends inside one frame). What this copy's last draw did with a shot.
struct ShotDraw {
    ShotShown last = ShotShown::kNone;
};
ShotDraw g_shot_draw;

// The ball's mark as the player this copy shows found it (each member's step of Spheda writes the one mark).
struct Mark {
    int   asked = 0;
    float at[4]{};
    float angle = 0.0f;
};

} // namespace

void ResetShotDraw() {
    g_shot_draw = ShotDraw{g_shot_draw.last}; // (the frame drawn last, until the next one)
}

ShotShown ShotShownHere() {
    return g_shot_draw.last;
}

} // namespace coop

using namespace coop;

// MainKeyCore, before the game's own Spheda step: the same step for each member in its pass, its own camera and ball in (a shot's camera
// starts as a copy of it), lowest first; the shot it starts is that player's own event from there. The game's own line after this finds
// its step run already (CoopSeamSphidaAside).
int CoopSeamPlayerSphidaStep(CSphida *sphida) {
    if (!OwnShots()) {
        SphedaAlone();
        return SphidaStepBeside(sphida);
    }
    if (sphida == nullptr) {
        return 0;
    }
    CCameraControl *camera = TownControlCamera(GetMainScene()); // (the place's: a floor's too)
    Mark            mark;
    SphedaSteps(sphida, [&](PlayerNo player, const std::function<void()> &step) {
        CameraIn(player, camera);
        step();
        CameraOut(player, camera);
        if (IsView(player)) {
            mark.asked = sphida->red_mark.draw_request;
            mark.angle = sphida->red_mark.angle;
            sphida->red_mark.GetPosition(mark.at);
        }
    });
    CameraOfView(camera);
    if (mark.asked != 0) {
        sphida->red_mark.SetPosition(mark.at);
        sphida->red_mark.angle = mark.angle;
    }
    sphida->red_mark.draw_request = mark.asked;
    return 0;
}

// (Nor in a player's own event, whose tick would step it once more; Spheda's own steps its gauge there.)
int CoopSeamSphidaAside() {
    const std::optional<PlayerNo> script = EventScriptOf();
    return (OwnShots() && !InPass()) || (script && !IsSpheda(*script)) ? 1 : 0;
}

// Each player's own event (event_slot.hpp) has its tick here, once, in its player's pass, with its camera and its screen's fade in.
void CoopSeamDngShot(int (*once)()) {
    if (!AnyEvent()) {
        return;
    }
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

void CoopSeamDngStatusBar(void (*once)(DNG_BATTLE_AREA *), DNG_BATTLE_AREA *area) {
    once(area);
    EventBarsStep([&] { once(area); });
}

void CoopSeamShotDraw(int begins) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (begins == 0) {
        g_shot_draw.last = !ShooterNow() ? ShotShown::kNone : view && EventIn() == view && Shoots(*view) ? ShotShown::kShown : ShotShown::kLeftOut;
        CatchWindowOut();
        EventViewOut();
        if (view && OwnEvents()) {
            DrawLeftFade(*view); // (an event's own cross-fade, over its player's screen)
        }
        return;
    }
    StepUnseenEvents(view); // (a copy that shows nobody yet too: the scripts read their windows on every copy)
    if (!view) {
        return;
    }
    if (!EventViewIn(*view)) { // (the whole screen is its player's event's: the camera, the windows, the characters)
        CatchWindowIn(*view);
    }
    StepCatchesBeside(); // (the floor's draw steps the window that is in)
}

// (An event's sprites and windows lie in its slot: those that are in are this view's.)
void CoopSeamShotWindow(void (*draw)()) {
    draw();
}

// Spheda's own draw (its panel, the map its player scrolls by its pad) reads "the player" and the pad: the player's this copy shows, its
// ball in. Before it the count of shots left over each other ball, as the game draws it on a floor in its field: of balls that lie on one spot (a
// shot put back) the own count is the one on top.
void CoopSeamSphidaDraw(void (*draw)(CSphida *), CSphida *sphida) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view || !OwnShots()) {
        draw(sphida);
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (player != *view && DngStatus.mode == DNG_STATUS_FIELD && !Holed(player)) {
            AsBallOf(player, [&] { sphida->DrawParCounter(); });
        }
    }
    const bool in = IsSpheda(*view) && MemberViewEnter(*view);
    AsBallOf(*view, [&] { draw(sphida); });
    if (in) {
        MemberViewLeave(*view);
    }
}

// Whether what asks (the mouse's camera, the quick panel) asks for a player whose event runs: its keys and its camera are the event's.
// The quick panel's routine under a window of its player's own is answered so too (menu.cpp CoopSeamQuickLoadoutPanel).
int CoopSeamShotKeys() {
    if (PanelRests()) {
        return 1;
    }
    const std::optional<PlayerNo> player = InPass() ? PassingPlayer() : ViewPassPlayer() ? ViewPassPlayer() : ViewPlayer();
    return player && HasEvent(*player) ? 1 : 0;
}
