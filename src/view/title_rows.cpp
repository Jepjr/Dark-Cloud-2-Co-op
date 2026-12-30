// title_rows.cpp: the title's Multiplayer rows (s7-lobby; mockup 6 frames 01-04, approved by the owner at SD 119; DC1 FEATURES.md
// "Connecting", title_mpmenu.cpp). Jep, 2026-12-09. Each copy's own (LOCAL): nothing here is the step's.
//   Top          New Game, Continue, Multiplayer, Extras, Options: the game's four rows as the game has them, Multiplayer
//                ours under Continue (Extras and Options a place down)
//   Multiplayer  Host New Game, Host Continue, Join, Back
//   Join         IP address, Code, Steam, Back
//   Steam        the Steam friends hosting, three to a page (Left and Right turn it), Back (s7-steam-join; mockup 9 frames 01-06,
//                DC1 FriendsLook): the pointer stays on its friend as the list changes, on Back once that friend is gone; a friend on
//                another build is dim and refused; Cross asks as any join by a code, once Steam gave the friend's (lobby steam.hpp)
// A line of help stands in the game's window under the rows where Steam has something to say (frames 01-03, 05, 06).
// Circle backs out a level at every level (on the top level the game's own: to PUSH START). The game's rows stay the game's:
// on a frame with no Up or Down the game's own lines choose them, with its select on the row our cursor is on (its sound, its
// fade, its menu). IP address and Code open the game's name entry screen (the keyword entry an event opens: SetEventKeyword
// with our prompt, through the title's own way into its menu, as Options opens it); the text typed (CoopSeamNameEntered)
// starts the joiner's ask (lobby AskJoin), whose stage the game's message window shows over the rows until Circle (or Cross
// once it is answered) closes it: a refusal in its plain words; and, back from a lobby the host ended (its closed word, its
// copy gone: lobby JoinOver), why (s7-lobby-leave).
// Drawn into TitleModeDraw's own sprite batch: the game's rows as the atlas's cells, ours on the port's blank plate in its
// title lettering (ui_native TitlePlate*), at the game's place and spacing (its first row at 0x64, 0x3A apart).
// A title with the hard disk row (TitleHDDCheckFlag: never on a PC) is the game's own, untouched.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/lobby/host.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/profiles.hpp"
#include "coop/lobby/room.hpp"
#include "coop/players/loan.hpp"
#include "coop/lobby/steam.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"

