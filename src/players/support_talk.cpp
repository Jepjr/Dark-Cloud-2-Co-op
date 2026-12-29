// support_talk.cpp: a pick refused because another player has that support character says so (setup-decisions 160, 170; support.hpp).
// Jep, 2026-12-21. DC1 has no support characters (its answer is none); its shape for a "yes" that does not take is followed: the
// press is held for one step of the script and then answered (leave.cpp, the seam CoopSeamEventButton).
// The game has one refusal of a pick, Lin's (partner_talk.luau open_companion_menu, and the same menu in every language and place): its
// window 3 says why, and the menu comes back. The script decides by a pick it read as the talk began, which nothing of ours can
// change later. Its next choice, what the townsperson does, runs the very same lines: window 3, the same mode, speed and place, then
// the menu again. So where "Add To Party" is confirmed (window 2, the first line) for a townsperson another player has at that
// moment, that press is held, the script's own list steps one line down, unheard and unseen (its cursor's sound and move are not
// taken), and the press is given at the script's next read of it, one frame on: the menu closes as the game closes it, and the window
// the script then makes gets our words in the place of its own (CoopSeamTalkWords). The script goes on by itself from there.
// Both buttons in one read: the script reads cancel first, but its confirm wins (message.luau choose_option), so the cancel is not taken
// either; else the held confirm let the cancel end the talk. The pick's steps are its menu's: they go as that menu closes any
// other way (its cursor set to -1), and as any event's script starts (taker.cpp CoopSeamEventStart), so no later talk meets them.
// Every copy's step does this alike; only the copy that draws for the picker draws that window (view talk_words.cpp).
// From a confirm that stands to the script's pick is a fade of half a second, and a second player's confirm in it was refused by the pick alone,
// with no word. So the townsperson is the first one's from the confirm (kPicks), and the second's gets the same words
// (town-small-things). Two confirms in one step: the first talk of the step has it.
// Lin with the picker: the game's own refusal comes first, as it stands. A story's pick asks no menu, so nothing here meets it.
#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/support.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop::support {
namespace {

constexpr int kMenuWindow = 2, kWordsWindow = 3; // the talk's own: its choices, and what it says after one
constexpr int kChoicesKind = 4;                  // the script asks a townsperson's own choices: its menu is being made
constexpr int kWhole = 1;                        // (MakeMesWin: open at once, as the script's show(3, -1) opens Lin's; its fade from the start)

// Where a talk's pick stands: its menu is up; its confirm stands and the script goes to make the pick; the held press's step down; the press given; our words next; our words on.
enum class Step : int { kNone, kMenu, kPicks, kDown, kYes, kWords, kShown };

// SHARED, lifetime: floor. By whose event it is, each player's own (event_slot.hpp) and last the place's. The talk's menu that is up: of which townsperson, and
// a refused pick's step and picker. Written by the event's script calls, in every copy's step alike. Summed: the
// world part "talk pick"; sum: carried. Set to {} at each place's start and each event script's (ResetTalkPick, TalkScriptStarts).
struct TalkPick {
    int  npc = 0;
    Step step = Step::kNone;
    int  picker = 0; // (of a pick on its way, or a refused one: its number; 0: nobody)
};
TalkPick g_talk_picks[kMaxPlayers + 1];

// Of the event whose script runs, or whose windows are drawn, now.
TalkPick &PickNow() {
    const std::optional<PlayerNo> player = EventScriptOf();
    return g_talk_picks[player ? player->row() : kMaxPlayers];
}

void TalkPickPart(state::Fields &fields) {
    fields.Field("talk pick", &g_talk_picks, sizeof g_talk_picks);
}

// "You can't do that right now. <name> is with another player already.", its line broken as the game breaks its own refusal: at the
// last word that keeps the first line within the length of the approved one.
std::string Words(int npc) {
    constexpr std::size_t kLine = 38;
    const char *const     name = GetNPCName(npc);
    std::string           text = "You can't do that right now. " + std::string(name != nullptr ? name : "") + " is with another player already.";
    if (const std::size_t at = text.rfind(' ', kLine); at != std::string::npos) {
        text[at] = '\n';
    }
    return "[(!)]" + text;
}

// Who has the menu's pointer on "Add To Party" now; nobody: no such menu is up.
std::optional<PlayerNo> AsksAlong() {
    const ClsMes *const menu = PickNow().step == Step::kMenu ? GetEventMessage(kMenuWindow) : nullptr;
    return menu != nullptr && menu->select == 0 ? EventStarterNow() : std::nullopt;
}

// Whether another talk that still runs is about to make that pick.
bool PickedNow(int npc) {
    for (const TalkPick &talk : g_talk_picks) {
        const std::optional<PlayerNo> picker = &talk != &PickNow() && talk.step == Step::kPicks && talk.npc == npc ? PlayerNo::FromNumber(talk.picker) : std::nullopt;
        const bool                    of_place = &talk == &g_talk_picks[kMaxPlayers];
        if (picker && roster::In(*picker) && (of_place ? SceneShown() : HasEvent(*picker))) {
            return SupportUnique();
        }
    }
    return false;
}

// Who asks along a townsperson another player has or is getting; nobody: nothing to refuse. (Lin with the asker: the game's own refusal.)
std::optional<PlayerNo> RefusedNow() {
    const std::optional<PlayerNo> asker = AsksAlong();
    const int                     npc = PickNow().npc;
    return asker && (TakenByAnother(npc) || (PickOf(*asker) != PARTY_NPC_LIN && PickedNow(npc))) ? asker : std::nullopt;
}

} // namespace

