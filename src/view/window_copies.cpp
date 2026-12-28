// window_copies.cpp: this copy's window: what its Display page asks of it, its place beside the others' on one PC, and a second
// copy's own display choices (view.hpp; DCO2-NEW-coop-s7-window-mode). Jep, 2026-12-15.
// DC1 gave a second copy on the PC a folder and a config.json of its own (netplay_local.cpp PrepareFolder: windowed, 960 x 720, at
// the right, written once, its player's changes kept). Here both start from one shortcut, so one save folder: the second's
// (third's, ...) three display fields alone are its own, in coop_windows.json beside config.json:
// {"copies": {"2": {"fullscreen": false, "width": 960, "height": 720}}}. They are in force on it from before its window opens
// (CoopSeamWindowOpening), and round each of its ConfigSaves config.json's own are back in (CoopSeamDisplaySaving, Saved), so
// neither copy writes the other's. Everything else in config.json stays one for all. Each copy's own (LOCAL): the step never
// reads any of it.
// A split screen's panes have one window, so one set of display settings, whoever changes it (ShareDisplay; s11-one-display, DC1's
// DCO-317), and its three fields are kept where the window's are: a pane is no copy of its own here, it has the window's number
// (DC2_SPLIT_COPY, the window's word to the games it starts).
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <nlohmann/json.hpp>

#include "coop/core/log_line.hpp"
#include "coop/lobby/room.hpp"
#include "coop/lobby/small_files.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/scene_word.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/config_write.hpp"
#include "coop/view/copy_number.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"
#include "coop/view/window_rule.hpp"
#include "coop/split/display_set.hpp"
#include "coop/split/local_play.hpp"
#include "coop/split/moment.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/window_lobby.hpp"

