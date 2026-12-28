// scene_word.cpp: scene_word.hpp. Jep, 2026-12-27.
#include "coop/players/scene_word.hpp"

#include <algorithm>
#include <iterator>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/taker.hpp"

namespace coop {
namespace {

// The events that are no scene wherever their camera looks, by number: a town's save point, and a floor's doors opened by a key (d04's 345, the star
// key's 340, the web's 348: own-event.md). The floor's list, load and walk-in are one event of their own (FloorListEvent).
constexpr int kSavePoint = 400, kKeyDoors[] = {340, 345, 348};
constexpr int kTownArrival = 100; // (after every door: editloop.cpp EditLoop)

bool OfGroup(PlayerNo player) {
    return roster::In(player) && InLinkGroup(player);
}

// Something of a way still goes on: the door's, the question's or the menu's way out, or the event of the arrival, asked for or running (a town's is
// nobody's, so EventRuns alone does not know it), or a floor not in its field yet. A player's own talk is none of it.
bool WayGoesOn() {
    return LeaveUnderWay() || EventRuns() || SceneShown() || AskedNow().event || (CurrentPlace() == Place::kDungeon && !WorldInField());
}

bool NoScene(int event_no) {
    if (CurrentPlace() == Place::kDungeon) {
        return FloorListEvent() || std::ranges::find(kKeyDoors, event_no) != std::end(kKeyDoors);
    }
    return event_no == kSavePoint || (event_no == kTownArrival && !EventMarks());
}

// The script shows it by a camera of its own: one that looks at none of the players here.
bool OwnCamera() {
    bool any = false;
    for (PlayerNo player : AllPlayers()) {
        CActionChara *const body = InPlace(player) ? BodyOf(player) : nullptr;
        if (body != nullptr && SceneLooksAt(*body)) {
            return false;
        }
        any = any || body != nullptr;
    }
    return any;
}

} // namespace

bool SceneLooksAt(CActionChara &body) {
    constexpr float kNear = 200.0f;
    CScene *const    scene = GetMainScene();
    mgCCamera *const camera = scene != nullptr ? scene->GetCamera(scene->active_camera) : nullptr;
    float            ref[4]{}, pos[4]{};
    if (camera != nullptr) {
        camera->GetRef(ref);
        body.GetPosition(pos);
    }
    return mgDistVector(ref, pos) < kNear;
}

std::optional<SceneWord> SceneWordNow(SceneSeen &seen) {
    const bool any = SwitchOn(TestSwitch::kSplitWordAny); // (the twin: whatever event runs, and everyone in it)
    const bool here = CurrentPlace() != Place::kNone;
    const bool shown = here && SceneShown();
    seen.on = (shown && (seen.on || EventIsScene() || (!NoScene(EventNumberNow()) && OwnCamera()))) || (seen.on && here && EventGoesOn());
    if (seen.on) {
        seen.way = {}; // (the scene's own word from here)
    } else if (seen.way.goer && !(OfGroup(*seen.way.goer) && WayGoesOn())) {
        LogLine("players: player %d's way into a scene is over, and none began", seen.way.goer->number());
        seen.way = {};
    }
    SceneWord word;
    if (seen.way.goer) {
        for (PlayerNo player : AllPlayers()) { // (a body may still be on its way in after the load, so not InPlace)
            word.players |= OfGroup(player) ? seen.way.players & 1u << player.row() : 0u;
        }
        word.reads = seen.way.goer;
        word.way = true;
        return word;
    }
    if (!seen.on && !(any && (shown || AnyEvent()))) {
        return std::nullopt;
    }
    for (PlayerNo player : AllPlayers()) {
        if (any || (roster::In(player) && InPlace(player) && InLinkGroup(player))) {
            word.players |= 1u << player.row();
        }
    }
    const std::optional<PlayerNo> taker = EventTakerNow();
    word.reads = taker ? taker : OutsidePlayer();
    return word;
}

} // namespace coop
