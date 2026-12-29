// split_window.cpp: the split screen's window (plan.md stage 11; s11-split-window). Jep, 2026-12-20. DC1's window owner
// (coop_split_owner.ipp SplitWindowOwnerRun): the game's own exe started with DC2_SPLIT_WINDOW=<session>, which loads no game.
// It is the only window: the port's own, made as a player's settings have it, with the game's icon (DCO-306), before the seam
// CoopSeamSplitWindow in main.cpp's Run takes it. It lays the panes out (split\panes.hpp), takes every view's newest picture from the
// session's ring each frame and asks each for its next (split\reader.hpp), draws each in its pane, pixel for pixel, and the 2-pixel
// line inside the pane to its left or above. The keys held in it go to the first pane's game (DCO-310); each pane is given a
// controller to open. A pane whose player quit gives its space to the others at once; the host's game ending, or the window
// closed, ends every copy (split::WindowEnds).
// A pane that stands still says why (pane-notes; mockups 1228\5a and 5b): its game gives no beat (split::PaneWaits), so its last picture stays, darkened,
// "Waiting for <name>'s game..." in it; its game ended by itself (split::PaneStops), so it is black, "<name>'s game has stopped." and the button by
// which this window starts that game once more, for the same player. The boxes are that game's own, drawn ahead (view pane_words.cpp).
//   DC2_SPLIT_WINDOW=<session>  this process is the window of that session; "new": of one of its own name
//   DC2_SPLIT_PLAYERS=<n>       the copies it starts, 1 to kMaxPlayers (2): each its own exe and arguments, --offscreen and its
//                               pane's size, DC2_SPLIT=<session>, DC2_SPLIT_VIEW=<pane>; 0: none, its panes are the views that
//                               come (a row's)
//   DC2_SPLIT_HANDED=<views>    the host's copy started it to stand for its own window (hand_over.cpp), those views its players', a bit each:
//                               unseen till the first view's first picture, then in that window's place (DC2_SPLIT_AT=<x>,<y>[,max])
//   DC2_SPLIT_LAYOUT=<key>      the layout it opens in (split\panes.hpp LayoutKey); side by side without it. Any pane's player may choose
//                               another (split::ChooseLayout): the window takes it in the next load all its panes are in (Turn)
// Tests alone:
//   DC2_SPLIT_VERIFY=1          a second's last frame read back: each pane's pixels against the picture taken for it
//   DC2_SPLIT_SHOT=<n>:<path>   the composed frame written as a PNG at the <n>th second every pane has had a picture
//   DC2_SPLIT_SHOT=ask:<file>  the same whenever that file is there: its text is the PNG's path, and it is taken away
//   DC2_SPLIT_KEY=<n>:<scancode>  that key held for the first pane in that second
//   DC2_SPLIT_AGAIN=<file>      a stopped pane's button, whenever that file is there (it is taken away)
//   DC2_SPLIT_DISPLAY=<w>x<h>   a headless window takes the size or fullscreen its display settings ask for, on a display of that size
// Its display settings are its panes' (split\display_set.hpp): what any pane's player changes on PC SETTINGS' Display page it takes, as
// the port's own window does (DisplayApply), presents by (V-Sync), and draws no faster than (Frame cap).
// A moment everyone in the window is in, a story's scene, has one view across the whole of it (split\moment.hpp; s11-scene-across, DC1's
// scene_view): the panes' own words say so, and the other games run on unseen, asked for no pictures. The change, there and back, is made
// at once where the window is dark, else under a dip to black.
// Lines: "split-window: ..." below, and the reader's "split: second view=..." a second.
#include "coop/core/log_line.hpp"
#include "coop/present/game_api.hpp"
#include "coop/present/local_games.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/split/display_set.hpp"
#include "coop/split/moment.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/reader.hpp"
#include "coop/split/ring.hpp"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace coop {
namespace {

constexpr int          kLine = 2;                 // CONST. The line between panes, in pixels (split-layouts 01 to 03; DC1's)
constexpr std::uint8_t kWaitsGrey = 0x33;         // CONST. How bright a waiting pane's last picture is, of 0x80 (mockup 1228\5a: 0.4)
constexpr std::uint8_t kLineGrey = 0x10;          // CONST. Its grey (DC1's)
constexpr std::int64_t kCloseNs = 10'000'000'000; // CONST. How long the closing window waits for its copies to end themselves (DC1's)
constexpr std::int64_t kPadsNs = 1'000'000'000;   // CONST. How often it looks for controllers that came or went

// A box of a pane's game (split::PaneWord), in its texture.
struct WordBox {
    gfx::TextureHandle texture = gfx::kNullTexture;
    std::uint32_t      width = 0, height = 0, seen = 0;
};

// A picture of a pane's game, in its texture.
struct Picture {
    gfx::TextureHandle texture = gfx::kNullTexture;
    std::uint32_t      width = 0, height = 0;
    split::FrameTag    shown;    // (seq 0: none of this size yet)
    std::uint64_t      hash = 0; // its uncovered part's (DC2_SPLIT_VERIFY)
};

// A pane's copy and the picture it shows (its own, as a Picture); while the window turns to a new layout, its place there and the
// newest picture its game has drawn for that place.
struct ViewPane : Picture {
    HANDLE             process = nullptr; // the copy this window started for it
    bool               there = false;     // its copy is started or in the ring, and not gone
    split::Rect        at;
    Picture            next;
    split::ChangingPane change;        // where it goes and what its game has shown, a layout taken
    std::int64_t       after_ns = 0;   // the end of the last load SayAfterLoad spoke of
    std::int64_t       live_ns = 0;    // when it last had a new picture to show
    int                lit = -1;       // how lit its last picture was, a change for a moment under way (split::LitPerMille; -1 not known)
    int                grey = -1;      // how bright its last picture of the old size was, out of its load (0 to 255; -1 none)
    bool               still = false;  // it gave no picture for a moment's change (split::StoodStill): not the view across again while anyone says a moment
    long long          fresh = 0, unfit = 0;
    WordBox            words[static_cast<int>(split::PaneWord::kCount)];
    bool               waits = false;   // its game gives no beat (split::PaneWaits)
    bool               stopped = false; // its game ended by itself: it stays, to join again
    bool               again = false;   // that game was started once more, and has not played since
    std::uint32_t      again_pid = 0;
    split::AgainWords  how;             // how it is started
    SDL_Gamepad       *button = nullptr; // its player's controller, read here while it is stopped
    bool               held = true;      // ... its button was down at the last look
    // It has a game that runs, or is on its way for the first time.
    bool Live() const { return there && !stopped; }
};

struct SplitWindow {
    std::string                    session;
    std::unique_ptr<split::Ring>   ring;
    std::unique_ptr<split::Reader> reader;
    ViewPane                       panes[split::kViews];
    split::Layout                  layout = split::Layout::kSide;
    int                            copies = 2;     // DC2_SPLIT_PLAYERS
    bool                           handed = false; // DC2_SPLIT_HANDED: the host's copy started it, to stand for its own window
    unsigned                       first = 0;      // ... the views it waits for, a bit each: till all play, the first is across the window
    bool                           beside = false; // ... they came to a window two or more played in (split::LoadAcross)
    bool                           up = true;      // on the screen (one handed: from its first picture)
    int                            width = 0, height = 0;
    bool                           changed = true; // the panes are laid out at the next frame
    bool                           verify = false;
    split::Ring::Keys              keys;
    int                            keys_to = 0; // the first pane there, whose they are
    std::vector<split::PanePad>    pads = std::vector<split::PanePad>(split::kViews); // each pane's controller, and its last one while that is away
    std::int64_t                   pads_at = 0, closing_ns = 0;
    std::int64_t                   laid_ns = 0;   // when it took a layout a player chose
    std::int64_t                   turned_ns = 0; // when it turned to it
    bool                           turning = false; // next is taken; the panes stand in layout until Turn
    bool                           told = false;    // the games are told their sizes in it
    split::Layout                  next = split::Layout::kSide;
    int                            across = -1;     // the view across the whole window, -1: the panes (split::AcrossPane)
    int                            next_across = -1; // ... after the change under way
    bool                           moment = false;  // the change under way is a moment's: turning, by MomentStep
    int                            dip = 0;         // how black the window is over its pictures (split::Dipped)
    std::int64_t                   told_ns = 0, black_ns = 0, still_ns = 0; // of a moment's change: its games told; the window black (0: never); the longest a pane stood still
    split::DisplayShare            display;
    std::string                    display_set;         // its settings' display part as they are
    std::int64_t                   refresh_ns = 0;      // its display's
    int                            display_w = 0, display_h = 0; // DC2_SPLIT_DISPLAY
};
SplitWindow g_window_of; // LOCAL, lifetime: process. The window's own: this process has no game.

