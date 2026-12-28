// lobby_screen.cpp: the lobby, on the game's own Select Costume screen (s7-lobby; mockup 6 frames 05-08, approved by the owner at
// SD 119, question 2 (a)). Jep, 2026-12-09. The title opens it the game's own way, as New Game opens that screen (its key seam
// chooses New Game: title_rows.cpp), and the screen's two seams hand it here while it is the lobby (LobbyScreenOpen): its key
// step (CoopSeamCostumeKey) and its draw after its tiles (CoopSeamCostumeDraw, ui_native.cpp). The screen's own model, loader,
// tiles, bars, arrows and pointer are used; its three costume lines are not (the mockup's smaller choices: hat, clothes and
// shoes are left to the game's own New Game).
// Rows: Profile (Left, Right: the room's profiles another seat does not hold, then New profile; Cross on New profile: the name entry screen, through the
// title, frame 07b) and Hero (Left, Right: each hero; one another seat holds is dimmed, "<Hero> is <Name>'s.", and Cross on it
// is refused; a free one loads its model by the screen's own load, as its Monica change does). Cross: ready; Circle: not
// ready, or out of the lobby when not ready. The host's Start, once every seated player is ready: the room says start (link),
// and once the link is open the screen ends as the game's own costume choice ends it (MENU_END_COSTUME): New Game begins on
// every copy. Below the rows: Players 1 to kMaxPlayers, each its number and name in its colour, its hero, its state (a seat
// nobody can take, past lobby RoomSeats, is not drawn: the owner, 12-26). The place plate's line: the host's code, or whose game it is.
// Layout, the third row (s11-split-lobby; split-lobby 01 and 02, approved by the owner 12-21): for a player who shares a split screen's window
// alone, coming and going as a pane joins or leaves it; Left, Right: the window's layout (split\panes.hpp ChooseLayout), before the game
// and in it, under DC1's names. With it the rows stand closer (kWithLayout); without it nothing is moved (kPlain).
// The host's Connection panel and its friend's code (connection.hpp; mockup 9): Triangle puts IP address and Steam in the places of
// Profile and Hero, Select turns the screen to the name entry and back (MenuPageTurn), before the game and in it alike.
// The message window: the room's words; on the host, a seat's note for kNoteFrames first ("<Name> joined.", "<Name> left.",
// "<Name> lost connection.": DC1's Note; s7-lobby-leave).
// In the game (frame 09, answer (b)): the game menu's seventh row, Multiplayer, under its six (in the port's own lettering of
// the six: ui_native MenuRowWords), opens this screen as a page of the menu, as the menu opens its own pages (the page's init,
// then the menu's next mode); the game goes on for the others (menu.cpp: a menu is its player's own). There the lobby is to
// look at: the seats, the heroes, the code; picks are the game's own trade (s8) and the hero model is the player's; Circle
// ends the page and the menu as a page's end does. The row is dim, its Cross refused as the game refuses a shut row, while
// this copy is in no begun room (hosting from a game already running is the join of a game in progress: Left).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/local_seats.hpp"
#include "coop/lobby/profiles.hpp"
#include "coop/lobby/room.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/split/panes.hpp"
#include "coop/view/connection.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

using session::SeatState;

// CONST. The rows' places on the screen, from CMenuCostumeSel::Draw's lines (tab x 46, line y 0x50 + 0x1E, a line every 0x42,
// the text at 0x4E), the seats' bars 0.72 of the line's height (mockup 6), the window's top, the plate's line.
constexpr float kTabX = 46.0f, kTabW = 0x48, kBarX = 70.0f, kBarW = 0xB0, kBarH = 0x20, kTextX = 0x4E, kFirstY = 0x50;
constexpr float kSeatH = kBarH * 0.72f, kSeatStep = kSeatH + 3.0f, kPlateX = 330.0f, kPlateY = 12.0f;
constexpr float kHeaderY = 34.0f, kHeaderRight = 498.0f; // the header's second line, kept left of the screen's edge (mockup 9)
constexpr char  kFriendPrompt[] = "Type or paste (Ctrl+V) your friend's code.";
constexpr int   kRows = 2; // Profile, Hero
constexpr int   kLayoutRow = kRows; // Layout, a split screen's players' alone
// CONST. From a row to the next, a tab to its bar, the bar's height, its words, its arrows and pointer (both made for a bar of
// kBarH) and the window's top: as the game's screen has them, and closer for the third row (split-lobby 01).
struct Places {
    float step, bar, bar_h, words, middle, window_y;
};
constexpr Places kPlain{0x42, 0x1E, kBarH, 4.0f, 0.0f, 352.0f};
constexpr Places kWithLayout{54.0f, 25.0f, kSeatH, 3.5f, (kSeatH - kBarH) / 2.0f, 373.0f};
constexpr int   kNoteFrames = 180; // frames a note stays in the window (DC1 coop_lobby_profiles.ipp Note's note_frames)

SettingsBox B(const ui::Box &box) {
    return {box.x, box.y, box.w, box.h};
}

const char *HeroName(int hero) {
    constexpr const char *kNames[lobby::kHeroes] = {"Maximilian", "Monica"}; // (the mockup's; the game's message data: Left)
    return hero >= 0 && hero < lobby::kHeroes ? kNames[hero] : "-";
}

// LOCAL, lifetime: process. The lobby's screen: asked for, open, its cursor and picks, the model it loaded.
struct Screen {
    bool  next = false;     // the title opens New Game's screen as the lobby (title_rows.cpp chooses it)
    bool  open = false;     // the costume screen is the lobby
    bool  ending = false;   // the screen fades out (Start, or out of the lobby)
    int   row = 0;
    int   profile = 0;      // index into the profiles, then New profile
    int   hero = 0;         // the hero under the cursor
    int   loaded = 0;       // the hero the screen's model is
    bool  name_wanted = false; // Cross on New profile: the title asks a name, then opens the lobby again
    long  in_game_circles = 0; // the Circles the page opened from the game menu took (the row's line)
    bool  in_game = false;  // opened from the game menu's Multiplayer row (a page of the menu, to look at)
    // Select: the screen fades out to the friend's code entry (wanted until it is out), which is open; what was typed (none: left)
    bool  code_wanted = false, code_open = false;
    std::optional<std::string> code_typed;
    long  refused = 0;      // the room's refused Readies this screen played
    long  notes = 0;        // the room's notes this screen showed
    int   note_frames = 0;  // frames the last note stays in the window
    float wave[kRows + 1]{};
    LobbyShown shown;
};
Screen g_screen;

