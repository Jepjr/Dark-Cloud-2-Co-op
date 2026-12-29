// ready_box.cpp: the ready question of a story scene on this copy (s9-ready-box; mockup 4, debug\notes\mockups\questions, frames 05 to 07,
// the owner's answers SD 140 and 141; DC1 coop_worlds.cpp CoopWorldsReadyBox and QuestionKeys). Jep, 2026-12-17.
// The question is sync-story's, the same on every copy. Here: the box of the player who opened the door (a row for each player asked,
// Start now, Cancel), the question of each of them, their keys and sounds. A word goes out with the player's next input and names the
// question. The pointer is this copy's own and starts on Cancel, or on NO: a button held from before starts nothing.
#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

#include "coop/players/event_slot.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/free.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/story_call.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/sync-story/story_ready.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// CONST. The box in the game's 2D space (the mockup's frame 05, at 1280 by 960; a unit is 2.5 by 2 pixels), from its frame's corner.
constexpr float kBoxW = 200.0f;
constexpr float kTextX = 20.0f, kTitleY = 24.0f;
constexpr float kRowsY = 52.0f, kRowPitch = 26.0f; // the rows' first line, and from one to the next (52 pixels, as frame 05 has them)
constexpr float kFaceX = 28.8f, kFaceY = 6.25f;    // the middle of a row's face and its ring, down from the row's line
constexpr float kNameX = 41.6f, kAnswerRight = 182.0f, kNameGap = 5.0f;
constexpr float kChoicesGap = 6.0f, kChoiceX = 59.0f, kChoicePitch = 22.0f, kFootH = 26.0f;

// A row's ring touches neither its name nor the ring under it.
constexpr ui::Box kRing = ui::RingBox(kFaceX, kFaceY, ui::PortraitSize::Box);
static_assert(kRing.x > 0.0f && kRing.x + kRing.w < kNameX && kRing.h < kRowPitch);

// The pointer's places, up to down in the box and left to right in the question.
constexpr int kStartNow = 0, kCancel = 1, kYes = 0, kNo = 1;
// A floor's call (mockup limited-floor, frame 02): its three choices, up to down, the pointer on the last; the box's lines.
constexpr int   kGo = 0, kSwap = 1, kFloorCancel = 2;
constexpr float kFloorW = 220.0f, kFloorLineY = 20.0f, kFloorPitch = 22.0f, kFloorChoiceX = 52.0f, kFloorFootH = 43.0f;
constexpr float kFloorChoiceY = kFloorLineY + 2.5f * kFloorPitch; // (half a line between the words and the choices: mockup limited-floor 02)

// LOCAL, lifetime: session. Each seated player's box on this copy: the question it is up for (its number, and whether as its starter),
// its age and its pointer.
struct OwnReady {
    std::uint32_t number = 0; // (0: none up)
    bool          starts = false;
    bool          floor = false; // a floor's call (players seal.hpp), not the story's
    int           age = 0;
    int           choice = kCancel;
};
OwnReady g_ready_boxes[kMaxPlayers];
// LOCAL, lifetime: process. What the last frame drew (the rows' numbers).
ReadyShown g_ready_shown;
// LOCAL, lifetime: process. A test's word (SetReadyBoxRows): how many rows each asked player has.
int g_ready_rows_each = 1;
// LOCAL, lifetime: process. What the list's window drew last (its numbers, for the rows).
FloorWaitShown g_floor_wait_shown;
// The wait of a pick on the world map's list: how many picks its player had asked with before it (seal.hpp PickNow), and whether its Circle is said.
struct OwnListPick {
    std::uint32_t before = 0;
    bool          back = false;
};
// LOCAL, lifetime: floor. The world map's list of this copy's own menu waits for its player's pick.
std::optional<OwnListPick> g_own_list_pick;
// Its top: under the list's Floor Info panel, which is up at every pick (dngmenu.cpp TREE_MAP_ACTION_SELECT), and over the list's button line.
constexpr int   kUnderFloorInfo = 298;
constexpr float kWaitH = kFloorLineY + 2 * kFloorPitch + kFloorFootH;
static_assert(kUnderFloorInfo + kWaitH < 410.0f); // (the button line's top on a floor that gives materials: dngmenu.cpp, mgScreenHeight - 0x46)

void Say(PlayerReadyBox &own, ReadySaid what, std::uint32_t number) {
    own.said = what;
    own.number = number;
    own.over = true;
}

const char *AnswerOf(session::ReadyStatus status) {
    switch (status) {
        case session::ReadyStatus::kAccepted: return "Accepted";
        case session::ReadyStatus::kDeclined: return "Declined";
        default: return "Not answered yet";
    }
}