const char *Env(const char *name) {
    const char *value = std::getenv(name);
    return value != nullptr && *value != 0 ? value : nullptr;
}

// ---- the copies it starts ----

// The environment is this process' own, set before each start (the window has no other thread that reads it).
bool StartCopy(SplitWindow &w, int view) {
    if (!TakeSeatFolder(view)) {
        return false;
    }
    (void)split::PadClaims(); // (its games read the table this window made)
    wchar_t exe[MAX_PATH * 4] = L"";
    GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
    ViewPane &pane = w.panes[view];
    SetEnvironmentVariableA("DC2_SPLIT_WINDOW", nullptr);
    SetEnvironmentVariableA("DC2_SPLIT", w.session.c_str());
    SetEnvironmentVariableA("DC2_SPLIT_VIEW", std::to_string(view).c_str());
    // (a row's: the game of pane <n> writes its row log in folder <n + 1> of the window's, its copy's number)
    const char       *row = Env("DC2_ROW_LOG");
    const std::string mine = row != nullptr ? row : "";
    if (row != nullptr) {
        const std::string folder = mine.substr(0, mine.find_last_of("/\\")) + "\\" + std::to_string(view + 1);
        CreateDirectoryA(folder.c_str(), nullptr);
        SetEnvironmentVariableA("DC2_ROW_LOG", (folder + "\\row.log").c_str());
    }
    std::wstring        line = Quoted(exe) + CopyArguments(view, pane.at.w, pane.at.h, true);
    STARTUPINFOW        start{};
    PROCESS_INFORMATION made{};
    start.cb = sizeof start;
    const bool  ok = CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &made) != 0;
    const DWORD error = ok ? 0 : GetLastError();
    if (row != nullptr) {
        SetEnvironmentVariableA("DC2_ROW_LOG", mine.c_str());
    }
    SeatFolderGoesTo(ok ? made.hProcess : nullptr);
    if (ok) {
        CloseHandle(made.hThread);
        pane.process = made.hProcess;
    }
    LogLine("split-window: pane %d's game %s (pid %lu, error %lu), %dx%d", view, ok ? "started" : "did NOT start", made.dwProcessId, error,
            pane.at.w, pane.at.h);
    return ok;
}

// ---- the panes ----

int Shown(const SplitWindow &w) {
    return static_cast<int>(std::count_if(std::begin(w.panes), std::end(w.panes), [](const ViewPane &p) { return p.there; }));
}

// Those with a game.
int Playing(const SplitWindow &w) {
    return static_cast<int>(std::count_if(std::begin(w.panes), std::end(w.panes), [](const ViewPane &p) { return p.Live(); }));
}

// The first pane there with a game (split::FirstView, of the panes laid out; 0 before any is).
int First(const SplitWindow &w) {
    const auto at = std::find_if(std::begin(w.panes), std::end(w.panes), [](const ViewPane &p) { return p.Live(); });
    return at != std::end(w.panes) ? static_cast<int>(at - std::begin(w.panes)) : 0;
}

void Blank(SplitWindow &w) {
    w.turned_ns = split::NowNs();
    for (ViewPane &pane : w.panes) {
        pane.shown = {};
    }
}

std::vector<split::Rect> PlacesIn(const SplitWindow &w, split::Layout layout, int across) {
    std::vector<bool> there;
    for (const ViewPane &pane : w.panes) {
        there.push_back(pane.there);
    }
    return split::Places(there, w.width, w.height, layout, across);
}

// The view the panes' words put across the window now, -1 none.
int AcrossNow(const SplitWindow &w) {
    if (w.first != 0) { // (DC1: the first load is the first view's, across the window, till every pane plays)
        if (const std::optional<int> across = split::LoadAcross(*w.ring, w.first, w.beside, split::NowNs())) {
            return *across;
        }
    }
    std::vector<split::MomentPane> panes;
    for (int v = 0; v < split::kViews; v++) {
        panes.push_back({w.panes[v].Live(), w.ring->Player(v), split::MomentOf(w.ring->Moment(v)), w.ring->MomentNs(v), w.panes[v].still,
                         w.ring->Loading(v), w.ring->LoadedNs(v)});
    }
    return split::AcrossPane(panes, w.moment ? w.next_across : w.across, split::NowNs());
}

void LayOut(SplitWindow &w, int across) {
    w.changed = false;
    if (std::exchange(w.turning, false)) { // (its size changed while it turned: at once, every pane black till a picture of its new one)
        w.layout = w.next;
        Blank(w);
    }
    w.moment = false;
    w.across = across;
    w.dip = Shown(w) < 2 ? 0 : w.dip; // (one game left has the whole window as it is: nothing to hide, DCO-1009)
    const std::vector<split::Rect> at = PlacesIn(w, w.layout, across);
    for (int v = 0; v < split::kViews; v++) {
        ViewPane &pane = w.panes[v];
        if (pane.at.w == 0) {
            pane.shown = {}; // (not shown till now: what it has is from before)
        }
        pane.at = at[static_cast<std::size_t>(v)];
        w.ring->SetPaneSize(v, static_cast<std::uint32_t>(pane.at.w), static_cast<std::uint32_t>(pane.at.h));
        if (pane.there && pane.at.w == 0) {
            LogLine("split-window: pane %d stands unseen, pane %d across the window", v, across);
        } else if (pane.there) {
            LogLine("split-window: pane %d at %d,%d %dx%d of %dx%d (%s, %d panes)", v, pane.at.x, pane.at.y, pane.at.w, pane.at.h, w.width,
                    w.height, across >= 0 ? "across" : split::LayoutKey(split::OfferedOr(w.layout, Shown(w))), Shown(w));
        }
    }
}

// Where each pane goes in the change that begins, nothing shown for it yet.
void GiveTurns(SplitWindow &w, int across) {
    const std::vector<split::Rect> at = PlacesIn(w, w.next, across);
    for (int v = 0; v < split::kViews; v++) {
        ViewPane &pane = w.panes[v];
        pane.change = {};
        pane.change.turn = at[static_cast<std::size_t>(v)];
        pane.next.shown = {};
        pane.grey = pane.lit = -1;
    }
}