namespace coop {
namespace {

// CONST. The rows of each level: a game row (its TITLE_MENU_* and its plate) or ours (words).
enum class Act { kGame, kMultiplayer, kHostNew, kHostContinue, kJoin, kJoinAddress, kJoinCode, kJoinSteam, kFriend, kBack };
struct Row {
    Act               act;
    const char       *words;    // ours
    int               game;     // the game's TITLE_MENU_* (kGame)
    ui::TitleGameRow  plate;    // (kGame)
    std::size_t       friend_at = 0; // (kFriend: which of lobby Steam's list)
};
constexpr Row kTop[] = {
    {Act::kGame, nullptr, TITLE_MENU_NEW_GAME, ui::TitleGameRow::kNewGame},
    {Act::kGame, nullptr, TITLE_MENU_CONTINUE, ui::TitleGameRow::kContinue},
    {Act::kMultiplayer, "Multiplayer", -1, {}},
    {Act::kGame, nullptr, TITLE_MENU_OMAKE, ui::TitleGameRow::kExtras},
    {Act::kGame, nullptr, TITLE_MENU_OPTION, ui::TitleGameRow::kOptions},
};
constexpr Row kMultiplayer[] = {
    {Act::kHostNew, "Host New Game", -1, {}},
    {Act::kHostContinue, "Host Continue", -1, {}},
    {Act::kJoin, "Join", -1, {}},
    {Act::kBack, "Back", -1, {}},
};
constexpr Row kJoinRows[] = {
    {Act::kJoinAddress, "IP address", -1, {}},
    {Act::kJoinCode, "Code", -1, {}},
    {Act::kJoinSteam, "Steam", -1, {}},
    {Act::kBack, "Back", -1, {}},
};
struct Rows {
    const Row *row;
    int        count;
};
constexpr Row  kFriendRow = {Act::kFriend, nullptr, -1, {}};
constexpr int  kFriendsPage = 3; // (DC1's)
constexpr Rows kLevels[] = {
    {kTop, static_cast<int>(std::size(kTop))},
    {kMultiplayer, static_cast<int>(std::size(kMultiplayer))},
    {kJoinRows, static_cast<int>(std::size(kJoinRows))},
};
// CONST. The game's own plates: the first row's top, the step between rows (TitleModeDraw), its menu's full alpha, and where
// the message window's top sits (over the rows' middle; the line of help's: under them).
constexpr int   kFirstY = 0x64, kStepY = 0x3A, kWindowY = 0xA0, kHelpY = 323;
constexpr float kFullAlpha = 128.0f;
// CONST. The name entry screen's prompts (its message window: mockup 6 frames 04, 07b).
constexpr char kCodePrompt[] = "Enter the host's code.";
constexpr char kAddressPrompt[] = "Enter the host's address.";
constexpr char kProfilePrompt[] = "Enter your profile's name.";

// What a name entry is for: Join's two rows, or the lobby's profile (a new profile's name).
enum class Entry { kAddress, kCode, kProfile };

// LOCAL, lifetime: process. Where this copy's title rows stand: the level and our cursor, the game's select as we last set it
// (a change by the game: its title return, its start), whether the game's menu was full (a fall below: the menu came back
// from PUSH START, a new entry at the top), Join's name entry, and what the last frames showed (TitleRowsShown).
struct TitleRows {
    TitleLevel                     level = TitleLevel::kTop;
    int                            row = 0;
    int                            written = -1;
    bool                           full_seen = false;
    std::optional<Entry>           entry;      // a name entry asked: the title opens it as its next menu
    bool                           entry_open = false;
    std::optional<std::string>     typed;      // the text the entry gave (none: cancelled)
    bool                           window = false;
    std::string                    pane_asked; // the first pane's game this pane last asked to join, as typed (JoinFirstPane)
    std::optional<std::string>     typed_choice;   // a test's word for the text typed on Join (SetJoinTypedChoice)
    std::optional<std::string>     profile_choice; // ... for a new profile's name (SetProfileTypedChoice)
    std::string                    profile;        // the last profile name typed (the entry starts from it)
    bool                           continue_load = false; // Host Continue: the game's load screen is open for the host's lobby
    std::optional<std::array<int, sizeof MenuArg.result / sizeof MenuArg.result[0]>> loaded; // ... and the save it loaded: the load's result, held
    std::optional<int>             lobby_world; // a lobby was opened in the open room: the game's record is its world (a New Game's param 0: the extra costumes)
    std::vector<SteamFriend>       friends;  // Join > Steam's list, as last looked at
    std::array<Row, kFriendsPage + 1> friend_rows{}; // ... its rows: a page of them, then Back
    int                            friend_count = 0;
    int                            page = 0;
    TitleShown                     shown;
};
TitleRows g_title;

Rows Level() {
    if (g_title.level == TitleLevel::kFriends) {
        return {g_title.friend_rows.data(), g_title.friend_count};
    }
    return kLevels[static_cast<int>(g_title.level)];
}

int FriendPages() {
    return std::max(1, (static_cast<int>(g_title.friends.size()) + kFriendsPage - 1) / kFriendsPage);
}

// The page's rows made anew.
void FriendRows() {
    TitleRows &t = g_title;
    t.page = std::clamp(t.page, 0, FriendPages() - 1);
    t.friend_count = 0;
    for (std::size_t i = static_cast<std::size_t>(t.page * kFriendsPage); i < t.friends.size() && t.friend_count < kFriendsPage; ++i) {
        Row &row = t.friend_rows[static_cast<std::size_t>(t.friend_count++)];
        row = kFriendRow;
        row.friend_at = i;
    }
    t.friend_rows[static_cast<std::size_t>(t.friend_count++)] = kMultiplayer[std::size(kMultiplayer) - 1];
}

// The friend a row is, nothing for any other row.
const SteamFriend *FriendOf(const Row &row) {
    return row.act == Act::kFriend && row.friend_at < g_title.friends.size() ? &g_title.friends[row.friend_at] : nullptr;
}

// Join > Steam's list as Steam has it now (DC1 FriendsLook): the pointer on the same friend's game, on Back when it was there or
// that game is gone.
void FriendsLook() {
    TitleRows &t = g_title;
    if (t.friends == lobby::Steam().friends) {
        return;
    }
    const SteamFriend *on = FriendOf(t.friend_rows[static_cast<std::size_t>(t.row)]);
    const std::uint64_t was = on != nullptr ? on->lobby : 0;
    t.friends = lobby::Steam().friends;
    const auto still = std::find_if(t.friends.begin(), t.friends.end(), [&](const SteamFriend &f) { return was != 0 && f.lobby == was; });
    const int  at = static_cast<int>(still - t.friends.begin());
    if (still != t.friends.end()) {
        t.page = at / kFriendsPage;
    }
    FriendRows();
    t.row = still != t.friends.end() ? at % kFriendsPage : t.friend_count - 1;
}

// The line of help under the rows, "" for none (DC1 RowHint).
std::string HelpWords() {
    const SteamDoorNow &steam = lobby::Steam();
    const Row          &on = Level().row[g_title.row];
    if (g_title.level == TitleLevel::kJoin) {
        return on.act == Act::kJoinSteam && !steam.set_up ? "Steam is not set up.\nRun Set up Steam.bat in the launcher folder." : "";
    }
    if (g_title.level != TitleLevel::kFriends) {
        return "";
    }
    if (!steam.set_up) {
        return "Steam is not set up.\nRun Set up Steam.bat in the launcher folder.";
    }
    if (!steam.running) {
        return "Steam is not running.\nOpen Steam and sign in: the list fills then.";
    }
    if (steam.failed) {
        return "Steam couldn't start.";
    }
    const std::string page = FriendPages() > 1 ? "Page " + std::to_string(g_title.page + 1) + " of " + std::to_string(FriendPages()) + "." : "";
    if (const SteamFriend *f = FriendOf(on)) {
        return f->build_differs ? f->name + " runs another build of\nDark Cloud 2 Co-op."
                              : (f->invited ? f->name + " invited you: join their game." : "Join " + f->name + "'s game.") + (page.empty() ? "" : "\n" + page);
    }
    return !steam.listed           ? "Looking for Steam friends hosting..."
           : g_title.friends.empty() ? "No Steam friend is hosting yet.\nThe list looks again every few seconds."
                                     : page;
}

int TopRowOfGame(int select) {
    for (int r = 0; r < static_cast<int>(std::size(kTop)); ++r) {
        if (kTop[r].act == Act::kGame && kTop[r].game == select) {
            return r;
        }
    }
    return 0;
}

void Enter(TitleLevel level, int row) {
    g_title.level = level;
    g_title.row = row;
}

int RowOf(const Row *rows, int count, Act act) {
    for (int r = 0; r < count; ++r) {
        if (rows[r].act == act) {
            return r;
        }
    }
    return 0;
}

// Back, or Circle: a level up, on the row that led here.
void LevelUp() {
    switch (g_title.level) {
        case TitleLevel::kFriends:
            Enter(TitleLevel::kJoin, RowOf(kJoinRows, static_cast<int>(std::size(kJoinRows)), Act::kJoinSteam));
            return;
        case TitleLevel::kJoin:
            Enter(TitleLevel::kMultiplayer, RowOf(kMultiplayer, static_cast<int>(std::size(kMultiplayer)), Act::kJoin));
            return;
        case TitleLevel::kMultiplayer:
        case TitleLevel::kTop:
            Enter(TitleLevel::kTop, RowOf(kTop, static_cast<int>(std::size(kTop)), Act::kMultiplayer));
            return;
    }
}

// The window's frame: the ask, once the name entry gave its text. The host's Hello the same: link opens the joiner's room on
// that verdict, and the lobby opens on the first room the host says with a seat for this copy (the joiner names its profile
// in the lobby, its New profile row); a room with no seat ends the room and the window says why (lobby NoSeatWords: the
// game is full), the lobby never opened (DC1 coop_lobby_messages.ipp: the first table opens the guest's lobby, none with no seat).
bool WindowKey(int push) {
    const lobby::JoinNow &join = lobby::Join();
    if (join.stage == lobby::JoinStage::kNone) {
        g_title.window = false;
        return false;
    }
    const bool seated = join.stage == lobby::JoinStage::kSame && lobby::Room().role == lobby::RoomRole::kJoiner && lobby::Room().room.yours != 0;
    if (seated) { // the lobby: the host's room seats this copy
        g_title.window = false;
        LobbyScreenNext();
        return false;
    }
    const bool asking = join.stage == lobby::JoinStage::kFinding || join.stage == lobby::JoinStage::kAsking || join.stage == lobby::JoinStage::kSame; // (kSame: its room not heard yet)
    if ((push & MENU_PUSH_BUTTON_CANCEL) || (!asking && (push & MENU_PUSH_BUTTON_DECIDE))) {
        ui::Sound(asking ? ui::Se::Refused : ui::Se::Decide);
        lobby::EndJoin();
        if (lobby::Room().role == lobby::RoomRole::kJoiner) {
            lobby::RoomEnd(); // (out before the host's room was heard: link's joiner side ends with it)
        }
        g_title.window = false;
    }
    return true;
}

} // namespace

const TitleShown &TitleRowsShown() {
    return g_title.shown;
}

void SetJoinTypedChoice(std::optional<std::string> text) {
    g_title.typed_choice = std::move(text);
}

void SetProfileTypedChoice(std::optional<std::string> text) {
    g_title.profile_choice = std::move(text);
}

} // namespace coop