const lobby::RoomNow &RoomOf() {
    return lobby::Room();
}

int MySeat() {
    return RoomOf().role == lobby::RoomRole::kHost ? 1 : RoomOf().room.yours;
}

// The Layout row is this player's: its window has other players' panes, and their count has layouts to choose from (DC1 LayoutOffered).
bool LayoutOffered() {
    const int panes = split::PanesInMyWindow();
    return (panes >= 2 && split::LayoutsFor(panes).size() > 1) || SwitchOn(TestSwitch::kLayoutRowEveryone);
}

int Rows() {
    return kRows + (LayoutOffered() ? 1 : 0);
}

// DC1's names (coop_lobby_playing.ipp LayoutName): by the line that parts two panes; three panes' by the player with the wide or tall one.
std::string LayoutName(split::Layout layout) {
    using enum split::Layout;
    const auto of = [&](split::Layout first, const char *shape) {
        return "P" + std::to_string(split::PlayerOfPane(static_cast<int>(layout) - static_cast<int>(first))) + shape;
    };
    switch (layout) {
    case kSide: return "Vertical";
    case kStacked: return "Horizontal";
    case kWide0: case kWide1: case kWide2: return of(kWide0, " wide");
    case kTall0: case kTall1: case kTall2: return of(kTall0, " tall");
    default: return "Quadrants";
    }
}

// Left, Right on the Layout row: the next of the layouts (DC1 LayoutStep).
void StepLayout(int move) {
    const std::vector<split::Layout> offered = split::LayoutsFor(split::PanesInMyWindow());
    const auto                       count = static_cast<int>(offered.size());
    const auto                       at = static_cast<int>(std::find(offered.begin(), offered.end(), split::LayoutNow()) - offered.begin());
    const split::Layout              next = offered[static_cast<std::size_t>((at + move + count) % count)];
    const bool                       chosen = split::ChooseLayout(next);
    if (chosen) {
        lobby::SessionLine(std::string("split: this pane's player chooses the layout ") + split::LayoutKey(next));
    }
    ui::Sound(chosen ? ui::Se::Cursor : ui::Se::Refused);
}

// The Profile row's list: the room's profiles less those another seat holds (lobby FreeProfiles), then New profile.
std::vector<std::string> Listed() {
    return lobby::FreeProfiles(MySeat());
}

int Choices() {
    return static_cast<int>(Listed().size()) + 1;
}

bool OnNewProfile() {
    return g_screen.profile >= static_cast<int>(Listed().size());
}

// The Profile row's cursor on this copy's profile in the list as it stands now (another seat's pick takes one out), else on
// New profile.
void Anchor() {
    const std::vector<std::string> listed = Listed();
    g_screen.profile = static_cast<int>(listed.size());
    for (int p = 0; p < static_cast<int>(listed.size()); ++p) {
        g_screen.profile = lobby::SameProfile(listed[static_cast<std::size_t>(p)], RoomOf().mine.profile) ? p : g_screen.profile;
    }
}

const session::LobbySeat *SeatOf(int seat) {
    return seat >= 1 && seat <= kMaxPlayers ? &RoomOf().room.seats[static_cast<std::size_t>(seat - 1)] : nullptr;
}

std::string HolderWords(int hero) {
    const std::optional<int> holder = lobby::HeroHolder(hero, MySeat());
    return holder ? std::string(HeroName(hero)) + " is " + SeatOf(*holder)->name + "'s." : std::string();
}

std::string Words() {
    const lobby::RoomNow &now = RoomOf();
    if (g_screen.note_frames > 0 && !now.note.empty() && !g_screen.in_game) { // a seat's note, for a while (DC1 Note)
        return now.note;
    }
    if (const std::string held = HolderWords(g_screen.hero); !held.empty()) {
        return held;
    }
    if (g_screen.in_game) {
        return "Circle returns to the game.";
    }
    if (lobby::ProfileHolder(now.mine.profile, MySeat())) { // this copy's profile another seat holds: refused (lobby RoomTake)
        return now.mine.profile + " is taken.";
    }
    if (g_screen.row == 0 && OnNewProfile()) {
        return "New profiles start empty.";
    }
    if (lobby::LocalStarting()) {
        return "Starting split screen.";
    }
    if (now.role == lobby::RoomRole::kHost && lobby::AllReady()) {
        return "All ready: Start begins.";
    }
    for (int s = 1; s <= kMaxPlayers; ++s) {
        if (s != MySeat() && SeatOf(s)->state == SeatState::kChoosing) {
            return (SeatOf(s)->name.empty() ? std::string("Player ") + std::to_string(s) : SeatOf(s)->name) + " is choosing.";
        }
    }
    if (SeatOf(MySeat()) != nullptr && SeatOf(MySeat())->state == SeatState::kReady) {
        return now.role == lobby::RoomRole::kHost ? "Waiting for the others." : "Waiting for the host to start.";
    }
    return "Cross when you are ready.";
}

