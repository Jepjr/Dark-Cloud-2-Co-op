// split_window.cpp: the split screen's window (plan.md stage 11; s11-split-window). Jep, 2026-12-20. DC1's window owner
// (coop_split_owner.ipp SplitWindowOwnerRun): the game's own exe started with DC2_SPLIT_WINDOW=<session>, which loads no game.
// It is the only window: the port's own, made as a player's settings have it, with the game's icon (DCO-306), before the seam
// CoopSeamSplitWindow in main.cpp's Run takes it. It lays the panes out (split\panes.hpp), takes every view's newest picture from the
// session's ring each frame and asks each for its next (split\reader.hpp), draws each in its pane, pixel for pixel, and the 2-pixel
// line inside the pane to its left or above. The keys held in it go to the first pane's game (DCO-310); each pane is given a
// controller to open. A pane whose game ended gives its space to the others at once; the first pane's game ending, or the window
// closed, ends every copy.
//   DC2_SPLIT_WINDOW=<session>  this process is the window of that session; "new": of one of its own name
//   DC2_SPLIT_PLAYERS=<n>       the copies it starts, 1 to kMaxPlayers (2): each its own exe and arguments, --offscreen and its
//                               pane's size, DC2_SPLIT=<session>, DC2_SPLIT_VIEW=<pane>; 0: none, its panes are the views that
//                               come (a row's)
//   DC2_SPLIT_LAYOUT=<key>      the layout it opens in (split\panes.hpp LayoutKey); side by side without it. Any pane's player may choose
//                               another (split::ChooseLayout): the window takes it in the next load all its panes are in (Turn)
// Tests alone:
//   DC2_SPLIT_VERIFY=1          a second's last frame read back: each pane's pixels against the picture taken for it
//   DC2_SPLIT_SHOT=<n>:<path>   the composed frame written as a PNG at the <n>th second every pane has had a picture
//   DC2_SPLIT_KEY=<n>:<scancode>  that key held for the first pane in that second
// Lines: "split-window: ..." below, and the reader's "split: second view=..." a second.
#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/present/game_api.hpp"
#include "coop/seam/coop_seam.hpp"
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
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace coop {
namespace {

constexpr int          kLine = 2;                 // CONST. The line between panes, in pixels (split-layouts 01 to 03; DC1's)
constexpr std::uint8_t kLineGrey = 0x10;          // CONST. Its grey (DC1's)
constexpr std::int64_t kCloseNs = 10'000'000'000; // CONST. How long the closing window waits for its copies to end themselves (DC1's)
constexpr std::int64_t kPadsNs = 1'000'000'000;   // CONST. How often it looks for controllers that came or went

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
    int                grey = -1;      // how bright its last picture of the old size was, out of its load (0 to 255; -1 none)
    long long          fresh = 0, unfit = 0;
};

struct SplitWindow {
    std::string                    session;
    std::unique_ptr<split::Ring>   ring;
    std::unique_ptr<split::Reader> reader;
    ViewPane                       panes[split::kViews];
    split::Layout                  layout = split::Layout::kSide;
    int                            copies = 2;     // DC2_SPLIT_PLAYERS
    int                            width = 0, height = 0;
    bool                           changed = true; // the panes are laid out at the next frame
    bool                           verify = false;
    split::Ring::Keys              keys;
    std::vector<std::string>       pads = std::vector<std::string>(split::kViews);
    std::int64_t                   pads_at = 0, closing_ns = 0;
    std::int64_t                   laid_ns = 0;   // when it took a layout a player chose
    std::int64_t                   turned_ns = 0; // when it turned to it
    bool                           turning = false; // next is taken; the panes stand in layout until Turn
    bool                           told = false;    // the games are told their sizes in it
    split::Layout                  next = split::Layout::kSide;
};
SplitWindow g_window_of; // LOCAL, lifetime: process. The window's own: this process has no game.

const char *Env(const char *name) {
    const char *value = std::getenv(name);
    return value != nullptr && *value != 0 ? value : nullptr;
}

// ---- the copies it starts ----

// An argument as CommandLineToArgvW reads it back.
std::wstring Quoted(const std::wstring &text) {
    if (!text.empty() && text.find_first_of(L" \t\"") == std::wstring::npos) {
        return text;
    }
    std::wstring out = L"\"";
    std::size_t  slashes = 0;
    for (const wchar_t c : text) {
        if (c == L'"') {
            out.append(slashes + 1, L'\\');
        }
        slashes = c == L'\\' ? slashes + 1 : 0;
        out += c;
    }
    out.append(slashes, L'\\');
    return out + L'"';
}