using namespace coop;

namespace {

// The game's own choice made on this frame, its select on `row`: as if the decide button were pushed (the title's way into
// its menus: Options' to a name entry, New Game's to its Select Costume screen as the lobby).
int Choose(short *select, int *push, int row) {
    *select = static_cast<short>(row);
    *push |= MENU_PUSH_BUTTON_DECIDE;
    g_title.written = *select;
    return 0;
}

// Back from the lobby's New profile name entry: a name that fits is this copy's new profile; the lobby opens again either way.
void ProfileEntered(const std::optional<std::string> &typed) {
    if (typed && session::NameFits(*typed)) {
        g_title.profile = *typed;
        session::LobbySay say = lobby::Room().mine;
        say.profile = *typed;
        say.new_profile = true;
        say.ready = false;
        lobby::SetMine(say);
    } else if (typed) {
        ui::Sound(ui::Se::Refused);
    }
    if (lobby::Room().role != lobby::RoomRole::kNone) {
        LobbyScreenNext();
    }
}

// A split screen's pane past the first (DC1: a second player on this PC joins by its card): the first pane's player is in a
// game, hosted here or joined elsewhere, so this one, at the title's rows, asks to join the same, once each time, its stages in the
// window as its player's own ask has them (a game with no seat left says so there: lobby NoSeatWords).
void JoinFirstPane(TitleRows &t) {
    const split::Pane &pane = split::ThisPane();
    // (a player's own window, opened from the lobby of this PC's host: it joins that lobby, once; DC1 NetplayLocalSpawnWindowPc)
    if (const char *own = std::getenv("DC2_LOCAL_WINDOW"); own != nullptr && pane.ring == nullptr && t.pane_asked != own) {
        t.pane_asked = own;
        lobby::AskJoin(std::getenv("DC2_LOCAL_CODE") != nullptr ? session::JoinBy::kCode : session::JoinBy::kAddress, own, false);
        t.window = true;
        ui::Sound(ui::Se::Window);
        return;
    }
    if (pane.ring == nullptr || split::IsFirstPane()) {
        return;
    }
    split::Ring::Game game;
    if (!pane.ring->ReadGame(game)) {
        return; // (being said: the next frame)
    }
    // (this pane's own ask, not answered yet, gives way to the first pane's next game: one by a code is asked for ever)
    const lobby::JoinNow &join = lobby::Join();
    const bool            gives_way = join.stage == lobby::JoinStage::kAsking && !join.keep && !join.steam;
    if (game.typed != t.pane_asked && (game.typed.empty() || gives_way || (!t.window && !t.entry && join.stage == lobby::JoinStage::kNone))) {
        t.pane_asked = game.typed;
        if (!game.typed.empty()) {
            lobby::AskJoin(game.by_code ? session::JoinBy::kCode : session::JoinBy::kAddress, game.typed, false);
            t.window = true;
            ui::Sound(ui::Se::Window);
        }
    }
}

} // namespace

