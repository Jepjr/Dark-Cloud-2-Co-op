// pane_sound.hpp: a player's pane plays on this PC's own speakers. Jep, 2026-12-28. A header alone, so the fast test 'pane-heard' runs it
// beside the game's own WindowInit, without the game.
#pragma once

#include <SDL3/SDL.h>

namespace coop {

// A player's game is started hidden, and the game gives every hidden copy SDL's "dummy" sound driver (window.cpp WindowInit): a device that
// opens as any other and plays to nobody, with no word of it. Called before the first of its sound opens. SDL_AUDIODRIVER still
// has its say, as in every test copy.
inline void HearThisPane() {
    SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
}

} // namespace coop
