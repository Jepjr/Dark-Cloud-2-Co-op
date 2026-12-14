// notices.cpp: the words about the others and the session (notices.hpp; s7-leave-release, s8-notices). Jep, 2026-12-15.
#include "coop/view/notices.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// CONST. How far above the game's own small message our line stands (the game's 2D space: its line is 24 high, and a black edge).
constexpr int kLineUp = 26;

using Clock = std::chrono::steady_clock;

double MsSince(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

// LOCAL, lifetime: process. The word this copy shows (its sentence; its player and its row's words, or a line of no row's; when
// it was said; its clock and how long it was on screen; the frame and the moment it was last drawn), the player waited for, and
// what the last frame drew (the rows' numbers). Draw-only: nothing of the step reads it.
struct Notices {
    std::string             text, row;
    std::optional<PlayerNo> player;
    Clock::time_point       said{};
    double                  clock_ms = 0, shown_ms = 0;
    int                     drawn_frame = -1; // (-1: not drawn yet)
    Clock::time_point       drawn_at{};
    std::optional<PlayerNo> waiting;
    double                  waiting_ms = 0;
    bool                    open = false; // the HUD's frame now shows words
    NoticeShown             shown;
};
Notices g_notices;

bool Off() { // the twin notices-off: no word on screen
    return SwitchOn(TestSwitch::kNoticesOff);
}

bool WordLeft() {
    return !g_notices.text.empty() && g_notices.clock_ms < static_cast<double>(kNoticeMs);
}

float Fade() { // (DC1: the last second)
    return std::clamp(static_cast<float>((static_cast<double>(kNoticeMs) - g_notices.clock_ms) / static_cast<double>(kNoticeFadeMs)), 0.0f, 1.0f);
}

void Say(const std::string &text) {
    g_notices.text = text;
    g_notices.row.clear();
    g_notices.player.reset();
    g_notices.said = Clock::now();
    g_notices.clock_ms = g_notices.shown_ms = 0;
    g_notices.drawn_frame = -1;
    if (!text.empty()) {
        coop::LogLine("view: notice: %s%s\n", text.c_str(), Off() ? " (not shown: the twin notices-off)" : "");
    }
}

// A word drawn in this frame, at box: the numbers, and the frame its clock goes on from.
void Drawn(const char *words, std::optional<PlayerNo> player, bool waiting, const ui::Box &box, float fade) {
    NoticeShown &now = g_notices.shown;
    std::snprintf(now.text, sizeof now.text, "%s", words);
    now.player = player;
    now.waiting = waiting;
    now.x = box.x;
    now.y = box.y;
    now.w = box.w;
    now.h = box.h;
    now.fade = fade;
    now.shown_ms = waiting ? g_notices.waiting_ms : g_notices.shown_ms;
    ++now.frames;
    g_notices.drawn_frame = mgPortFrameCount();
    g_notices.drawn_at = Clock::now();
}

// The time since the word was last drawn: on screen when that was the frame before this one, else hidden (the clock stands).
void Tick() {
    if (g_notices.drawn_frame < 0) {
        return;
    }
    const double ms = MsSince(g_notices.drawn_at, Clock::now());
    const bool   stood = mgPortFrameCount() - g_notices.drawn_frame <= 1;
    if (g_notices.shown.waiting) {
        g_notices.waiting_ms += stood ? ms : 0;
    } else {
        g_notices.shown_ms += stood ? ms : 0;
        g_notices.clock_ms += stood || SwitchOn(TestSwitch::kNoticeRunsHidden) ? ms : 0;
    }
    if (SwitchOn(TestSwitch::kNoticeRunsHidden)) {
        g_notices.drawn_at = Clock::now(); // (the twin: on through every hidden frame)
        return;
    }
    g_notices.drawn_frame = -1; // (counted: this frame's draw starts the next stretch)
}

} // namespace

void ShowNotice(const std::string &text) {
    Say(text);
}

void ShowPlayerNotice(PlayerNo player, const std::string &text, const char *row) {
    if (IsView(player)) {
        return;
    }
    Say(text);
    g_notices.player = player;
    g_notices.row = row;
}

void EndPlayerNotice(PlayerNo player, const char *row) {
    if (WordLeft() && g_notices.player == player && g_notices.row == row) {
        coop::LogLine("view: notice over: %s's %s\n", ShownName(player).c_str(), row);
        Say({});
    }
}

void ShowFindNotice(PlayerNo finder, int item_no, std::uint32_t floor) {
    const std::optional<PlayerNo> view = ViewPlayer();
    const char                   *item = GetItemMessage(item_no);
    if (!view || IsView(finder) || item == nullptr) {
        return; // (nobody is told of their own moves)
    }
    if (floor != 0 && (CurrentPlace() != Place::kDungeon || SessionRow(*view).away.floor != floor)) {
        coop::LogLine("view: notice: %s found item %d on floor %u: not told here (its floor's alone)\n", ShownName(finder).c_str(), item_no,
                      static_cast<unsigned>(floor));
        return;
    }
    Say(ShownName(finder) + " found " + item + ".");
}

void SayWaitingNotice(std::optional<PlayerNo> player) {
    if (player == g_notices.waiting) {
        return;
    }
    if (g_notices.waiting) {
        coop::LogLine("view: notice over: Waiting for %s...\n", ShownName(*g_notices.waiting).c_str());
    }
    g_notices.waiting = player;
    g_notices.waiting_ms = 0;
    if (player) {
        Say({}); // (the newest takes the place)
        coop::LogLine("view: notice: Waiting for %s... (while it holds)%s\n", ShownName(*player).c_str(),
                      Off() ? " (not shown: the twin notices-off)" : "");
    }
}

bool NoticeUp() {
    return !Off() && WordLeft() && MsSince(g_notices.said, Clock::now()) < static_cast<double>(kNoticeHeldMs);
}

void ForgetNotices() {
    Say({});
    g_notices.waiting.reset();
}

std::optional<RowNotice> RowNoticeOf(PlayerNo player) {
    if (Off() || !g_notices.open) {
        return std::nullopt;
    }
    if (WordLeft()) { // (a new word first, then the waiting word again)
        return g_notices.player == player ? std::optional(RowNotice{g_notices.row.c_str(), Fade()}) : std::nullopt;
    }
    return g_notices.waiting == player ? std::optional(RowNotice{kRowWaiting, 1.0f}) : std::nullopt;
}

void RowNoticeDrawn(PlayerNo player, float x, float y, float w, float h) {
    if (const std::optional<RowNotice> word = RowNoticeOf(player)) {
        Drawn(word->words, player, !WordLeft(), {x, y, w, h}, word->fade);
    }
}

const NoticeShown &NoticesShown() {
    return g_notices.shown;
}

void NoticesDraw(bool shown) {
    Tick();
    g_notices.shown.text[0] = 0;
    g_notices.open = shown && !MenuOwner(); // (a floor's world draws its HUD into an open menu's backdrop: hidden all the same)
    if (Off() || !g_notices.open || !WordLeft() || g_notices.player) {
        return;
    }
    if (const ui::Box box = ui::SmallMessage(g_notices.text.c_str(), kLineUp, Fade()); box.drawn()) {
        Drawn(g_notices.text.c_str(), std::nullopt, false, box, Fade());
    }
}

} // namespace coop
