// boot_cards.cpp: a press ends the opening cards before the title (s7-skip-cards; DC1's rule, its coop_boot). Jep, 2026-12-13.
// The cards DC2 shows before its title: the Sony text (nowload.cpp SCElogoFade: it fades in, stays through the boot's loads and
// a hold of 65 vsyncs, and fades out), then the title's copyright mode, which plays the Level-5 movie and which retail ends on
// Circle or Start (title.cpp CopyrightStepCore). Retail reads no button while the Sony text shows. Here the game's own skip for
// its movie, Circle or Start on its pad (GamePad__2: the first pad and the keyboard's bindings, read by the game's own UpDate),
// pressed while the Sony text shows, ends the text's hold (its fade runs on, as when the hold ends by itself), and the title's
// copyright mode then ends at once, as game.skip_intro ends it: the movie is not shown. The title itself is not skipped, and the
// language select (PAL's: a choice) is not a card. Every boot. Each copy's own (LOCAL): the cards run before any session and
// change nothing the game simulates. The twin boot-skip-off: no press counts.
#include "coop/core/switches.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/split/local_play.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace {

// LOCAL, lifetime: process. This boot's cards: the frames the Sony text first and last asked at, the frame a skip was pressed
// at (-1: not yet) and whether the title took it.
struct BootCardsState {
    int  first_frame = -1;
    int  last_frame = -1;
    int  pressed_frame = -1;
    bool taken = false;
};
BootCardsState g_boot_cards;

} // namespace

int CoopSeamBootCardPress() {
    if (coop::split::HandedSeat()) {
        return 1; // (nobody sees this boot, and the players wait for it)
    }
    g_boot_cards.last_frame = mgPortFrameCount();
    g_boot_cards.first_frame = g_boot_cards.first_frame < 0 ? g_boot_cards.last_frame : g_boot_cards.first_frame;
    if (g_boot_cards.pressed_frame < 0 && !coop::SwitchOn(coop::TestSwitch::kBootSkipOff)) {
        // The game's own read, as its language select reads between frames; its edges keep a held button (the language's
        // confirm) from counting until it is pressed again.
        GamePad__2.UpDate();
        if (GamePad__2.Down(PAD_CIRCLE) || GamePad__2.Down(PAD_START)) {
            g_boot_cards.pressed_frame = mgPortFrameCount();
        }
    }
    return g_boot_cards.pressed_frame >= 0 ? 1 : 0;
}

int CoopSeamBootCardsSkipped() {
    if (g_boot_cards.pressed_frame < 0 || g_boot_cards.taken) {
        return 0;
    }
    g_boot_cards.taken = true; // (once: a later visit to the title plays its cards as retail does)
    return 1;
}

namespace coop {

BootCardsShown BootCards() {
    return {g_boot_cards.first_frame, g_boot_cards.last_frame, g_boot_cards.pressed_frame, g_boot_cards.taken};
}

} // namespace coop
