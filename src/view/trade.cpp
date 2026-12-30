// trade.cpp: the hero trade on this copy (plan.md stage 6; mockup 3, debug\notes\mockups\hero-trade, the owner's approval SD 113;
// DC1's "Trade characters"). Jep, 2026-12-08.
// What is decided is the step's (players\trade.hpp). Here: what a seated player's keys say (the asked's YES / NO, the
// asker's Circle), the boxes of the player this copy draws (the asker's "Waiting for ..." in the game's message window, the
// asked's question in the game's YES/NO window, both through ui_native), the sounds, and the frame's run of a due trade by
// the game's own hero change. A NO or a cancel closes the asker's box with the game's refusal sound and no notice (frame 05).
#include <functional>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "coop/players/free.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/trade.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// CONST. Where the boxes sit in the game's 2D space (the mockup's frames 02 and 03).
constexpr int kWaitingTop = 220;
constexpr int kYes = 0, kNo = 1;

// LOCAL, lifetime: session. Each seated player's box on this copy: the ask it is up for (its asker, and which of the asker's
// asks; the player's own ask is the waiting box), its age, whether the player has said its word on it, the question's pointer,
// and the counts its sounds were last played for. The step reads nothing of it but the word and "asked", as the player's input.
struct OwnBox {
    std::optional<PlayerNo> asker;
    unsigned      ask = 0;
    int           age = 0;
    int           choice = kNo;
    bool          known = false;
    trade::Counts seen;
};
OwnBox g_boxes[kMaxPlayers];
// LOCAL, lifetime: process. What the last frame drew (the rows' numbers).
TradeShown g_trade_shown;
// LOCAL, lifetime: process. Whether the place's last draw showed the game's HUD, and the boxes over it: a question nobody can see (a
// scene's) holds nobody. Each draw's own word, kept till the next: a held frame beside an own menu draws none.
bool g_hud_shown = false;
// LOCAL, lifetime: tick. A member's request pass that takes a quick change for the trade (TakeChange), and the hero or form
// the game's request block answered in it (CoopSeamDngChangeOpen): the block's own change lines did not run.
struct TakenChange {
    bool                  taking = false;
    std::optional<HeroId> hero;
};
TakenChange g_taken;
// LOCAL, lifetime: process. The floor request's own change lines (DngChangeOpen), as LoopDungeonMain hands them each frame.
void (*g_dng_change_lines)(int unit) = nullptr;

OwnBox &BoxOf(PlayerNo player) {
    return g_boxes[player.row()];
}

bool Pressed(int presses, int button) {
    return (presses & button) != 0;
}

// The seat's presses its box takes this frame: every one since the box's last frame (pads.cpp), once.
int TakePresses(PlayerNo player) {
    PlayerTradeBox &own = OwnRow(player).trade;
    const int       presses = own.presses;
    own.presses = 0;
    return presses;
}

void Say(PlayerNo player, TradeSay what) {
    PlayerTradeBox &own = OwnRow(player).trade;
    own.said = PlayerTradeInput{what, -1};
    own.over = true;
}

} // namespace

// CONST. The game's own words for the characters of its monster box, by their place there (dng_object.cpp mons_attr_tbl2, static: copies.tsv; what it
// says as one is found). It has no routine that names a character by its number: GetMonsterName is the monster's, which changes.
constexpr const char *kKinds[] = {
    "Beast",
    "Windup",
    "Aquatic",
    "Flora",
    "Magical Creature",
    "Darkling",
    "Reptile Family",
    "Spirit",
    "Undead",
    "Card",
};
static_assert(std::size(kKinds) == Character::kCount - Character::kHeroes);

const char *CharacterName(Character character) {
    return character == Character::Max() ? "Max" : character == Character::Monica() ? "Monica" : kKinds[character.number() - Character::kHeroes];
}

// view's line of the record registry for g_boxes (start.cpp).
void ResetTradeBox(PlayerNo player) {
    BoxOf(player) = OwnBox{};
}

