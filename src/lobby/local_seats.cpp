// local_seats.cpp: local_seats.hpp. Jep, 2026-12-28.
#include "coop/lobby/local_seats.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>
#include <random>
#include <utility>
#include <vector>

#include "coop/core/may_play.hpp"
#include "coop/core/player_types.hpp"
#include "coop/lobby/game_api.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/join.hpp"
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
    std::uint64_t who = 0;     // its player's number
    session::LobbySay said;    // at a joining PC: as last said to the host
    bool         came = false; // its game is in its seat
    bool         starts = false; // its game is asked for (the split asked last)
    bool         opens = false; // its own window is asked for: its seat is given back once that runs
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
    int                                        asker_port = 0; // at a joining PC: AskerPortIs
    std::chrono::steady_clock::time_point      looked;         // Starting's last look
    std::vector<std::pair<std::uint64_t, std::string>> asks;  // at a joining PC: players with no seat yet, and their controllers
    std::vector<std::uint64_t>                 byes;  // ... those whose seat is given back, to be said
    bool                                       runs_said = false; // a Multiwindow player's own window: SayOwnWindowRuns
    split::AgainWords                          again; // AgainAs' last ones: this player's own number stays while the game is the same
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
bool AtHost() {
    return Room().role == RoomRole::kHost;
}

std::uint64_t NewWho() {
    std::random_device  random;
    const std::uint64_t who = static_cast<std::uint64_t>(random()) << 32 | random();
    return who != 0 ? who : 1;
}

// The game the players here join: this copy's own, or, at a joining PC, the one it joined, in the way it did.
split::SplitAsk OwnGame() {
    if (AtHost()) {
        return {.join = "127.0.0.1:" + std::to_string(HostPort()), .players = {}, .language = LanguageCode};
    }
    return {.join = Join().typed, .by_code = Join().by == session::JoinBy::kCode, .elsewhere = true, .asker_port = g_seats.asker_port, .players = {}, .language = LanguageCode};
}

// A seat here given back: the room's at once, or, at a joining PC, the host is told.
void LeaveSeat(int seat) {
    if (AtHost()) {
        RoomLeave(seat, false);
    } else {
        g_seats.byes.push_back(g_seats.seats[seat - 1].who);
    }
}