int CoopSeamTitleMenuKey(short *select, int *push_at, int start, float menu_alpha, int hdd_row) {
    TitleRows &t = g_title;
    if (hdd_row != 0 || select == nullptr || push_at == nullptr) {
        return 0;
    }
    const int push = *push_at;
    if (lobby::Room().role == lobby::RoomRole::kNone) {
        t.lobby_world.reset();
    }
    if (menu_alpha < kFullAlpha && t.full_seen && !t.entry_open) { // the menu came back from PUSH START: a new entry, at the top
        t.full_seen = false;
        Enter(TitleLevel::kTop, TopRowOfGame(*select));
        t.written = *select;
    }
    t.full_seen = t.full_seen || menu_alpha >= kFullAlpha;
    if (t.entry_open) { // back from a name entry (the title's return): Join's text starts the ask; a profile's opens the lobby
        t.entry_open = false;
        CodeEntryOpened(false);
        t.shown.entry = 0;
        t.shown.entry_start[0] = 0;
        if (t.entry == Entry::kProfile) {
            ProfileEntered(t.typed);
        } else if (t.typed && t.entry) {
            lobby::AskJoin(*t.entry == Entry::kCode ? session::JoinBy::kCode : session::JoinBy::kAddress, *t.typed);
            t.window = true;
            ui::Sound(ui::Se::Window);
        }
        t.entry.reset();
        t.typed.reset();
        t.written = *select;
        return 1;
    }
    JoinFirstPane(t);
    if (const lobby::JoinStage stage = lobby::Join().stage; !t.window && (stage == lobby::JoinStage::kOver || stage == lobby::JoinStage::kGivenUp)) {
        // (the host's lobby ended for this copy, or its join did before it was in: why, over the rows)
        t.window = true;
        ui::Sound(ui::Se::Window);
    }
    if (t.level == TitleLevel::kFriends) {
        lobby::SteamListSeen();
        FriendsLook();
        if (!t.window && lobby::Join().stage == lobby::JoinStage::kFinding) { // (an invite accepted in Steam: its join, in its window)
            t.window = true;
            ui::Sound(ui::Se::Window);
        }
    } else if (t.level == TitleLevel::kJoin) {
        lobby::SteamLookSeen();
    }
    if (t.window && WindowKey(push)) {
        return 1;
    }
    if (LobbyNameWanted()) { // the lobby's New profile: its name entry, then the lobby again
        t.entry = Entry::kProfile;
    }
    if (t.entry == Entry::kProfile) { // the profile's name entry, through Options' way into the title's menu
        return Choose(select, push_at, TITLE_MENU_OPTION);
    }
    if (LobbyScreenWanted()) { // the lobby: New Game's own Select Costume screen (Host Continue's, and one that opens again: through Continue's way in)
        return Choose(select, push_at, t.loaded || t.lobby_world ? TITLE_MENU_CONTINUE : TITLE_MENU_NEW_GAME);
    }
    if (t.loaded && lobby::Room().role == lobby::RoomRole::kNone) {
        t.loaded.reset(); // (out of the Host Continue lobby: its save is no longer held for it)
    }
    if (t.level == TitleLevel::kTop && *select != t.written) { // the game set its select (its start, its return)
        t.row = TopRowOfGame(*select);
        t.written = *select;
    }
    const Rows rows = Level();
    const Row &on = rows.row[t.row];
    const int   move = (GamePad__2.Down(PAD_DOWN) != 0 ? 1 : 0) - (GamePad__2.Down(PAD_UP) != 0 ? 1 : 0);
    if (GamePad__2.Down(PAD_DOWN) != 0 || GamePad__2.Down(PAD_UP) != 0) {
        const int to = std::clamp(t.row + move, 0, rows.count - 1);
        if (to != t.row) {
            t.row = to;
            ui::Sound(ui::Se::Cursor);
            if (rows.row[to].act == Act::kGame) {
                *select = static_cast<short>(rows.row[to].game);
                t.written = *select;
            }
        }
        return 1;
    }
    if (const int turn = (GamePad__2.Down(PAD_RIGHT) != 0 ? 1 : 0) - (GamePad__2.Down(PAD_LEFT) != 0 ? 1 : 0); t.level == TitleLevel::kFriends && turn != 0) {
        const int page = std::clamp(t.page + turn, 0, FriendPages() - 1);
        if (page != t.page) {
            t.page = page;
            FriendRows();
            t.row = std::min(t.row, t.friend_count - 1);
            ui::Sound(ui::Se::Cursor);
        }
        return 1;
    }
    const bool decide = (push & MENU_PUSH_BUTTON_DECIDE) != 0 || start != 0;
    if (on.act == Act::kGame) {
        return 0; // the game's own choice and cancel, its select on this row
    }
    if (push & MENU_PUSH_BUTTON_CANCEL) {
        if (t.level == TitleLevel::kTop) {
            return 0; // the game's own: to PUSH START
        }
        ui::Sound(ui::Se::Refused);
        LevelUp();
        return 1;
    }
    if (!decide) {
        return 1;
    }
    switch (on.act) {
        case Act::kMultiplayer:
            ui::Sound(ui::Se::Decide);
            Enter(TitleLevel::kMultiplayer, 0);
            lobby::MultiplayerOpened(); // (a host or a join comes next: this copy's scripts read while the player chooses)
            return 1;
        case Act::kJoin:
            ui::Sound(ui::Se::Decide);
            Enter(TitleLevel::kJoin, 0);
            return 1;
        case Act::kBack:
            ui::Sound(ui::Se::Refused);
            LevelUp();
            return 1;
        case Act::kJoinAddress:
        case Act::kJoinCode:
            // The name entry, through the title's own way into its menu (Options' fade and open; CoopSeamTitleMenuOpen names
            // the entry in place of the Options page): the game's lines run with its select on Options.
            t.entry = on.act == Act::kJoinCode ? Entry::kCode : Entry::kAddress;
            *select = TITLE_MENU_OPTION;
            t.written = *select;
            return 0;
        case Act::kHostContinue:
            // Host Continue: the game's own Continue first, its load screen (DC1 coop_lobby.hpp:5-7: the save is picked, then
            // the lobby opens: CoopSeamTitleMenuEnded).
            t.continue_load = true;
            t.loaded.reset();
            lobby::SessionLine("Host Continue: the load screen");
            return Choose(select, push_at, TITLE_MENU_CONTINUE);
        case Act::kHostNew:
            // Host: the lobby, seat 1 this copy's; its Profile row lists the profiles this save folder keeps (lobby profiles)
            ui::Sound(ui::Se::Decide);
            t.loaded.reset();
            lobby::HostStart(on.act == Act::kHostNew);
            lobby::RoomOpenHost("", lobby::ProfilesRead(), false); // (a new story)
            LobbyScreenNext();
            return 1;
        case Act::kJoinSteam:
            if (!lobby::Steam().set_up) {
                ui::Sound(ui::Se::Refused); // (the line of help says what to do: frame 05)
                return 1;
            }
            ui::Sound(ui::Se::Decide);
            t.friends.clear();
            t.page = 0;
            FriendRows();
            Enter(TitleLevel::kFriends, 0);
            lobby::SteamListSeen();
            return 1;
        case Act::kFriend: {
            const SteamFriend *f = FriendOf(on);
            if (f == nullptr || f->build_differs) {
                ui::Sound(ui::Se::Refused);
                return 1;
            }
            lobby::PickSteamFriend(f->lobby, f->name);
            t.window = true;
            ui::Sound(ui::Se::Window);
            return 1;
        }
        default:
            return 1;
    }
}