const TradeShown &TradeBoxesShown() {
    return g_trade_shown;
}

std::optional<HeroId> TownChangeAsked() {
    return MenuArg.open_type == MENU_OPEN_MAIN_CHARA_BG ? HeroId::FromChrNo(MenuArg.param[0]) : std::nullopt;
}

void TakeChange(bool taking) {
    g_taken = TakenChange{taking, std::nullopt};
}

std::optional<HeroId> ChangeTaken() {
    const std::optional<HeroId> hero = g_taken.hero;
    g_taken = TakenChange{};
    return hero;
}

bool TradeRequest(PlayerNo player, HeroId wants) {
    return trade::Request(player, wants);
}

void TradeBoxesFrame() {
    for (PlayerNo player : AllPlayers()) {
        OwnBox   &box = BoxOf(player);
        const int presses = TakePresses(player);
        if (!OwnRow(player).PlaysNow() || !roster::In(player)) {
            OwnRow(player).trade.question.Down();
            OwnRow(player).trade.waits.Down();
            box.asker.reset();
            continue;
        }
        const trade::Counts             counts = trade::CountsOf(player);
        const std::optional<trade::Ask> to = trade::AskTo(player);
        const bool                      question = BoxComesUp(player, Question::kTrade, OwnRow(player).trade.question, to.has_value());
        const bool                      waiting = BoxComesUp(player, Question::kTradeWaits, OwnRow(player).trade.waits, !question && trade::AskOf(player));
        const std::optional<PlayerNo>   asker = question ? std::optional<PlayerNo>(to->asker) : waiting ? std::optional<PlayerNo>(player) : std::nullopt;
        const unsigned                  ask = asker ? trade::CountsOf(*asker).asked : 0;
        const bool                      comes_up = asker && (box.asker != asker || box.ask != ask);
        if (comes_up) { // a box comes up: a question with its pointer on NO
            box.age = 0;
            OwnRow(player).trade.over = false;
            box.choice = kNo;
        }
        box.asker = asker;
        box.ask = ask;
        const int pad = box.age < kAnswerGrace ? 0 : presses;
        box.age = std::min(box.age + mgFrameRate, kAnswerGrace);
        if (question && comes_up) {
            if (IsView(player)) {
                ui::Sound(ui::Se::Window);
            }
        } else if (question) {
            const int before = box.choice;
            box.choice = Pressed(pad, PAD_LEFT) ? kYes : Pressed(pad, PAD_RIGHT) ? kNo : box.choice;
            if (box.choice != before && IsView(player)) {
                ui::Sound(ui::Se::Cursor);
            }
            if (Pressed(pad, PAD_CROSS)) {
                Say(player, box.choice == kYes ? TradeSay::kYes : TradeSay::kNo);
            } else if (Pressed(pad, PAD_CIRCLE)) {
                Say(player, TradeSay::kNo);
            }
        } else if (waiting && Pressed(pad, PAD_CIRCLE)) {
            Say(player, TradeSay::kCancel);
        }
        if (box.known && IsView(player) && (counts.refused != box.seen.refused || counts.cancelled != box.seen.cancelled)) {
            ui::Sound(ui::Se::Refused);
            ++g_trade_shown.refused_sounds;
        }
        if (const std::optional<PlayerNo> needs = trade::NeedsHere(player); needs && box.known && IsView(player) && counts.apart != box.seen.apart) {
            ShowNotice("Trading needs " + ShownName(*needs) + " in the same area."); // (DC1 coop_prompt.cpp:1644; mockup 8's line)
        }
        box.known = true;
        box.seen = counts;
    }
}