// The player's name cut to the room its row has beside its answer (a profile's name is as long as it was typed).
std::string CutName(std::string name, float room) {
    if (ui::TextWidth(name.c_str(), ui::TextSize::Name) <= room) {
        return name;
    }
    while (!name.empty() && ui::TextWidth((name + "...").c_str(), ui::TextSize::Name) > room) {
        name.pop_back(); // (a letter of a name is one byte)
    }
    return name + "...";
}

ui::Box DrawBox(const session::ReadyTable &table, int choice) {
    int rows = 0;
    for (PlayerNo player : AllPlayers()) {
        rows += table.StatusOf(player) != session::ReadyStatus::kNotAsked ? g_ready_rows_each : 0;
    }
    const float        choices = kRowsY + kRowPitch * static_cast<float>(rows) + kChoicesGap;
    const ui::ListLine lines[] = {{"Starting a story scene", kTextX, kTitleY},
                                  {"Start now", kChoiceX, choices, !table.OffersStartNow()},
                                  {"Cancel", kChoiceX, choices + kChoicePitch}};
    const ui::Box      box = ui::ListWindow(kBoxW, choices + 2 * kChoicePitch + kFootH, kQuestionTop, lines, 1 + choice);
    float              y = box.y + kRowsY;
    const auto         row = [&](PlayerNo player) {
        const session::ReadyStatus status = table.StatusOf(player);
        if (status == session::ReadyStatus::kNotAsked) {
            return;
        }
        const char *const answer = AnswerOf(status);
        const float       at = box.x + kAnswerRight - ui::TextWidth(answer, ui::TextSize::Name);
        const std::string name = CutName(ShownName(player), at - kNameGap - (box.x + kNameX));
        const ui::Box ring = ui::Portrait(box.x + kFaceX, y + kFaceY, ui::PortraitSize::Box, FaceNow(player)).ring;
        char          ring_text[64];
        std::snprintf(ring_text, sizeof ring_text, "%s%d@%.1f,%.1f,%.1f,%.1f", g_ready_shown.rings.empty() ? "" : "/", player.number(), ring.x, ring.y,
                      ring.w, ring.h);
        g_ready_shown.rings += ring_text;
        ui::Text(box.x + kNameX, y, name.c_str(), PlayerColour(player), ui::TextSize::Name);
        ui::Text(at, y, answer, status == session::ReadyStatus::kPending ? ui::kGrey : ui::kWhite, ui::TextSize::Name);
        g_ready_shown.text += (g_ready_shown.text.empty() ? "" : "/") + std::to_string(player.number()) + " " + name + ": " + answer;
        y += kRowPitch;
    };
    for (PlayerNo player : AllPlayers()) {
        for (int i = 0; i < g_ready_rows_each; ++i) {
            row(player);
        }
    }
    return box;
}

} // namespace

// view's line of the record registry for g_ready_boxes (start.cpp).
void ResetReadyBox(PlayerNo player) {
    g_ready_boxes[player.row()] = OwnReady{};
}

void SetReadyBoxRows(int each) {
    g_ready_rows_each = std::clamp(each, 1, kMaxPlayers - 1);
}

const ReadyShown &ReadyBoxShown() {
    return g_ready_shown;
}

// The boxes are drawn under the game's windows. A story step can come right after the script's own question ("Proceed to the next floor?"),
// whose window still stands, answered: it covered YES and NO, so it is not drawn while they are up. Nobody asked is in a talk of their own (sync-story BusyWith), so what stands is that one.
bool ReadyBoxHides(const ClsMes *mes) {
    if ((!g_ready_shown.box && !g_ready_shown.question) || !IsSceneWindow(mes)) {
        return false;
    }
    ++g_ready_shown.gave_way;
    return true;
}