// The screen's own model load, as its Monica change loads her (CMenuCostumeSel::KeyStep's step 1, answer yes): the
// character, its record and the load from its first step (copies.tsv).
void LoadHero(CMenuCostumeSel &screen, short *load_phase, int hero) {
    screen.chara = static_cast<s16>(hero);
    MenuLoadInfo.chara_no = static_cast<s8>(hero);
    screen.chara_data = GetUserDataMan()->GetCharaDataPtr(hero == 1 ? USER_CHARA_MONICA : USER_CHARA_MAX);
    MenuLoadInfo.mode = MENU_LOAD_MODE_MENU;
    MenuLoadInfo.load_all = true;
    MenuLoadInfo.load_phase = 0;
    MenuLoadInfo.request_phase = -1;
    *load_phase = 1;
    g_screen.loaded = hero;
}

// The screen ends as its own choices end it: faded out, the game told how (CMenuCostumeSel::KeyStep's cancel and yes).
void EndScreen(CMenuCostumeSel &screen, int end_code) {
    screen.wait_load = 0;
    screen.mode = 2;
    MenuArg.end_code = end_code;
    MenuCommonInfo->key_enable = 0;
    screen.FadeOutMenu(40, 0.0f);
    g_screen.ending = true;
}

void Leave() {
    if (RoomOf().role == lobby::RoomRole::kHost) {
        lobby::HostEnd();
    } else {
        lobby::EndJoin();
    }
    lobby::RoomEnd();
}

// The presses of the players on this PC past the first (lobby local_seats.cpp).
void PlayLocalSound() {
    switch (lobby::TakeLocalSound()) {
    case lobby::LocalSound::kCursor: ui::Sound(ui::Se::Cursor); break;
    case lobby::LocalSound::kDecide: ui::Sound(ui::Se::Decide); break;
    case lobby::LocalSound::kCancel: ui::Sound(ui::Se::Cancel); break;
    case lobby::LocalSound::kRefused: ui::Sound(ui::Se::Refused); break;
    case lobby::LocalSound::kNone: break;
    }
}

// The card of a player on this PC (DC1 coop_lobby_draw.ipp DrawSeat), in its seat's line and the one below: Split Screen over
// Multiwindow, its pick in yellow; then its profile over its hero, the row its controller is on lit, "< Sam >" in yellow. Its height.
float DrawCard(int seat, const lobby::LocalSeatNow &local, float y) {
    const bool        asks = local.stage == lobby::LocalStage::kAsks;
    const std::string words[] = {asks ? "Split Screen" : local.row == 0 ? "< " + local.say.profile + " >" : local.say.profile,
                                 asks ? "Multiwindow" : local.row == 1 ? std::string("< ") + HeroName(local.say.hero) + " >" : HeroName(local.say.hero)};
    const int         on = asks ? (local.split ? 0 : 1) : local.row;
    const bool        held = !asks && lobby::HeroHolder(local.say.hero, seat).has_value(); // (another seat's hero is dim, as the host's row)
    char              number[4];
    std::snprintf(number, sizeof number, "%d", seat);
    for (int i = 0; i < 2; ++i) {
        const bool    picked = i == on;
        const float   line = y + static_cast<float>(i) * kSeatStep;
        const ui::Box bar = ui::CostumeBar(kBarX, line, kBarW, kSeatH, picked ? ui::Lit::kSelected : ui::Lit::kOwn);
        g_screen.shown.seat[seat - 1] = i == 0 ? B(bar) : g_screen.shown.seat[seat - 1];
        ui::Text(kTextX + 14.0f, line + 3.0f, words[i].c_str(), i == 1 && held ? ui::kDimWords : picked ? ui::kPicked : ui::kWhite,
                 ui::TextSize::Name);
    }
    ui::Text(kTextX, y + 3.0f, number, PlayerColour(*PlayerNo::FromNumber(seat)), ui::TextSize::Name);
    std::snprintf(g_screen.shown.seat_words[seat - 1], sizeof g_screen.shown.seat_words[seat - 1], "card %s", words[on].c_str());
    return 2.0f * kSeatStep;
}

// The chosen row's arrows swing, the others' rest.
void WaveRows() {
    for (int r = 0; r <= kRows; ++r) {
        g_screen.wave[r] = r == g_screen.row ? g_screen.wave[r] + 0.07853982f : 0.0f;
    }
}

// Select: the friend's code entry, once the screen's model is loaded (its load writes where the entry's own files go).
bool TurnsToCode(CMenuCostumeSel &screen, short load_phase) {
    if (!g_screen.code_wanted || load_phase < 4) {
        return g_screen.code_wanted;
    }
    g_screen.open = false;
    EndScreen(screen, MENU_END_NONE);
    return true;
}

// The page opened from the game menu: Up and Down move between the rows, a pick is refused (the hero is the trade's in the
// game), all but the window's layout (DC1's Layout row is its lobby's in play), Circle ends the page.
int InGameKey(CMenuCostumeSel &screen, int keys, int push) {
    if (const int move = (keys & MENU_SELECT_KEY_DOWN ? 1 : 0) - (keys & MENU_SELECT_KEY_UP ? 1 : 0); move != 0) {
        g_screen.row = (g_screen.row + move + Rows()) % Rows();
        ui::Sound(ui::Se::Cursor);
    }
    const int move_x = (keys & MENU_SELECT_KEY_RIGHT ? 1 : 0) - (keys & MENU_SELECT_KEY_LEFT ? 1 : 0);
    if (move_x != 0 && g_screen.row == kLayoutRow) {
        StepLayout(move_x);
    } else if (keys & (MENU_SELECT_KEY_LEFT | MENU_SELECT_KEY_RIGHT) || push & (MENU_PUSH_BUTTON_DECIDE | MENU_PUSH_BUTTON_START)) {
        ui::Sound(ui::Se::Refused);
    } else if (push & MENU_PUSH_BUTTON_CANCEL) {
        ++g_screen.in_game_circles;
        lobby::SessionLine("the menu's lobby page closed (Circle)");
        g_screen.open = false;
        EndScreen(screen, MENU_END_NONE);
        ui::Sound(ui::Se::Cancel);
    }
    WaveRows();
    return 1;
}