// Asked or asking, a player is held as in a pause until it has said its word (DC1 coop_pause.cpp PauseZoneHeld, PromptHolds): the
// word and the end of its hold go in one frame's input, so the world runs at that frame and its step decides the word there.
void QuestionsFrame() {
    ReadyBoxesFrame(); // (first: a trade's question waits for it)
    TradeBoxesFrame();
    AlongBoxesFrame(); // (it waits for both, and for the asker's "Waiting for ...", as those after it do)
    DownBoxesFrame();  // (a fallen player's box and the question beside one wait for every other)
    ItemsBetweenFrame(); // (last: an item asked of the player waits for all of them)
    for (PlayerNo player : AllPlayers()) { // (a window that asks adds its own here: its BoxOnScreen, brought up by BoxComesUp)
        const PlayerOwnRow &own = OwnRow(player);
        const auto          holds = [](const BoxOnScreen &up, bool over) { return up && !over; };
        OwnRow(player).asked = g_hud_shown && ((holds(own.trade.waits, own.trade.over) && trade::AskHolds(player)) || holds(own.trade.question, own.trade.over) ||
                                               holds(own.ready.up, own.ready.over) || holds(own.along.up, own.along.over) || holds(own.down.up, own.down.over) ||
                                               holds(own.revive.up, own.revive.over) || holds(own.give.up, own.give.over));
        OwnRow(player).asked = OwnRow(player).asked || own.under_lobby; // (under the window's lobby: DC1 kActorMenuHeld)
    }
}

void TradeBoxesDraw(bool shown) {
    g_hud_shown = shown;
    g_trade_shown.waiting = false;
    g_trade_shown.question = false;
    g_trade_shown.choice = -1;
    g_trade_shown.w = 0.0f;
    g_trade_shown.text[0] = 0;
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view || !shown) {
        return;
    }
    ui::Box drawn;
    if (const std::optional<trade::Ask> ask = trade::AskTo(*view); ask && BoxOf(*view).asker == ask->asker) {
        const std::optional<Character> gives = roster::CharacterOf(ask->asker);
        std::snprintf(g_trade_shown.text, sizeof g_trade_shown.text, "%s wants %s.\nSwap %s for %s?", ShownName(ask->asker).c_str(),
                      CharacterName(ask->wants), CharacterName(ask->wants), gives ? CharacterName(*gives) : "");
        drawn = ui::Question(g_trade_shown.text, BoxOf(*view).choice, kQuestionTop);
        g_trade_shown.question = true;
        g_trade_shown.choice = BoxOf(*view).choice;
    } else if (const std::optional<trade::Ask> own = trade::AskOf(*view); own && OwnRow(*view).trade.waits) {
        std::snprintf(g_trade_shown.text, sizeof g_trade_shown.text, "Waiting for %s\nto answer the swap.", ShownName(own->asked).c_str());
        drawn = ui::MessageWindow(g_trade_shown.text, kWaitingTop);
        g_trade_shown.waiting = true;
    }
    if (drawn.drawn()) {
        ++g_trade_shown.frames;
        g_trade_shown.x = drawn.x;
        g_trade_shown.y = drawn.y;
        g_trade_shown.w = drawn.w;
        g_trade_shown.h = drawn.h;
    }
}

} // namespace coop

using namespace coop;

namespace {

// LOCAL, lifetime: session. What waits for the loop's next change block (LoadAtHeroChange): a return's bodies; true: done.
std::function<bool(const HeroChange &)> g_at_change;

// The due trade or change run with the place's own pieces, and each screen's banner: its own player's new hero or form
// (frame 04); a screen of none of them names none: the game's change shows no banner in the pass of a player this copy does
// not draw (CoopSeamQuickChangeBanner). It was shown there and cancelled here by the game's PortCancelQuickChangeBanner,
// which also stops the change's effect (flash and stars: lines of the swap set, summed) of the player whose values are in
// the globals: on that copy alone, so a change only one copy draws parted the copies (DCO2-NEW-coop-s7-own-chr-page-banner).
void RunChange(const HeroChange &game) {
    if (g_at_change && g_at_change(game)) {
        g_at_change = nullptr;
    }
    const std::vector<PlayerNo> ran = RunDueTrade(game);
    if (ran.empty()) {
        return;
    }
    const std::optional<PlayerNo> view = ViewPlayer();
    const bool                    changed = view && std::find(ran.begin(), ran.end(), *view) != ran.end();
    g_trade_shown.banner_chr = changed ? BodyChrOf(*view) : -1;
    const std::optional<HeroId> hero = changed ? HeroId::FromChrNo(BodyChrOf(*view)) : std::nullopt;
    g_trade_shown.banners += hero ? 1 : 0;
    if (changed) {
        ui::HeroBanner(g_trade_shown.banner_chr);
    }
}

} // namespace