void coop::TitleRowsPlates(int x, int *row_num, int select, float menu_alpha, int omake_enabled, float *cursor_goal_y) {
    TitleRows &t = g_title;
    if (row_num == nullptr || *row_num != 4) { // (the hard disk row's title: the game's own)
        return;
    }
    (void) select;
    const Rows  rows = Level();
    TitleShown &shown = t.shown;
    ++shown.frames;
    shown.level = t.level;
    shown.row = t.row;
    shown.rows = rows.count;
    for (int r = 0; r < rows.count; ++r) {
        const Row  &row = rows.row[r];
        const float y = static_cast<float>(kFirstY + r * kStepY);
        const SteamFriend *f = FriendOf(row);
        const char *words = f != nullptr ? f->name.c_str() : row.words;
        const bool  dim = f != nullptr ? f->build_differs : row.act == Act::kGame && row.game == TITLE_MENU_OMAKE && omake_enabled == 0;
        const ui::Box box = row.act == Act::kGame ? ui::TitleGamePlate(static_cast<float>(x), y, row.plate, dim, menu_alpha)
                                                  : ui::TitleWordsPlate(static_cast<float>(x), y, words, dim, menu_alpha);
        if (r < kTitleRowsMost) {
            shown.plate[r] = {box.x, box.y, box.w, box.h};
            std::snprintf(shown.words[r], sizeof shown.words[r], "%s", words != nullptr ? words : "(game)");
            shown.dim[r] = dim;
        }
        if (r == t.row && cursor_goal_y != nullptr) {
            *cursor_goal_y = y;
        }
    }
    *row_num = 0; // the game's loop draws none
}