// The layout a player chose, taken while every pane's game is in one load (split::PanesInOneLoad), so the window changes its shape at a
// door, or in the first moments of play after a short one, not in the middle of play (DC1's window changed at once, its lobby across the
// whole of it; design-principles H4). Tell gives the games their new sizes; the panes stand as they are, with their games' pictures of
// the old size, till Turn.
void TakeLayout(SplitWindow &w) {
    if (w.moment || w.across >= 0) { // (one chosen meanwhile comes with the panes: BeginMoment)
        return;
    }
    const int chosen = w.ring->Layout();
    if (chosen < 0 || static_cast<split::Layout>(chosen) == (w.turning ? w.next : w.layout)) {
        return;
    }
    std::vector<split::LoadingPane> panes;
    for (int v = 0; v < split::kViews; v++) {
        panes.push_back({w.panes[v].Live(), w.ring->Loading(v), w.ring->LoadedNs(v)});
    }
    const int loading = split::PanesInOneLoad(panes, split::NowNs());
    if (loading == 0 || loading < Playing(w)) {
        return;
    }
    w.next = static_cast<split::Layout>(chosen);
    w.turning = true;
    w.told = false;
    w.laid_ns = split::NowNs();
    GiveTurns(w, -1);
    LogLine("split-window: the layout chosen is taken: %s, %d of %d panes in a load", split::LayoutKey(w.next), loading, Shown(w));
}

// A pane of the change as it stands now.
split::ChangingPane Changing(const SplitWindow &w, int view) {
    split::ChangingPane pane = w.panes[view].change;
    pane.there = w.panes[view].Live();
    pane.loading = w.ring->Loading(view);
    pane.loaded_ns = w.ring->LoadedNs(view);
    pane.at = w.panes[view].at;
    return pane;
}

std::vector<split::ChangingPane> Changing(const SplitWindow &w) {
    std::vector<split::ChangingPane> panes;
    for (int v = 0; v < split::kViews; v++) {
        panes.push_back(Changing(w, v));
    }
    return panes;
}

// The games are told their sizes in the layout taken, all at the same look, when split::TellsNow says.
void Tell(SplitWindow &w) {
    const std::vector<split::ChangingPane> panes = Changing(w);
    if (!w.turning || w.told || !split::TellsNow(panes, split::NowNs())) {
        return;
    }
    w.told = true;
    int gave = 0, loading = 0;
    for (int v = 0; v < split::kViews; v++) {
        gave += panes[v].there && split::Gave(panes[v]) ? 1 : 0;
        loading += panes[v].there && panes[v].loading ? 1 : 0;
        w.ring->SetPaneSize(v, static_cast<std::uint32_t>(panes[v].turn.w), static_cast<std::uint32_t>(panes[v].turn.h));
    }
    LogLine("split-window: the games are told their new sizes, %d of %d having shown a picture since, %d in a load", gave, Shown(w), loading);
}

// A pane's first picture in the new layout, on the screen now. past: how long it stood still or black outside its game's load, from its
// last new picture before (0 in the load); black: how long since the window turned (0: turned with it in hand); turned: how long after
// its load's end the new shape came.
void SayFirst(const SplitWindow &w, int view) {
    const ViewPane    &pane = w.panes[view];
    const std::int64_t now = split::NowNs(), loaded = w.ring->LoadedNs(view);
    const bool         loading = w.ring->Loading(view);
    const auto         ms = [&](std::int64_t from) { return static_cast<long long>((now - from) / 1'000'000); };
    LogLine("split-window: pane %d's first picture in the new layout after %lld ms, its game %s, past=%lld ms, black=%lld ms, turned=%lld ms, grey=%d", view,
            ms(w.laid_ns), loading ? "in its load" : "out of its load", loading ? 0ll : ms(std::max(loaded, pane.live_ns)),
            pane.change.ready ? 0ll : ms(w.turned_ns), loading ? 0ll : ms(loaded), pane.grey);
}

// The first picture on the screen that its game showed after a load, a new layout or none: how long after the load's end its game showed it,
// and how long until it was on the screen. What a door costs with no change of layout, beside SayFirst's times.
void SayAfterLoad(SplitWindow &w, int view) {
    ViewPane          &pane = w.panes[view];
    const std::int64_t loaded = w.ring->LoadedNs(view);
    if (w.ring->Loading(view) || loaded == 0 || pane.after_ns == loaded || pane.shown.shown_ns <= loaded) {
        return;
    }
    pane.after_ns = loaded;
    LogLine("split-window: pane %d's first picture after a load: shown by its game after %lld ms, on the screen after %lld ms", view,
            static_cast<long long>((pane.shown.shown_ns - loaded) / 1'000'000), static_cast<long long>((split::NowNs() - loaded) / 1'000'000));
}

// The window turns to the layout taken when split::TurnsNow says. A pane with no picture for its new place yet is black till its first:
// the old one, cut to a pane of another shape, is never seen.
void Turn(SplitWindow &w) {
    if (!w.turning || !split::TurnsNow(Changing(w), w.told)) {
        return;
    }
    w.turning = false;
    w.layout = w.next;
    w.turned_ns = split::NowNs();
    for (ViewPane &pane : w.panes) {
        if (pane.change.turn.w != pane.at.w || pane.change.turn.h != pane.at.h) { // (a pane that keeps its size keeps its picture)
            std::swap(static_cast<Picture &>(pane), pane.next);
        }
    }
    LayOut(w, -1);
    for (int v = 0; v < split::kViews; v++) {
        ViewPane &pane = w.panes[v];
        if (pane.there && pane.change.ready) {
            SayFirst(w, v);
            SayAfterLoad(w, v);
            pane.live_ns = split::NowNs();
        }
    }
}

// ---- a moment everyone here is in ----

// The panes' words ask for another shape than the one there is or is on its way: the change begins, or, one under way, begins anew from where the
// window stands. A layout chosen meanwhile, or on its way, comes with it.
void TakeMoment(SplitWindow &w) {
    if (w.first != 0 && !w.changed && split::EveryPanePlays(*w.ring, w.first, split::NowNs())) {
        LogLine("split-window: every player's game plays: the panes from here");
        w.first = 0;
    }
    bool said = false;
    for (int v = 0; v < split::kViews; v++) {
        said = said || (w.panes[v].Live() && split::MomentOf(w.ring->Moment(v)).kind != split::MomentKind::kNone);
    }
    for (ViewPane &pane : w.panes) {
        pane.still = pane.still && said;
    }
    const int across = AcrossNow(w);
    if (w.changed || across == (w.moment ? w.next_across : w.across)) { // (LayOut takes it with what else changed)
        return;
    }
    const int chosen = w.ring->Layout();
    w.next = chosen >= 0 ? static_cast<split::Layout>(chosen) : w.layout;
    if (!w.moment) {
        w.still_ns = w.black_ns = 0;
    }
    w.moment = w.turning = true;
    w.told = false;
    w.next_across = across;
    w.laid_ns = split::NowNs();
    GiveTurns(w, across);
    if (across >= 0) {
        LogLine("split-window: a moment of everyone's here: pane %d, player %d, goes across the window", across, w.ring->Player(across));
    } else {
        LogLine("split-window: a moment of everyone's no more: the panes again");
    }
}

// Every pane shown has given a picture since the change began, and each is dark.
bool Dark(const SplitWindow &w) {
    return std::all_of(std::begin(w.panes), std::end(w.panes),
                       [](const ViewPane &p) { return !p.Live() || p.at.w == 0 || (p.lit >= 0 && p.lit <= split::kDarkLit); });
}

