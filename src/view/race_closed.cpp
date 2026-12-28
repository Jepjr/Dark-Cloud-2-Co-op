// race_closed.cpp: the fish race is closed until ChronicleTwo writes its loop (s11-fish-race-closed; plan.md stage 10, a9).
// object/subgame/gyorace.cpp's sgLoopGyoRace is Ps2Unimplemented: entering the race ends the program of the player who enters.
// The race host's script asks which fish through the event menu MENU_OPEN_GYORACE_FISH_SEL, its last question the game's C++
// sees before the class, the tank and the warp. It is answered here as the menu answers a cancel, so the script's own way out
// ends the talk in the hall with nothing taken, and the player who asked reads one line. The same in a session and alone.
// The title's Extras race (MENU_OPEN_GYORACE) is not closed here. src\race.cmake defines COOP_GYORACE_UNWRITTEN only while the
// loop is the stub, so the race opens by itself at the pin's move that brings it. DC1 has no fish race.
#include <optional>

#include "coop/players/players.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/view.hpp"

int CoopSeamGyoRaceClosed(int open_type, int *results) {
#ifdef COOP_GYORACE_UNWRITTEN
    if (open_type != MENU_OPEN_GYORACE_FISH_SEL) {
        return 0;
    }
    results[0] = -1; // (MenuGyoraceFishSelKey's cancel)
    results[1] = 0;
    results[2] = 0;
    const std::optional<coop::PlayerNo> asker = coop::EventTakerNow(); // (none: the plain game, or a place's own event)
    if (!asker || coop::IsView(*asker)) {
        coop::ShowNotice("The fish race is not in this version yet.");
    }
    return 1;
#else
    static_cast<void>(open_type);
    static_cast<void>(results);
    return 0;
#endif
}