void Say() {
    session::LobbySay say = RoomOf().mine;
    if (!OnNewProfile()) {
        say.profile = Listed()[static_cast<std::size_t>(g_screen.profile)];
        say.new_profile = false;
    }
    lobby::SetMine(say);
}

} // namespace

void LobbyScreenNext() {
    g_screen.next = true;
}

bool LobbyScreenWanted() {
    return g_screen.next;
}

bool LobbyNameWanted() {
    const bool wanted = g_screen.name_wanted;
    g_screen.name_wanted = false;
    return wanted;
}

bool LobbyScreenOpen() {
    return g_screen.open;
}

bool MultiplayerPageOpen() {
    return g_screen.in_game && (g_screen.open || g_screen.code_wanted || g_screen.code_open);
}

const LobbyShown &LobbyScreenShown() {
    return g_screen.shown;
}

void LobbyScreenOpened() {
    if (!g_screen.next) {
        return;
    }
    const bool in_game = g_screen.in_game;
    const long seen = g_screen.notes;
    g_screen = Screen{};
    g_screen.open = true;
    g_screen.in_game = in_game;
    ConnectionReset();
    g_screen.refused = RoomOf().refused;
    g_screen.notes = seen; // (a note made while this copy was off the screen, in its own name entry, shows on its return)
    Anchor();
    if (in_game) { // the room as it is: this copy's own picks stand
        g_screen.hero = std::clamp(RoomOf().mine.hero, 0, lobby::kHeroes - 1);
        return;
    }
    // the lowest hero no other seat holds
    g_screen.hero = 0;
    while (g_screen.hero + 1 < lobby::kHeroes && lobby::HeroHolder(g_screen.hero, MySeat())) {
        ++g_screen.hero;
    }
    session::LobbySay say = RoomOf().mine;
    say.hero = g_screen.hero;
    say.ready = false;
    lobby::SetMine(say);
}

int LobbyScreenKey(CMenuCostumeSel *screen, short *load_phase) {
    if (screen == nullptr || load_phase == nullptr || !g_screen.open) {
        return 0;
    }
    if (g_screen.ending) {
        return 0; // the screen's own fade-out step (its mode 2) ends it
    }
    if (RoomOf().role == lobby::RoomRole::kNone) { // the host gone, or this copy out: the screen ends
        if (g_screen.in_game) {
            lobby::SessionLine("the menu's lobby page closed (no room)");
        }
        g_screen.open = false;
        EndScreen(*screen, MENU_END_NONE);
        return 1;
    }
    if (!g_screen.in_game && RoomOf().room.start && lobby::RoomBegun()) { // the link is open: the game begins, on every copy
        // Host New Game, and every joiner: the game's New Game (a joiner arrives on the host's anchor); Host Continue's host:
        // the save its load screen loaded, as the load screen's own end begins it (title_rows.cpp ContinueBegin)
        g_screen.open = false;
        const bool loaded = RoomOf().role == lobby::RoomRole::kHost && ContinueLoaded();
        EndScreen(*screen, loaded ? MENU_END_LOAD : MENU_END_COSTUME);
        if (loaded) {
            ContinueBegin();
        }
        ui::Sound(ui::Se::Decide);
        return 1;
    }
    PlayLocalSound();
    if (lobby::LocalStarting()) { // (the host's Start, waiting for the games of this PC's players)
        return 1;
    }
    screen->loading = 0;
    screen->cursor_show = 1;
    g_screen.row = std::min(g_screen.row, Rows() - 1); // (the Layout row gone with the last pane beside this one)
    if (*load_phase >= 4 && g_screen.loaded != g_screen.hero && !lobby::HeroHolder(g_screen.hero, MySeat())) {
        LoadHero(*screen, load_phase, g_screen.hero); // the model is the hero the Hero row has (the screen loads Maximilian)
    }
    if (!OnNewProfile() || g_screen.profile >= Choices()) {
        Anchor(); // (the list as it stands: a profile another seat took is out of it)
    }
    if (g_screen.refused != RoomOf().refused) { // this copy's Ready refused, its hero another seat's: the window says whose
        g_screen.refused = RoomOf().refused;
        g_screen.hero = std::clamp(RoomOf().mine.hero, 0, lobby::kHeroes - 1);
        ui::Sound(ui::Se::Refused);
    }
    if (ConnectionFrame()) { // what the entry gave is no code
        ui::Sound(ui::Se::Refused);
    }
    if (TurnsToCode(*screen, *load_phase)) {
        return 1;
    }
    const int keys = MenuCommonInfo->CheckSelectKey();
    const int push = MenuCommonInfo->CheckPushButton();
    if (const ConnectionKey key = ConnectionKeys(keys, push); key != ConnectionKey::kNone) {
        if (key == ConnectionKey::kFriendCode) {
            g_screen.code_wanted = true;
            ui::Sound(ui::Se::Decide);
        }
        return 1;
    }
    if (g_screen.in_game) {
        return InGameKey(*screen, keys, push);
    }
    const session::LobbySeat *mine = SeatOf(MySeat());
    const bool                ready = mine != nullptr && mine->state == SeatState::kReady;
    int                       move_y = (keys & MENU_SELECT_KEY_DOWN ? 1 : 0) - (keys & MENU_SELECT_KEY_UP ? 1 : 0);
    int                       move_x = (keys & MENU_SELECT_KEY_RIGHT ? 1 : 0) - (keys & MENU_SELECT_KEY_LEFT ? 1 : 0);
    if (ready && (move_y || move_x)) { // a ready player's picks hold until Circle
        move_y = move_x = 0;
    }
    if (move_y) {
        g_screen.row = (g_screen.row + move_y + Rows()) % Rows();
        ui::Sound(ui::Se::Cursor);
    }
    if (move_x && g_screen.row == 0) {
        g_screen.profile = (g_screen.profile + move_x + Choices()) % Choices();
        Say();
        ui::Sound(ui::Se::Cursor);
    }
    if (move_x && g_screen.row == 1) {
        g_screen.hero = (g_screen.hero + move_x + lobby::kHeroes) % lobby::kHeroes;
        if (!lobby::HeroHolder(g_screen.hero, MySeat())) {
            session::LobbySay say = RoomOf().mine;
            say.hero = g_screen.hero;
            lobby::SetMine(say);
            if (*load_phase >= 4 && g_screen.loaded != g_screen.hero) {
                LoadHero(*screen, load_phase, g_screen.hero);
            }
        }
        ui::Sound(ui::Se::Cursor);
    }
    if (move_x && g_screen.row == kLayoutRow) {
        StepLayout(move_x);
    }
    WaveRows();
    if (push & MENU_PUSH_BUTTON_START && lobby::LocalStartHeld()) {
        // (a controller that is not the host's: it took a seat, lobby local_seats.cpp)
    } else if (push & MENU_PUSH_BUTTON_START) {
        if (RoomOf().role == lobby::RoomRole::kHost && lobby::AllReady() && (lobby::Host().new_game || ContinueLoaded())) {
            if (!lobby::LocalStart()) {
                lobby::RoomStart();
            }
            ui::Sound(ui::Se::Decide);
        } else {
            ui::Sound(ui::Se::Refused);
        }
    } else if (push & MENU_PUSH_BUTTON_DECIDE) {
        if (g_screen.row == 0 && OnNewProfile() && !ready) { // New profile: its name entry (through the title), then the lobby
            g_screen.name_wanted = true;
            g_screen.open = false;
            EndScreen(*screen, MENU_END_NONE);
            ui::Sound(ui::Se::Decide);
        } else if (lobby::HeroHolder(g_screen.hero, MySeat()) || RoomOf().mine.profile.empty() ||
                   lobby::ProfileHolder(RoomOf().mine.profile, MySeat())) {
            ui::Sound(ui::Se::Refused);
        } else if (!ready) {
            session::LobbySay say = RoomOf().mine;
            say.hero = g_screen.hero;
            say.ready = true;
            lobby::SetMine(say);
            ui::Sound(ui::Se::Decide);
        }
    } else if (push & MENU_PUSH_BUTTON_CANCEL) {
        if (ready) {
            session::LobbySay say = RoomOf().mine;
            say.ready = false;
            lobby::SetMine(say);
        } else {
            g_screen.open = false;
            Leave();
            EndScreen(*screen, MENU_END_NONE);
        }
        ui::Sound(ui::Se::Cancel);
    }
    return 1;
}