// Each frame of a moment's change. The games go on in their old places till the window is dark, by itself or by the dip; then they are told their
// new sizes, and the window changes with their first pictures of them (split::MomentTurns). So no picture stands still while it can be seen, but
// a dark one.
void MomentStep(SplitWindow &w) {
    const std::int64_t now = split::NowNs();
    for (int v = 0; v < split::kViews && !w.told && w.dip < split::kDipFull; v++) { // (told, or the dip full: the window is dark)
        const ViewPane &pane = w.panes[v];
        if (pane.Live() && pane.at.w > 0 && pane.live_ns != 0 && !w.ring->Loading(v)) {
            w.still_ns = std::max(w.still_ns, now - std::max(w.ring->LoadedNs(v), pane.live_ns));
        }
    }
    if (!w.told) {
        const bool dark = Dark(w);
        w.dip = dark ? w.dip : split::Dipped(w.dip, true);
        if (!dark && w.dip < split::kDipFull) {
            return;
        }
        w.black_ns = w.dip >= split::kDipFull && w.black_ns == 0 ? now : w.black_ns;
        w.told = true;
        w.told_ns = now;
        for (int v = 0; v < split::kViews; v++) {
            const split::Rect &turn = w.panes[v].change.turn;
            w.ring->SetPaneSize(v, static_cast<std::uint32_t>(turn.w), static_cast<std::uint32_t>(turn.h));
        }
        return;
    }
    if (!split::MomentTurns(Changing(w), w.told_ns, now)) {
        for (int v = 0; v < split::kViews; v++) { // (black: a view that hangs gives the window to another, TakeMoment)
            if (!w.panes[v].still && split::StoodStill(Changing(w, v), w.told_ns, now)) {
                w.panes[v].still = true;
                LogLine("split-window: pane %d gave no picture for the change in %lld ms: nobody waits for it", v, static_cast<long long>((now - w.told_ns) / 1'000'000));
            }
        }
        return;
    }
    w.layout = w.next;
    w.turned_ns = now;
    w.turning = false;
    for (ViewPane &pane : w.panes) {
        if (pane.change.turn.w != pane.at.w || pane.change.turn.h != pane.at.h) {
            std::swap(static_cast<Picture &>(pane), pane.next);
        }
        pane.at = pane.change.turn;
        pane.live_ns = pane.change.ready ? now : pane.live_ns;
    }
    const auto ms = [](std::int64_t ns) { return static_cast<long long>(ns / 1'000'000); };
    bool       in_load = false, loaded = false; // (of the panes shown now: a load that began before their new pictures came kept the window black through it)
    for (int v = 0; v < split::kViews; v++) {
        const bool shown = w.panes[v].Live() && w.panes[v].at.w > 0;
        in_load = in_load || (shown && w.ring->Loading(v));
        loaded = loaded || (shown && w.ring->LoadedNs(v) > w.laid_ns);
    }
    LogLine("split-window: the change is made under %s: %s, still=%lld ms, black=%lld ms, told=%lld ms, load=%s", w.black_ns != 0 ? "a dip" : "a dark picture",
            w.next_across >= 0 ? "one view across" : "the panes", ms(w.still_ns), w.black_ns != 0 ? ms(now - w.black_ns) : 0ll, ms(now - w.told_ns),
            in_load ? "in" : loaded ? "since" : "none");
    LayOut(w, w.next_across);
}

// Its box or its controller is read here no more.
void LetGo(ViewPane &pane, bool boxes) {
    if (pane.button != nullptr) {
        SDL_CloseGamepad(std::exchange(pane.button, nullptr));
    }
    for (WordBox &box : pane.words) {
        if (boxes && box.texture != gfx::kNullTexture) {
            gfx::DestroyTexture(std::exchange(box.texture, gfx::kNullTexture));
        }
    }
}

// Its game ended: it stays, to join again (split::PaneStops), or its space goes to the others (DCO-314), or the window ends with it
// (split::WindowEnds).
void Gone(SplitWindow &w, int view) {
    ViewPane &pane = w.panes[view];
    if (!pane.there || w.ring->Left(view)) {
        return;
    }
    const bool       first = view == First(w);
    std::vector<int> left;
    for (int v = 0; v < split::kViews; v++) {
        if (v != view && w.panes[v].Live()) {
            left.push_back(w.ring->Player(v));
        }
    }
    const bool ends = split::WindowEnds(first, w.ring->Hosts(view), left);
    const bool stops = !ends && split::PaneStops(w.ring->EndingNs(view) != 0, w.ring->Player(view), pane.again);
    LogLine("split-window: pane %d's game ended%s", view, ends ? ": the window closes with it" : stops ? " by itself: its pane stays, to join again" : "");
    w.ring->SetStopped(view, stops);
    w.ring->SetLeft(view, true);
    if (ends) {
        w.ring->Close();
    } else if (stops) {
        if (const split::AgainWords how = w.ring->Again(view); !how.join.empty()) {
            pane.how = how;
        }
        pane.stopped = pane.held = w.changed = true;
        pane.again = pane.waits = pane.still = false;
        pane.shown = pane.next.shown = {};
        w.moment = false; // (LayOut asks the panes left anew)
        if (std::exchange(w.turning, false)) {
            Blank(w);
        }
    } else {
        pane.there = false;
        LetGo(pane, true);
        w.changed = true;
        w.moment = false; // (LayOut asks the panes left anew)
        if (std::exchange(w.turning, false)) { // (it goes on for those left, in their own layout)
            Blank(w);
        }
        w.layout = split::LayoutsFor(Shown(w)).front(); // (the count's own layout for those left: DC1 SplitViewQuits)
        w.ring->SetLayout(static_cast<int>(w.layout));
    }
}

// A new game has the view: one that comes for the first time, or a stopped pane's started once more.
void Comes(SplitWindow &w, int view) {
    ViewPane &pane = w.panes[view];
    w.beside = w.first == 0 ? Shown(w) > 1 : w.beside;
    pane.there = w.changed = true;
    pane.again = pane.stopped && pane.again && w.ring->Pid(view) == pane.again_pid; // (its own: should it end before it plays, it can be asked again)
    pane.stopped = false;
    LetGo(pane, !pane.again);
    pane.shown = pane.next.shown = {}; // (nothing of the game that had this view before)
    pane.after_ns = pane.live_ns = 0;
    pane.lit = pane.grey = -1;
    pane.still = pane.waits = false;
    w.first |= w.handed ? 1u | 1u << view : 0u; // (every split's first load is the first view's, across: AcrossNow)
}

// Whether the button that its box shows is held: Start as its player has it set, on its own controller, or on the keyboard for a pane with none.
bool ButtonHeld(SplitWindow &w, int view) {
    ViewPane          &pane = w.panes[view];
    const std::string &path = w.pads[static_cast<std::size_t>(view)].has;
    if (path.empty()) {
        const int    key = InputScancodeFromName(InputPrimaryBindingName("start"));
        int          count = 0;
        const bool  *held = SDL_GetKeyboardState(&count);
        return SDL_GetKeyboardFocus() == WindowHandle() && held != nullptr && key > 0 && key < count && held[key];
    }
    if (pane.button != nullptr && !SDL_GamepadConnected(pane.button)) {
        SDL_CloseGamepad(std::exchange(pane.button, nullptr));
    }
    int             count = 0;
    SDL_JoystickID *ids = pane.button == nullptr ? SDL_GetGamepads(&count) : nullptr;
    for (int i = 0; ids != nullptr && i < count && pane.button == nullptr; i++) {
        const char *its = SDL_GetGamepadPathForID(ids[i]);
        pane.button = its != nullptr && path == its ? SDL_OpenGamepad(ids[i]) : nullptr;
    }
    SDL_free(ids);
    bool held = false;
    for (const std::string &name : InputPadBindingNames("start")) {
        const SDL_GamepadButton button = SDL_GetGamepadButtonFromString(name.c_str());
        held = held || (pane.button != nullptr && button != SDL_GAMEPAD_BUTTON_INVALID && SDL_GetGamepadButton(pane.button, button));
    }
    return held;
}