// The save folder of a pane's seat (DC1's DCO-292): the first pane's is the window's, where its player's saves are already; every other
// seat's is "local-p<seat>" beside it, so nothing one pane writes there (its log, caches, album and quick loadouts, its saves until a lobby
// names its profile: lobby\seat_saves.hpp) takes the place of another's. The settings stay one for all: their files are in the folder above, the same one for every seat.
std::filesystem::path SeatFolder(int view) {
    return (PathsSaveRoot() / ".." / ("local-p" + std::to_string(view + 1))).lexically_normal();
}

// This process' own arguments, less its window's: a copy's data folder is the window's, its save folder its seat's (the last --save holds).
std::wstring CopyArguments(int view, int width, int height) {
    int          count = 0;
    wchar_t    **words = CommandLineToArgvW(GetCommandLineW(), &count);
    std::wstring out;
    for (int i = 1; words != nullptr && i < count; i++) {
        const std::wstring word = words[i];
        if (word == L"--window") {
            i++;
        } else if (word != L"--headless" && word != L"--offscreen") {
            out += L" " + Quoted(word);
        }
    }
    LocalFree(words);
    if (view > 0 && !SwitchOn(TestSwitch::kSplitSavesShared)) {
        out += L" --save " + Quoted(SeatFolder(view).wstring());
    }
    return out + L" --offscreen --window " + std::to_wstring(width) + L"x" + std::to_wstring(height);
}

// The environment is this process' own, set before each start (the window has no other thread that reads it).
bool StartCopy(SplitWindow &w, int view) {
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
    std::wstring        line = Quoted(exe) + CopyArguments(view, pane.at.w, pane.at.h);
    STARTUPINFOW        start{};
    PROCESS_INFORMATION made{};
    start.cb = sizeof start;
    const bool  ok = CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &made) != 0;
    const DWORD error = ok ? 0 : GetLastError();
    if (row != nullptr) {
        SetEnvironmentVariableA("DC2_ROW_LOG", mine.c_str());
    }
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

void Blank(SplitWindow &w) {
    w.turned_ns = split::NowNs();
    for (ViewPane &pane : w.panes) {
        pane.shown = {};
    }
}

void LayOut(SplitWindow &w) {
    w.changed = false;
    if (std::exchange(w.turning, false)) { // (its size changed while it turned: at once, every pane black till a picture of its new one)
        w.layout = w.next;
        Blank(w);
    }
    const std::vector<split::Rect> at = split::Panes(Shown(w), w.width, w.height, w.layout);
    std::size_t                    next = 0;
    for (int v = 0; v < split::kViews; v++) {
        ViewPane &pane = w.panes[v];
        pane.at = pane.there && next < at.size() ? at[next++] : split::Rect{};
        w.ring->SetPaneSize(v, static_cast<std::uint32_t>(pane.at.w), static_cast<std::uint32_t>(pane.at.h));
        if (pane.there) {
            LogLine("split-window: pane %d at %d,%d %dx%d of %dx%d (%s, %d panes)", v, pane.at.x, pane.at.y, pane.at.w, pane.at.h, w.width,
                    w.height, split::LayoutKey(w.layout), static_cast<int>(at.size()));
        }
    }
}

// The layout a player chose, taken while every pane's game is in one load (split::PanesInOneLoad), so the window changes its shape at a
// door, or in the first moments of play after a short one, not in the middle of play (DC1's window changed at once, its lobby across the
// whole of it; design-principles H4). Tell gives the games their new sizes; the panes stand as they are, with their games' pictures of
// the old size, till Turn.
void TakeLayout(SplitWindow &w) {
    const int chosen = w.ring->Layout();
    if (chosen < 0 || static_cast<split::Layout>(chosen) == (w.turning ? w.next : w.layout)) {
        return;
    }
    std::vector<split::LoadingPane> panes;
    for (int v = 0; v < split::kViews; v++) {
        panes.push_back({w.panes[v].there, w.ring->Loading(v), w.ring->LoadedNs(v)});
    }
    const int loading = split::PanesInOneLoad(panes, split::NowNs());
    if ((loading == 0 || loading < Shown(w)) && !SwitchOn(TestSwitch::kSplitLayoutAtOnce)) {
        return;
    }
    w.next = static_cast<split::Layout>(chosen);
    w.turning = true;
    w.told = false;
    w.laid_ns = split::NowNs();
    const std::vector<split::Rect> at = split::Panes(Shown(w), w.width, w.height, w.next);
    std::size_t                    next = 0;
    for (int v = 0; v < split::kViews; v++) {
        ViewPane &pane = w.panes[v];
        pane.change = {};
        pane.change.turn = pane.there && next < at.size() ? at[next++] : split::Rect{};
        pane.next.shown = {};
        pane.grey = -1;
    }
    LogLine("split-window: the layout chosen is taken: %s, %d of %d panes in a load", split::LayoutKey(w.next), loading, Shown(w));
}