// A controller some player here past the first has: one of the lobby's, of a game started here, or the one another pane has now (one whose game stopped too: it joins
// again by it); or one that another window of this PC has, its own player's or a seat's.
bool Taken(const std::string &pad) {
    const split::Pane &pane = split::ThisPane();
    bool               taken = split::PadHeld(pad) || split::PadElsewhere(pad);
    for (int v = 0; pane.ring != nullptr && v < split::kViews; ++v) {
        taken = taken || (v != pane.view && pane.ring->Pid(v) != 0 && (!pane.ring->Left(v) || pane.ring->Stopped(v)) && pane.ring->Pad(v) == pad);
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
    if (!AtHost()) { // (the host's to take: its room says so; what this copy knows to be another's is refused at once)
        const std::optional<int> hero = HeroHolder(row.now.say.hero, seat), profile = ProfileHolder(row.now.say.profile, seat);
        if (ready && (hero || profile)) {
            row.now.say.ready = false;
            g_seats.sound = LocalSound::kRefused;
            SessionLine(Who(seat) + ": refused: its " + (hero ? "hero" : "profile") + " is seat " + std::to_string(hero ? *hero : *profile) + "'s");
        }
    } else if (!RoomTake(seat, row.now.say, &why)) {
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

void SayFull() {
    session::LobbyRoom full = Room().room;
    full.yours = 0;
    RoomNote(*NoSeatWords(full));
    g_seats.sound = LocalSound::kRefused;
}

// At a joining PC, the host not begun: this seat's game is closed, and the split window with the last of them.
void EndGameHere(int seat) {
    split::EndPaneGame(seat);
    bool any = false;
    for (int each = 1; each <= kMaxPlayers; ++each) {
        any = any || split::PaneGameThere(each);
    }
    if (!any && split::HandOverNow() == split::HandOver::kStarting) {
        g_seats.starting = false;
        split::SetHandOver(split::HandOver::kNone);
    }
}

bool SeatOpen() {
    const auto &seats = Room().room.seats;
    return std::any_of(seats.begin(), seats.begin() + RoomSeats(), [](const session::LobbySeat &seat) { return seat.state == session::SeatState::kOpen; });
}

void SeatTaken(int seat, const std::string &pad, std::uint64_t who);

// Start on a controller nobody plays with (DC1 TakeLocalSeat).
void TakeSeat(const std::string &pad) {
    if (!split::HoldPad(pad)) {
        SessionLine("room: a controller's Start: another window on this PC has it, no seat here");
        return;
    }
    if (!AtHost() && (SeatOpen() || RoomBegun())) { // (the host gives it: LocalSeatsHeard; in play it alone knows whether one is open)
        g_seats.asks.emplace_back(NewWho(), pad);
        SessionLine("room: a controller on this PC asks the host for a seat");
        return;
    }
    const std::optional<int> seat = AtHost() ? RoomSeat() : std::nullopt;
    if (!seat) {
        split::LetPadGo(pad);
        SayFull();
        return;
    }
    SeatTaken(*seat, pad, NewWho());
}

void SeatTaken(int seat, const std::string &pad, std::uint64_t who) {
    LocalSeatRow &row = Row(seat);
    row = LocalSeatRow{};
    row.who = who;
    row.now.stage = LocalStage::kAsks;
    row.pad = pad;
    split::HoldPad(pad);
    g_seats.sound = LocalSound::kDecide;
    SessionLine(Who(seat) + " presses Start: Split Screen or Multiwindow");
}

// Its card answered (DC1 PickScreen).
void PickScreen(int seat) {
    LocalSeatRow &row = Row(seat);
    SessionLine(Who(seat) + " picks " + (row.now.split ? "Split Screen" : "Multiwindow"));
    g_seats.sound = LocalSound::kDecide;
    if (!row.now.split) { // (its own window joins this lobby as a friend's copy does, its controller with it)
        split::SplitAsk ask = OwnGame();
        ask.players = {{.seat = seat, .profile = {}, .hero = -1, .pad = row.pad, .who = NewWho()}};
        split::AskOwnWindow(std::move(ask));
        row.opens = true; // (Opening)
        return;
    }
    row.now.stage = LocalStage::kChooses;
    row.now.say.profile = Profiles(seat).empty() ? "" : Profiles(seat).front();
    row.now.say.hero = FirstPick(seat);
    Choose(row, seat, false);
}

// The players whose own window is asked for: once it runs the seat is given back for that window to take, its controller that game's (local_play.hpp LocalGame);
// one that did not start leaves its player in the seat, the card up again (DC1 PickScreen).
void Opening() {
    for (int seat = 1; seat <= kMaxPlayers; ++seat) {
        const std::optional<split::OwnWindow> window = Row(seat).opens ? split::OwnWindowNow(Row(seat).pad) : split::OwnWindow::kAsked;
        if (window == split::OwnWindow::kStarted) {
            LeaveSeat(seat);
            GiveBack(seat);
        } else if (!window) {
            Row(seat).opens = false;
            split::LetPadGo(Row(seat).pad); // (its claim ended with that window's game)
            split::HoldPad(Row(seat).pad);
            SessionLine(Who(seat) + ": its own window did not start: it keeps its seat");
            RoomNote("Multiwindow did not start.");
            g_seats.sound = LocalSound::kRefused;
        }
    }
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
            LeaveSeat(seat);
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
            LeaveSeat(seat);
            GiveBack(seat);
        }
        return;
    }
    if (now.say.ready) { // (its picks hold until Circle, as the host's)
        return;
    }
    if (move_y != 0) {
        const int rows = 2 + static_cast<int>(OutfitOf(now.say.hero).size());
        now.row = (now.row + move_y + rows) % rows;
        g_seats.sound = LocalSound::kCursor;
    } else if (move_x != 0 && now.row == 1) {
        now.say.hero = NextPlayable(now.say.hero, move_x, RoomPlaying());
        Choose(row, seat, false); // (the room has the hero it is on: its slot on a friend's copy)
        g_seats.sound = LocalSound::kCursor;
    } else if (move_x != 0 && now.row > 1) {
        const int box = now.row - 2;
        g_seats.sound = RoomMayChange(seat, box) ? LocalSound::kCursor : LocalSound::kRefused; // (its box holds the piece that is on alone)
        if (g_seats.sound == LocalSound::kCursor) {
            now.say.pieces[static_cast<std::size_t>(box)] = static_cast<std::int8_t>(now.say.pieces[static_cast<std::size_t>(box)] + move_x);
            Choose(row, seat, false);
        }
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
    // (only while this copy's frames go on: a first load stands them still, and the games' answers with them)
    const auto now = std::chrono::steady_clock::now();
    if (const auto stood = now - std::exchange(g_seats.looked, now); stood > std::chrono::seconds(1)) {
        g_seats.started += stood;
    }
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
    if (split::HandOverNow() == split::HandOver::kFailed || now - g_seats.started > kStartWait) {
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
    for (const auto &each : std::exchange(g_seats.asks, {})) {
        split::LetPadGo(each.second);
    }
    g_seats.byes.clear();
    g_seats.starting = g_seats.joining = g_seats.start_held = false;
    split::EndLocalPlay();
}

void LocalSeatsFrame() {
    LocalSeats       &s = g_seats;
    const char *const given = std::getenv("DC2_LOCAL_PAD"); // (a Multiwindow player's own window: its player is that controller's, whatever another one presses)
    const bool        own_pad = given != nullptr && *given != '\0';
    if (own_pad) {
        s.host_pad = given;
    }
    if (split::OwnWindowSeat() && !std::exchange(s.runs_said, true)) {
        split::SayOwnWindowRuns(split::OwnPid());
    }
    Opening();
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
    const bool page = RoomBegun() && Room().role != RoomRole::kNone && (s.page || s.starting);
    const bool lobby = (Room().role != RoomRole::kNone && Room().room.yours != 0 && !RoomBegun()) || page;
    const bool sits = lobby || Room().role == RoomRole::kNone;
    if (split::ThisPane().ring != nullptr && !split::OwnSplit()) {
        return; // (a pane of a window another copy started: that one seats the players here)
    }
    if (split::HandedSeat() || !sits) { // (the game's: each controller stays where it is)
        for (int seat = 1; seat <= kMaxPlayers; ++seat) { // (the page closed under one who was choosing)
            if (LocalSeatWaits(seat)) {
                LeaveSeat(seat);
                GiveBack(seat);
            }
        }
        for (const auto &each : std::exchange(s.asks, {})) {
            split::LetPadGo(each.second);
            s.byes.push_back(each.first);
        }
        s.start_held = s.page_read = false;
        s.before.clear();
        for (const auto &each : s.open) {
            SDL_CloseGamepad(each.second);
        }
        s.open.clear();
        return;
    }
    split::OwnPad(lobby || own_pad ? s.host_pad : std::string());
    s.start_held = false;
    std::map<std::string, int> held;
    for (const Pressed &pad : PadsNow()) {
        const int before = s.before.contains(pad.pad) ? s.before[pad.pad] : pad.held;
        const int push = pad.held & ~before;
        held[pad.pad] = pad.held;
        if (page && !own_pad && !s.page_read && (pad.held & kInputCross) && !Taken(pad.pad)) {
            s.host_pad = pad.pad; // (the press that opened the page)
        }
        int seat = 0;
        for (int each = 1; each <= kMaxPlayers; ++each) {
            seat = Row(each).now.stage != LocalStage::kNone && Row(each).pad == pad.pad ? each : seat;
        }
        const bool asked = std::any_of(s.asks.begin(), s.asks.end(), [&](const auto &each) { return each.second == pad.pad; });
        if (asked) {
            s.start_held = s.start_held || (pad.held & kInputStart) != 0;
        } else if (!lobby) {
            s.host_pad = push != 0 && !own_pad && !split::PadElsewhere(pad.pad) ? pad.pad : s.host_pad; // (who chose Host at the title is the host)
        } else if (s.starting) {
            continue;
        } else if (seat != 0) {
            if (!Row(seat).came && !Row(seat).opens) { // (one who plays here already: its presses are its game's)
                StepSeat(seat, push);
            }
        } else if (pad.pad != s.host_pad && !Taken(pad.pad)) {
            s.start_held = s.start_held || ((pad.held | before) & kInputStart) != 0;
            if (push & kInputStart) {
                if (split::PadClaims().SeatsStarts(split::OwnPid())) { // (the window in front seats it: DC1 StartTakesSeatHere)
                    TakeSeat(pad.pad);
                }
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
    split::SplitAsk ask = OwnGame();
    for (int seat = 1; seat <= kMaxPlayers; ++seat) {
        LocalSeatRow &row = Row(seat);
        if (row.now.stage == LocalStage::kChooses && row.now.say.ready && !row.came) { // (one who came plays here already)
            row.starts = true;
            ask.players.push_back({seat, row.now.say.profile, row.now.say.hero, row.pad, row.who});
        }
    }
    if (ask.players.empty()) {
        return false;
    }
    SessionLine("room: " + std::string(RoomBegun() ? "in the game under way" : "the host starts") + ", " + std::to_string(ask.players.size()) +
                " more on this PC in a split screen");
    g_seats.starting = true;
    g_seats.started = g_seats.looked = std::chrono::steady_clock::now();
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

std::optional<int> LocalSeatFor(std::uint64_t who) {
    for (int seat = 1; seat <= kMaxPlayers; ++seat) {
        const LocalSeatRow &row = Row(seat);
        if (g_seats.starting && row.starts && !row.came && who != 0 && row.who == who) {
            return seat;
        }
    }
    return std::nullopt;
}

std::optional<int> LocalNoWay() {
    const split::Pane &pane = split::ThisPane();
    for (int seat = 1; seat <= kMaxPlayers && g_seats.starting && pane.ring != nullptr; ++seat) {
        if (Row(seat).starts && !Row(seat).came && pane.ring->There(seat - 1) && pane.ring->NoWay(seat - 1)) {
            return seat;
        }
    }
    return std::nullopt;
}

split::AgainWords AgainAs(int hero) {
    split::AgainWords &said = g_seats.again;
    split::AgainWords  now{.profile = Room().mine.profile, .hero = hero, .language = LanguageCode};
    const char *const  join = std::getenv("DC2_LOCAL_JOIN"), *const asker = std::getenv("DC2_LOCAL_ASKER");
    if (join != nullptr) { // (started for a seat: as it was)
        now.join = join;
        now.by_code = std::getenv("DC2_LOCAL_CODE") != nullptr;
        now.asker_port = asker != nullptr ? std::atoi(asker) : 0;
    } else if (Room().role == RoomRole::kJoiner) {
        now.join = Join().typed;
        now.by_code = Join().by == session::JoinBy::kCode;
    }
    now.who = now.join.empty() ? 0 : said.who != 0 && said.join == now.join ? said.who : OwnWho();
    said = now;
    return now;
}

void LocalSeatCame(int seat) {
    Row(seat).came = true;
}

std::uint64_t OwnWho() {
    const char *given = std::getenv("DC2_LOCAL_WHO");
    const auto  who = given != nullptr ? std::strtoull(given, nullptr, 16) : 0ull;
    return who != 0 ? who : KeptWho();
}

void AskerPortIs(int port) {
    g_seats.asker_port = port;
}

std::vector<session::LobbySay> LocalAsks(bool again) {
    std::vector<session::LobbySay> says;
    for (const std::uint64_t who : std::exchange(g_seats.byes, {})) {
        says.push_back({.bye = true, .who = who});
    }
    for (const auto &each : g_seats.asks) {
        if (again) {
            says.push_back({.who = each.first});
        }
    }
    for (LocalSeatRow &row : g_seats.seats) {
        if (AtHost() || row.now.stage == LocalStage::kNone || row.came) {
            continue;
        }
        session::LobbySay say = row.now.say;
        say.who = row.who;
        if (again || !(say == row.said)) {
            row.said = say;
            says.push_back(say);
        }
    }
    if (again && says.empty() && RoomBegun() && g_seats.page) {
        says.emplace_back(); // (nobody's: the page shows the room as it is now)
    }
    return says;
}

void LocalSeatsHeard() {
    const session::LobbyRoom &room = Room().room;
    for (int seat = 1; seat <= kMaxPlayers; ++seat) {
        LocalSeatRow       &row = Row(seat);
        const std::uint64_t who = room.asked[static_cast<std::size_t>(seat - 1)];
        const bool          open = room.seats[static_cast<std::size_t>(seat - 1)].state == session::SeatState::kOpen;
        if (row.now.stage != LocalStage::kNone && who == row.who && row.now.say.ready && !row.starts &&
            room.seats[static_cast<std::size_t>(seat - 1)].state == session::SeatState::kChoosing) { // (another seat's Ready came first at the host)
            Choose(row, seat, true);
        }
        if (row.now.stage != LocalStage::kNone && who != row.who && !(row.came && RoomBegun())) { // (one who plays: its game's own matter)
            if (!open && row.starts && !row.came) { // (the host hears its own copy now)
                LocalSeatCame(seat);
            } else if (open || !row.came) { // (freed at the host, or another's by now)
                SessionLine(Who(seat) + " has its seat no more");
                EndGameHere(seat);
                GiveBack(seat);
            }
        }
        const auto ask = std::find_if(g_seats.asks.begin(), g_seats.asks.end(), [&](const auto &each) { return who != 0 && each.first == who; });
        if (ask != g_seats.asks.end()) {
            const std::string pad = ask->second;
            g_seats.asks.erase(ask);
            SeatTaken(seat, pad, who);
        }
    }
    if (!g_seats.asks.empty() && !SeatOpen()) { // (another took the last one first)
        for (const auto &each : std::exchange(g_seats.asks, {})) {
            split::LetPadGo(each.second);
        }
        SayFull();
    }
}

} // namespace coop::lobby