// The stopped pane's game once more, for the same player, into the game it was in.
void StartAgain(SplitWindow &w, int view) {
    ViewPane &pane = w.panes[view];
    if (pane.process != nullptr) {
        CloseHandle(std::exchange(pane.process, nullptr));
    }
    if (pane.how.join.empty()) { // (a game that joined by hand and never played: as this window first started it)
        StartCopy(w, view);
    } else {
        const split::SplitAsk ask{.join = pane.how.join, .by_code = pane.how.by_code, .asker_port = pane.how.asker_port, .players = {}, .language = pane.how.language};
        pane.process = StartPlayerGame(w.session, ask, {.seat = view + 1, .profile = pane.how.profile, .hero = pane.how.hero, .who = pane.how.who}, Shown(w));
    }
    pane.again = pane.process != nullptr;
    pane.again_pid = pane.again ? GetProcessId(pane.process) : 0;
    LogLine("split-window: pane %d joins again (pid %u)", view, pane.again_pid);
}

// A pane whose game stopped, at each look: a new game came to it, or its button is pressed, or there is no session left to join again.
void Stopped(SplitWindow &w, int view, bool test_press) {
    ViewPane &pane = w.panes[view];
    if (w.ring->Pid(view) != 0 && !w.ring->Left(view)) {
        Comes(w, view);
        return;
    }
    if (pane.again && WaitForSingleObject(pane.process, 0) == WAIT_OBJECT_0) { // (before it came to the ring)
        pane.again = false;
        pane.held = true;
    }
    if (pane.again) {
        return;
    }
    if (!split::SessionHere(*w.ring)) {
        LogLine("split-window: pane %d leaves: nobody here plays the game it would join", view);
        w.ring->SetStopped(view, false);
        pane.there = pane.stopped = false;
        w.changed = true;
        LetGo(pane, true);
        return;
    }
    const bool held = ButtonHeld(w, view);
    if (test_press || (held && !pane.held)) {
        StartAgain(w, view);
    }
    pane.held = held;
}

// Each pane's boxes as its game drew them last, and whether it stands still.
void TakeWords(SplitWindow &w, std::int64_t now) {
    for (int v = 0; v < split::kViews; v++) {
        ViewPane &pane = w.panes[v];
        if (!pane.Live()) {
            continue;
        }
        pane.again = pane.again && !w.ring->Plays(v);
        if (const bool waits = split::PaneWaits(*w.ring, v, now); waits != pane.waits) {
            pane.waits = waits;
            LogLine("split-window: pane %d's game %s", v, waits ? "gives no beat: its pane says that it is waited for" : "is back");
        }
        for (int word = 0; word < static_cast<int>(split::PaneWord::kCount); word++) {
            WordBox                  &box = pane.words[word];
            std::uint32_t             width = 0, height = 0;
            std::vector<std::uint8_t> rgba;
            if (!w.ring->ReadWord(v, static_cast<split::PaneWord>(word), box.seen, width, height, rgba)) {
                continue;
            }
            if (box.texture != gfx::kNullTexture) {
                gfx::DestroyTexture(box.texture);
            }
            gfx::TextureDesc desc;
            desc.width = box.width = width;
            desc.height = box.height = height;
            box.texture = gfx::CreateTexture(desc);
            gfx::UpdateTextureNow(box.texture, 0, 0, 0, width, height, rgba.data());
        }
    }
}

// The part of a pane no line covers: a line is drawn inside the pane to its left or above.
split::Rect Uncovered(const SplitWindow &w, const split::Rect &r) {
    return {r.x, r.y, r.w - (r.x + r.w < w.width ? kLine : 0), r.h - (r.y + r.h < w.height ? kLine : 0)};
}

std::uint64_t HashOf(const std::uint8_t *rgba, std::uint32_t width, int x, int y, int w, int h) { // (the colours alone)
    std::uint64_t hash = 1469598103934665603ull;
    for (int row = y; row < y + h; row++) {
        const std::uint8_t *at = rgba + (static_cast<std::size_t>(row) * width + static_cast<std::size_t>(x)) * 4;
        for (int i = 0; i < w; i++, at += 4) {
            hash = (hash ^ (static_cast<std::uint32_t>(at[0]) | static_cast<std::uint32_t>(at[1]) << 8 | static_cast<std::uint32_t>(at[2]) << 16)) *
                   1099511628211ull;
        }
    }
    return hash;
}

// How bright a picture is, by every 61st of its pixels (0 to 255).
int GreyOf(const split::FrameTag &tag, const std::uint8_t *rgba) {
    const std::size_t bytes = static_cast<std::size_t>(tag.width) * tag.height * 4;
    std::uint64_t     sum = 0, count = 0;
    for (std::size_t i = 0; i + 3 < bytes; i += 61 * 4, count += 3) {
        sum += static_cast<std::uint64_t>(rgba[i]) + rgba[i + 1] + rgba[i + 2];
    }
    return count == 0 ? 0 : static_cast<int>(sum / count);
}

void Take(SplitWindow &w, int view, const split::FrameTag &tag, const std::uint8_t *pixels) {
    ViewPane &pane = w.panes[view];
    if (!pane.Live()) {
        return;
    }
    const auto is = [&](const split::Rect &r) { return tag.width == static_cast<std::uint32_t>(r.w) && tag.height == static_cast<std::uint32_t>(r.h); };
    const bool counts = !w.moment || (w.told && tag.shown_ns > w.told_ns); // (for a moment's change: one from before it was told may be of an earlier moment)
    const bool now = is(pane.at), turned = w.turning && counts && is(pane.change.turn);
    if (w.turning && counts) { // (of any size: WithPicture)
        pane.change = split::WithPicture(Changing(w, view), static_cast<int>(tag.width), static_cast<int>(tag.height), tag.shown_ns, w.laid_ns, split::NowNs());
    }
    if (!now && !turned) { // (drawn before its game took its pane's new size: never stretched)
        pane.unfit++;
        return;
    }
    Picture           &to = now ? pane : pane.next;
    const split::Rect &at = now ? pane.at : pane.change.turn;
    const auto         width = tag.width, height = tag.height;
    if (to.texture == gfx::kNullTexture || to.width != width || to.height != height) {
        if (to.texture != gfx::kNullTexture) {
            gfx::DestroyTexture(to.texture);
        }
        gfx::TextureDesc desc;
        desc.width = width;
        desc.height = height;
        desc.has_alpha = false;
        to.texture = gfx::CreateTexture(desc);
        to.width = width;
        to.height = height;
    }
    gfx::UpdateTextureNow(to.texture, 0, 0, 0, width, height, pixels);
    if (now && pane.shown.seq == 0 && w.laid_ns != 0 && !w.turning) { // (black since the window turned)
        SayFirst(w, view);
    }
    if (now) {
        pane.live_ns = split::NowNs();
        pane.lit = w.moment ? split::LitPerMille(pixels, width, height) : pane.lit;
        pane.grey = w.turning && !w.ring->Loading(view) ? GreyOf(tag, pixels) : pane.grey;
    }
    to.shown = tag;
    if (now) {
        SayAfterLoad(w, view);
    }
    pane.fresh++;
    if (w.verify) {
        const split::Rect u = Uncovered(w, at);
        to.hash = HashOf(pixels, width, 0, 0, u.w, u.h);
    }
}

// The picture in its texture is of its pane's size now (false while its game takes a new one).
bool Fits(const ViewPane &pane) {
    return pane.shown.seq != 0 && pane.width == static_cast<std::uint32_t>(pane.at.w) && pane.height == static_cast<std::uint32_t>(pane.at.h);
}

