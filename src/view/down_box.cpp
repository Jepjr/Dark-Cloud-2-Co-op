// down_box.cpp: a fallen player's own box on this copy, and the question beside a fallen player (s10-down-screens; mockup downs,
// debug\notes\mockups\downs, frames 01, 01b, 02 and 03, the owner's decisions 154, 161 and 165). Jep, 2026-12-20.
// DC1's answer: coop_deathmenu.cpp (the down's own menu: its keys, Leave for half the purse, Request help and its wait, drawn on its
// player's screen alone) and coop_prompt.hpp:109 (the Cross question beside a fallen player, its YES the reviver's own powder).
// The fallen player's box (players downs.hpp LiesDown): over the game's defeat message (the defeat sequence's own words and window,
// message.luau show_defeat_message) the game's message window with two choices, the pointer on the first as the game opens a list:
//   Leave (1/2 the $)      half its own purse, to the dungeon's town alone (players DownLeave: the floor map's paid jump and the escape
//                          item's way out); the others play on.
//   Use an Escape Powder   the item's own way out, one taken from its bag; grey, refused, with none.
//   Revive (Priest Bruno)  only while he is its support character and may be used (players support.hpp MayReviveSelf; frame 03): his
//                          ability as the Character page's, the same act (kAbility), which spends his points and gives its hero life.
// and outside both, at the screen's foot, the game's button picture of Triangle (the font's own cell, which the port draws for the
// controller in use: frame 01b) and ": Request help": a call (players CallForHelp) the others on its floor, and with Revive
// from anywhere on in every place, see in its party row as "Needs Revive", with its hero's voice (HelpVoice; from afar the window's sound), again only after DC1's half second. The box cannot be closed: it goes when the player has life again (GetsUp) or nobody stands for it (LiesForNobody), leaves, or everyone is
// down (the game's defeat runs). A standing player beside a fallen one (players FallenBeside: the game's check reach) who presses Cross
// is asked "Use a Resurrection Powder?" in the game's YES/NO window, its pointer on NO (frame 02); YES uses one from its own bag on the
// fallen hero (players kRevive: the Items page's own use, which gets the player up). Every answer is the player's act: it goes as its
// input, and every copy's step runs it in its pass at one tick. Nothing here is the world's: the boxes are this copy's and go with the floor.
// A broken-down Ridepod's or monster form's message (players downs.hpp BreakdownWaits; DCO2-NEW-coop-s10-breakdown-show): the game's own, in
// the defeat message's window and place, on its player's screen alone, until its press, which is the step's to read (downs.cpp HeldBroken).
#include <algorithm>
#include <optional>
#include <span>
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
#include "coop/players/support.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// CONST. The places in the game's 2D space (512 by 480 on the mockup's 1280 by 960 screen: 2.5 and 2 pixels a unit), measured on the built
// screens against frames 01 and 02 (job 00639334206136491589-87700): the defeat message where the defeat sequence stands it; over it the
// choices' window (its drawn frame stands 4 units inside its size), each choice's place from that window's corner; the prompt a little
// under the small message's own line; the question in the middle of the screen, as frame 02 has it.
constexpr int   kDefeatTop = 348;
constexpr float kChoicesW = 225.0f, kChoicesH = 103.0f, kChoicesGap = 1.0f;
constexpr float kChoiceX = 52.0f, kChoiceY = 30.0f, kChoicePitch = 24.0f;
constexpr int   kPromptUp = -3, kReviveTop = 171;
constexpr int   kRidepodBreaks = 2, kMonsterBreaks = 4; // CONST. a form's breakdown among the game's defeat messages (from 60 on)
constexpr int   kLeave = 0, kEscape = 1, kBruno = 2, kYes = 0, kNo = 1;
// CONST. DC1's wait between one player's calls for help (coop_deathmenu.hpp kRequestWaitTicks: 30 ticks at 60), in 60ths.
constexpr int kHelpWait = 30;
// CONST. The words (frame 03: the third choice; frame 01: the choices, the prompt, its button the font's Triangle cell "(A)"; frame 02: the question).
constexpr const char *kLeaveWords = "Leave (1/2 the $)";
constexpr const char *kEscapeWords = "Use an Escape Powder";
constexpr const char *kBrunoWords = "Revive (Priest Bruno)";
constexpr const char *kHelpPrompt = "(A): Request help";
constexpr const char *kReviveWords = "Use a Resurrection\nPowder?";

