// local_seats.cpp: local_seats.hpp. Jep, 2026-12-28.
#include "coop/lobby/local_seats.hpp"

#include <algorithm>
#include <chrono>
#include <map>
#include <utility>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/lobby/game_api.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/profiles.hpp"
#include "coop/lobby/room.hpp"
#include "coop/split/local_play.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"

namespace coop::lobby {
namespace {

constexpr char kSecondPort[] = "port 2"; // CONST. The name of the game's second port when no controller is in it (an input script's presses)
constexpr int  kStick = 16000;           // CONST. How far a stick is pushed to be a press (of 32767)
constexpr auto kStartWait = std::chrono::seconds(60); // CONST. How long the host's Start waits for the games of this PC's players

struct Pressed {
    std::string pad;      // its device path
    int         held = 0; // kInput bits: the four ways, Cross, Circle, Start
};

struct LocalSeatRow {
    LocalSeatNow now;
    std::string  pad;
    bool         came = false; // its game is in its seat
    bool         starts = false; // its game is asked for (the split asked last)
};

// LOCAL, lifetime: process. The lobby's players on this PC, by seat, and every controller as last read.
struct LocalSeats {
    LocalSeatRow                               seats[kMaxPlayers];
    std::map<SDL_JoystickID, SDL_Gamepad *>    open;
    std::map<std::string, int>                 before;
    std::string                                host_pad; // the controller the host plays with ("": the keyboard)
    bool                                       start_held = false;
    bool                                       starting = false;
    bool                                       joining = false; // in play: those games are in, one does not play yet
    bool                                       page = false;    // the Multiplayer page is up in play
    bool                                       page_read = false; // ... and the controllers were read since
    std::chrono::steady_clock::time_point      started;
    LocalSound                                 sound = LocalSound::kNone;
};
LocalSeats g_seats;

int HeldOf(SDL_Gamepad *pad) {
    const auto button = [pad](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad, b); };
    const int  x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    int        held = 0;
    held |= button(SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -kStick ? kInputUp : 0;
    held |= button(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > kStick ? kInputDown : 0;
    held |= button(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -kStick ? kInputLeft : 0;
    held |= button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > kStick ? kInputRight : 0;
    held |= button(SDL_GAMEPAD_BUTTON_SOUTH) ? kInputCross : 0;
    held |= button(SDL_GAMEPAD_BUTTON_EAST) ? kInputCircle : 0;
    held |= button(SDL_GAMEPAD_BUTTON_START) ? kInputStart : 0;
    return held;
}

// Every controller of the PC, not the two alone that the game opens; a copy that opens none (a test's) has its script's second port.
std::vector<Pressed> PadsNow() {
    std::vector<Pressed> pads;
    if (SDL_WasInit(SDL_INIT_GAMEPAD) == 0) {
        pads.push_back({kSecondPort, InputGetPad(1).buttons});
        return pads;
    }
    int             count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    std::erase_if(g_seats.open, [](const auto &each) {
        const bool gone = !SDL_GamepadConnected(each.second);
        if (gone) {
            SDL_CloseGamepad(each.second);
        }
        return gone;
    });
    for (int i = 0; ids != nullptr && i < count; ++i) {
        const char *path = SDL_GetGamepadPathForID(ids[i]);
        if (path == nullptr || *path == '\0') {
            continue; // (no game of its own could open it)
        }
        SDL_Gamepad *&pad = g_seats.open[ids[i]];
        pad = pad != nullptr ? pad : SDL_OpenGamepad(ids[i]);
        if (pad == nullptr) {
            g_seats.open.erase(ids[i]);
            continue;
        }
        pads.push_back({path, HeldOf(pad)});
    }
    SDL_free(ids);
    return pads;
}

LocalSeatRow &Row(int seat) {
    return g_seats.seats[seat - 1];
}

// This copy's game as a copy on this PC reaches it: the port it listens on, never the one its code holds (its router's).
std::string OwnGame() {
    return "127.0.0.1:" + std::to_string(HostPort());
}

// A controller some player here past the first has: one of the lobby's, of a game started here, or the one another pane has now.
bool Taken(const std::string &pad) {
    const split::Pane &pane = split::ThisPane();
    bool               taken = split::PadHeld(pad);
    for (int v = 0; pane.ring != nullptr && v < split::kViews; ++v) {
        taken = taken || (v != pane.view && pane.ring->Pid(v) != 0 && !pane.ring->Left(v) && pane.ring->Pad(v) == pad);
    }
    return taken;
}

std::string Who(int seat) {
    return "room: player " + std::to_string(seat) + " on this PC";
}

// The profiles this seat may pick: the free ones, then a new one by its number.
std::vector<std::string> Profiles(int seat) {
    std::vector<std::string> list = FreeProfiles(seat);
    const std::string        made = "Player " + std::to_string(seat);
    if (std::none_of(list.begin(), list.end(), [&](const std::string &p) { return SameProfile(p, made); }) && !ProfileHolder(made, seat)) {
        list.push_back(made);
    }
    return list;
}

void Choose(LocalSeatRow &row, int seat, bool ready) {
    row.now.say.ready = ready;
    const std::vector<std::string> &kept = Room().room.profiles;
    row.now.say.new_profile = std::none_of(kept.begin(), kept.end(), [&](const std::string &p) { return SameProfile(p, row.now.say.profile); });
    std::string why;
    if (!RoomTake(seat, row.now.say, &why)) {
        row.now.say.ready = false;
        g_seats.sound = LocalSound::kRefused;
        SessionLine(Who(seat) + ": refused: " + why);
    }
}

void GiveBack(int seat) {
    LocalSeatRow &row = Row(seat);
    split::LetPadGo(row.pad);
    row = LocalSeatRow{};
}

// Start on a controller nobody plays with (DC1 TakeLocalSeat).
void TakeSeat(const std::string &pad) {
    const std::optional<int> seat = RoomSeat();
    if (!seat) {
        RoomNote("No open seat.");
        g_seats.sound = LocalSound::kRefused;
        return;
    }
    LocalSeatRow &row = Row(*seat);
    row = LocalSeatRow{};
    row.now.stage = LocalStage::kAsks;
    row.pad = pad;
    split::HoldPad(pad);
    g_seats.sound = LocalSound::kDecide;
    SessionLine(Who(*seat) + " presses Start: Split Screen or Multiwindow");
}

// Its card answered (DC1 PickScreen).
void PickScreen(int seat) {
    LocalSeatRow &row = Row(seat);
    SessionLine(Who(seat) + " picks " + (row.now.split ? "Split Screen" : "Multiwindow"));
    g_seats.sound = LocalSound::kDecide;
    if (!row.now.split) { // (its own window joins this lobby as a friend's copy does, its controller with it)
        split::AskOwnWindow({.join = OwnGame(), .players = {{.seat = seat, .profile = {}, .hero = -1, .pad = row.pad}}, .language = LanguageCode});
        RoomLeave(seat, false);
        GiveBack(seat); // (its controller is its game's from the ask: local_play.hpp LocalGame)
        return;
    }
    row.now.stage = LocalStage::kChooses;
    row.now.say.profile = Profiles(seat).empty() ? "" : Profiles(seat).front();
    row.now.say.hero = 0;
    while (row.now.say.hero + 1 < kHeroes && HeroHolder(row.now.say.hero, seat)) {
        ++row.now.say.hero;
    }
    Choose(row, seat, false);
}

void StepSeat(int seat, int push) {
    LocalSeatRow &row = Row(seat);
    LocalSeatNow &now = row.now;
    const int     move_x = (push & kInputRight ? 1 : 0) - (push & kInputLeft ? 1 : 0), move_y = (push & kInputDown ? 1 : 0) - (push & kInputUp ? 1 : 0);
    if (now.stage == LocalStage::kAsks) {
        if (move_x != 0 || move_y != 0) {
            now.split = !now.split;
            g_seats.sound = LocalSound::kCursor;
        } else if (push & kInputCross) {
            PickScreen(seat);
        } else if (push & kInputCircle) {
            RoomLeave(seat, false);
            GiveBack(seat);
            g_seats.sound = LocalSound::kCancel;
        }
        return;
    }
    if (push & kInputCircle) {
        g_seats.sound = LocalSound::kCancel;
        if (now.say.ready) {
            Choose(row, seat, false);
        } else {
            RoomLeave(seat, false);
            GiveBack(seat);
        }
        return;
    }
    if (now.say.ready) { // (its picks hold until Circle, as the host's)
        return;
    }
    if (move_y != 0) {
        now.row = 1 - now.row;
        g_seats.sound = LocalSound::kCursor;
    } else if (move_x != 0 && now.row == 1) {
        now.say.hero = (now.say.hero + move_x + kHeroes) % kHeroes;
        Choose(row, seat, false); // (the room has the hero it is on: its slot on a friend's copy)
        g_seats.sound = LocalSound::kCursor;
    } else if (move_x != 0) {
        const std::vector<std::string> list = Profiles(seat);
        const auto                     count = static_cast<int>(list.size());
        const auto at = static_cast<int>(std::find_if(list.begin(), list.end(), [&](const std::string &p) { return SameProfile(p, now.say.profile); }) - list.begin());
        if (count > 0) {
            now.say.profile = list[static_cast<std::size_t>((at + move_x + count) % count)];
            Choose(row, seat, false);
        }
        g_seats.sound = LocalSound::kCursor;
    } else if (push & (kInputCross | kInputStart)) {
        g_seats.sound = LocalSound::kDecide;
        Choose(row, seat, true);
    }
}

// The host's Start waits for this PC's games: all in their seats, the room starts; one that failed gives the lobby back. In play the session is
// there already: this copy's picture goes to the split window, and they join.
void Starting() {
    bool every = true;
    for (const LocalSeatRow &row : g_seats.seats) {
        every = every && (!row.starts || row.came);
    }
    if (every) {
        g_seats.starting = false;
        for (LocalSeatRow &row : g_seats.seats) {
            row.starts = false;
        }
        if (RoomBegun()) {
            SessionLine("room: every new player on this PC has its game: they join the game under way");
            split::SetHandOver(split::HandOver::kBegun);
            g_seats.joining = true;
            return;
        }
        SessionLine("room: every player on this PC has its game: the game starts");
        RoomStart();
        return;
    }
    if (split::HandOverNow() == split::HandOver::kFailed || std::chrono::steady_clock::now() - g_seats.started > kStartWait) {
        g_seats.starting = false;
        split::SetHandOver(split::HandOver::kFailed);
        RoomNote("Split screen did not start.");
        g_seats.sound = LocalSound::kRefused;
        for (int s = 1; s <= kMaxPlayers; ++s) {
            if (Row(s).starts) {
                split::EndPaneGame(s);
                Row(s).starts = Row(s).came = false;
                Choose(Row(s), s, false);
            }
        }
    }
}

// In play: every new player here is ready, so their games start (nobody presses Start for them: the game goes on).
void StartsInPlay() {
    bool any = false, every = true;
    for (const LocalSeatRow &row : g_seats.seats) {
        const bool waits = row.now.stage != LocalStage::kNone && !row.came;
        any = any || waits;
        every = every && (!waits || row.now.say.ready);
    }
    if (any && every) {
        LocalStart();
    }
}

} // namespace

const LocalSeatNow &LocalSeat(int seat) {
    static const LocalSeatNow kNobody; // CONST
    return seat >= 1 && seat <= kMaxPlayers ? Row(seat).now : kNobody;
}

void LocalSeatsEnd() {
    for (int seat = 1; seat <= kMaxPlayers; ++seat) {
        GiveBack(seat);
    }
    g_seats.starting = g_seats.joining = g_seats.start_held = false;
    split::EndLocalPlay();
}

void LocalSeatsFrame() {
    LocalSeats &s = g_seats;
    for (int seat = 1; seat <= kMaxPlayers; ++seat) {
        if (!s.starting && Row(seat).came && !split::PaneGameThere(seat)) { // (its player quit, or its game ended: the seat ends with it, the host plays on)
            SessionLine(Who(seat) + " has no game any more: its seat and its controller are free");
            GiveBack(seat);
        }
    }
    if (s.joining) {
        const split::Ring *ring = split::ThisPane().ring;
        s.joining = false;
        for (int seat = 1; seat <= kMaxPlayers; ++seat) {
            s.joining = s.joining || (Row(seat).came && (ring == nullptr || !ring->Plays(seat - 1)));
        }
    }
    const bool page = RoomBegun() && Room().role == RoomRole::kHost && (s.page || s.starting);
    const bool lobby = (Room().role == RoomRole::kHost && !RoomBegun()) || page;
    if (split::ThisPane().ring != nullptr && !split::OwnSplit()) {
        return; // (a pane of a window another copy started: that one seats the players here)
    }
    if ((RoomBegun() && !page) || Room().role == RoomRole::kJoiner) { // (the game's: each controller stays where it is)
        for (int seat = 1; seat <= kMaxPlayers; ++seat) { // (the page closed under one who was choosing)
            if (LocalSeatWaits(seat)) {
                RoomLeave(seat, false);
                GiveBack(seat);
            }
        }
        s.start_held = s.page_read = false;
        s.before.clear();
        for (const auto &each : s.open) {
            SDL_CloseGamepad(each.second);
        }
        s.open.clear();
        return;
    }
    s.start_held = false;
    std::map<std::string, int> held;
    for (const Pressed &pad : PadsNow()) {
        const int before = s.before.contains(pad.pad) ? s.before[pad.pad] : pad.held;
        const int push = pad.held & ~before;
        held[pad.pad] = pad.held;
        if (page && !s.page_read && (pad.held & kInputCross) && !Taken(pad.pad)) {
            s.host_pad = pad.pad; // (the press that opened the page)
        }
        int seat = 0;
        for (int each = 1; each <= kMaxPlayers; ++each) {
            seat = Row(each).now.stage != LocalStage::kNone && Row(each).pad == pad.pad ? each : seat;
        }
        if (!lobby) {
            s.host_pad = push != 0 ? pad.pad : s.host_pad; // (who chose Host at the title is the host)
        } else if (s.starting) {
            continue;
        } else if (seat != 0) {
            StepSeat(seat, push);
        } else if (pad.pad != s.host_pad && !Taken(pad.pad)) {
            s.start_held = s.start_held || ((pad.held | before) & kInputStart) != 0;
            if (push & kInputStart) {
                TakeSeat(pad.pad);
            } else if (push != 0 && s.host_pad.empty()) {
                s.host_pad = pad.pad; // (a host who began on the keyboard picks up a controller)
            }
        }
    }
    s.before = std::move(held);
    s.page_read = page;
    if (page && !s.starting) {
        StartsInPlay();
    }
    if (s.starting) {
        Starting();
    }
}

LocalSound TakeLocalSound() {
    return std::exchange(g_seats.sound, LocalSound::kNone);
}

bool LocalStartHeld() {
    return g_seats.start_held;
}

bool LocalStart() {
    split::SplitAsk ask{.join = OwnGame(), .players = {}, .language = LanguageCode};
    for (int seat = 1; seat <= kMaxPlayers; ++seat) {
        LocalSeatRow &row = Row(seat);
        if (row.now.stage == LocalStage::kChooses && !row.came) { // (one who came plays here already)
            row.starts = true;
            ask.players.push_back({seat, row.now.say.profile, row.now.say.hero, row.pad});
        }
    }
    if (ask.players.empty()) {
        return false;
    }
    SessionLine("room: " + std::string(RoomBegun() ? "in the game under way" : "the host starts") + ", " + std::to_string(ask.players.size()) +
                " more on this PC in a split screen");
    g_seats.starting = true;
    g_seats.started = std::chrono::steady_clock::now();
    split::AskSplit(std::move(ask));
    return true;
}

bool LocalStarting() {
    return g_seats.starting;
}

void LocalSeatsPage(bool open) {
    g_seats.page = open;
}

bool LocalJoining() {
    return g_seats.joining;
}

bool LocalSeatWaits(int seat) {
    return LocalSeat(seat).stage != LocalStage::kNone && !Row(seat).came;
}

std::optional<int> LocalSeatFor(const std::string &profile) {
    for (int seat = 1; seat <= kMaxPlayers; ++seat) {
        const LocalSeatRow &row = Row(seat);
        if (g_seats.starting && row.starts && !row.came && SameProfile(row.now.say.profile, profile)) {
            return seat;
        }
    }
    return std::nullopt;
}

void LocalSeatCame(int seat) {
    Row(seat).came = true;
}

} // namespace coop::lobby