namespace coop {
namespace {

constexpr std::uintmax_t kFileMost = 1u << 16; // CONST. The file is a few lines: anything larger is not ours
constexpr int            kLookFrames = 30;     // CONST. How often a copy looks whether another has started

// LOCAL, lifetime: process. This copy's window among its folder's copies'.
struct WindowCopy {
    int                     number = 1;
    DisplayChoice           own;               // a later copy's own choices, as its file has them
    DisplayChoice           files;             // config.json's, as this copy read them
    std::optional<DisplayChoice> in_force;     // kept across a ConfigSave
    int                     count = 1;         // the copies there at the last look
    int                     frames = 0;
    bool                    place = false;     // a press changed the window: to its place at the next frame
    std::optional<WindowAt> opened;            // where the window opened: still there, its player has not moved it
};
WindowCopy g_window;

// LOCAL, lifetime: process. This pane's part in its window's display settings.
struct PaneDisplay {
    std::optional<Config> looked; // the settings at the last look
    std::string           set;    // the display's in them
    split::DisplayShare   share;
};
PaneDisplay g_pane_display;

// LOCAL, lifetime: process. The scene seen here, and the way into one (players SceneWordNow): for this pane's window alone.
SceneSeen g_pane_scene;

DisplayChoice DisplayOf(const Config &config) {
    return {config.fullscreen, config.window_width, config.window_height};
}

void PutDisplay(Config &config, const DisplayChoice &display) {
    config.fullscreen = display.fullscreen;
    config.window_width = display.width;
    config.window_height = display.height;
}

std::filesystem::path WindowsPath() {
    return (PathsSaveRoot() / ".." / "coop_windows.json").lexically_normal();
}

// The file's document (a write of it still on its way as if it were there), an empty one when there is none or it is not ours.
nlohmann::json ReadWindows() {
    if (const std::optional<std::string> coming = lobby::small_files::Coming(WindowsPath())) {
        return nlohmann::json::parse(*coming); // (this copy's own dump)
    }
    std::error_code      error;
    const std::uintmax_t size = std::filesystem::file_size(WindowsPath(), error);
    if (error || size == 0 || size > kFileMost) {
        return nlohmann::json::object();
    }
    std::string text(static_cast<std::size_t>(size), ' ');
    if (FilesRead(WindowsPath(), text.data(), text.size()) != text.size()) {
        return nlohmann::json::object();
    }
    nlohmann::json root = nlohmann::json::parse(text, nullptr, false);
    return root.is_object() ? root : nlohmann::json::object();
}

std::optional<DisplayChoice> KeptDisplay(int number) {
    const nlohmann::json root = ReadWindows();
    const auto           copies = root.find("copies");
    if (copies == root.end() || !copies->is_object()) {
        return std::nullopt;
    }
    const auto it = copies->find(std::to_string(number));
    if (it == copies->end() || !it->is_object()) {
        return std::nullopt;
    }
    const auto full = it->find("fullscreen"), width = it->find("width"), height = it->find("height");
    if (full == it->end() || !full->is_boolean() || width == it->end() || !width->is_number_integer() || height == it->end() || !height->is_number_integer()) {
        return std::nullopt;
    }
    return DisplayChoice{full->get<bool>(), width->get<int>(), height->get<int>()};
}

void KeepDisplay(int number, const DisplayChoice &display) {
    nlohmann::json root = ReadWindows();
    if (!root["copies"].is_object()) {
        root["copies"] = nlohmann::json::object();
    }
    root["copies"][std::to_string(number)] = {{"fullscreen", display.fullscreen}, {"width", display.width}, {"height", display.height}};
    lobby::small_files::Write(WindowsPath(), root.dump(2) + "\n", [number](bool written, long long) {
        if (!written) {
            LogLine("coop: window: coop_windows.json could not be written: copy %d's display choices last this run\n", number);
        }
    });
}

// Whether the window is fullscreen now; with no window to ask (headless), what the port's rule makes of the settings.
bool WindowFull(const DisplayChoice &settings) {
    WindowMode mode;
    return WindowCurrentMode(mode) ? mode.fullscreen : settings.fullscreen || settings.NoSize();
}

// This copy's window to its place among `count`: a window only, never a fullscreen or maximized one.
void PlaceWindow(int count) {
    WindowMode   mode;
    SDL_Window  *window = WindowHandle();
    SDL_Rect     room;
    if (!WindowCurrentMode(mode) || mode.fullscreen || (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) != 0 ||
        !SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &room)) {
        return;
    }
    int top = 0, left = 0, bottom = 0, right = 0;
    SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
    const WindowAt at = WindowSpot({room.x, room.y, room.w, room.h}, mode.width + left + right, mode.height + top + bottom, g_window.number, count);
    SDL_SetWindowPosition(window, at.x + left, at.y + top); // (the inside's corner: the frame is outside it)
    LogLine("coop: window: copy %d of %d, %d x %d, at %d,%d\n", g_window.number, count, mode.width, mode.height, at.x, at.y);
}

std::optional<WindowAt> WindowNow() {
    WindowMode mode;
    WindowAt   at;
    if (!WindowCurrentMode(mode) || mode.fullscreen || !SDL_GetWindowPosition(WindowHandle(), &at.x, &at.y)) {
        return std::nullopt;
    }
    return at;
}

// A split screen's pane, once a frame: what its player changed goes to every pane and the window, what another's did is taken as this
// player's own change would be (ConfigChange: the port's hook puts it in force).
void ShareDisplay() {
    const split::Pane &pane = split::ThisPane();
    if (pane.ring == nullptr) {
        return;
    }
    PaneDisplay &mine = g_pane_display;
    if (!mine.looked || *mine.looked != ConfigGet()) {
        mine.looked = ConfigGet();
        mine.set = split::DisplayText(ConfigSerialize(*mine.looked));
    }
    if (const std::optional<std::string> theirs = mine.share.Look(*pane.ring, pane.view, pane.view == 0, mine.set)) {
        ConfigChange(ConfigParse(split::WithDisplay(ConfigSerialize(ConfigGet()), *theirs)));
        LogLine("split: view %d takes the window's display settings: %s", pane.view, theirs->c_str());
    }
}

// A split screen's pane, once a frame: the moment its player is in, for the window (split\moment.hpp; s11-scene-across, s11-way-in-across).
void SayMoment() {
    const split::Pane &pane = split::ThisPane();
    if (pane.ring == nullptr) {
        return;
    }
    split::Moment moment;
    if (const std::optional<SceneWord> scene = SceneWordNow(g_pane_scene)) {
        moment = {scene->way ? split::MomentKind::kWayIn : split::MomentKind::kScene, scene->players, scene->reads ? scene->reads->number() : 0, false};
    }
    if (const std::optional<PlayerNo> view = ViewPlayer()) {
        const PlayerOwnRow &own = OwnRow(*view);
        moment.asks = own.menu.open || own.menu.paused || own.asked;
    }
    const bool lobby = split::IsFirstPane() && MultiplayerPageOpen(); // (the lobby in play is the whole window's: DC1 SplitLobbySpanBegin)
    if (lobby) {
        moment = {split::MomentKind::kLobby, moment.players, 0, false};
    }
    if (split::SayMoment(moment)) {
        LogLine("split: view %d says moment kind=%d players=%x reader=%d asks=%d", pane.view, static_cast<int>(moment.kind), moment.players, moment.reader,
                moment.asks ? 1 : 0);
    }
    if (lobby && split::LobbyAsked() >= 0) {
        split::LobbyAnswered(); // (after its word: who asked is held all the way)
    }
}

// The number this copy's display choices are kept by: its own among the folder's copies, a split screen's pane its window's.
int WindowNumber(int own) {
    const char *window = std::getenv("DC2_SPLIT_COPY");
    if (window != nullptr && std::getenv("DC2_SPLIT_HANDED") != nullptr) { // (the split window that stands for the host copy's own)
        return std::max(1, std::atoi(window));
    }
    if (std::getenv("DC2_SPLIT_WINDOW") != nullptr) {
        SDL_setenv_unsafe("DC2_SPLIT_COPY", std::to_string(own).c_str(), 1);
    } else if (window != nullptr && std::getenv("DC2_SPLIT_VIEW") != nullptr) {
        return std::max(1, std::atoi(window));
    }
    return own;
}

} // namespace