// LOCAL, lifetime: floor. Each seated player's box (while it lies down) and its question (beside a fallen one) on this copy, and the
// calls for help of each player this copy has shown.
struct OwnDown {
    int                     age = 0;
    int                     choice = kLeave;
    int                     help_wait = 0;
    bool                    bruno = false;      // (the third choice stands)
    bool                    bruno_asked = false; // (it was taken: its act is on its way)
    bool                    shown = false;      // (it came up once: its sound played)
    std::optional<PlayerNo> fallen;             // the question: whom it is about
    int                     question_age = 0;
    int                     question_choice = kNo;
};
OwnDown g_down_boxes[kMaxPlayers];
// LOCAL, lifetime: session. Each player's calls for help this copy has heard, as its word last counted them: it outlives this copy's own place, for a
// friend may lie elsewhere while its player goes through a door.
std::uint32_t g_calls_heard[kMaxPlayers] = {};
// LOCAL, lifetime: process. What the last frame drew.
DownShown g_down_shown;

// Whether a box of ours may come up for the player here now (as the come-along question's: no menu, pause, event or other question).
bool Free(PlayerNo player) {
    const PlayerOwnRow &own = OwnRow(player);
    return own.PlaysNow() && roster::In(player) && InPlace(player) && !own.menu.open && !own.menu.paused && !EventRuns() && !HasEvent(player) &&
           !own.ready.up && !own.trade.question && !own.along.up;
}

void Ask(PlayerNo player, ActKind kind, int quantity) {
    PlayerAct act;
    act.kind = kind;
    act.quantity = quantity;
    AskAct(player, act);
}

// The calls for help heard here: the caller's voice and a word in its row for each new one, on its floor; with Revive from anywhere on, in every
// place (DC1 HelpHeard, DeathMenuHelpHeardApart). A call is new when the count differs, not when it is more: it begins again with each floor of the
// caller's (DCO-4202). The word goes when the caller is up.
void HelpHeard() {
    for (PlayerNo caller : AllPlayers()) {
        const std::uint32_t calls = HelpCalls(caller), heard = std::exchange(g_calls_heard[caller.row()], calls);
        if (calls != heard && calls != 0 && LiesAnywhere(caller) && (InPlace(caller) || RevivedFromAnywhere(caller))) {
            if (InPlace(caller)) {
                HelpVoice(caller);
            } else if (!OwnRow(caller).PlaysNow()) {
                ui::Sound(ui::Se::Window);
            }
            ShowPlayerNotice(caller, ShownName(caller) + " is requesting a revive", kRowHelp);
        }
        if (!LiesAnywhere(caller)) {
            EndPlayerNotice(caller, kRowHelp);
        }
    }
}