void DrawPanes(const SplitWindow &w) {
    const gfx::LogicalMapping m = gfx::GetUiMapping(gfx::kMainTarget);
    const auto                corner = [&](int x, int y, float u, float v, std::uint8_t grey) {
        return gfx::Vertex2D{(static_cast<float>(x) - m.offset_x) / m.scale_x, (static_cast<float>(y) - m.offset_y) / m.scale_y, 0.0f, u, v,
                             {grey, grey, grey, 0x80}};
    };
    const auto quad = [&](const split::Rect &r, float u, float v, std::uint8_t grey, const gfx::TextureBinding &texture) {
        const gfx::Vertex2D corners[] = {corner(r.x, r.y, 0, 0, grey), corner(r.x + r.w, r.y, u, 0, grey),
                                         corner(r.x + r.w, r.y + r.h, u, v, grey), corner(r.x, r.y + r.h, 0, v, grey)};
        gfx::Draw2D(gfx::Primitive::Quads, corners, texture, {});
    };
    quad({0, 0, w.width, w.height}, 0, 0, 0, {});
    for (const ViewPane &pane : w.panes) {
        if (pane.there && pane.at.w > 0 && pane.shown.seq != 0) { // (until the first of a new size the last one stays, unscaled, cut to the pane)
            gfx::TextureBinding picture;
            picture.texture = pane.texture;
            picture.filter = gfx::Filter::Nearest;
            const split::Rect part = {pane.at.x, pane.at.y, std::min(pane.at.w, static_cast<int>(pane.width)), std::min(pane.at.h, static_cast<int>(pane.height))};
            quad(part, static_cast<float>(part.w), static_cast<float>(part.h), pane.waits ? kWaitsGrey : 0x80, picture);
        }
    }
    for (const ViewPane &pane : w.panes) { // (a box in the middle of its pane, pixel for pixel; one drawn for a larger pane as large as fits)
        const WordBox &box = pane.words[static_cast<int>(pane.stopped ? split::PaneWord::kStopped : split::PaneWord::kWaits)];
        if (!pane.there || pane.at.w == 0 || box.texture == gfx::kNullTexture || !(pane.stopped ? !pane.again : pane.waits)) {
            continue;
        }
        const float         fits = std::min({1.0f, static_cast<float>(pane.at.w) / static_cast<float>(box.width), static_cast<float>(pane.at.h) / static_cast<float>(box.height)});
        const int           wide = static_cast<int>(static_cast<float>(box.width) * fits), high = static_cast<int>(static_cast<float>(box.height) * fits);
        const int           x = pane.at.x + (pane.at.w - wide) / 2, y = pane.at.y + (pane.at.h - high) / 2;
        const auto          u = static_cast<float>(box.width), v = static_cast<float>(box.height);
        const gfx::Vertex2D corners[] = {corner(x, y, 0, 0, 0x80), corner(x + wide, y, u, 0, 0x80), corner(x + wide, y + high, u, v, 0x80), corner(x, y + high, 0, v, 0x80)};
        gfx::TextureBinding picture;
        picture.texture = box.texture;
        picture.filter = fits < 1.0f ? gfx::Filter::Linear : gfx::Filter::Nearest;
        gfx::Draw2D(gfx::Primitive::Quads, corners, picture, {.blend = true});
    }
    for (const ViewPane &pane : w.panes) {
        if (pane.there && pane.at.x > 0) {
            quad({pane.at.x - kLine, pane.at.y, kLine, pane.at.h}, 0, 0, kLineGrey, {});
        }
        if (pane.there && pane.at.y > 0) {
            quad({pane.at.x, pane.at.y - kLine, pane.at.w, kLine}, 0, 0, kLineGrey, {});
        }
    }
    if (w.dip > 0) {
        gfx::Vertex2D corners[] = {corner(0, 0, 0, 0, 0), corner(w.width, 0, 0, 0, 0), corner(w.width, w.height, 0, 0, 0), corner(0, w.height, 0, 0, 0)};
        for (gfx::Vertex2D &at : corners) {
            at.color[3] = static_cast<std::uint8_t>(w.dip);
        }
        gfx::Draw2D(gfx::Primitive::Quads, corners, {}, {.blend = true});
    }
}

// ---- its input ----

void SayKeys(SplitWindow &w, int test_key) {
    split::Ring::Keys keys;
    const bool        focused = SDL_GetKeyboardFocus() == WindowHandle();
    if (focused) {
        int         count = 0;
        const bool *held = SDL_GetKeyboardState(&count);
        for (int k = 0; held != nullptr && k < std::min(count, 512); k++) {
            keys.bits[k / 32] |= held[k] ? 1u << (k % 32) : 0u;
        }
        keys.mod = static_cast<std::uint32_t>(SDL_GetModState());
    }
    if (test_key > 0 && test_key < 512) {
        keys.bits[test_key / 32] |= 1u << (test_key % 32);
    }
    w.ring->SetFocused(focused);
    // (a pane that joins again by the keyboard has it till then)
    const int to = w.panes[w.keys_to].stopped && w.pads[static_cast<std::size_t>(w.keys_to)].has.empty() ? w.keys_to : First(w);
    if (to != w.keys_to) { // (the first pane went: what was held in it is let go there)
        w.ring->SetKeys(w.keys_to, {});
    }
    if (!(keys == w.keys) || to != w.keys_to) {
        w.keys = keys;
        w.keys_to = to;
        w.ring->SetKeys(to, keys);
    }
}

// Another window's of this PC (a Multiwindow player's): no pane's to have.
bool HeldOutside(const SplitWindow &w, const std::string &path) {
    const std::uint32_t owner = path.empty() ? 0 : split::PadClaims().OwnerOf(path);
    bool                ours = owner == 0;
    for (int v = 0; v < split::kViews; v++) {
        ours = ours || w.ring->Pid(v) == owner;
    }
    return !ours;
}

// Which controller each pane's game opens: the window opens none itself. Each is claimed for that game, so no other window seats it.
void SayPads(SplitWindow &w, std::int64_t now) {
    if (now < w.pads_at || !SDL_WasInit(SDL_INIT_GAMEPAD)) {
        return;
    }
    w.pads_at = now + kPadsNs;
    std::vector<std::string> there;
    int                      count = 0;
    SDL_JoystickID          *ids = SDL_GetGamepads(&count);
    for (int i = 0; ids != nullptr && i < count; i++) {
        const char *path = SDL_GetGamepadPathForID(ids[i]);
        there.emplace_back(path != nullptr ? path : "");
    }
    SDL_free(ids);
    std::erase_if(there, [&w](const std::string &path) { return HeldOutside(w, path); });
    for (int v = 0; v < split::kViews; v++) {
        split::PanePad &pad = w.pads[static_cast<std::size_t>(v)];
        if (w.handed && w.panes[v].there && !pad.there) { // (the lobby knew whose each one is)
            const std::string its = w.ring->Pad(v);
            for (split::PanePad &held : w.pads) { // (given meanwhile to a pane that had none)
                held = !its.empty() && held.has == its ? split::PanePad{.there = held.there, .has = {}, .last = {}} : held;
            }
            pad.has = pad.last = its;
        }
        pad.there = w.panes[v].there;
    }
    std::vector<split::PanePad> given = split::AssignPads(w.pads, there);
    for (int v = 0; v < split::kViews; v++) {
        const auto  at = static_cast<std::size_t>(v);
        const auto &now_has = given[at].has;
        const auto  pid = w.ring->Pid(v);
        if (w.pads[at].has != now_has && !w.pads[at].has.empty()) {
            split::PadClaims().Free(w.pads[at].has, pid);
        }
        if (!now_has.empty() && pid != 0) {
            split::PadClaims().Claim(now_has, pid); // (each look: a game started again is another process)
        }
        if (w.pads[at].has != now_has) {
            w.ring->SetPad(v, now_has);
            LogLine("split-window: pane %d has %s", v, now_has.empty() ? "no controller" : now_has == w.pads[at].last ? "its own controller back" : "a controller of its own");
        }
    }
    w.pads = std::move(given);
}

// ---- its display settings ----

// How long a frame is: its display's, or the frame cap's when that is longer (DC1's window: max(display period, 1 / max fps)).
std::int64_t PeriodNs(const SplitWindow &w) {
    const double cap = ConfigGet().max_fps;
    return cap > 0.0 ? std::max(w.refresh_ns, static_cast<std::int64_t>(1e9 / cap)) : w.refresh_ns;
}