void LobbyScreenDraw() {
    LobbyShown &shown = g_screen.shown;
    shown = LobbyShown{};
    ++shown.frames;
    const lobby::RoomNow &now = RoomOf();
    if (g_screen.notes != now.notes) { // a new note: it shows for kNoteFrames
        g_screen.notes = now.notes;
        g_screen.note_frames = kNoteFrames;
    } else if (g_screen.note_frames > 0) {
        --g_screen.note_frames;
    }
    const ui::LobbyTitleShown title = ui::LobbyTitle();
    shown.title_box = B(title.box), shown.title = title.words;
    shown.tab_lettering = ui::CostumeTabLettering();
    shown.model = B(ui::CostumeModel());
    const ui::CostumeState state = ui::CostumeNow();
    shown.mode = state.mode, shown.phase = state.phase, shown.wait = state.wait;
    const bool        panel = ConnectionOpen();
    const bool        layout = !panel && LayoutOffered(); // (the panel's two rows are the host's alone, where every lobby has them)
    const Places     &at = layout ? kWithLayout : kPlain;
    const int         rows = kRows + (layout ? 1 : 0);
    const int         row = panel ? ConnectionRow() : std::min(g_screen.row, rows - 1);
    const char *const tabs[] = {panel ? ConnectionTab(0) : "Profile", panel ? ConnectionTab(1) : "Hero", "Layout"};
    float             y = kFirstY;
    for (int r = 0; r < rows; ++r) {
        const ui::Lit lit = r == row ? ui::Lit::kSelected : ui::Lit::kOwn;
        (r == kLayoutRow ? shown.layout_tab : shown.tab[r]) = B(ui::CostumeTab(kTabX, y, kTabW, lit));
        ui::Text(kTabX + 8.0f, y + 4.0f, tabs[r], ui::kWhite, ui::TextSize::Words);
        const float line_y = y + at.bar;
        (r == kLayoutRow ? shown.layout_bar : shown.bar[r]) = B(ui::CostumeBar(kBarX, line_y, kBarW, at.bar_h, lit));
        if (!panel) { // (Cross acts on the panel's rows, as DC1: no arrows)
            ui::CostumeArrows(line_y + at.middle, std::fabs(6.0f * std::sin(g_screen.wave[r])), lit);
        }
        y += at.step;
    }
    // the rows' words: the profile, the hero (dimmed when another seat holds it)
    const std::string profile = !OnNewProfile()           ? Listed()[static_cast<std::size_t>(g_screen.profile)]
                                : now.mine.profile.empty() ? std::string("New profile")
                                                           : now.mine.profile;
    const bool        held = !panel && lobby::HeroHolder(g_screen.hero, MySeat()).has_value();
    std::snprintf(shown.words[0], sizeof shown.words[0], "%s", panel ? ConnectionValue(0).c_str() : profile.c_str());
    std::snprintf(shown.words[1], sizeof shown.words[1], "%s", panel ? ConnectionValue(1).c_str() : HeroName(g_screen.hero));
    shown.panel = panel;
    shown.hero_dim = held;
    shown.choices = Choices();
    ui::Text(kTextX, kFirstY + at.bar + at.words, shown.words[0], ui::kWhite, ui::TextSize::Words);
    ui::Text(kTextX, kFirstY + at.step + at.bar + at.words, shown.words[1], held ? ui::kDimWords : ui::kWhite, ui::TextSize::Words);
    if (layout) {
        std::snprintf(shown.layout, sizeof shown.layout, "%s", LayoutName(split::LayoutNow()).c_str());
        ui::Text(kTextX, kFirstY + kLayoutRow * at.step + at.bar + at.words, shown.layout, ui::kWhite, ui::TextSize::Words);
    }
    // Players: a seat a line
    shown.tab[kRows] = B(ui::CostumeTab(kTabX, y, kTabW, ui::Lit::kOwn));
    ui::Text(kTabX + 8.0f, y + 4.0f, "Players", ui::kWhite, ui::TextSize::Words);
    float seat_y = y + at.bar;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        const session::LobbySeat &seat = *SeatOf(s);
        // a seat nobody can take (past lobby RoomSeats) has no line (the owner, 12-26; DC1 dims it "coming later")
        if (s > lobby::RoomSeats() && seat.state == SeatState::kOpen && !SwitchOn(TestSwitch::kLobbySeatsPastDrawn)) {
            continue;
        }
        const lobby::LocalSeatNow &local = lobby::LocalSeat(s);
        if (!g_screen.in_game && (local.stage == lobby::LocalStage::kAsks ||
                                  (local.stage == lobby::LocalStage::kChooses && seat.state == SeatState::kChoosing))) {
            seat_y += DrawCard(s, local, seat_y);
            continue;
        }
        const PlayerNo            player = *PlayerNo::FromNumber(s);
        shown.seat[s - 1] = B(ui::CostumeBar(kBarX, seat_y, kBarW, kSeatH, ui::Lit::kOwn));
        char number[4];
        std::snprintf(number, sizeof number, "%d", s);
        ui::Text(kTextX, seat_y + 3.0f, number, seat.state == SeatState::kOpen ? ui::kWhite : PlayerColour(player), ui::TextSize::Name);
        const char *state = seat.state == SeatState::kOpen ? "Open" : seat.state == SeatState::kReady ? "Ready" : "Choosing";
        std::snprintf(shown.seat_words[s - 1], sizeof shown.seat_words[s - 1], "%s %s %s", seat.name.c_str(),
                      seat.hero >= 0 ? HeroName(seat.hero) : "-", state);
        float      x = kTextX + 14.0f; // each word after the one before; a player with no name or no hero yet has none
        const auto word = [&](const char *text, PlayerRgb colour) {
            const ui::Box box = ui::Text(x, seat_y + 3.0f, text, colour, ui::TextSize::Name);
            x = box.drawn() ? box.x + box.w + 8.0f : x;
            return box;
        };
        if (seat.state != SeatState::kOpen) {
            word(seat.name.c_str(), PlayerColour(player));
            word(seat.hero >= 0 ? HeroName(seat.hero) : "", ui::kWhite);
        }
        shown.state[s - 1] = B(word(state, seat.state == SeatState::kOpen ? ui::kWhite : ui::kDimWords));
        seat_y += kSeatStep;
    }
    // the place plate's line, the window, the pointer
    const lobby::HostNow &host = lobby::Host();
    std::string           plate;
    if (now.role == lobby::RoomRole::kHost) {
        const std::string &code = host.code.empty() ? lobby::Internet().own_code : host.code; // (in play the hosting is the link's)
        plate = "Hosting   Code " + (code.empty() ? std::string("-") : code);
    } else if (const session::LobbySeat *first = SeatOf(1); first != nullptr && !first->name.empty()) {
        plate = "Joined " + first->name + "'s game";
    }
    std::snprintf(shown.plate, sizeof shown.plate, "%s", plate.c_str());
    shown.plate_box = B(ui::Text(kPlateX, kPlateY, shown.plate, ui::kWhite, ui::TextSize::Words));
    if (ConnectionOffered()) {
        std::snprintf(shown.header, sizeof shown.header, "%s", ConnectionHeader().c_str());
        const float w = ui::TextWidth(shown.header, ui::TextSize::Words);
        shown.header_box = B(ui::Text(std::min(kPlateX, kHeaderRight - w), kHeaderY, shown.header, ui::kWhite, ui::TextSize::Words));
    }
    const std::string words = ConnectionWords(Words());
    std::snprintf(shown.window_words, sizeof shown.window_words, "%s", words.c_str());
    shown.window = B(ui::MessageWindow(shown.window_words, static_cast<int>(at.window_y)));
    ui::CostumeCursor(kBarX - 38.0f, kFirstY + at.bar + at.middle + static_cast<float>(row) * at.step);
    shown.row = row;
}