void TalkPress(int button, int *pressed) {
    TalkPick &talk = PickNow();
    if (button == EVENT_BUTTON_CANCEL && *pressed != 0) {
        constexpr int kBoth = PAD_CROSS | PAD_CIRCLE; // (confirm and cancel, whichever the language makes them)
        if ((GamePad__2.GetPadDown() & kBoth) == kBoth && RefusedNow()) {
            *pressed = 0;
        }
        return;
    }
    if (button != EVENT_BUTTON_CONFIRM) {
        return;
    }
    if (talk.step == Step::kYes) {
        *pressed = 1;
        talk.step = Step::kWords;
        return;
    }
    const std::optional<PlayerNo> picker = *pressed != 0 ? RefusedNow() : std::nullopt;
    if (!picker) {
        if (const std::optional<PlayerNo> asker = *pressed != 0 ? AsksAlong() : std::nullopt; asker && PickOf(*asker) != PARTY_NPC_LIN) {
            talk.step = Step::kPicks;
            talk.picker = asker->number();
        }
        return;
    }
    *pressed = 0;
    talk.step = Step::kDown;
    talk.picker = picker->number();
}

bool IsWordsWindow(const ClsMes *window) {
    return window != nullptr && window == GetEventMessage(kWordsWindow);
}

std::optional<PlayerNo> WordsTo(const ClsMes *window) {
    return PickNow().step == Step::kShown && IsWordsWindow(window) ? PlayerNo::FromNumber(PickNow().picker) : std::nullopt;
}

void ResetTalkPick() {
    std::ranges::fill(g_talk_picks, TalkPick{});
}

void PickMade(int npc) {
    if (TalkPick &talk = PickNow(); talk.step == Step::kPicks && talk.npc == npc) {
        talk = {};
    }
}

void TalkPickToPlace(PlayerNo player) {
    g_talk_picks[kMaxPlayers] = std::exchange(g_talk_picks[player.row()], TalkPick{});
}

void TalkScriptStarts() {
    PickNow() = {};
}

void TalkPickStart() {
    state::AddWorldPart("talk pick", TalkPickPart);
}

} // namespace coop::support

using namespace coop;
using support::Step;

void CoopSeamTalkMenu(int npc, int kind) {
    if (kind == support::kChoicesKind) {
        support::PickNow() = {npc, Step::kMenu, 0};
    }
}

void CoopSeamTalkPad(int *down) {
    if (support::PickNow().step == Step::kDown) {
        *down = PAD_DOWN | PAD_RIGHT; // (the list's next line, whichever way its window lists them)
    }
    coop::QuestionPad(down);
}

int CoopSeamTalkSound() {
    return support::PickNow().step == Step::kDown ? 1 : 0;
}

int CoopSeamTalkCursor(int window, int cursor) {
    support::TalkPick &talk = support::PickNow();
    if (window == support::kMenuWindow && cursor < 0 && (talk.step == Step::kDown || talk.step == Step::kYes)) {
        talk = {}; // (the menu closes, and its pick with it)
        return 0;
    }
    if (talk.step != Step::kDown) {
        return 0;
    }
    talk.step = Step::kYes;
    return 1;
}

int CoopSeamTalkWords(int window, ClsMes *mes) {
    support::TalkPick &talk = support::PickNow();
    if (window != support::kWordsWindow || talk.step < Step::kWords) {
        return 0;
    }
    if (talk.step == Step::kShown) { // (the script's next words there: the menu comes back, or the talk ends)
        talk = {};
        return 0;
    }
    const std::string words = support::Words(talk.npc);
    CoopSeamMesMaking(mes);
    mes->MakeMesWin(words.c_str(), support::kWhole, support::kWhole);
    CoopSeamMesMade(mes);
    talk.step = Step::kShown;
    std::string line = words;
    std::replace(line.begin(), line.end(), '\n', '/');
    LogLine("players: player %d's pick of townsperson %d is refused, and its window says: %s", talk.picker, talk.npc, line.c_str());
    return 1;
}