void CoopSeamTitleMenuDrawn() {
    TitleShown &shown = g_title.shown;
    shown.window = {};
    shown.window_words[0] = 0;
    if (!g_title.window) {
        const std::string help = g_title.entry || !g_title.full_seen ? std::string() : HelpWords();
        if (!help.empty()) {
            const ui::Box box = ui::MessageWindow(help.c_str(), kHelpY);
            shown.window = {box.x, box.y, box.w, box.h};
            std::snprintf(shown.window_words, sizeof shown.window_words, "%s", help.c_str());
        }
        return;
    }
    const lobby::JoinNow &join = lobby::Join();
    std::string           words = join.words;
    if (const std::string own = lobby::OwnCodeLine(); join.stage == lobby::JoinStage::kAsking && !join.steam && !own.empty()) {
        words += "\n" + own; // a join by code: this copy's own code, for a host behind a strict router (mockup 9 frames 20, 21)
    }
    const ui::Box         box = ui::MessageWindow(words.c_str(), kWindowY);
    shown.window = {box.x, box.y, box.w, box.h};
    std::snprintf(shown.window_words, sizeof shown.window_words, "%s", words.c_str());
}

void CoopSeamTitleMenuOpen() {
    TitleRows &t = g_title;
    if (MenuArg.open_type == MENU_OPEN_TITLE_SAVE && (t.loaded || t.lobby_world) && LobbyScreenWanted()) {
        // Host Continue's lobby, its save loaded, or a lobby back from a name entry, whose players' clothes are in the record: Continue's way into the title's menu opens the Select Costume screen in place
        // of the load screen (no New Game's InitSaveData: the record stands), as New Game opens it (its param 0: the extra
        // costumes, as the lobby first had them; a save's lobby has none)
        MenuArg.open_type = MENU_OPEN_COSTUME;
        MenuArg.param[0] = t.lobby_world.value_or(0);
    }
    if (MenuArg.open_type == MENU_OPEN_COSTUME) { // New Game's screen: the lobby, when the title chose it for the lobby
        if (LobbyScreenWanted()) {
            t.lobby_world = MenuArg.param[0];
        }
        LobbyScreenOpened();
        return;
    }
    if (!t.entry || t.entry_open) {
        return;
    }
    char keyword[sizeof Nameregi_Target.keyword]; // (SetEventKeyword copies both into the entry's own)
    char topic[64];
    const std::optional<std::string> &choice = *t.entry == Entry::kProfile ? t.profile_choice : t.typed_choice; // a test's word
    const std::string &last = choice                       ? *choice
                              : *t.entry == Entry::kProfile ? t.profile
                                                            : lobby::LastTyped(*t.entry == Entry::kCode ? session::JoinBy::kCode : session::JoinBy::kAddress);
    std::snprintf(keyword, sizeof keyword, "%s", last.c_str());
    std::snprintf(t.shown.entry_start, sizeof t.shown.entry_start, "%s", last.c_str());
    std::snprintf(topic, sizeof topic, "%s", *t.entry == Entry::kProfile ? kProfilePrompt : *t.entry == Entry::kCode ? kCodePrompt : kAddressPrompt);
    SetEventKeyword(keyword, topic, last.empty() ? 0 : 1);
    MenuArg.open_type = MENU_OPEN_NAME_REGIST;
    t.entry_open = true;
    CodeEntryOpened(*t.entry == Entry::kCode);
    t.shown.entry = *t.entry == Entry::kAddress ? 1 : *t.entry == Entry::kCode ? 2 : 3;
    t.typed.reset();
}