namespace {

// LOCAL, lifetime: process (each game menu of this copy leaves it off the row: its Circle and its close). The Multiplayer row:
// whether the cursor is on it, the x the bottom row rests at (it slides out while chosen), what the last frame drew.
struct MenuRow {
    bool         on = false;
    float        rest_x = 0.0f;
    bool         rest_known = false;
    int          help = 0; // the help line it put in the menu's help window: kHelpShut, kHelpLit, or 0 (the game's own)
    MenuRowShown shown;
};
MenuRow g_row;

// The row's help line, in the menu's help window as the game puts a row's (the owner, 12-09, SD 123 (ii)): dim, the game's own line
// for a shut row (allmenu.mes message 30, "???"); lit, these words.
constexpr int  kHelpShut = 30;
constexpr int  kHelpLit = 1;
constexpr char kHelpWords[] = "Host a game or join\na friend's game.";

// The menu's row picture: a row's form (its icon, by the mode it opens) and the part its words are drawn from.
CMenuPosDataForm *RowForm(const CMenuInter &inter, int index) {
    if (MenuPosData == nullptr || inter.mode_list == nullptr || index < 0 || index >= inter.select_num) {
        return nullptr;
    }
    return MenuPosData->GetFormInfo(dc2::menu::MainIconName(inter.mode_list[index]).data());
}
const MENUFORMPARTS_TYPE *WordsPart(const CMenuPosDataForm &form) {
    for (int i = 0; i < form.parts_num && form.parts != nullptr; ++i) {
        if (form.parts[i].name != nullptr && std::strcmp(form.parts[i].name, "mi0") == 0) {
            return &form.parts[i];
        }
    }
    return form.parts_num > 0 ? form.parts : nullptr;
}

// Where the row is: a row step below the menu's bottom row (the step between its last two), at the x the bottom row rests at.
struct RowPlace {
    float x = 0.0f, y = 0.0f;
    float pen_x = 0.0f, base_y = 0.0f;
    int   alpha = 0;
    bool  known = false;
};
RowPlace PlaceOf(const CMenuInter &inter) {
    const int               last = inter.select_num - 1;
    const CMenuPosDataForm *bottom = RowForm(inter, last);
    const CMenuPosDataForm *above = RowForm(inter, last - 1);
    if (bottom == nullptr || above == nullptr) {
        return {};
    }
    const bool bottom_chosen = inter.select_no == last && !g_row.on;
    if (!bottom_chosen || !g_row.rest_known) {
        g_row.rest_x = bottom_chosen ? g_row.rest_x : bottom->x;
        g_row.rest_known = g_row.rest_known || !bottom_chosen;
    }
    RowPlace place;
    place.x = bottom_chosen ? g_row.rest_x : bottom->x;
    place.y = bottom->y + (bottom->y - above->y);
    const dc2::text::MenuLabelGeometry geometry = dc2::text::MenuLabelGeometryOf(dc2::text::MenuLettering::Words);
    const MENUFORMPARTS_TYPE          *part = WordsPart(*bottom);
    place.pen_x = place.x + (part != nullptr ? part->x : 0.0f) + geometry.start;
    place.base_y = place.y + (part != nullptr ? part->y : 0.0f) + geometry.baseline;
    place.alpha = bottom->rgba[3];
    place.known = true;
    return place;
}

bool RowOpens() {
    const lobby::RoomNow &now = RoomOf();
    return now.role != lobby::RoomRole::kNone && now.begun;
}

// Cross on the row: the lobby, as a page of the menu (the menu's own way into a page: the page's init on the page stack, the
// background read of the row the cursor passed left off, then the menu's next mode; MenuMainDraw turns to it).
void OpenLobbyPage(CMenuInter &inter, mgCMemory &page_stack) {
    BreakReadBG();
    page_stack.stClearUsed();
    page_stack.stSetLocked(false);
    page_stack.Align64();
    inter.next_mode = -1;
    if (MenuCommonInfo->cursor_form != nullptr) {
        MenuCommonInfo->cursor_form->draw_flag = false;
    }
    g_screen.in_game = true;
    LobbyScreenNext();
    MenuCostumeInit(&page_stack, &MenuCommonInfo->tex_block[3], 0);
    MenuCommonInfo->next_mode = MENU_MODE_COSTUME;
    LobbyScreenOpened();
    lobby::SessionLine("the menu's lobby page opened");
    g_row.on = false;
    ui::Sound(ui::Se::Window); // as the menu opens a page (CMenuInter::PushOk)
}

} // namespace

