// talk.cpp: a town's own talks beside the town's own frame, and what this copy shows of them (players\event_slot.hpp; s10-own-event,
// landing 2). Jep, 2026-12-23. The tick is the game's own event branch (EditLoop's, its EventLoop and all), once a tick for each player
// who talks, in that one's pass with its camera in, after the town's branch ran for everyone who walks: a press starts its talk in the
// same tick, as the game's EditStep does. Shown on its player's copy alone: the camera, the windows and the fade are the slot's.
#include <optional>

#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/players.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

using namespace coop;

void CoopSeamTownTalks(void (*once)(int &, int &, int &, int &, int &, int &), void (*start)(int), int &finish, int &change_mode, int &open_menu,
                       int &menu_mode) {
    if (!AnyEvent()) {
        return;
    }
    CCameraControl *const camera = TownControlCamera(GetMainScene());
    for (PlayerNo player : AllPlayers()) {
        if (PlaceHoldsTalks()) { // (one just became the place's event: the others stand still till its end)
            break;
        }
        if (!HasEvent(player) || !BeginOwnPass(player)) {
            continue;
        }
        CameraIn(player, camera);
        TalkTickBegins();
        TickTalk(player, start, [&] {
            int return_to_player = 0, start_event = 0; // (EditLoop's own, of one frame)
            int open = 0, mode = menu_mode;
            once(finish, change_mode, open, mode, return_to_player, start_event);
            if (open != 0 && !HasEvent(player)) { // (the talk is the place's from here, its menu everyone's; its player's own opens at the request)
                open_menu = open;
                menu_mode = mode;
            }
        });
        TalkTickEnds(player);
        CameraOut(player, camera);
        EndOwnPass(); // (a jump ended it already: TalkJumps)
    }
    TalksOfOldScriptEnd();
    CameraOfView(camera);
}