// Whether its frames wait for its own clock: no present waits for the display, or not for as long as the cap says.
bool OwnClock(const SplitWindow &w, bool headless) {
    return headless || PeriodNs(w) > w.refresh_ns || ConfigGet().present_mode != ConfigPresentMode::Fifo;
}

void TakeDisplay(SplitWindow &w) {
    DisplayPump(); // (a change of mode the system finishes late, as main.cpp's PumpHost)
    if (w.display_set.empty() || DisplayTakePumpSave()) {
        w.display_set = split::DisplayText(ConfigSerialize(ConfigGet()));
    }
    const std::optional<std::string> theirs = w.display.Look(*w.ring, split::kViews, false, w.display_set);
    if (!theirs) {
        return;
    }
    const ConfigPresentMode before = ConfigGet().present_mode;
    const Config            set = ConfigParse(split::WithDisplay(ConfigSerialize(ConfigGet()), *theirs));
    DisplayApply([&set] { return ConfigChange(set); });
    if (const ConfigPresentMode now = ConfigGet().present_mode; now != before) {
        gfx::SetPresentMode(now == ConfigPresentMode::Fifo ? gfx::PresentMode::Fifo : now == ConfigPresentMode::Mailbox ? gfx::PresentMode::Mailbox : gfx::PresentMode::Immediate);
    }
    w.display_set = split::DisplayText(ConfigSerialize(ConfigGet())); // (a mode the system refused is not in it: said back to the panes at the next look)
    LogLine("split-window: takes the display settings %s, a frame every %lld us", w.display_set.c_str(), static_cast<long long>(PeriodNs(w) / 1000));
}

// A row's headless window on a display of its own size (DC2_SPLIT_DISPLAY): it takes each mode as the port's window would.
void StandOnDisplay() {
    SplitWindow &w = g_window_of; // (what the port's window calls has no argument for it)
    const char  *size = Env("DC2_SPLIT_DISPLAY");
    if (size == nullptr || std::sscanf(size, "%dx%d", &w.display_w, &w.display_h) != 2) {
        return;
    }
    DisplaySetOverrides(0, 0, true); // (the row's --window is the size it opened with, no player's)
    DisplayUseWindow({.set_mode = [](const WindowConfig &asked) {
                          const bool       full = asked.fullscreen || (asked.width <= 0 && asked.height <= 0);
                          WindowModeResult result;
                          result.requested = result.observed = {full, full ? g_window_of.display_w : asked.width, full ? g_window_of.display_h : asked.height};
                          SDL_SetWindowSize(WindowHandle(), result.observed.width, result.observed.height);
                          return result;
                      },
                      .current_mode = [](WindowMode &) { return false; },
                      .take_event = [] { return false; }});
}

// ---- its run ----

bool Opened(SplitWindow &w, const char *session) {
    w.session = std::strcmp(session, "new") == 0 ? "w" + std::to_string(GetCurrentProcessId()) : session;
    w.verify = Env("DC2_SPLIT_VERIFY") != nullptr;
    if (const char *count = Env("DC2_SPLIT_PLAYERS")) {
        w.copies = std::clamp(std::atoi(count), 0, split::kViews);
    }
    if (const char *views = Env("DC2_SPLIT_HANDED")) {
        w.handed = true;
        w.up = false;
        w.first = static_cast<unsigned>(std::atoi(views));
    }
    if (const char *key = Env("DC2_SPLIT_LAYOUT")) {
        w.layout = split::LayoutOf(key).value_or(split::Layout::kSide);
    }
    split::Ring::Refused why = split::Ring::Refused::kNone;
    std::uint64_t        theirs = 0;
    w.ring = split::Ring::Open(w.session, split::SlotPixelsWanted(), &why, &theirs);
    if (w.ring == nullptr) {
        LogLine("split-window: no ring %s: %s", w.session.c_str(), split::Ring::Why(why));
        return false;
    }
    if (w.ring->Layout() >= 0) { // (chosen before the window came: it opens so)
        w.layout = static_cast<split::Layout>(w.ring->Layout());
    }
    w.ring->SetLayout(static_cast<int>(w.layout));
    w.ring->SetWindow(static_cast<std::uint32_t>(GetCurrentProcessId()));
    return true;
}

void ReadSize(SplitWindow &w) {
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(WindowHandle(), &width, &height);
    if (width > 0 && height > 0 && (width != w.width || height != w.height)) {
        w.width = width;
        w.height = height;
        w.changed = true;
    }
}

// Each pane as the window drew it, read back, against the picture taken for it; and the shot.
void ReadBack(const SplitWindow &w, const char *shot) {
    std::vector<std::uint8_t> rgba;
    std::uint32_t             width = 0, height = 0;
    if (!gfx::ReadbackFrame(rgba, width, height)) {
        LogLine("split-window: the frame could not be read back");
        return;
    }
    for (int v = 0; v < split::kViews; v++) {
        const ViewPane &pane = w.panes[v];
        if (pane.Live() && !pane.waits && Fits(pane) && static_cast<int>(width) >= pane.at.x + pane.at.w &&
            static_cast<int>(height) >= pane.at.y + pane.at.h) {
            const split::Rect u = Uncovered(w, pane.at);
            const bool        equal = HashOf(rgba.data(), width, u.x, u.y, u.w, u.h) == pane.hash;
            LogLine("split-window: drawn pane=%d seq=%llu equal=%d", v, static_cast<unsigned long long>(pane.shown.seq), equal ? 1 : 0);
        }
    }
    if (shot != nullptr) {
        const bool ok = gfx::WritePng(shot, rgba.data(), width, height);
        LogLine("split-window: shot %ux%u %s", width, height, ok ? "written" : "NOT written");
    }
}

// True while a copy of the window's is still running.
bool AnyLeft(const SplitWindow &w) {
    for (int v = 0; v < split::kViews; v++) {
        const std::uint32_t pid = w.ring->Pid(v);
        if (w.panes[v].process != nullptr ? WaitForSingleObject(w.panes[v].process, 0) == WAIT_TIMEOUT : pid != 0 && !split::Ended(pid)) {
            return true;
        }
    }
    return false;
}

void WaitUntil(std::int64_t due) {
    for (std::int64_t left = due - split::NowNs(); left > 0; left = due - split::NowNs()) {
        if (left > 1'500'000) {
            Sleep(1);
        } else {
            std::this_thread::yield();
        }
    }
}

// The window that stands for the host copy's own comes up with that copy's first picture in it, and says so: that one hides under it.
void ComeUp(SplitWindow &w, bool headless) {
    const ViewPane &first = w.panes[First(w)];
    if (w.up || !first.there || first.shown.seq == 0) {
        return;
    }
    w.up = true;
    if (!headless) {
        SDL_ShowWindow(WindowHandle());
        SDL_RaiseWindow(WindowHandle());
    }
    w.ring->SetUp();
    LogLine("split-window: up, the first view's picture in it");
}