void MenuRowKey(CMenuInter *inter, int *select_key, int *push, mgCMemory *page_stack) {
    if (inter == nullptr || select_key == nullptr || push == nullptr || page_stack == nullptr || inter->select_num < 2) {
        return;
    }
    if (inter->step != MENU_INTER_STEP_SELECT) {
        g_row.on = g_row.on && inter->step == MENU_INTER_STEP_MESSAGE;
        return;
    }
    const int  last = inter->select_num - 1;
    const bool up = (*select_key & MENU_SELECT_KEY_UP) != 0, down = (*select_key & MENU_SELECT_KEY_DOWN) != 0;
    if (!g_row.on) {
        if (down && !up && inter->select_no == last && !SwitchOn(TestSwitch::kMenuRowWraps)) { // Down from the bottom row: ours (the game's would wrap to its top)
            g_row.on = true;
            *select_key = 0;
            ui::Sound(ui::Se::Cursor);
        }
        return;
    }
    inter->select_no = last; // parked for the game's own check, which our keys leave still (the place seam takes it off)
    *select_key = 0;
    if (up != down) { // Up: the bottom row; Down: the top (the game's wrap, its cursor jumping as it jumps a wrap)
        g_row.on = false;
        inter->select_no = up ? last : 0;
        inter->cursor_jump = down;
        inter->help_update = true;
        ui::Sound(ui::Se::Cursor);
        return;
    }
    if (*push & (MENU_PUSH_BUTTON_DECIDE | MENU_PUSH_BUTTON_TRIANGLE | MENU_PUSH_BUTTON_SQUARE)) {
        *push = 0;
        if (RowOpens()) {
            OpenLobbyPage(*inter, *page_stack);
        } else {
            ui::Sound(ui::Se::Cancel); // as the game answers a shut row (CMenuInter::PushOk)
        }
    } else if (*push & MENU_PUSH_BUTTON_CANCEL) {
        g_row.on = false; // the game's own close
    }
}

void MenuRowPlace(CMenuInter *inter) {
    if (inter == nullptr || !g_row.on) {
        g_row.help = 0; // off the row: the game's help_update (set by our Up and Down) puts its own line back
        return;
    }
    inter->select_no = -1; // no game row chosen: its icons rest, its cursor and help stay off them
    const int help = RowOpens() ? kHelpLit : kHelpShut;
    if (g_row.help != help) {
        if (help == kHelpLit) {
            ui::MenuHelp(kHelpWords);
        } else {
            ui::MenuHelp(kHelpShut);
        }
        g_row.help = help;
    }
    const RowPlace place = PlaceOf(*inter);
    if (place.known && MenuCommonInfo != nullptr) {
        int pos[2] = {static_cast<int>(place.x - 42.0f), static_cast<int>(place.y)}; // where the game puts it by a row's icon
        MenuCommonInfo->MenuPosStep(pos, nullptr);
    }
}

