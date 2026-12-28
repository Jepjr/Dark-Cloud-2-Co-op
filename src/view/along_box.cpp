// along_box.cpp: "Come along?" on this copy (s9-come-along; mockup 4, debug\notes\mockups\questions, frames 01, 03, 04, the owner's answers SD 140
// and 141). Jep, 2026-12-18. DC1's answer: coop_worlds.cpp:16230 AskAlong (who stays on the floor is asked, the question its own copy's), :13893
// CallTick (busy: the question waits unseen; the leaver gone from the floor: it closes), :14164 (unanswered in 20 seconds: it stays), :14247
// (YES: its own floor menu), drawn by coop_useprompt.cpp:2004.
// A player who leaves a floor goes at once (the link parts it: link_leave.ipp). Each player of this copy who stays on that floor is asked on
// its own screen, in the game's YES/NO window where the hero trade's question stands. Its pointer starts on NO. YES is the player's own act,
// the way the one who left took (players leave.hpp AlongAct: a gate's floor list, or the floor map's way): it goes as its input, so every
// copy of its group runs it in the step, and the link parts it as it parts anyone who takes a way out (the one way in). NO, or 20 seconds of
// the question on the screen, closes it here: nothing is said, the player plays on. While it is up the player is held as in its pause
// (PlayerOwnRow.asked, trade.cpp QuestionsFrame). Nothing of this is the world's: the box is this copy's alone and goes with the floor.
#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// CONST. The pointer's places, left to right; how long the question stands on the screen unanswered (in 60ths, as mgFrameRate counts:
// DC1's kAskTicks, 1200 ticks at 60).
constexpr int kYes = 0, kNo = 1;
constexpr int kAlongTime = 20 * 60;

// LOCAL, lifetime: floor. Each seated player's question on this copy: who left, the act its YES is, its age on the screen (the grace and
// the clock: neither runs while it waits unseen) and its pointer. A new floor closes it (the registry's floor line).
struct OwnAlong {
    std::optional<PlayerNo> from;
    PlayerAct               act;
    int                     age = 0;
    int                     choice = kNo;
    bool                    shown = false; // (it came up once: its sound played)
    bool                    out = false;   // the one who left is out of the place here (it stands in its way's event until that is over)
};
OwnAlong g_along_boxes[kMaxPlayers];
// LOCAL, lifetime: process. What the last frame drew.
AlongShown g_along_shown;

void Close(PlayerNo player, const char *why) {
    OwnAlong &box = g_along_boxes[player.row()];
    LogLine("view: along player=%d from=%d closes why=%s age=%d\n", player.number(), box.from ? box.from->number() : 0, why, box.age);
    box = OwnAlong{};
    OwnRow(player).along.up = false;
}

} // namespace

void ResetAlongBox(PlayerNo player) {
    g_along_boxes[player.row()] = OwnAlong{};
    OwnRow(player).along = PlayerAlongBox{};
}

const AlongShown &AlongBoxShown() {
    return g_along_shown;
}

void AskAlong(PlayerNo from, const std::optional<PlayerAct> &act) {
    if (!act || CurrentPlace() != Place::kDungeon) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (player == from || !OwnRow(player).PlaysNow() || !roster::In(player) || !InPlace(player) || LiesDown(player)) {
            continue; // (who went along, who plays elsewhere, who is not on this floor; who lies down has its own box, whose way out has its price)
        }
        g_along_boxes[player.row()] = OwnAlong{from, *act};
        OwnRow(player).along = PlayerAlongBox{};
        LogLine("view: along asked player=%d from=%d loop=%d floor=%d\n", player.number(), from.number(), act->quantity, act->c.no - 1);
    }
}

void AlongBoxesFrame() {
    for (PlayerNo player : AllPlayers()) {
        OwnAlong         &box = g_along_boxes[player.row()];
        PlayerAlongBox   &own = OwnRow(player).along;
        const PlayerMenu &menu = OwnRow(player).menu;
        const int         presses = std::exchange(own.presses, 0);
        if (!box.from) {
            own.up = false;
            continue;
        }
        const bool back = box.out && InPlace(*box.from);
        box.out = box.out || !InPlace(*box.from);
        if (back || !InPlace(player) || !roster::In(player) || !OwnRow(player).PlaysNow()) {
            Close(player, back ? "back" : "gone"); // (the one who left came back first; or this one is off the floor)
            continue;
        }
        if (LiesDown(player)) { // (it fell while the question waited unseen)
            Close(player, "down");
            continue;
        }
        // Busy (its menu, its pause, an event of the place: a talk, a chest, a scene; another question of ours): it waits unseen.
        const bool was = own.up;
        own.up = !menu.open && !menu.paused && !EventRuns() && !HasEvent(player) && !OwnRow(player).ready.up && !OwnRow(player).trade.question;
        if (!own.up) {
            continue;
        }
        if (!was) { // (it comes up, its pointer on NO; the grace runs again)
            box.age = 0;
            box.choice = kNo;
            own.over = false;
            if (!std::exchange(box.shown, true) && IsView(player)) {
                ui::Sound(ui::Se::Window);
            }
            continue;
        }
        const bool awake = box.age >= kAnswerGrace && !own.over;
        const int  pad = awake ? presses : 0;
        box.age += mgFrameRate;
        const int before = box.choice;
        box.choice = (pad & PAD_LEFT) != 0 ? kYes : (pad & PAD_RIGHT) != 0 ? kNo : box.choice;
        const bool takes = (pad & PAD_CROSS) != 0, circle = (pad & PAD_CIRCLE) != 0;
        if (IsView(player) && (takes || circle || box.choice != before)) {
            ui::Sound(circle ? ui::Se::Cancel : takes ? ui::Se::Decide : ui::Se::Cursor);
        }
        if (takes && box.choice == kYes) {
            own.over = true; // (its word goes with its next input: held until then, as a trade's)
            const bool asked = AskAct(player, box.act);
            Close(player, asked ? "yes" : "yes-unasked");
        } else if (takes || circle) {
            own.over = true;
            Close(player, "no");
        } else if (box.age >= kAlongTime) {
            own.over = true;
            Close(player, "late");
        }
    }
}

void AlongBoxesDraw(bool shown) {
    const long frames = g_along_shown.frames;
    g_along_shown = AlongShown{};
    g_along_shown.frames = frames;
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view || !shown || !OwnRow(*view).along.up || !g_along_boxes[view->row()].from) {
        return;
    }
    const OwnAlong &own = g_along_boxes[view->row()];
    g_along_shown.text = ShownName(*own.from) + " left the floor.\nCome along?";
    const ui::Box box = ui::Question(g_along_shown.text.c_str(), own.choice, kQuestionTop);
    g_along_shown.question = true;
    g_along_shown.choice = own.choice;
    g_along_shown.x = box.x;
    g_along_shown.y = box.y;
    g_along_shown.w = box.w;
    g_along_shown.h = box.h;
    ++g_along_shown.frames;
}

} // namespace coop