void coop::LoadAtHeroChange(std::function<bool(const HeroChange &)> load) {
    g_at_change = std::move(load);
}

int CoopSeamQuickChangeBanner(int) {
    const std::optional<PlayerNo> player = PassingPlayer();
    return player && !IsView(*player) ? 1 : 0;
}

void CoopSeamDngChangeLines(void (*open)(int unit)) {
    g_dng_change_lines = open;
}

void CoopSeamDngChangeOpen(void (*open)(int unit), int unit) {
    const std::optional<HeroId> hero = g_taken.taking ? HeroId::FromChrNo(unit) : std::nullopt;
    if (!hero) { // the plain game, or no member's request pass: the game's lines
        open(unit);
        return;
    }
    g_taken.hero = hero; // the trade's: nothing of the change happens until it runs (an ask until a yes)
}

void CoopSeamDngHeroChange(void (*own)(), void (*close)()) {
    if (!Resident() || (!ChangeRunsNow() && !HeroBackDue() && !g_at_change) || DngStatus.mode != DNG_STATUS_FIELD || ShooterNow() || g_dng_change_lines == nullptr) {
        return;
    }
    EndOwnMenu(close); // the game has one menu: the one open on this copy ends by the loop's own close before the change's
    RunChange(HeroChange{g_dng_change_lines, own, MenuMainKey, close});
}

void CoopSeamTownHeroChange(void (*request)(int &open_menu, int &menu_mode, int next_chara), void (*open)(int menu_mode),
                            void (*close)(int &finish, CCharacter2 *chara, SubGameInfo *current_subgame)) {
    // The town's world in its walk on every copy alike (the loop mode is the world's: an own menu's world frames keep the
    // walk's, notes "Town design"), the player in control, and no background map load (the open block's own condition: there
    // the game drops the request): else the change waits.
    CScene *scene = GetMainScene();
    if (!Resident() || (!ChangeRunsNow() && !HeroBackDue() && !g_at_change) || PortTownLoopMode != EDIT_LOOP_WALK ||
        PortTownControlMode != EDIT_CONTROL_PLAYER || scene == nullptr || scene->bg_load_step > 0) {
        return;
    }
    // The game has one menu: the one open on this copy ends by the game's own exit (as when the world leaves the walk).
    EndOwnMenu([] { MenuMainExit(); });
    int menu_mode = EDIT_LOOP_WALK; // (the request's own lines set it, the open block reads it: one change at a time)
    RunChange(HeroChange{
        [request, &menu_mode](int chr) {
            int open_menu = 0;
            request(open_menu, menu_mode, chr);
        },
        [open, &menu_mode] { open(menu_mode); },
        [] {
            // The port's own finish of a quick change in its opening frame (key, exit and the town's change close, as one
            // player alone sees it); a change it did not finish at once goes on frame by frame, as the loop's menu frames run it.
            if (PortTownLoopMode == EDIT_LOOP_WALK_MENU) {
                PortFinishQuickChange();
            }
            return PortTownLoopMode != EDIT_LOOP_WALK_MENU ? 1 : MenuMainKey();
        },
        [close] {
            if (PortTownLoopMode == EDIT_LOOP_WALK_MENU) { // (finished frame by frame: the loop's own close block)
                int finish = 0;
                close(finish, nullptr, nullptr);
            }
        }});
}