void RunWindow(SplitWindow &w, bool headless) {
    // The window opens no controller and holds no mouse: they are its copies' (the port's own shutdown finds them closed).
    InputShutdown();
    if (!headless) {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    }
    gfx::SetFrameLayout({.aspect = gfx::AspectMode::Fill, .ui_scale = 1.0f});
    if (headless) {
        StandOnDisplay();
    }
    ReadSize(w);
    for (int v = 0; v < w.copies; v++) {
        w.panes[v].there = true;
    }
    LayOut(w, -1);
    for (int v = 0; v < w.copies; v++) {
        if (!StartCopy(w, v)) {
            Gone(w, v);
        }
    }
    split::ReaderOptions   options;
    const SDL_DisplayMode *mode = headless ? nullptr : SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(WindowHandle()));
    w.refresh_ns = static_cast<std::int64_t>(1e9 / (mode != nullptr && mode->refresh_rate > 1.0f ? mode->refresh_rate : 60.0f));
    options.period_ns = w.refresh_ns;
    options.totals = false;
    options.take = [&w](int view, const split::FrameTag &tag, const std::uint8_t *pixels) { Take(w, view, tag, pixels); };
    options.asked = [&w](int view) { // (a view that stands unseen draws nothing; one on its way back does)
        const ViewPane &pane = w.panes[view];
        return !pane.there || pane.at.w > 0 || (w.turning && pane.change.turn.w > 0);
    };
    options.gone = [&w](int view) { Gone(w, view); };
    w.reader = std::make_unique<split::Reader>(*w.ring, options, [](const std::string &line) { LogText(line); });
    LogLine("split-window: session %s, %dx%d, %d games to start, %s, a frame every %lld us", w.session.c_str(), w.width, w.height, w.copies,
            split::LayoutKey(w.layout), static_cast<long long>(options.period_ns / 1000));
    // A display render needs a canonical image first (DC1's owner): black.
    gfx::BeginRecording(gfx::RecordingKind::Game);
    const std::uint8_t black[4] = {0, 0, 0, 0xff};
    gfx::Clear(true, black, true, 1.0f);
    if (const gfx::DisplayListRef list = gfx::EndRecording()) {
        gfx::RenderList(*list, 1.0f, {.canonical = true});
    }
    int         shot_at = -1, key_at = -1, key = 0;
    std::string shot, ask;
    if (const char *text = Env("DC2_SPLIT_SHOT"); text != nullptr && std::strncmp(text, "ask:", 4) == 0) {
        ask = text + 4;
    } else if (text != nullptr) {
        shot_at = std::atoi(text);
        shot = std::strchr(text, ':') != nullptr ? std::strchr(text, ':') + 1 : "";
    }
    if (const char *text = Env("DC2_SPLIT_KEY"); text != nullptr && std::sscanf(text, "%d:%d", &key_at, &key) != 2) {
        key_at = -1;
    }
    const char  *again = Env("DC2_SPLIT_AGAIN");
    std::int64_t due = split::NowNs(), second = due, last = 0, worst_ns = 0;
    long long    frames = 0, presented = 0;
    int          seconds = 0; // whole seconds every pane had a picture
    for (;;) {
        const std::int64_t now = split::NowNs();
        worst_ns = last != 0 ? std::max(worst_ns, now - last) : 0;
        last = now;
        frames++;
        if (!WindowPollEvents()) { // (closed by its player)
            w.ring->Close();
        }
        if (w.ring->Closing()) {
            if (w.closing_ns == 0) {
                w.closing_ns = now;
                LogLine("split-window: the window closes");
            }
            const bool left = AnyLeft(w);
            if (!left || now - w.closing_ns > kCloseNs) {
                LogLine("split-window: closed, %s", left ? "a game was still running" : "every game ended");
                break;
            }
        }
        TakeDisplay(w);
        ReadSize(w);
        bool pressed = false;
        if (std::error_code none; again != nullptr && Playing(w) < Shown(w)) {
            pressed = std::filesystem::remove(again, none);
        }
        for (int v = 0; v < split::kViews; v++) {
            ViewPane &pane = w.panes[v];
            if (pane.stopped) {
                Stopped(w, v, pressed);
            } else if (pane.there && (w.ring->EndingNs(v) != 0 || (pane.process != nullptr && WaitForSingleObject(pane.process, 0) == WAIT_OBJECT_0))) {
                Gone(w, v); // (as it says it ends, its process a moment later; or it ended before it came to the ring)
            } else if (w.copies == 0 && !pane.there && w.ring->Pid(v) != 0 && !w.ring->Left(v)) {
                Comes(w, v);
            }
        }
        SayKeys(w, seconds == key_at ? key : 0);
        SayPads(w, now);
        TakeWords(w, now);
        TakeLayout(w);
        TakeMoment(w);
        if (w.changed) {
            LayOut(w, AcrossNow(w));
        }
        w.reader->Step(); // (each view's newest into its texture)
        if (w.moment) {
            MomentStep(w);
        } else {
            w.dip = split::Dipped(w.dip, false);
            Tell(w);
            Turn(w);
        }
        gfx::BeginRecording(gfx::RecordingKind::Overlay);
        DrawPanes(w);
        const gfx::DisplayListRef list = gfx::EndRecording();
        const bool                drawn = list && gfx::RenderList(*list, 1.0f, {.present = true, .host = true});
        presented += drawn ? 1 : 0;
        if (drawn) {
            ComeUp(w, headless);
        }
        if (now - second >= 1'000'000'000) {
            std::string said;
            const bool  bare = w.dip == 0; // (under a dip the frame is no picture of a game's: not read back, no second for the shot)
            bool        every = Shown(w) > 0 && bare;
            for (int v = 0; v < split::kViews; v++) {
                ViewPane &pane = w.panes[v];
                if (pane.there) {
                    char text[160];
                    std::snprintf(text, sizeof text, " | pane %d seq=%llu new=%lld unfit=%lld player=%d", v,
                                  static_cast<unsigned long long>(pane.shown.seq), pane.fresh, pane.unfit,
                                  static_cast<int>(w.ring->Player(v)));
                    said += text;
                    every = every && (pane.fresh > 0 || pane.at.w == 0 || pane.stopped || pane.waits);
                }
                pane.fresh = pane.unfit = 0;
            }
            LogLine("split-window: second frames=%lld presented=%lld worst_us=%lld%s", frames, presented, static_cast<long long>(worst_ns / 1000),
                    said.c_str());
            seconds += every ? 1 : 0;
            bool shoot = every && seconds == shot_at;
            if (std::error_code none; every && !ask.empty() && std::filesystem::exists(ask, none)) {
                std::getline(std::ifstream(ask), shot);
                shoot = std::filesystem::remove(ask, none) && !shot.empty();
            }
            if (drawn && bare && (w.verify || shoot)) {
                ReadBack(w, shoot ? shot.c_str() : nullptr);
            }
            frames = presented = 0;
            worst_ns = 0;
            second = now;
        }
        if (OwnClock(w, headless) || !drawn || !w.up) { // (a real window's present waits for its display; without that, by the clock)
            const std::int64_t period = PeriodNs(w);
            due = std::max(due + period, split::NowNs() - period);
            WaitUntil(due);
        }
    }
    for (int v = 0; v < split::kViews; v++) {
        ViewPane &pane = w.panes[v];
        if (pane.process != nullptr) {
            DWORD code = 0;
            if (WaitForSingleObject(pane.process, 0) == WAIT_TIMEOUT) {
                LogLine("split-window: pane %d's game did not end by itself: it was ended", v);
                TerminateProcess(pane.process, 0);
            } else if (GetExitCodeProcess(pane.process, &code)) {
                LogLine("split-window: pane %d's game exited with %#lx", v, code);
            }
            CloseHandle(pane.process);
        }
        LetGo(pane, true);
        for (const gfx::TextureHandle texture : {pane.texture, pane.next.texture}) {
            if (texture != gfx::kNullTexture) {
                gfx::DestroyTexture(texture);
            }
        }
    }
}

} // namespace
} // namespace coop

bool CoopSeamSplitWindow(bool headless) {
    const char *session = coop::Env("DC2_SPLIT_WINDOW");
    if (session == nullptr) {
        return false;
    }
    coop::SplitWindow &w = coop::g_window_of;
    if (coop::Opened(w, session)) {
        coop::RunWindow(w, headless);
        w.reader.reset();
        w.ring.reset();
    }
    return true;
}