void MenuRowDraw(CMenuInter *inter) {
    MenuRowShown &shown = g_row.shown;
    if (inter == nullptr) {
        return;
    }
    const RowPlace place = PlaceOf(*inter);
    if (!place.known) {
        return;
    }
    ++shown.frames;
    shown.on = g_row.on;
    shown.lit = RowOpens();
    shown.help = g_row.help;
    std::snprintf(shown.help_window, sizeof shown.help_window, "%s", ui::MenuHelpNow().c_str());
    shown.word = B(ui::MenuRowWords(place.pen_x, place.base_y, "Multiplayer", !shown.lit, place.alpha));
    const CMenuPosDataForm *bottom = RowForm(*inter, inter->select_num - 1);
    shown.bottom = bottom != nullptr ? SettingsBox{bottom->x, bottom->y, 0.0f, 0.0f} : SettingsBox{};
}

// The game's menu ended (CoopSeamMenuExit: MenuMainExit, every end of the menu: its own close, or from outside, an event or a
// world move that ends a player's own menu, menu.cpp CoopSeamDngMenuEnded and CoopSeamTownMenuOver). The lobby page and the
// Multiplayer row are the menu's: they end with it, however it ends. The page kept its marks past a menu ended under it, so
// the next Select Costume screen the game opened (the title's New Game) was taken as the lobby page (DC1 DCO-515: the screen
// closes itself as soon as the menu under it stops running it; DCO2-NEW-coop-s7-own-menu-outside). The game's own exit frees
// the page's screen and its model; only co-op's marks go here. The title's lobby is no page of a game menu: left alone.
void MenuPagesEnded() {
    if (g_screen.in_game) {
        g_screen.code_wanted = g_screen.code_open = false;
        CodeEntryOpened(false);
        if (g_screen.open) {
            lobby::SessionLine("the menu's lobby page closed (the menu ended)");
        }
        g_screen.open = false;
        g_screen.ending = false;
        g_screen.in_game = false;
    }
    g_row.on = false;
    g_row.help = 0;
    g_row.rest_known = false;
}

void LobbyCostumeLast(int &mode, int &phase, int &chara) {
    const ui::CostumeState last = ui::CostumeLast();
    mode = last.mode, phase = last.phase, chara = last.chara;
}

// A page of the menu at its end (CoopSeamMenuPageEnd). The lobby's screen and the friend's code entry are two pages of one menu: the
// screen faded out for the entry turns to it, and the entry's end, answered or left, turns back to the screen as it was (its
// seat, its picks, its Ready). In play neither is one of the pages the game takes back to its top menu (MenuMainKey), so an
// end let through would close the player's menu. `menu`, `page`: where the title's menu and the game menu keep a page.
int MenuPageTurn(int result, mgCMemory *menu, mgCMemory *page) {
    CMenuKeyFunc &common = *MenuCommonInfo;
    CodeEntryForm(common.now_mode == MENU_MODE_NAME_REGIST ? NameRegiMenuPtr : nullptr);
    if (result != 1 || !(g_screen.code_wanted || g_screen.code_open)) {
        return result;
    }
    mgCMemory *stack = g_screen.in_game ? page : menu;
    int       *blocks = &common.tex_block[g_screen.in_game ? 3 : 0];
    if (g_screen.code_wanted && common.now_mode == MENU_MODE_COSTUME) {
        g_screen.code_wanted = false;
        g_screen.code_open = true;
        g_screen.code_typed.reset();
        char              keyword[sizeof Nameregi_Target.keyword], topic[64];
        const std::string last = lobby::LastFriendCode();
        std::snprintf(keyword, sizeof keyword, "%s", last.c_str());
        std::snprintf(topic, sizeof topic, "%s", kFriendPrompt);
        SetEventKeyword(keyword, topic, last.empty() ? 0 : 1);
        Nameregi_Target.target = NAMEREGI_TARGET_KEYWORD; // (as MenuInitCore opens the entry an event asks for)
        NameRegistInit(stack, blocks, common.open_type);
        CodeEntryOpened(true);
        common.now_mode = MENU_MODE_NAME_REGIST;
        lobby::SessionLine(std::string("the friend's code entry opened") + (last.empty() ? "" : " (the last one taken)"));
        return 0;
    }
    if (g_screen.code_open && common.now_mode == MENU_MODE_NAME_REGIST) {
        g_screen.code_open = false;
        CodeEntryOpened(false);
        MenuCostumeInit(stack, blocks, 0);
        common.now_mode = MENU_MODE_COSTUME;
        g_screen.open = true;
        g_screen.ending = false;
        g_screen.loaded = 0; // (the screen loads Maximilian)
        lobby::SessionLine(g_screen.code_typed ? "the friend's code entry answered" : "the friend's code entry left");
        if (g_screen.code_typed) {
            FriendCodeGiven(*g_screen.code_typed);
        }
        return 0;
    }
    return result;
}

bool FriendCodeEntered(const char *text) {
    if (!g_screen.code_open || text == nullptr) {
        return false;
    }
    g_screen.code_typed = text;
    return true;
}

long LobbyInGameCircles() {
    return g_screen.in_game_circles;
}

const MenuRowShown &MenuRowShownNow() {
    return g_row.shown;
}

} // namespace coop

void CoopSeamMenuPageEnd(int *result, mgCMemory *menu, mgCMemory *page) {
    *result = coop::MenuPageTurn(*result, menu, page);
}

void CoopSeamMenuRowKey(CMenuInter *inter, int *select_key, int *push, mgCMemory *page_stack) {
    coop::MenuRowKey(inter, select_key, push, page_stack);
}

void CoopSeamMenuRowPlace(CMenuInter *inter) {
    coop::MenuRowPlace(inter);
}

void CoopSeamMenuRowDraw(CMenuInter *inter) {
    coop::MenuRowDraw(inter);
}

int CoopSeamCostumeKey(CMenuCostumeSel *screen, short *load_phase) {
    return coop::LobbyScreenKey(screen, load_phase);
}