void CoopSeamNameEntered(const char *text) {
    if (FriendCodeEntered(text)) { // the lobby's friend's code entry (lobby_screen.cpp)
        return;
    }
    if (g_title.entry_open && text != nullptr) {
        const std::optional<std::string> &choice = g_title.entry == Entry::kProfile ? g_title.profile_choice : g_title.typed_choice;
        g_title.typed = choice ? *choice : std::string(text);
    }
}

void CoopSeamTitleMenuEnded() {
    TitleRows &t = g_title;
    if (!t.continue_load) {
        return;
    }
    t.continue_load = false;
    if (MenuArg.end_code != MENU_END_LOAD) {
        lobby::SessionLine("Host Continue: no save loaded");
        return; // (the load screen's Circle: the game's own return to the title, its Multiplayer rows)
    }
    // A save loaded for the host's lobby: its result held (the Select Costume screen's init clears it), the game's own return
    // to the title in place of its start (the title's config takes the loaded save's, as its menu's other ends do), and the
    // room opened: the title's next frame opens the lobby (CoopSeamTitleMenuKey, CoopSeamTitleMenuOpen).
    t.loaded.emplace();
    std::copy(std::begin(MenuArg.result), std::end(MenuArg.result), t.loaded->begin());
    MenuArg.end_code = MENU_END_NONE;
    lobby::SessionLine("Host Continue: a save loaded, the lobby");
    lobby::HostStart(false);
    lobby::RoomOpenHost("", lobby::ProfilesRead(), loan::MonicaMet()); // (the save loaded is the game's record now)
    LobbyScreenNext();
}

bool coop::ContinueLoaded() {
    return g_title.loaded.has_value();
}

void coop::ContinueBegin() {
    if (g_title.loaded) {
        std::copy(g_title.loaded->begin(), g_title.loaded->end(), std::begin(MenuArg.result));
        MenuArg.end_code = MENU_END_LOAD;
        g_title.loaded.reset();
    }
}