void ReadyBoxesFrame() {
    const session::ReadyTable &table = sync::StoryTable();
    for (PlayerNo player : AllPlayers()) {
        OwnReady         &box = g_ready_boxes[player.row()];
        PlayerReadyBox   &own = OwnRow(player).ready;
        const int         presses = std::exchange(own.presses, 0);
        const bool                    story = sync::StoryAsks(player);
        const std::optional<PlayerNo> goer = story ? std::nullopt : sync::FloorAskerOf(player);
        if (!BoxComesUp(player, Question::kReadyBox, own.up, story || goer)) {
            box.number = story || goer ? box.number : 0;
            continue;
        }
        const bool          starts = table.starter() == player;
        const bool          floor = goer.has_value();
        // (its own group's question, or a call from another place: the story's, or a floor's)
        const std::uint32_t number = floor ? story_call::CallOf(*goer).number : sync::StoryNumberOf(player);
        if (box.number != number || box.starts != starts || box.floor != floor) { // it comes up, its pointer on Cancel or NO
            box = OwnReady{number, starts, floor, 0, floor ? kFloorCancel : starts ? kCancel : kNo};
            own.over = false;
            if (IsView(player)) {
                ui::Sound(ui::Se::Window);
            }
            continue;
        }
        const bool awake = box.age >= kAnswerGrace && !own.over;
        const int  pad = awake ? presses : 0;
        box.age = std::min(box.age + mgFrameRate, kAnswerGrace);
        const int before = box.choice;
        if (floor) {
            box.choice = std::clamp(box.choice + ((pad & PAD_DOWN) != 0 ? 1 : 0) - ((pad & PAD_UP) != 0 ? 1 : 0), kGo, kFloorCancel);
        } else if (starts) {
            box.choice = (pad & PAD_UP) != 0 ? kStartNow : (pad & PAD_DOWN) != 0 ? kCancel : box.choice;
            box.choice = table.OffersStartNow() ? box.choice : kCancel;
        } else {
            box.choice = (pad & PAD_LEFT) != 0 ? kYes : (pad & PAD_RIGHT) != 0 ? kNo : box.choice;
        }
        const bool takes = (pad & PAD_CROSS) != 0, back = (pad & PAD_CIRCLE) != 0;
        if (floor && (takes || back)) {
            const int picked = back ? kFloorCancel : box.choice;
            Say(own, picked == kGo ? ReadySaid::kYes : picked == kSwap ? ReadySaid::kSwap : ReadySaid::kNo, box.number);
        } else if (takes || back) {
            const bool first = takes && box.choice == 0; // (Start now, or YES)
            Say(own, starts ? (first ? ReadySaid::kStartNow : ReadySaid::kCancel) : (first ? ReadySaid::kYes : ReadySaid::kNo), box.number);
        }
        if (IsView(player) && (takes || back || box.choice != before)) {
            ui::Sound(back ? ui::Se::Cancel : takes ? ui::Se::Decide : ui::Se::Cursor);
        }
    }
}

// Whatever the HUD does: it stands over the place's event too (free.cpp kOwnWord), and a town's event has the HUD off. One up is always drawn: it takes presses.
void ReadyBoxesDraw() {
    const long frames = g_ready_shown.frames;
    g_ready_shown = ReadyShown{};
    g_ready_shown.frames = frames;
    const std::optional<PlayerNo> view = ViewPlayer();
    const std::optional<PlayerNo> goer = view ? sync::FloorAskerOf(*view) : std::nullopt;
    if (!view || !OwnRow(*view).ready.up || (!sync::StoryAsks(*view) && !goer)) {
        return;
    }
    const session::ReadyTable &table = sync::StoryTable();
    const OwnReady            &own = g_ready_boxes[view->row()];
    ui::Box                    box;
    if (own.floor && goer) {
        const std::optional<HeroId>    hero = story_call::CallOf(*goer).floor_hero;
        const std::optional<Character> mine = roster::CharacterOf(*goer);
        const std::string              name = CharacterName(hero ? Character::Hero(*hero) : Character::Monica());
        const ui::ListLine          lines[] = {{ShownName(*goer) + " is going to a floor", kTextX, kFloorLineY},
                                               {"only " + name + " can enter.", kTextX, kFloorLineY + kFloorPitch},
                                               {"Go there too", kFloorChoiceX, kFloorChoiceY},
                                               {std::string("Swap: you become ") + CharacterName(mine.value_or(Character::Max())), kFloorChoiceX,
                                                kFloorChoiceY + kFloorPitch},
                                               {"Cancel", kFloorChoiceX, kFloorChoiceY + 2 * kFloorPitch}};
        box = ui::ListWindow(kFloorW, kFloorChoiceY + 2 * kFloorPitch + kFloorFootH, kQuestionTop, lines, 2 + own.choice, kTextX);
        for (const ui::ListLine &line : lines) {
            g_ready_shown.text += (g_ready_shown.text.empty() ? "" : "/") + line.text;
        }
        g_ready_shown.question = true;
    } else if (own.starts) {
        box = DrawBox(table, own.choice);
        g_ready_shown.box = true;
        g_ready_shown.start_now = table.OffersStartNow();
    } else {
        g_ready_shown.text = ShownName(*sync::StoryAskerOf(*view)) + " wants to start\na story scene.\nCome along?";
        box = ui::Question(g_ready_shown.text.c_str(), own.choice, kQuestionTop);
        g_ready_shown.letters = ui::QuestionLetters();
        g_ready_shown.question = true;
    }
    g_ready_shown.choice = own.choice;
    g_ready_shown.x = box.x;
    g_ready_shown.y = box.y;
    g_ready_shown.w = box.w;
    g_ready_shown.h = box.h;
    ++g_ready_shown.frames;
}