void WindowOpensAs(int number) {
    g_window.number = number;
    split::SetCopyNumber(number); // (a split window this copy starts opens with the same display settings)
    g_window.count = number;
    if (number <= 1) {
        return; // config.json's are its own
    }
    g_window.files = DisplayOf(ConfigGet());
    const std::optional<DisplayChoice> kept = KeptDisplay(number);
    const WindowSpace                  size = WindowedSize(0, 0);
    g_window.own = kept.value_or(DisplayChoice{false, size.w, size.h});
    if (!kept) { // written once; its player's changes after it stay
        KeepDisplay(number, g_window.own);
    }
    Config config = ConfigGet();
    PutDisplay(config, g_window.own);
    ConfigChange(config);
    LogLine("coop: window: copy %d from this folder: its own display, %s %d x %d (coop_windows.json)\n", number,
            g_window.own.fullscreen ? "Fullscreen" : "Windowed", g_window.own.width, g_window.own.height);
}

void WayInBegins(PlayerNo goer, std::uint32_t players) {
    g_pane_scene.way = {goer, players};
}

void WindowMomentFrame() {
    SayMoment();
    WindowLobbyFrame();
}

// Once a frame (CoopSeamFramePad). A copy whose window its player has not moved makes room as another starts.
void WindowFrame() {
    split::SayIHost(lobby::Room().role == lobby::RoomRole::kHost);
    split::SayMyPlayer(ViewPlayer()); // (a split screen's pane: whose it is, for the others in its window)
    ShareDisplay();
    if (g_window.place) {
        g_window.place = false;
        g_window.count = CopiesThere();
        if (g_window.count > 1) {
            PlaceWindow(g_window.count);
            g_window.opened = WindowNow();
        }
        return;
    }
    if (!g_window.opened || ++g_window.frames % kLookFrames != 0) {
        return;
    }
    const int count = CopiesThere();
    if (count > g_window.count) {
        if (WindowNow() == g_window.opened) {
            PlaceWindow(count);
            g_window.opened = WindowNow();
        } else {
            g_window.opened.reset(); // (moved by its player: it stays there)
        }
    }
    g_window.count = count;
}

// LOCAL, lifetime: process. This copy's window was told to close (WindowClosed; an event may be added on another thread).
static std::atomic<bool> g_window_closed = false;

static bool SDLCALL CloseSeen(void *, SDL_Event *event) {
    if (event->type == SDL_EVENT_QUIT || event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        g_window_closed = true;
    }
    return true;
}

bool WindowClosed() {
    return g_window_closed;
}

bool WindowCloses() {
    SDL_PumpEvents();
    return SDL_HasEvent(SDL_EVENT_QUIT) || SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
}

} // namespace coop

using namespace coop;

void CoopSeamWindowOpening() {
    WindowOpensAs(WindowNumber(ClaimCopyNumber((PathsSaveRoot() / "..").lexically_normal())));
}

void CoopSeamWindowOpened() {
    SDL_AddEventWatch(CloseSeen, nullptr);
    if (std::getenv("DC2_SPLIT_HANDED") != nullptr) { // (unseen till it has a picture: present split_window.cpp ComeUp; then where the host copy's window is)
        SDL_HideWindow(WindowHandle());
        int         x = 0, y = 0;
        const char *at = std::getenv("DC2_SPLIT_AT");
        if (at != nullptr && std::sscanf(at, "%d,%d", &x, &y) == 2) {
            SDL_SetWindowPosition(WindowHandle(), x, y);
            if (std::string_view(at).ends_with(",max")) {
                SDL_MaximizeWindow(WindowHandle());
                SDL_HideWindow(WindowHandle());
            }
        }
        return;
    }
    if (g_window.number > 1) {
        PlaceWindow(CopiesThere());
    }
    g_window.opened = WindowNow();
}

void CoopSeamDisplayChosen(const char *row, Config *config) {
    const bool mode_row = std::string_view(row) == "video.fullscreen";
    if (!mode_row && std::string_view(row) != "video.width") {
        return;
    }
    const DisplayChoice before = DisplayOf(ConfigGet());
    int                 width = 0, height = 0;
    if (!WindowDisplaySize(width, height, true)) {
        width = height = 0;
    }
    PutDisplay(*config, DisplayChosen(before, DisplayOf(*config), mode_row, WindowFull(before), width, height));
    g_window.place = true;
}

bool CoopSeamConfigWrite(const std::filesystem::path &path, std::string_view text, bool &written) {
    written = coop::ConfigWriteWhole(path, text);
    return true;
}

void CoopSeamDisplaySaving(Config *config) {
    if (g_window.number <= 1) {
        return;
    }
    g_window.in_force = DisplayOf(*config);
    if (*g_window.in_force != g_window.own) {
        g_window.own = *g_window.in_force;
        KeepDisplay(g_window.number, g_window.own);
    }
    PutDisplay(*config, g_window.files);
}

void CoopSeamDisplaySaved(Config *config) {
    if (g_window.in_force) {
        PutDisplay(*config, *g_window.in_force);
        g_window.in_force.reset();
    }
}