// The fallen player's box: its keys.
void BoxFrame(PlayerNo player, OwnDown &box, PlayerDownBox &own, int presses) {
    const bool was = own.up;
    own.up = LiesDown(player) && !GetsUp(player) && !LiesForNobody(player) && !DefeatRuns() && Free(player);
    if (!own.up) {
        own.over = own.over && LiesDown(player); // (an answer given holds it till the player is up or gone)
        return;
    }
    box.bruno = support::MayReviveSelf(player); // (each frame: his points may fill, or go, while the box is open; the pointer stays)
    box.choice = std::min(box.choice, box.bruno ? kBruno : kEscape);
    if (box.bruno_asked && !ActsPending(player)) { // (his act ran and the player still lies: his points were gone; the box answers again)
        box.bruno_asked = false;
        own.over = false;
    }
    if (!was) { // (it comes up, its pointer on the first choice, as the game opens a list)
        box.age = 0;
        box.choice = kLeave;
        box.bruno_asked = false;
        if (!std::exchange(box.shown, true) && IsView(player)) {
            ui::Sound(ui::Se::Window);
        }
        return;
    }
    const bool awake = box.age >= kAnswerGrace && !own.over;
    const int  pad = awake ? presses : 0;
    box.age = std::min(box.age + mgFrameRate, kAnswerGrace);
    box.help_wait = std::max(box.help_wait - mgFrameRate, 0);
    const int before = box.choice;
    box.choice = (pad & PAD_UP) != 0 ? std::max(before - 1, kLeave) : (pad & PAD_DOWN) != 0 ? std::min(before + 1, box.bruno ? kBruno : kEscape) : before;
    ui::Se sound = box.choice != before ? ui::Se::Cursor : ui::Se::Window;
    bool   sounds = box.choice != before;
    if ((pad & PAD_CROSS) != 0) {
        sounds = true;
        if (box.choice == kEscape && !BagHolds(player, ITEM_ID_ESCAPE_POWDER)) {
            sound = ui::Se::Refused;
        } else if (box.choice == kBruno) {
            own.over = true;
            box.bruno_asked = true;
            AskAct(player, PlayerAct{ActKind::kAbility, {}, ActPlace{ActPlaceKind::kNone, support::kReviveCommand, 0}, {}, PARTY_NPC_PRIEST_BRUNO});
            sound = ui::Se::Decide;
            LogLine("view: down player=%d takes bruno\n", player.number());
        } else {
            own.over = true; // (its word goes with its next input)
            Ask(player, ActKind::kDownLeave, static_cast<int>(box.choice == kLeave ? DownPay::kHalf : DownPay::kEscapePowder));
            sound = ui::Se::Decide;
            LogLine("view: down player=%d takes %s\n", player.number(), box.choice == kLeave ? "leave" : "escape");
        }
    } else if ((pad & PAD_TRIANGLE) != 0) {
        sounds = true;
        sound = box.help_wait > 0 ? ui::Se::Refused : ui::Se::Decide;
        if (box.help_wait == 0) {
            box.help_wait = kHelpWait;
            Ask(player, ActKind::kHelp, 0);
            LogLine("view: down player=%d calls for help\n", player.number());
        } else {
            LogLine("view: down player=%d calls again too soon: refused\n", player.number());
        }
    }
    if (sounds && IsView(player)) {
        ui::Sound(sound);
    }
}

// The question beside a fallen player: its opening Cross and its keys.
void QuestionFrame(PlayerNo player, OwnDown &box, PlayerDownBox &own, int presses) {
    const bool                    free = !LiesDown(player) && Free(player) && !OwnRow(player).down.up;
    const std::optional<PlayerNo> beside = free ? FallenBeside(player) : std::nullopt;
    if (!box.fallen) {
        own.up = false;
        own.over = false;
        if (beside && (presses & PAD_CROSS) != 0) { // (it comes up, its pointer on NO: a press held from before takes nothing)
            box.fallen = beside;
            box.question_age = 0;
            box.question_choice = kNo;
            own.up = true;
            LogLine("view: revive asked player=%d fallen=%d\n", player.number(), beside->number());
            if (IsView(player)) {
                ui::Sound(ui::Se::Window);
            }
        }
        return;
    }
    if (beside != box.fallen) { // (the fallen one is up, gone or out of reach; or this one is busy or down)
        LogLine("view: revive question player=%d closes: the fallen player is not beside it\n", player.number());
        box.fallen.reset();
        own.up = false;
        return;
    }
    const bool awake = box.question_age >= kAnswerGrace && !own.over;
    const int  pad = awake ? presses : 0;
    box.question_age = std::min(box.question_age + mgFrameRate, kAnswerGrace);
    const int before = box.question_choice;
    box.question_choice = (pad & PAD_LEFT) != 0 ? kYes : (pad & PAD_RIGHT) != 0 ? kNo : box.question_choice;
    const bool takes = (pad & PAD_CROSS) != 0, circle = (pad & PAD_CIRCLE) != 0;
    bool       refused = false;
    if (takes && box.question_choice == kYes) {
        refused = !BagHolds(player, ITEM_ID_RESURRECTION_POWDER);
        if (!refused) {
            own.over = true;
            Ask(player, ActKind::kRevive, box.fallen->number());
            LogLine("view: revive player=%d fallen=%d yes\n", player.number(), box.fallen->number());
            box.fallen.reset();
            own.up = false;
        }
    } else if (takes || circle) {
        own.over = true;
        box.fallen.reset();
        own.up = false;
    }
    if (IsView(player) && (takes || circle || box.question_choice != before)) {
        ui::Sound(refused ? ui::Se::Refused : circle ? ui::Se::Cancel : takes ? ui::Se::Decide : ui::Se::Cursor);
    }
}

} // namespace