void OwnListOver() {
    g_own_list_pick.reset();
}

namespace {

// The world map's list, in its player's own menu on this copy alone: the pick and its Circle are the player's acts, and the list does what every copy's
// step made of them. A Circle that crosses a yes has the yes: the one who said it is on its way.
void OwnListStep(PlayerNo owner, int *action, int stage, int floor, const seal::ListActions &does) {
    if (!g_own_list_pick) {
        const std::optional<seal::SealedFloor> sealed = *action == does.jump ? seal::SealedFloorOf(stage, floor) : std::nullopt;
        if (!sealed || !LockstepInputsOn() || !seal::AsksFor(owner, *sealed, true)) {
            return;
        }
        if (AskAct(owner, seal::AskAct(*sealed))) { // (no room for it: nothing is picked, the press again does)
            g_own_list_pick = OwnListPick{seal::PickOf(owner).asks};
        }
        *action = does.none;
        return;
    }
    const seal::PickNow now = seal::PickOf(owner);
    const bool          ran = static_cast<std::int32_t>(OwnRow(owner).acts_until - SessionRow(owner).user.acts_run) <= 0;
    if (now.waits || (now.asks == g_own_list_pick->before && !ran)) {
        g_own_list_pick->back = g_own_list_pick->back || (*action == does.cancel && AskAct(owner, seal::BackAct()));
        *action = does.none;
        return;
    }
    *action = now.asks != g_own_list_pick->before && now.goes ? does.jump : does.cancel;
    g_own_list_pick.reset();
}

} // namespace

const FloorWaitShown &FloorWaitDrawn() {
    return g_floor_wait_shown;
}

} // namespace coop

using namespace coop;

void CoopSeamSealPick(int *action, int stage, int floor, int jump, int cancel, int none) {
    if (!SessionOpen()) {
        return;
    }
    const seal::ListActions does{jump, cancel, none};
    if (const std::optional<PlayerNo> owner = MenuOwner()) {
        OwnListStep(*owner, action, stage, floor, does);
    } else {
        seal::ListPick(action, stage, floor, does);
    }
}

// The floor list's window of a held pick (mockup 1228, 2), on its goer's screen: the wait, then for a moment what it came to
// (DC1 CallAnswered's notes); (X) is the game's own tag of the Circle button (buttonlint). Its Circle takes the call back (players seal.cpp). The list's own windows stand under it.
void CoopSeamSealPickDrawn() {
    const long frames = g_floor_wait_shown.frames;
    g_floor_wait_shown = FloorWaitShown{};
    g_floor_wait_shown.frames = frames;
    const std::optional<PlayerNo>           view = ViewPlayer();
    const std::optional<seal::Held>         held = view ? seal::HeldOf(*view) : std::nullopt;
    const std::optional<seal::Outcome>      last = view ? seal::LastOutcome(*view) : std::nullopt;
    std::string                             words;
    if (!view) {
        return;
    }
    ui::Box                                 box;
    if (held) {
        const std::string  name = CharacterName(Character::Hero(held->hero));
        const ui::ListLine lines[] = {{"Only " + name + " can enter this floor.", kTextX, kFloorLineY},
                                      {ShownName(held->keeper) + " plays " + name + ": waiting for an answer.", kTextX, kFloorLineY + kFloorPitch},
                                      {"(X): Cancel", kTextX, kFloorLineY + 2 * kFloorPitch}};
        box = ui::ListWindow(0.0f, kWaitH, kUnderFloorInfo, lines, -1, kTextX);
        for (const ui::ListLine &line : lines) {
            words += (words.empty() ? "" : "\n") + line.text;
        }
    } else if (last && last->answer && *last->answer != story_call::Answer::kYes && *last->answer != story_call::Answer::kSwap) {
        const std::string name = ShownName(last->held.keeper);
        words = *last->answer == story_call::Answer::kBusy     ? name + " is busy right now."
                : *last->answer == story_call::Answer::kLapsed ? name + " didn't make it."
                                                               : name + " can't come now.";
    }
    if (words.empty()) {
        return;
    }
    box = held ? box : ui::MessageWindow(words.c_str(), kUnderFloorInfo);
    g_floor_wait_shown.text = words;
    g_floor_wait_shown.x = box.x;
    g_floor_wait_shown.y = box.y;
    g_floor_wait_shown.w = box.w;
    g_floor_wait_shown.h = box.h;
    ++g_floor_wait_shown.frames;
}