// A pane of the change as it stands now.
split::ChangingPane Changing(const SplitWindow &w, int view) {
    split::ChangingPane pane = w.panes[view].change;
    pane.there = w.panes[view].there;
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
    if (!w.turning || w.told || (!split::TellsNow(panes, split::NowNs()) && !SwitchOn(TestSwitch::kSplitSizeAtOnce))) {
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
    if (!w.turning || (!split::TurnsNow(Changing(w), w.told) && !SwitchOn(TestSwitch::kSplitTurnBlack))) {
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
    LayOut(w);
    for (int v = 0; v < split::kViews; v++) {
        ViewPane &pane = w.panes[v];
        if (pane.there && pane.change.ready) {
            SayFirst(w, v);
            SayAfterLoad(w, v);
            pane.live_ns = split::NowNs();
        }
    }
}

// Its game ended: its space goes to the others (DCO-314); the first pane's: the window ends with it.
void Gone(SplitWindow &w, int view) {
    ViewPane &pane = w.panes[view];
    if (!pane.there || w.ring->Left(view)) {
        return;
    }
    LogLine("split-window: pane %d's game ended%s", view, view == 0 ? ": the window closes with it" : "");
    w.ring->SetLeft(view, true);
    if (view == 0) {
        w.ring->Close();
    } else if (!SwitchOn(TestSwitch::kSplitPaneKept)) {
        pane.there = false;
        w.changed = true;
        if (std::exchange(w.turning, false)) { // (it goes on for those left, in their own layout)
            Blank(w);
        }
        w.layout = split::LayoutsFor(Shown(w)).front(); // (the count's own layout for those left: DC1 SplitViewQuits)
        w.ring->SetLayout(static_cast<int>(w.layout));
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
    if (!pane.there) {
        return;
    }
    const auto is = [&](const split::Rect &r) { return tag.width == static_cast<std::uint32_t>(r.w) && tag.height == static_cast<std::uint32_t>(r.h); };
    const bool now = is(pane.at), turned = w.turning && is(pane.change.turn);
    if (w.turning) { // (of any size: WithPicture)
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
        if (pane.there && pane.shown.seq != 0) { // (until the first of a new size the last one stays, unscaled, cut to the pane)
            gfx::TextureBinding picture;
            picture.texture = pane.texture;
            picture.filter = gfx::Filter::Nearest;
            const split::Rect part = {pane.at.x, pane.at.y, std::min(pane.at.w, static_cast<int>(pane.width)), std::min(pane.at.h, static_cast<int>(pane.height))};
            quad(part, static_cast<float>(part.w), static_cast<float>(part.h), 0x80, picture);
        }
    }
    for (const ViewPane &pane : w.panes) {
        if (pane.there && pane.at.x > 0) {
            quad({pane.at.x - kLine, pane.at.y, kLine, pane.at.h}, 0, 0, kLineGrey, {});
        }
        if (pane.there && pane.at.y > 0) {
            quad({pane.at.x, pane.at.y - kLine, pane.at.w, kLine}, 0, 0, kLineGrey, {});
        }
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
    if (!(keys == w.keys)) {
        w.keys = keys;
        w.ring->SetKeys(0, keys);
    }
}

// Which controller each pane's game opens: the window opens none itself.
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
    std::vector<std::string> has;
    std::vector<int>         of;
    for (int v = 0; v < split::kViews; v++) {
        if (w.panes[v].there) {
            has.push_back(w.pads[static_cast<std::size_t>(v)]);
            of.push_back(v);
        }
    }
    const std::vector<std::string> given = split::AssignPads(has, there);
    for (std::size_t i = 0; i < of.size(); i++) {
        const auto v = static_cast<std::size_t>(of[i]);
        if (w.pads[v] != given[i]) {
            w.pads[v] = given[i];
            w.ring->SetPad(of[i], w.pads[v]);
            LogLine("split-window: pane %d has %s", of[i], w.pads[v].empty() ? "no controller" : "a controller of its own");
        }
    }
}

// ---- its run ----

bool Opened(SplitWindow &w, const char *session) {
    w.session = std::strcmp(session, "new") == 0 ? "w" + std::to_string(GetCurrentProcessId()) : session;
    w.verify = Env("DC2_SPLIT_VERIFY") != nullptr;
    if (const char *count = Env("DC2_SPLIT_PLAYERS")) {
        w.copies = std::clamp(std::atoi(count), 0, split::kViews);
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
        if (pane.there && Fits(pane) && static_cast<int>(width) >= pane.at.x + pane.at.w &&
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

void RunWindow(SplitWindow &w, bool headless) {
    // The window opens no controller and holds no mouse: they are its copies' (the port's own shutdown finds them closed).
    InputShutdown();
    if (!headless) {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    }
    gfx::SetFrameLayout({.aspect = gfx::AspectMode::Fill, .ui_scale = 1.0f});
    ReadSize(w);
    for (int v = 0; v < w.copies; v++) {
        w.panes[v].there = true;
    }
    LayOut(w);
    for (int v = 0; v < w.copies; v++) {
        if (!StartCopy(w, v)) {
            Gone(w, v);
        }
    }
    split::ReaderOptions   options;
    const SDL_DisplayMode *mode = headless ? nullptr : SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(WindowHandle()));
    options.period_ns = static_cast<std::int64_t>(1e9 / (mode != nullptr && mode->refresh_rate > 1.0f ? mode->refresh_rate : 60.0f));
    options.totals = false;
    options.take = [&w](int view, const split::FrameTag &tag, const std::uint8_t *pixels) { Take(w, view, tag, pixels); };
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
    std::string shot;
    if (const char *text = Env("DC2_SPLIT_SHOT")) {
        shot_at = std::atoi(text);
        shot = std::strchr(text, ':') != nullptr ? std::strchr(text, ':') + 1 : "";
    }
    if (const char *text = Env("DC2_SPLIT_KEY"); text != nullptr && std::sscanf(text, "%d:%d", &key_at, &key) != 2) {
        key_at = -1;
    }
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
        ReadSize(w);
        for (int v = 0; v < split::kViews; v++) {
            ViewPane &pane = w.panes[v];
            if (pane.there && (w.ring->EndingNs(v) != 0 || (pane.process != nullptr && WaitForSingleObject(pane.process, 0) == WAIT_OBJECT_0))) {
                Gone(w, v); // (as it says it ends, its process a moment later; or it ended before it came to the ring)
            } else if (w.copies == 0 && !pane.there && w.ring->Pid(v) != 0 && !w.ring->Left(v)) {
                pane.there = true;
                w.changed = true;
            }
        }
        SayKeys(w, seconds == key_at ? key : 0);
        SayPads(w, now);
        TakeLayout(w);
        if (w.changed) {
            LayOut(w);
        }
        w.reader->Step(); // (each view's newest into its texture)
        Tell(w);
        Turn(w);
        gfx::BeginRecording(gfx::RecordingKind::Overlay);
        DrawPanes(w);
        const gfx::DisplayListRef list = gfx::EndRecording();
        const bool                drawn = list && gfx::RenderList(*list, 1.0f, {.present = true, .host = true});
        presented += drawn ? 1 : 0;
        if (now - second >= 1'000'000'000) {
            std::string said;
            bool        every = Shown(w) > 0;
            for (int v = 0; v < split::kViews; v++) {
                ViewPane &pane = w.panes[v];
                if (pane.there) {
                    char text[160];
                    std::snprintf(text, sizeof text, " | pane %d seq=%llu new=%lld unfit=%lld player=%d", v,
                                  static_cast<unsigned long long>(pane.shown.seq), pane.fresh, pane.unfit,
                                  static_cast<int>(w.ring->Player(v)));
                    said += text;
                    every = every && pane.fresh > 0;
                }
                pane.fresh = pane.unfit = 0;
            }
            LogLine("split-window: second frames=%lld presented=%lld worst_us=%lld%s", frames, presented, static_cast<long long>(worst_ns / 1000),
                    said.c_str());
            seconds += every ? 1 : 0;
            const bool shoot = every && seconds == shot_at;
            if (drawn && (w.verify || shoot)) {
                ReadBack(w, shoot ? shot.c_str() : nullptr);
            }
            frames = presented = 0;
            worst_ns = 0;
            second = now;
        }
        if (headless || !drawn) { // (a real window's present waits for its display; without one, by the clock)
            due = std::max(due + options.period_ns, split::NowNs() - options.period_ns);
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