void ResetDownBox(PlayerNo player) {
    g_down_boxes[player.row()] = OwnDown{};
    OwnRow(player).down = PlayerDownBox{};
    OwnRow(player).revive = PlayerDownBox{};
}

void ResetCallsHeard(PlayerNo player) {
    g_calls_heard[player.row()] = 0;
}

const DownShown &DownBoxShown() {
    return g_down_shown;
}

void DownBoxesFrame() {
    HelpHeard();
    for (PlayerNo player : AllPlayers()) {
        OwnDown  &box = g_down_boxes[player.row()];
        const int down = std::exchange(OwnRow(player).down.presses, 0);
        const int revive = std::exchange(OwnRow(player).revive.presses, 0);
        BoxFrame(player, box, OwnRow(player).down, down);
        QuestionFrame(player, box, OwnRow(player).revive, revive);
    }
}

void DownBoxesDraw(bool shown) {
    const long frames = g_down_shown.frames;
    g_down_shown = DownShown{};
    g_down_shown.frames = frames;
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view || !shown) {
        return;
    }
    const OwnDown &own = g_down_boxes[view->row()];
    if (BreakdownWaits(*view) && Free(*view)) { // (the floor's own numbers, d01_0.luau run_defeat_sequence: 62 the Ridepod, 64 a monster form whose hero takes over)
        const int     form = InMonsterForm(*view) ? kMonsterBreaks : kRidepodBreaks;
        const ui::Box broken = ui::DefeatMessage(form, kDefeatTop);
        g_down_shown.dx = broken.x, g_down_shown.dy = broken.y, g_down_shown.dw = broken.w, g_down_shown.dh = broken.h;
        g_down_shown.text = "msg:" + std::to_string(60 + form);
        ++g_down_shown.frames;
    } else if (OwnRow(*view).down.up) {
        const std::optional<Character> character = roster::CharacterOf(*view);
        // (whom the game's message names: dungeon.luau run_defeat_sequence, a monster form's that lies down is Monica's: a badge's too)
        const int     fallen = !character ? 0 : character->OwnBody().GamesPerson().chr_no();
        const ui::Box defeat = ui::DefeatMessage(fallen, kDefeatTop);
        const bool    escape = BagHolds(*view, ITEM_ID_ESCAPE_POWDER);
        const ui::ListLine lines[] = {{kLeaveWords, kChoiceX, kChoiceY},
                                      {kEscapeWords, kChoiceX, kChoiceY + kChoicePitch, !escape},
                                      {kBrunoWords, kChoiceX, kChoiceY + 2 * kChoicePitch}};
        const float   high = kChoicesH + (own.bruno ? kChoicePitch : 0.0f); // (frame 03: the window a row higher, its foot where it was)
        const ui::Box choices = ui::ListWindow(kChoicesW, high, static_cast<int>(defeat.y - kChoicesGap - high),
                                               std::span(lines).first(own.bruno ? 3 : 2), own.choice);
        const ui::Box prompt = ui::SmallMessage(kHelpPrompt, kPromptUp, 1.0f);
        g_down_shown.box = true;
        g_down_shown.choice = own.choice;
        g_down_shown.escape_dim = !escape;
        g_down_shown.bruno = own.bruno;
        g_down_shown.x = choices.x, g_down_shown.y = choices.y, g_down_shown.w = choices.w, g_down_shown.h = choices.h;
        g_down_shown.dx = defeat.x, g_down_shown.dy = defeat.y, g_down_shown.dw = defeat.w, g_down_shown.dh = defeat.h;
        g_down_shown.px = prompt.x, g_down_shown.py = prompt.y, g_down_shown.pw = prompt.w, g_down_shown.ph = prompt.h;
        g_down_shown.text = "msg:" + std::to_string(60 + fallen);
        ++g_down_shown.frames;
    } else if (OwnRow(*view).revive.up && own.fallen) {
        const ui::Box box = ui::Question(kReviveWords, own.question_choice, kReviveTop);
        g_down_shown.question = true;
        g_down_shown.choice = own.question_choice;
        g_down_shown.x = box.x, g_down_shown.y = box.y, g_down_shown.w = box.w, g_down_shown.h = box.h;
        g_down_shown.text = kReviveWords;
        ++g_down_shown.frames;
    }
}

} // namespace coop
