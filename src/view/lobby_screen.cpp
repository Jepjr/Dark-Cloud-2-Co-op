// lobby_screen.cpp: the lobby, on the game's own Select Costume screen (s7-lobby; mockup 6 frames 05-08, approved by the owner at
// SD 119, question 2 (a)). Jep, 2026-12-09. The title opens it the game's own way, as New Game opens that screen (its key seam
// chooses New Game: title_rows.cpp), and the screen's two seams hand it here while it is the lobby (LobbyScreenOpen): its key
// step (CoopSeamCostumeKey) and its draw after its tiles (CoopSeamCostumeDraw, ui_native.cpp). The screen's own model, loader,
// tiles, bars and arrows are used; its three costume lines are not.
// Every player there has a card (the owner's layout, 12-28; mockups lobby-cards 05, lobby-status 01; DC1 coop_lobby_draw.ipp, coop_lobby_models):
// Profile with what they do beside it (Ready, Choosing), their number and name, Hero, and under them the hero they are on, the same on
// every copy, two cards on one hero too: in the dark while another seat has that hero. The row of cards is centred for however many there are; an empty seat has none.
// The hero stands in a frame, and beside it on the cards of the players who sit here are its boxes (mockup lobby-costumes: Hat, Clothes, Shoes; core
// may_play.hpp OutfitOf has whose they are). Up and Down go through Profile, Hero and the boxes; the chosen one is lit, with an outline in its player's colour, and on a
// box the camera goes near that part of the hero, the piece's name at the frame's foot.
// Rows: Profile (Left, Right: the room's profiles another seat does not hold, then New profile; Cross on New profile:
// the name entry screen, through the title, frame 07b) and Hero (Left, Right: each hero; Cross on one another seat has is
// refused, "<Hero> is <Name>'s."). Every hero's model is loaded as the screen opens (ui_native HeroModels*). Cross: ready; Circle: not
// ready, or out of the lobby when not ready. The host's Start, once every seated player is ready: the room says start (link),
// and once the link is open the screen ends as the game's own costume choice ends it (MENU_END_COSTUME): New Game begins on
// every copy. The place plate's line: the host's code, or whose game it is.
// Layout, the last row (s11-split-lobby; split-lobby 01 and 02, approved by the owner 12-21): for a player who shares a split screen's window
// alone, coming and going as a pane joins or leaves it; Left, Right: the window's layout (split\panes.hpp ChooseLayout), before the game
// and in it, under DC1's names. It stands between the models and the message window, which is lower with it; nothing else is moved.
// The host's Connection panel and its friend's code (connection.hpp; mockup 9): Triangle puts IP address and Steam in the place of
// the cards' rows, Select turns the screen to the name entry and back (MenuPageTurn), before the game and in it alike.
// The message window: the room's words; on the host, a seat's note for kNoteFrames first ("<Name> joined.", "<Name> left.",
// "<Name> lost connection.": DC1's Note; s7-lobby-leave).
// In the game (frame 09, answer (b); mockups/1228 1): the game menu's seventh row, Lobby, under its six (in the port's own lettering of
// the six: ui_native MenuRowWords), opens this screen as a page of the menu, as the menu opens its own pages (the page's init,
// then the menu's next mode); the game goes on for the others (menu.cpp: a menu is its player's own). There this player's own
// picks stand (they are the game's own trade, s8); Circle ends the page and the menu as a page's end does. A new player here
// sits down as before the game (Start on a controller nobody plays with: lobby local_seats.cpp), and once ready the page stays till
// their game plays. In a split screen it is the first pane's, across the window, whichever pane's player opens it, and every player
// there is held under it and works it (split window_lobby.hpp; DC1 DCO-308, DCO-625). The row is dim, its Cross refused as the game refuses a shut row, while
// this copy is in no begun room (hosting from a game already running is the join of a game in progress: Left).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/may_play.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/local_seats.hpp"
#include "coop/lobby/profiles.hpp"
#include "coop/lobby/room.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/roster.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/local_play.hpp"
#include "coop/split/window_lobby.hpp"
#include "coop/view/connection.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

using session::SeatState;

// CONST. The players' cards (the owner's own layout, 12-28 and 12-29; mockups lobby-cards 05, lobby-costumes): from one card's middle to the next, at most the
// mockup's 480 pixels of 1920; else kMaxPlayers of them share what the window shows. A card has one left and one right edge for everything in it: two rows
// (a tab over a bar), what its player does at the first tab's other end, the hero's frame with its boxes.
constexpr float kAspect = 0.8f; // a unit's height by its width on the screen
constexpr float kCardStep = 480.0f * 480.0f / 1080.0f * kAspect, kMiddleX = 256.0f, kCardMost = 156.0f, kCardGap = 8.0f;
constexpr float kPart = 0.6f, kArrow = 16.0f * kPart; // the arrows in a bar, of their size on the game's own screen
constexpr float kLineH = 16.0f, kFirstTab = 54.0f, kRowStep = 36.0f, kTabToBar = 17.0f, kTextDown = 1.5f, kTabW = 50.0f;
constexpr float kArrowIn = 5.0f, kArrowGap = 4.0f; // an arrow from its bar's end, and the words from it
constexpr float kPlateInset = 4.0f, kPlateGap = 5.0f; // the state's plate: its word's room at each end, its room to the tab (whose shadow is 4)
// The frame, its edge; the boxes in it, from its edge and from one to the next. The heroes' place: a hat stands 1/15 of it above its top and a toe 1/50
// below its foot (seen from near), so they stay in the frame.
constexpr float kFrameY = 126.5f, kFrameH = 221.5f, kEdge = 2.0f, kBoxIn = 6.0f, kBoxW = 46.0f, kBoxStep = kLineH + 5.0f;
constexpr float kModelTop = 142.8f, kModelFoot = 339.8f;
constexpr float kNear = 0.14f; // the camera, and the boxes as they open, go so much nearer a frame to where they are to be
constexpr float kHatHalf = 24.0f; // from the middle of a hero who stands whole to the side of the hat, with some room: the box beside it is clear of that
constexpr float kShut = 0.05f; // open less than this, the boxes are one in the first one's place, "Customize"
constexpr float kArrowWave = 0.05235988f; // (CMenuCostumeSel's cursor_wave a frame)
// The Connection panel's rows, in the place of the cards' own, and the Layout row, under the frames: a tab with its bar beside it, as wide as two cards.
constexpr float kPairW = kCardStep + kCardMost, kPairTabW = 72.0f, kPairGap = 4.0f, kPairH = 22.0f, kPanelY = 66.0f, kPanelStep = 32.0f, kLayoutY = 352.0f;
constexpr float kWindowY = 360.0f, kWindowYLayout = 381.0f; // the message window's top, and with the Layout row over it
constexpr float kPlateX = 330.0f, kPlateY = 12.0f;
constexpr float kHeaderY = 34.0f, kHeaderRight = 498.0f; // the header's second line, kept left of the screen's edge (mockup 9)
constexpr float kHeldLight = 0.45f, kEase = 0.2f; // the light a hero another seat has stands in (DC1's); what moves goes a fifth nearer a frame
constexpr char  kFriendPrompt[] = "Type or paste (Ctrl+V) your friend's code.";
constexpr int   kRows = 2; // Profile, Hero; then the hero's boxes, then Layout, a split screen's players' alone
constexpr int   kNoteFrames = 180; // frames a note stays in the window (DC1 coop_lobby_profiles.ipp Note's note_frames)

SettingsBox B(const ui::Box &box) {
    return {box.x, box.y, box.w, box.h};
}

const char *HeroName(int hero) {
    constexpr const char *kNames[Character::kHeroes] = {"Maximilian", "Monica"}; // (the mockup's; the game's message data: Left)
    if (hero >= 0 && hero < Character::kHeroes) {
        return kNames[hero];
    }
    const std::optional<Character> character = Character::FromNumber(hero);
    return character ? CharacterName(*character) : "-";
}

// Where a card's camera is: the point of the hero it looks at (shares of its height), how high the whole hero is, and where on the screen that point is,
// from the frame's middle.
struct CardCamera {
    ui::HeroAim at{0.0f, 0.5f};
    float       tall = 0.0f, down = 0.0f;
};

// A seat's card as it was last drawn: it glides to a new place as players come and go, and a new one appears in its own.
struct CardStands {
    bool  there = false;
    float middle = 0.0f;
    float light = 1.0f;    // its hero's
    int   hero = -1;       // the hero that stood in it
    CardCamera camera;     // (tall 0: not there yet)
    float open = 0.0f;     // how far open its boxes are, 0 to 1
    float aside = 0.0f;    // how far right of the frame's middle the hero stands
    int   box = -1;        // the box its player is on
    bool  aimed = false;   // ... and where that part of the hero was found, once: the camera stands still while the hero breathes
    ui::HeroAim aim;
};

// LOCAL, lifetime: process. The lobby's screen: asked for, open, its cursor and picks, each seat's card as it was drawn last.
struct Screen {
    bool  next = false;     // the title opens New Game's screen as the lobby (title_rows.cpp chooses it)
    bool  open = false;     // the costume screen is the lobby
    bool  ending = false;   // the screen fades out (Start, or out of the lobby)
    int   row = 0;
    int   profile = 0;      // index into the profiles, then New profile
    int   hero = 0;         // the hero under the cursor
    CardStands card[kMaxPlayers];
    float arrow_wave = 0.0f;
    bool  name_wanted = false; // Cross on New profile: the title asks a name, then opens the lobby again
    long  in_game_circles = 0; // the Circles the page opened from the game menu took (the row's line)
    bool  in_game = false;  // opened from the game menu's Lobby row (a page of the menu)
    bool  seating = false;  // ... and a new player's game was started from it: it closes as that game plays
    // Select: the screen fades out to the friend's code entry (wanted until it is out), which is open; what was typed (none: left)
    bool  code_wanted = false, code_open = false;
    std::optional<std::string> code_typed;
    long  refused = 0;      // the room's refused Readies this screen played
    long  notes = 0;        // the room's notes this screen showed
    int   note_frames = 0;  // frames the last note stays in the window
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
    return panes >= 2 && split::LayoutsFor(panes).size() > 1;
}

// This player's rows, from the first: the two, its hero's boxes, Layout.
int LayoutRow() {
    return kRows + static_cast<int>(OutfitOf(g_screen.hero).size());
}

int Rows() {
    return LayoutRow() + (LayoutOffered() ? 1 : 0);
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

// Whether that seat's player has another piece for a box of the hero it is on, as it could put it on now.
bool MayChange(int seat, int hero, int box) {
    const std::optional<PlayerNo> mine = g_screen.in_game && seat == MySeat() ? ViewPlayer() : std::nullopt;
    return mine ? OutfitMayChange(hero, box, {.in_play = mine->number()}) : lobby::RoomMayChange(seat, box);
}

std::string HolderWords(int hero) {
    const std::optional<int> holder = lobby::HeroHolder(hero, MySeat());
    return holder ? std::string(HeroName(hero)) + " is " + SeatOf(*holder)->name + "'s." : std::string();
}

std::string Words() {
    const lobby::RoomNow &now = RoomOf();
    if (const std::string &closed = lobby::Host().words; !closed.empty()) { // (no port opened: it stands as long as this lobby does)
        return closed;
    }
    if (const std::optional<int> seat = lobby::LocalNoWay()) { // (its game goes on trying: gone the moment it is in, or is given up)
        return lobby::LocalSeat(*seat).say.profile + " can't reach the host yet.\nThe host may need UPnP or a forwarded port.";
    }
    if (now.room.waits != JoinWait::kNone) { // (ready, in a game under way: why it is not in yet stands as long as it waits)
        return std::string(JoinWaitLineOf(now.room.waits).words);
    }
    if (g_screen.note_frames > 0 && !now.note.empty()) { // a seat's note, for a while (DC1 Note)
        return now.note;
    }
    if (const std::string held = HolderWords(g_screen.hero); !held.empty()) {
        return held;
    }
    if (g_screen.in_game) {
        return lobby::LocalStarting() || lobby::LocalJoining() ? "Starting split screen." : "(X) Return to the game.";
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
        return "All ready: [start] begins.";
    }
    for (int s = 1; s <= kMaxPlayers; ++s) {
        if (s != MySeat() && SeatOf(s)->state == SeatState::kChoosing) {
            return (SeatOf(s)->name.empty() ? std::string("Player ") + std::to_string(s) : SeatOf(s)->name) + " is choosing.";
        }
    }
    if (SeatOf(MySeat()) != nullptr && SeatOf(MySeat())->state == SeatState::kReady) {
        return now.role == lobby::RoomRole::kHost ? "Waiting for the others." : "Waiting for the host to start.";
    }
    return "(O) when you are ready.";
}

// The screen ends as its own choices end it: faded out, the game told how (CMenuCostumeSel::KeyStep's cancel and yes).
// A new game puts on Maximilian what the screen's own lists stand on: they are put on what the lobby left him in.
void EndScreen(CMenuCostumeSel &screen, int end_code) {
    if (const WornItems worn = lobby::RoomWorn(USER_CHARA_MAX); end_code == MENU_END_COSTUME && worn != kWornUnknown) {
        screen.costume_list[1][screen.costume_select[0]] = worn[CHARA_EQUIP_HEAD];
        screen.costume_list[0][screen.costume_select[1]] = worn[CHARA_EQUIP_CLOTHES];
        screen.costume_list[2][screen.costume_select[2]] = worn[CHARA_EQUIP_FEET];
    }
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

// A name or a word cut with "..." to the room it has (a profile's name is as long as it was typed).
std::string Fitted(std::string text, float room) {
    if (ui::TextWidth(text.c_str(), ui::TextSize::Name) <= room) {
        return text;
    }
    while (!text.empty() && ui::TextWidth((text + "...").c_str(), ui::TextSize::Name) > room) {
        text.pop_back(); // (a letter of a name is one byte)
    }
    return text + "...";
}

// A seat as its card shows it.
struct SeatView {
    const session::LobbySeat *seat = nullptr;
    bool        there = false;      // somebody is in it: it has a card
    bool        mine = false, here = false, asks = false; // this copy's own; a controller's here that picks; one that is asked how it plays
    bool        ready = false, picks = false;             // (picks: on this PC, and not ready: its rows have arrows)
    bool        sits_here = false;                        // its player is at this PC and has a hero to look at: the hero's boxes show
    int         row = -1;           // the row its player is on, where this copy shows it (-1: a player elsewhere)
    int         hero = -1;          // the hero that stands in it (-1: none)
    std::string profile;
    // as the draw found them (LookNow):
    bool        held = false, comes = false; // another seat has its hero; its game is on its way in
    std::string piece;              // on a box: the piece named there
    bool        may_change = false; // ... and there is another for it
    std::string says;               // for the rows
};

// What the lobby shows. It is looked at anew each frame until the screen fades out: the fade shows it as it was, whatever became of its room
// (left, gone or begun), as DC1's lobby fades out with its seats (coop_lobby.cpp Phase::FadeOut).
struct Look {
    bool        there = false;
    SeatView    seat[kMaxPlayers];
    int         mine = 0, row = 0, choices = 0;
    bool        panel = false, layout = false, hero_dim = false;
    std::string words[kRows], layout_name, plate, header, window;
};
// LOCAL, lifetime: process. The lobby as its last frame showed it.
Look g_look;

SeatView ViewOf(int s) {
    SeatView                   view;
    const lobby::LocalSeatNow &local = lobby::LocalSeat(s);
    view.seat = SeatOf(s);
    view.there = view.seat->state != SeatState::kOpen;
    view.ready = view.seat->state == SeatState::kReady;
    view.asks = local.stage == lobby::LocalStage::kAsks;
    view.mine = s == MySeat();
    const bool choosing = view.seat->state == SeatState::kChoosing;
    view.here = choosing && local.stage == lobby::LocalStage::kChooses;
    view.picks = choosing && ((view.mine && !g_screen.in_game) || view.here);
    view.profile = view.seat->name;
    view.hero = view.asks || !view.there ? -1 : view.ready ? view.seat->hero : view.seat->hover;
    view.row = view.mine ? g_screen.row : view.here ? local.row : view.asks ? (local.split ? 0 : 1) : -1;
    if (view.mine && choosing && !g_screen.in_game) {
        view.hero = g_screen.hero;
        view.profile = !OnNewProfile()                        ? Listed()[static_cast<std::size_t>(g_screen.profile)]
                       : RoomOf().mine.profile.empty() ? std::string("New profile")
                                                              : RoomOf().mine.profile;
    } else if (view.here) {
        view.hero = local.say.hero;
    }
    view.sits_here = view.hero >= 0 && (view.mine || local.stage == lobby::LocalStage::kChooses);
    return view;
}

// Where a card's parts stand.
struct CardPlace {
    float x = 0.0f, w = 0.0f;
    float right() const {
        return x + w;
    }
};

float RowY(int r) {
    return kFirstTab + static_cast<float>(r) * kRowStep;
}

// From one card's middle to the next: the same for any number of players in the window's shape.
float CardStep() {
    const ui::Across across = ui::ScreenAcross();
    return std::min(kCardStep, (across.right - across.left) / static_cast<float>(kMaxPlayers));
}

CardPlace PlaceAt(float middle, float step) {
    const float w = std::min(kCardMost, step - kCardGap);
    return {std::round(middle - w / 2.0f), w};
}

// A bar, a word in it cut to its room, which the arrows at its ends have theirs beside; they show on the chosen one, where there is more to choose.
ui::Box DrawBar(const ui::Box &box, const std::string &words, PlayerRgb colour, bool on, bool arrows) {
    ui::CostumeBar(box.x, box.y, box.w, box.h, on ? ui::Lit::kSelected : ui::Lit::kOwn);
    const float room = kArrowIn + kArrow + kArrowGap, y = box.y + (box.h - kLineH) / 2.0f;
    if (on && arrows) {
        ui::CostumeArrows(box.x + kArrowIn, box.x + box.w - kArrowIn - kArrow, y + kLineH / 2.0f, std::fabs(1.5f * std::sin(g_screen.arrow_wave)), kPart, ui::Lit::kSelected);
    }
    return ui::Text(box.x + room, y + kTextDown, Fitted(words, box.w - 2.0f * room + 2.0f).c_str(), colour, ui::TextSize::Name);
}

const char *StateWord(bool ready) {
    return ready ? "Ready" : "Choosing";
}

float StatePlateW(const char *word) {
    return ui::TextWidth(word, ui::TextSize::Name) + 2.0f * kPlateInset;
}

// The room both states' plates leave a card's tabs, so that none changes as its player gets ready.
float TabW(const CardPlace &place) {
    return std::min(kTabW, place.w - kPlateGap - std::max(StatePlateW(StateWord(false)), StatePlateW(StateWord(true))));
}

// What the card's player does, in a plate on the first tab's line, its right end the bars' (mockup lobby-status 01): a longer word widens it to
// the left, as far as the tab.
void DrawState(int s, const SeatView &view, const CardPlace &place) {
    const float       end = place.right(), most = place.w - TabW(place) - kPlateGap;
    const bool        comes = view.comes; // (mockup 1228\7)
    const char *const word = comes ? "Joining" : StateWord(view.ready);
    const float       w = std::min(most, std::max(StatePlateW(StateWord(false)), StatePlateW(word)));
    const std::string shown = Fitted(word, w - 2.0f * kPlateInset + 0.5f);
    ui::CostumeBar(end - w, RowY(0), w, kLineH, ui::Lit::kOwn);
    g_screen.shown.state[s - 1] = B(ui::Text(end - (w + ui::TextWidth(shown.c_str(), ui::TextSize::Name)) / 2.0f, RowY(0) + kTextDown, shown.c_str(),
                                             view.ready && !comes ? ui::kPicked : ui::kDimWords, ui::TextSize::Name));
}

// A player's number and name; a player with no profile is named by the number alone (lobby local_seats.cpp: "Player 2").
std::string Numbered(int s, const std::string &name) {
    const std::string number = std::to_string(s);
    return name.empty() || name == "Player " + number ? "Player " + number : number + " " + name;
}

// The card's two rows, the one its player is on lit, with an outline in the player's colour: the first has the player's number and name in that colour. A
// controller here that is asked how it plays has its two answers in them, and its number in the first tab.
void DrawRows(int s, const SeatView &view, const CardPlace &place) {
    const std::string words[kRows] = {view.asks ? "Split Screen" : Numbered(s, view.profile), view.asks ? "Multiwindow" : HeroName(view.hero)};
    const std::string tabs[kRows] = {view.asks ? "Player " + std::to_string(s) : "Profile", "Hero"};
    const PlayerRgb   colour = PlayerColour(*PlayerNo::FromNumber(s));
    for (int r = 0; r < kRows; ++r) {
        const bool    on = r == view.row;
        const ui::Box bar{place.x, RowY(r) + kTabToBar, place.w, kLineH};
        ui::Box       tab;
        if (!view.asks || r == 0) {
            const ui::Lit of_tab = on && !view.asks ? ui::Lit::kSelected : ui::Lit::kOwn;
            tab = ui::CostumeTab(place.x, RowY(r), TabW(place), kLineH, of_tab);
            ui::CostumeTabWord(tab, tabs[r].c_str(), view.asks ? colour : ui::kWhite, of_tab);
        }
        const PlayerRgb of_row = view.asks ? (on ? ui::kPicked : ui::MenuGrey()) : r == 0 ? colour : view.held ? ui::kDimWords : ui::MenuGrey();
        const ui::Box   said = DrawBar(bar, words[r], of_row, on, view.picks);
        if (on) {
            ui::ColourOutline(bar, colour);
        }
        if (r == 0 && !view.asks) {
            g_screen.shown.slot[s - 1].name = B(said);
        }
        if (view.mine) {
            g_screen.shown.tab[r] = B(tab), g_screen.shown.bar[r] = B(bar);
        }
    }
}

// The hero's boxes at the frame's side, over the hero, and on the one its player is on the piece's name at the frame's foot. While their player is on
// none of them they are together in one, and on the Hero row an arrow over it points down to it.
void DrawBoxes(int s, const SeatView &view, const ui::Box &in, const std::vector<OutfitBox> &boxes, float open) {
    const PlayerRgb colour = PlayerColour(*PlayerNo::FromNumber(s));
    const bool      one = boxes.size() == 1, shut = open < kShut;
    for (int i = static_cast<int>(boxes.size()) - 1; i >= 0; --i) { // (from the last: as they open each comes out from under the one before)
        const bool    on = i == view.row - kRows;
        const ui::Lit lit = on ? ui::Lit::kSelected : ui::Lit::kOwn;
        if (i > 0 && shut) {
            continue;
        }
        const ui::Box tab = ui::CostumeTab(in.x + kBoxIn, in.y + kBoxIn + static_cast<float>(i) * kBoxStep * open, kBoxW, kLineH, lit);
        ui::CostumeTabWord(tab, i == 0 && !one && view.row < kRows ? "Customize" : boxes[static_cast<std::size_t>(i)].name, ui::kWhite, lit);
        if (!on) {
            continue;
        }
        ui::ColourOutline(tab, colour);
        const ui::Box     bar{in.x + kBoxIn, in.y + in.h - kBoxIn - kLineH, in.w - 2.0f * kBoxIn, kLineH};
        SlotShown        &slot = g_screen.shown.slot[s - 1];
        slot.piece_box = B(DrawBar(bar, view.piece, ui::MenuGrey(), true, view.may_change));
        std::snprintf(slot.piece, sizeof slot.piece, "%s", view.piece.c_str());
        ui::ColourOutline(bar, colour);
    }
    if (!boxes.empty() && view.row == kRows - 1 && (g_screen.in_game || !view.ready) && (one || shut)) {
        const float bob = std::fabs(1.5f * std::sin(g_screen.arrow_wave));
        ui::CostumeArrowDown(in.x + kBoxIn + kBoxW / 2.0f, RowY(kRows - 1) + kTabToBar + kLineH + 0.5f + bob, kPart, ui::Lit::kSelected);
    }
}

// Where the camera of a card is to be: the whole hero, or near the part that its player's box is about, over the piece's name.
CardCamera CameraFor(const CardStands &card, const ui::Box &in, const std::vector<OutfitBox> &boxes) {
    const float middle_y = in.y + in.h / 2.0f;
    CardCamera  to;
    if (card.box < 0) {
        to.tall = kModelFoot - kModelTop;
        to.down = (kModelTop + kModelFoot) / 2.0f - middle_y;
        return to;
    }
    const float bottom = in.y + in.h - kBoxIn - kLineH - 4.0f;
    to.at = card.aim;
    const OutfitBox &box = boxes[static_cast<std::size_t>(card.box)];
    to.tall = (bottom - in.y) / box.shows;
    if (box.wide > 0.0f) { // (a narrow card: from as far back as the piece fits what the boxes leave of it)
        to.tall = std::min(to.tall, (in.w - kBoxIn - kBoxW - 4.0f) / (box.wide * kAspect));
    }
    to.down = (in.y + bottom) / 2.0f - middle_y;
    return to;
}

// The hero its player is on, in the frame under the rows, cut off there: in the dark while another seat has it.
void DrawHero(int s, const SeatView &view, const CardPlace &place, bool rows) {
    const bool    held = view.held;
    CardStands   &card = g_screen.card[s - 1];
    SlotShown    &slot = g_screen.shown.slot[s - 1];
    const ui::Box frame = ui::CostumeFrame({place.x, kFrameY, place.w, kFrameH});
    const ui::Box in{frame.x + kEdge, frame.y + kEdge, frame.w - 2.0f * kEdge, frame.h - 2.0f * kEdge};
    slot.hero = view.hero, slot.held = held, slot.locked = view.ready;
    if (view.hero < 0) {
        card.light = 1.0f;
        card.camera = {};
        return;
    }
    const std::vector<OutfitBox> boxes = rows && view.sits_here ? OutfitOf(view.hero) : std::vector<OutfitBox>{};
    const int                    box = view.row >= kRows && view.row - kRows < static_cast<int>(boxes.size()) ? view.row - kRows : -1;
    if (card.hero != view.hero) {
        card.hero = view.hero;
        card.aimed = false;
        ui::HeroModelsCut();
    }
    card.aimed = card.aimed && card.box == box;
    card.box = box;
    if (box >= 0 && !card.aimed && ui::HeroModelReady(view.hero)) {
        const std::optional<ui::HeroAim> found = ui::HeroPoint(view.hero, boxes[static_cast<std::size_t>(box)].part);
        if (!found) {
            LogLine("view: the lobby's character %d has no part of its body for the box %s\n", view.hero, boxes[static_cast<std::size_t>(box)].name);
        }
        card.aim = found.value_or(ui::HeroAim{0.0f, 0.5f});
        card.aimed = true;
    }
    card.light += ((held ? kHeldLight : 1.0f) - card.light) * kEase;
    const CardCamera to = CameraFor(card, in, boxes);
    CardCamera      &now = card.camera;
    const float      open = boxes.empty() ? 0.0f : box >= 0 || boxes.size() == 1 ? 1.0f : 0.0f;
    // (in the middle of what the open boxes leave free; with them together, as far aside as their one box needs, which a wide card has room for; one box
    // alone: a wide monster passes under it, and stays in the frame)
    const float boxes_w = kBoxIn + kBoxW;
    const float aside = boxes.empty() ? 0.0f : box >= 0 ? boxes_w / 2.0f : boxes.size() == 1 ? boxes_w * 0.15f : std::max(0.0f, boxes_w + kHatHalf - in.w / 2.0f);
    if (now.tall <= 0.0f) {
        now = to;
        card.open = open, card.aside = aside;
    }
    card.open += (open - card.open) * kNear, card.aside += (aside - card.aside) * kNear;
    now.at.right += (to.at.right - now.at.right) * kNear, now.at.up += (to.at.up - now.at.up) * kNear;
    now.down += (to.down - now.down) * kNear;
    now.tall *= std::pow(to.tall / now.tall, kNear);
    const float   middle = in.x + in.w / 2.0f + card.aside - now.at.right * now.tall * kAspect, foot = in.y + in.h / 2.0f + now.down + now.at.up * now.tall;
    slot.model = ui::HeroPart(view.hero, {middle - in.w / 2.0f, foot - now.tall, in.w, now.tall}, in, card.light).drawn();
    slot.boxes = static_cast<int>(boxes.size()), slot.on = box;
    DrawBoxes(s, view, in, boxes, card.open);
}

// A card for each player there, in seat order, the row of them centred: card i of n has its middle at the screen's plus (i - (n - 1) / 2)
// steps. As one comes or goes the others glide. rows: off while the Connection panel has their place.
void DrawCards(bool rows) {
    int count = 0;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        count += g_look.seat[s - 1].there ? 1 : 0;
    }
    const float step = CardStep();
    float       i = -static_cast<float>(count - 1) / 2.0f;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        const SeatView &view = g_look.seat[s - 1];
        CardStands     &card = g_screen.card[s - 1];
        if (!view.there) {
            card = CardStands{};
            continue;
        }
        const float to = kMiddleX + i * step, way = to - card.middle;
        card.middle = !card.there || std::fabs(way) < 0.5f ? to : card.middle + way * kEase;
        card.there = true;
        i += 1.0f;
        const CardPlace place = PlaceAt(card.middle, step);
        const float     top = rows ? kFirstTab : kFrameY;
        g_screen.shown.seat[s - 1] = {place.x, top, place.w, kFrameY + kFrameH - top};
        g_screen.shown.slot[s - 1].box = g_screen.shown.seat[s - 1];
        DrawHero(s, view, place, rows);
        if (rows) {
            DrawRows(s, view, place);
            DrawState(s, view, place);
        }
    }
}

// What a seat's card says, for the rows (a seat with no card too: Open).
std::string SaysOf(int s, const SeatView &view) {
    if (view.asks) {
        return std::string("card ") + (lobby::LocalSeat(s).split ? "Split Screen" : "Multiwindow");
    }
    if (!view.there && s > lobby::RoomSeats()) {
        return {};
    }
    return view.seat->name + " " + (view.seat->hero >= 0 ? HeroName(view.seat->hero) : "-") + " " + (view.there ? StateWord(view.ready) : "Open");
}

// How somebody comes in, while a seat is open: a controller nobody plays with, on every copy but a pane another started (DC1's "press Start to join"; a friend has the code above).
std::string WithJoin(const std::string &words) {
    if (split::HandedSeat() || !lobby::Host().words.empty() || lobby::LocalStarting() || lobby::LocalJoining() || (g_screen.note_frames > 0 && !RoomOf().note.empty())) {
        return words;
    }
    for (int s = 1; s <= lobby::RoomSeats(); ++s) {
        if (SeatOf(s)->state == SeatState::kOpen) {
            return words + "\nNew player: press [start] to join.";
        }
    }
    return words;
}

// A tab with its bar beside it and the bar's words (the Connection panel's rows, the Layout row), the chosen one's outline in this player's colour.
struct Pair {
    ui::Box tab, bar;
};
Pair DrawPair(float y, const char *tab, const char *value, bool on, bool arrows) {
    const ui::Lit lit = on ? ui::Lit::kSelected : ui::Lit::kOwn;
    const float   x = std::round(kMiddleX - kPairW / 2.0f), bar_x = x + kPairTabW + kPairGap;
    const Pair    drawn{ui::CostumeTab(x, y, kPairTabW, kPairH, lit), {bar_x, y, x + kPairW - bar_x, kPairH}};
    ui::CostumeTabWord(drawn.tab, tab, ui::kWhite, lit);
    DrawBar(drawn.bar, value, ui::MenuGrey(), on, arrows);
    if (const std::optional<PlayerNo> mine = PlayerNo::FromNumber(g_look.mine); on && mine) {
        ui::ColourOutline(drawn.bar, PlayerColour(*mine));
    }
    return drawn;
}

// The place plate's line: the host's code, or whose game it is.
std::string PlateWords() {
    if (RoomOf().role == lobby::RoomRole::kHost) {
        const std::string &code = lobby::Host().code.empty() ? lobby::Internet().own_code : lobby::Host().code; // (in play the hosting is the link's)
        return "Hosting   Code " + (code.empty() ? std::string("-") : code);
    }
    const session::LobbySeat *first = SeatOf(1);
    return first != nullptr && !first->name.empty() ? "Joined " + first->name + "'s game" : std::string();
}

// The lobby as it stands now.
Look LookNow() {
    Look look;
    look.there = true;
    look.mine = MySeat();
    look.panel = ConnectionOpen();
    look.layout = !look.panel && LayoutOffered(); // (the panel's two rows are the host's alone, where every lobby has them)
    look.row = look.panel ? ConnectionRow() : std::min(g_screen.row, LayoutRow() - (look.layout ? 0 : 1));
    look.choices = Choices();
    look.hero_dim = !look.panel && lobby::HeroHolder(g_screen.hero, MySeat()).has_value();
    for (int s = 1; s <= kMaxPlayers; ++s) {
        SeatView &view = look.seat[s - 1];
        view = ViewOf(s);
        view.held = !view.ready && view.hero >= 0 && lobby::HeroHolder(view.hero, s).has_value();
        view.comes = lobby::LocalStarting() && lobby::LocalSeatWaits(s);
        view.says = SaysOf(s, view);
        if (const int box = view.row - kRows; view.sits_here && box >= 0 && box < static_cast<int>(OutfitOf(view.hero).size())) {
            view.piece = OutfitWorn(view.hero, box, view.mine ? lobby::RoomWornShown(view.hero) : lobby::RoomWorn(view.hero));
            view.may_change = (view.picks || (view.mine && g_screen.in_game)) && MayChange(s, view.hero, box);
        }
    }
    // this player's own words, for the rows: its profile, its hero; the panel's two values while it is open
    look.words[0] = look.panel ? ConnectionValue(0) : SeatOf(look.mine) != nullptr ? look.seat[look.mine - 1].profile : std::string();
    look.words[1] = look.panel ? ConnectionValue(1) : HeroName(g_screen.hero);
    look.layout_name = look.layout ? LayoutName(split::LayoutNow()) : std::string();
    look.plate = PlateWords();
    look.header = ConnectionOffered() ? ConnectionHeader() : std::string();
    look.window = ConnectionWords(WithJoin(Words()));
    return look;
}

// Its player leaves the box it looked through (another row, the page's end): the piece it shows is put on.
void LeaveBox() {
    if (lobby::RoomPieceLeave() == lobby::PieceLeft::kRefused) { // (what it wears stays as it is while a trade with somebody elsewhere waits for its answer)
        lobby::RoomNote("You can't change clothes now.");
        ui::Sound(ui::Se::Refused);
    }
}

// Select: the friend's code entry, once the screen's model is loaded (its load writes where the entry's own files go).
bool TurnsToCode(CMenuCostumeSel &screen, short load_phase) {
    if (!g_screen.code_wanted || load_phase < 4) {
        return g_screen.code_wanted;
    }
    LeaveBox();
    g_screen.open = false;
    EndScreen(screen, MENU_END_NONE);
    return true;
}

// The page in play ends, and the menu with it (its player's Circle, or the new player's game plays).
void ClosePage(CMenuCostumeSel &screen, const char *why) {
    LeaveBox();
    lobby::SessionLine(std::string("the menu's lobby page closed (") + why + ")");
    g_screen.open = false;
    EndScreen(screen, MENU_END_NONE);
}

// The page opened from the game menu: Up and Down move between the rows, a pick is refused (the hero is the trade's in the
// game), all but the window's layout (DC1's Layout row is its lobby's in play) and the pieces of the hero it plays, Circle ends the page.
// own: the keys of this copy's own player alone, whose clothes they are (keys has those of the players held under the page too).
int InGameKey(CMenuCostumeSel &screen, int keys, int push, int own) {
    if (const int move = (keys & MENU_SELECT_KEY_DOWN ? 1 : 0) - (keys & MENU_SELECT_KEY_UP ? 1 : 0); move != 0) {
        g_screen.row = (g_screen.row + move + Rows()) % Rows();
        ui::Sound(ui::Se::Cursor);
        LeaveBox();
    }
    const int own_x = (own & MENU_SELECT_KEY_RIGHT ? 1 : 0) - (own & MENU_SELECT_KEY_LEFT ? 1 : 0);
    const int move_x = (keys & MENU_SELECT_KEY_RIGHT ? 1 : 0) - (keys & MENU_SELECT_KEY_LEFT ? 1 : 0);
    if (move_x != 0 && g_screen.row == LayoutRow()) {
        StepLayout(move_x);
    } else if (const std::optional<PlayerNo> mine = ViewPlayer(); mine && own_x != 0 && g_screen.row >= kRows &&
               lobby::RoomPieceTry(mine->number(), ViewOf(MySeat()).hero, g_screen.row - kRows, own_x)) {
        ui::Sound(ui::Se::Cursor);
    } else if (push & MENU_PUSH_BUTTON_START && lobby::LocalStartHeld()) {
        // (a new player's: it took a seat, or was told there is none)
    } else if (keys & (MENU_SELECT_KEY_LEFT | MENU_SELECT_KEY_RIGHT) || push & (MENU_PUSH_BUTTON_DECIDE | MENU_PUSH_BUTTON_START)) {
        ui::Sound(ui::Se::Refused);
    } else if (push & MENU_PUSH_BUTTON_CANCEL) {
        ++g_screen.in_game_circles;
        ClosePage(screen, "its player leaves it");
        ui::Sound(ui::Se::Cancel);
    }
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

bool LobbyScreenDraws() {
    return g_screen.open || g_screen.ending;
}

bool MultiplayerPageOpen() {
    return g_screen.in_game && (g_screen.open || g_screen.code_wanted || g_screen.code_open);
}

const LobbyShown &LobbyScreenShown() {
    return g_screen.shown;
}

void LobbyScreenOpened() {
    ui::HeroModelsForget(); // (whoever opened it: its load made its models anew)
    g_screen.ending = false; // (the last one's fade is over: the game's own screen may open next)
    g_look = {};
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
        g_screen.notes = RoomOf().notes; // (what was noted before the page is no news)
        split::TakeForwarded();
        g_screen.hero = MayPlay(RoomOf().mine.hero, lobby::RoomPlaying()) ? RoomOf().mine.hero : NextPlayable(-1, 1, lobby::RoomPlaying());
        return;
    }
    if (RoomOf().role == lobby::RoomRole::kJoiner && RoomOf().mine.ready) { // (back in its seat of this game: lobby RoomHeard)
        g_screen.hero = RoomOf().mine.hero;
        return;
    }
    // the hero its player was on (back from a name entry), else the lowest no other seat holds
    const int had = RoomOf().mine.hero;
    g_screen.hero = MayPlay(had, lobby::RoomPlaying()) && !lobby::HeroHolder(had, MySeat()) ? had : lobby::FirstPick(MySeat());
    session::LobbySay say = RoomOf().mine;
    say.hero = g_screen.hero;
    say.ready = false;
    lobby::SetMine(say);
}

// The items the screen loads a hero with, as its record has them: the lobby's are the room's game's (a joiner's own game is a New Game's till it plays).
void LobbyScreenWorn(int hero, std::int16_t *items) {
    WornItems worn{};
    if (const WornItems rooms = g_screen.open ? lobby::RoomWornShown(hero) : kWornUnknown; rooms != kWornUnknown) {
        std::ranges::copy(rooms, items);
    }
    std::copy_n(items, worn.size(), worn.begin());
    ui::HeroModelLoads(hero, worn);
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
    if (lobby::LocalStarting() && (g_screen.in_game || RoomOf().role == lobby::RoomRole::kHost)) { // (the host's Start, waiting for the games of this PC's players)
        g_screen.seating = g_screen.in_game;
        return 1;
    }
    if (g_screen.seating && !lobby::LocalJoining()) { // (did it not start, the page stays, its note in the window)
        g_screen.seating = false;
        if (split::HandOverNow() != split::HandOver::kFailed) {
            ClosePage(*screen, "the new player plays");
            return 1;
        }
    }
    screen->loading = 0;
    screen->cursor_show = 1;
    g_screen.row = std::min(g_screen.row, Rows() - 1); // (the Layout row gone with the last pane beside this one)
    std::array<int, Character::kCount> monsters{}; // (who may be played and is no hero: the ones on the cards first)
    for (int number = Character::kHeroes; number < Character::kCount; ++number) {
        monsters[static_cast<std::size_t>(number)] = MayPlay(number, lobby::RoomPlaying()) ? lobby::RoomMonster(number) : kNoMonster;
    }
    std::array<int, kMaxPlayers> on_cards{};
    for (int s = 1; s <= kMaxPlayers; ++s) {
        on_cards[static_cast<std::size_t>(s - 1)] = ViewOf(s).hero;
    }
    std::array<WornItems, Character::kHeroes> worn{};
    for (int hero = 0; hero < Character::kHeroes; ++hero) {
        worn[static_cast<std::size_t>(hero)] = lobby::RoomWornShown(hero);
    }
    ui::HeroModelsLoad(*screen, load_phase, monsters, on_cards, worn);
    if (!OnNewProfile() || g_screen.profile >= Choices()) {
        Anchor(); // (the list as it stands: a profile another seat took is out of it)
    }
    if (g_screen.refused != RoomOf().refused) { // this copy's Ready refused, its hero another seat's: the window says whose
        g_screen.refused = RoomOf().refused;
        g_screen.hero = MayPlay(RoomOf().mine.hero, lobby::RoomPlaying()) ? RoomOf().mine.hero : NextPlayable(-1, 1, lobby::RoomPlaying());
        ui::Sound(ui::Se::Refused);
    }
    if (!g_screen.in_game && !MayPlay(g_screen.hero, lobby::RoomPlaying())) { // (the last friend left: the room took the host's Monica back, room.cpp RoomLeave)
        g_screen.hero = RoomOf().mine.hero;
    }
    if (ConnectionFrame()) { // what the entry gave is no code
        ui::Sound(ui::Se::Refused);
    }
    if (TurnsToCode(*screen, *load_phase)) {
        return 1;
    }
    int keys = MenuCommonInfo->CheckSelectKey();
    int push = MenuCommonInfo->CheckPushButton();
    const int own = keys;
    if (g_screen.in_game) { // (the players held under it work it too: DC1 SplitLobbyTakeForwarded)
        const auto theirs = static_cast<int>(split::TakeForwarded());
        keys |= (theirs & kInputUp ? MENU_SELECT_KEY_UP : 0) | (theirs & kInputDown ? MENU_SELECT_KEY_DOWN : 0) |
                (theirs & kInputLeft ? MENU_SELECT_KEY_LEFT : 0) | (theirs & kInputRight ? MENU_SELECT_KEY_RIGHT : 0);
        push |= (theirs & kInputCross ? MENU_PUSH_BUTTON_DECIDE : 0) | (theirs & kInputCircle ? MENU_PUSH_BUTTON_CANCEL : 0);
    }
    if (const ConnectionKey key = ConnectionKeys(keys, push); key != ConnectionKey::kNone) {
        if (key == ConnectionKey::kFriendCode) {
            g_screen.code_wanted = true;
            ui::Sound(ui::Se::Decide);
        }
        return 1;
    }
    if (g_screen.in_game) {
        return InGameKey(*screen, keys, push, own);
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
        g_screen.hero = NextPlayable(g_screen.hero, move_x, lobby::RoomPlaying());
        session::LobbySay say = RoomOf().mine; // (one another seat has too: every copy's slot shows the hero its player is on)
        say.hero = g_screen.hero;
        lobby::SetMine(say);
        ui::Sound(ui::Se::Cursor);
    }
    if (move_x && g_screen.row == LayoutRow()) {
        StepLayout(move_x);
    } else if (move_x && g_screen.row >= kRows) {
        const int box = g_screen.row - kRows;
        if (lobby::RoomMayChange(MySeat(), box)) {
            session::LobbySay say = RoomOf().mine;
            say.pieces[static_cast<std::size_t>(box)] = static_cast<std::int8_t>(say.pieces[static_cast<std::size_t>(box)] + move_x);
            lobby::SetMine(say);
            ui::Sound(ui::Se::Cursor);
        } else {
            ui::Sound(ui::Se::Refused); // (its box holds the piece that is on alone)
        }
    }
    if (push & MENU_PUSH_BUTTON_START && lobby::LocalStartHeld()) {
        // (a controller that is not the host's: it took a seat, lobby local_seats.cpp)
    } else if (push & MENU_PUSH_BUTTON_START) {
        if (RoomOf().role == lobby::RoomRole::kHost && lobby::AllReady() && lobby::Host().words.empty() && (lobby::Host().new_game || ContinueLoaded())) {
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
    const ui::CostumeState state = ui::CostumeNow();
    shown.mode = state.mode, shown.phase = state.phase, shown.wait = state.wait;
    if (!g_look.there || (!g_screen.ending && now.role != lobby::RoomRole::kNone)) {
        g_look = LookNow();
    }
    const Look &look = g_look;
    std::snprintf(shown.words[0], sizeof shown.words[0], "%s", look.words[0].c_str());
    std::snprintf(shown.words[1], sizeof shown.words[1], "%s", look.words[1].c_str());
    shown.panel = look.panel;
    shown.hero_dim = look.hero_dim;
    shown.choices = look.choices;
    g_screen.arrow_wave = std::fmod(g_screen.arrow_wave + kArrowWave, 6.2831853f);
    DrawCards(!look.panel);
    for (int s = 0; s < kMaxPlayers; ++s) {
        std::snprintf(shown.seat_words[s], sizeof shown.seat_words[s], "%s", look.seat[s].says.c_str());
    }
    if (look.panel) { // (Cross acts on its rows, as DC1: no arrows)
        for (int r = 0; r < kConnectionRows; ++r) {
            const Pair pair = DrawPair(kPanelY + static_cast<float>(r) * kPanelStep, ConnectionTab(r), shown.words[r], r == look.row, false);
            shown.tab[r] = B(pair.tab), shown.bar[r] = B(pair.bar);
        }
    }
    if (look.layout) {
        std::snprintf(shown.layout, sizeof shown.layout, "%s", look.layout_name.c_str());
        const Pair pair = DrawPair(kLayoutY, "Layout", shown.layout, look.row == LayoutRow(), true);
        shown.layout_tab = B(pair.tab), shown.layout_bar = B(pair.bar);
    }
    // the place plate's line, the window
    std::snprintf(shown.plate, sizeof shown.plate, "%s", look.plate.c_str());
    shown.plate_box = B(ui::Text(kPlateX, kPlateY, shown.plate, ui::MenuGrey(), ui::TextSize::Words));
    if (!look.header.empty()) {
        std::snprintf(shown.header, sizeof shown.header, "%s", look.header.c_str());
        const float w = ui::TextWidth(shown.header, ui::TextSize::Words);
        shown.header_box = B(ui::Text(std::min(kPlateX, kHeaderRight - w), kHeaderY, shown.header, ui::MenuGrey(), ui::TextSize::Words));
    }
    std::snprintf(shown.window_words, sizeof shown.window_words, "%s", look.window.c_str());
    shown.window = B(ui::MessageWindow(shown.window_words, static_cast<int>(look.layout ? kWindowYLayout : kWindowY)));
    shown.row = look.row;
}

namespace {

// Our rows under the game's six (mockups/1228 1, approved by the owner 12-28): Lobby, then Quit Game, whose Cross asks first.
enum class OurRow { kNone, kLobby, kQuit };

// LOCAL, lifetime: process (each game menu of this copy leaves it off the rows: its Circle and its close). Our rows: the one the
// cursor is on, the x the bottom row rests at (it slides out while chosen), Quit Game's question, what the last frame drew.
struct MenuRow {
    OurRow       at = OurRow::kNone;
    bool         jumps = false; // the cursor came round the menu's end: it is there at once, as the game's
    float        rest_x = 0.0f;
    bool         rest_known = false;
    int          help = 0; // the help line it put in the menu's help window: kHelpShut, kHelpLit, kHelpQuit, or 0 (the game's own)
    bool         asks = false;   // the question is up
    int          choice = 1;     // ... its pointer (0 Yes, 1 No)
    bool         refused = false; // the game's message that nobody can leave now is up
    bool         quits = false;  // answered Yes: the menu closes as the game closes it, and the player quits as it has ended
    MenuRowShown shown;
};
MenuRow g_row;
bool    g_quit_asked = false; // LOCAL, lifetime: process. This copy's player quits (TakeQuitAsked): from its menu's end to link's next frame

// CONST. Where our rows' words start, right of the bottom row's (mockups/1228 1: 530 and 570 of 1920 beside its 474).
constexpr float kOurRowX[] = {0.0f, 56.0f * 512.0f / 1440.0f, 96.0f * 512.0f / 1440.0f}; // by OurRow
constexpr const char *kOurRowWords[] = {"", "Lobby", "Quit Game"};
// CONST. The question (mockups/1228 1c): its middle is the screen's; a host whose game others are in reads the second line too.
// Its window: the words' and the choices' x, the first line, from one to the next, the room over the choices and under the last.
constexpr float kQuitTextX = 16.0f, kQuitChoiceX = 52.0f, kQuitLineY = 16.0f, kQuitPitch = 24.0f, kQuitGap = 8.0f, kQuitFootH = 18.0f;
constexpr float kQuitMiddle = 240.0f;
constexpr int  kNoLeavingMessage = 0x2A; // the menu's own message for it (menumain.cpp CMenuInter::PushOk)
constexpr int  kNoLeaving = 1; // the save's control bit (players before_fight.cpp): the menu's World Map and a dungeon's ways out are barred

// The row's help line, in the menu's help window as the game puts a row's (the owner, 12-09, SD 123 (ii)): dim, the game's own line
// for a shut row (allmenu.mes message 30, "???"); lit, these words.
constexpr int  kHelpShut = 30;
constexpr int  kHelpLit = 1, kHelpQuit = 2;
constexpr char kHelpWords[] = "Host a game or join\na friend's game.", kHelpQuitWords[] = "Leave this game.";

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

// Where a row of ours is: so many row steps below the menu's bottom row (the step between its last two), right of the x that row rests at.
struct RowPlace {
    float x = 0.0f, y = 0.0f;
    float pen_x = 0.0f, base_y = 0.0f;
    int   alpha = 0;
    bool  known = false;
};
RowPlace PlaceOf(const CMenuInter &inter, OurRow row) {
    const int               last = inter.select_num - 1;
    const CMenuPosDataForm *bottom = RowForm(inter, last);
    const CMenuPosDataForm *above = RowForm(inter, last - 1);
    if (bottom == nullptr || above == nullptr) {
        return {};
    }
    // (as the menu closes no row is chosen, though the game's select may read the bottom one: all slide out together)
    const bool bottom_chosen = inter.select_no == last && g_row.at == OurRow::kNone && inter.step != MENU_INTER_STEP_CLOSE;
    if (!bottom_chosen || !g_row.rest_known) {
        g_row.rest_x = bottom_chosen ? g_row.rest_x : bottom->x;
        g_row.rest_known = g_row.rest_known || !bottom_chosen;
    }
    RowPlace place;
    place.x = (bottom_chosen ? g_row.rest_x : bottom->x) + kOurRowX[static_cast<int>(row)];
    place.y = bottom->y + (bottom->y - above->y) * static_cast<float>(row);
    const dc2::text::MenuLabelGeometry geometry = dc2::text::MenuLabelGeometryOf(dc2::text::MenuLettering::Words);
    const MENUFORMPARTS_TYPE          *part = WordsPart(*bottom);
    place.pen_x = place.x + (part != nullptr ? part->x : 0.0f) + geometry.start;
    place.base_y = place.y + (part != nullptr ? part->y : 0.0f) + geometry.baseline;
    place.alpha = bottom->rgba[3];
    place.known = true;
    return place;
}

// LOCAL, lifetime: process. The window's lobby on its way: on the first pane's copy how long another pane's player has asked for it, on
// that player's whether it still asks.
struct LobbyAsk {
    int  frames = 0;
    bool mine = false;
};
LobbyAsk      g_ask;
constexpr int kAskFrames = 150; // CONST. The first pane's player is where no menu opens (an event, another page): asked for no longer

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
    g_row.at = OurRow::kNone;
    ui::Sound(ui::Se::Window); // as the menu opens a page (CMenuInter::PushOk)
}

// This copy's player's quit ends the game for others too: it hosts, and somebody else is in (link QuitWhy).
bool QuitEndsAll() {
    if (RoomOf().role != lobby::RoomRole::kHost) {
        return false;
    }
    const std::optional<PlayerNo> own = ViewPlayer();
    for (PlayerNo player : AllPlayers()) {
        if (own && player != *own && roster::In(player)) {
            return true;
        }
    }
    return false;
}

// The question's window (the game's message window with its list's pointer).
ui::Box DrawQuitQuestion(bool ends_all, int choice) {
    std::vector<ui::ListLine> lines{{"Quit the game?", kQuitTextX, kQuitLineY}};
    if (ends_all) {
        lines.push_back({"It ends for everyone.", kQuitTextX, kQuitLineY + kQuitPitch});
    }
    const int   first = static_cast<int>(lines.size());
    const float choices = kQuitLineY + kQuitPitch * static_cast<float>(first) + kQuitGap;
    lines.push_back({"Yes", kQuitChoiceX, choices});
    lines.push_back({"No", kQuitChoiceX, choices + kQuitPitch});
    const float high = choices + 2.0f * kQuitPitch + kQuitFootH;
    return ui::ListWindow(0.0f, high, static_cast<int>(kQuitMiddle - high / 2.0f), lines, first + choice, kQuitTextX);
}

// The menu's message that nobody can leave is up or away (as CMenuInter::PushOk and the menu's own step put it: its pointer goes with it).
void Refuse(bool up) {
    g_row.refused = up;
    if (MenuCommonInfo != nullptr && MenuCommonInfo->cursor_form != nullptr) {
        MenuCommonInfo->cursor_form->draw_flag = !up;
    }
    ui::Sound(up ? ui::Se::Cancel : ui::Se::Decide);
}

// Cross on Quit Game: the question; in a fight the game lets nobody leave: its own message for that. (Its rows for a way out tell it only once the
// early game is done; before, they are shut, "???", and answer with a sound alone. Quit Game is never shut, so it always says why.)
void AskQuit() {
    if (MenuActiveSaveData != nullptr && (MenuActiveSaveData->GetBitCtrl() & kNoLeaving) != 0) {
        Refuse(true);
        return;
    }
    g_row.asks = true;
    g_row.choice = 1;
    ui::Sound(ui::Se::Window);
}

// The question's keys. Yes: the menu's own close is pressed, and the player quits at its end (MenuPagesEnded).
void QuitKey(int keys, int *push) {
    const int pressed = *push;
    *push = 0;
    if (((keys & MENU_SELECT_KEY_UP) != 0) != ((keys & MENU_SELECT_KEY_DOWN) != 0)) {
        g_row.choice = 1 - g_row.choice;
        ui::Sound(ui::Se::Cursor);
    } else if (pressed & MENU_PUSH_BUTTON_CANCEL) {
        g_row.asks = false;
        ui::Sound(ui::Se::Cancel);
    } else if (pressed & MENU_PUSH_BUTTON_DECIDE) {
        g_row.asks = false;
        if (g_row.choice != 0) {
            ui::Sound(ui::Se::Cancel);
            return;
        }
        lobby::SessionLine("this player quits the game by the menu's Quit Game");
        g_row.quits = true;
        g_row.at = OurRow::kNone;
        *push = MENU_PUSH_BUTTON_CANCEL;
    }
}

} // namespace

void MenuRowKey(CMenuInter *inter, int *select_key, int *push, mgCMemory *page_stack) {
    if (inter == nullptr || select_key == nullptr || push == nullptr || page_stack == nullptr || inter->select_num < 2) {
        return;
    }
    if (inter->step != MENU_INTER_STEP_SELECT) {
        g_row.at = inter->step == MENU_INTER_STEP_MESSAGE ? g_row.at : OurRow::kNone;
        return;
    }
    if (g_ask.frames > 0 && RowOpens()) { // (another pane's player asked: DC1 PlayingFrame)
        *select_key = *push = 0;
        g_row.asks = g_row.refused = false;
        OpenLobbyPage(*inter, *page_stack);
        return;
    }
    const int  last = inter->select_num - 1;
    const bool up = (*select_key & MENU_SELECT_KEY_UP) != 0, down = (*select_key & MENU_SELECT_KEY_DOWN) != 0;
    if (g_row.at == OurRow::kNone) {
        const bool from_bottom = down && !up && inter->select_no == last, from_top = up && !down && inter->select_no == 0;
        if (from_bottom || from_top) { // ours (the game's own would wrap from its bottom row to its top, and back)
            g_row.at = from_bottom ? OurRow::kLobby : OurRow::kQuit;
            g_row.jumps = from_top;
            inter->select_no = last;
            *select_key = 0;
            ui::Sound(ui::Se::Cursor);
        }
        return;
    }
    inter->select_no = last; // parked for the game's own check, which our keys leave still (the place seam takes it off)
    const int keys = *select_key;
    *select_key = 0;
    if (g_row.asks) {
        QuitKey(keys, push);
        return;
    }
    if (g_row.refused) {
        if (std::exchange(*push, 0) != 0) { // (any button, as the menu's own)
            Refuse(false);
        }
        return;
    }
    if (up != down) {
        const bool on_lobby = g_row.at == OurRow::kLobby;
        g_row.at = up && !on_lobby ? OurRow::kLobby : down && on_lobby ? OurRow::kQuit : OurRow::kNone;
        if (g_row.at == OurRow::kNone) { // Up from Lobby: the bottom row; Down from Quit Game: the top (the game's wrap, its cursor jumping as it jumps a wrap)
            inter->select_no = up ? last : 0;
            inter->cursor_jump = down;
            inter->help_update = true;
        }
        ui::Sound(ui::Se::Cursor);
        return;
    }
    if (*push & (MENU_PUSH_BUTTON_DECIDE | MENU_PUSH_BUTTON_TRIANGLE | MENU_PUSH_BUTTON_SQUARE)) {
        *push = 0;
        if (g_row.at == OurRow::kQuit) {
            AskQuit();
        } else if (RowOpens() && !split::LobbyIsHere()) { // (the window's lobby is the first pane's: DC1 PlayingOpen)
            g_ask.mine = split::AskLobby();
            ui::Sound(g_ask.mine ? ui::Se::Window : ui::Se::Refused);
        } else if (RowOpens()) {
            OpenLobbyPage(*inter, *page_stack);
        } else {
            ui::Sound(ui::Se::Cancel); // as the game answers a shut row (CMenuInter::PushOk)
        }
    } else if (*push & MENU_PUSH_BUTTON_CANCEL) {
        g_row.at = OurRow::kNone; // the game's own close
    }
}

void WindowLobbyFrame() {
    const bool open = MultiplayerPageOpen(), held = split::HeldByLobby();
    lobby::LocalSeatsPage(open);
    split::ForwardToLobby(static_cast<std::uint32_t>(PadsAreAway(held)));
    if (g_ask.mine && !held) { // (the first pane's player cannot open it now)
        ui::Sound(ui::Se::Refused);
    }
    g_ask.mine = g_ask.mine && held && split::WindowLobby() < 0;
    const int asks = open ? -1 : split::LobbyAsked();
    g_ask.frames = asks < 0 ? 0 : g_ask.frames + 1;
    if (g_ask.frames > kAskFrames) {
        lobby::SessionLine("the window's lobby cannot open now: view " + std::to_string(asks) + "'s ask is dropped");
        split::LobbyAnswered();
        g_ask.frames = 0;
    }
    // (its menu opens by the menu's own button, as its player opens it, so every rule of the game on when it may holds)
    const std::optional<PlayerNo> view = ViewPlayer();
    const bool                    menu = view && OwnRow(*view).menu.open;
    PutPress(g_ask.frames > 0 && !menu && g_ask.frames % 16 < 4 ? kInputTriangle : 0);
}

void MenuRowPlace(CMenuInter *inter) {
    if (inter == nullptr || g_row.at == OurRow::kNone) {
        g_row.help = 0; // off the row: the game's help_update (set by our Up and Down) puts its own line back
        return;
    }
    inter->select_no = -1; // no game row chosen: its icons rest, its cursor and help stay off them
    const int help = g_row.at == OurRow::kQuit ? kHelpQuit : RowOpens() ? kHelpLit : kHelpShut;
    if (g_row.help != help) {
        if (help != kHelpShut) {
            ui::MenuHelp(help == kHelpQuit ? kHelpQuitWords : kHelpWords);
        } else {
            ui::MenuHelp(kHelpShut);
        }
        g_row.help = help;
    }
    const RowPlace place = PlaceOf(*inter, g_row.at);
    if (place.known && MenuCommonInfo != nullptr) {
        int pos[2] = {static_cast<int>(place.x - 42.0f), static_cast<int>(place.y)}; // where the game puts it by a row's icon
        MenuCommonInfo->MenuPosStep(pos, nullptr);
        if (g_row.jumps) {
            MenuCommonInfo->MenuSetPos(pos[0], pos[1]);
        }
    }
    g_row.jumps = false;
}

void MenuRowDraw(CMenuInter *inter) {
    MenuRowShown &shown = g_row.shown;
    if (inter == nullptr) {
        return;
    }
    const RowPlace place = PlaceOf(*inter, OurRow::kLobby), quit = PlaceOf(*inter, OurRow::kQuit);
    if (!place.known) {
        return;
    }
    ++shown.frames;
    shown.on = static_cast<int>(g_row.at);
    shown.lit = RowOpens();
    shown.help = g_row.help;
    std::snprintf(shown.help_window, sizeof shown.help_window, "%s", ui::MenuHelpNow().c_str());
    shown.line = B(ui::MenuRowLine());
    shown.word = B(ui::MenuRowWords(place.pen_x, place.base_y, kOurRowWords[1], !shown.lit, g_row.at == OurRow::kLobby, place.alpha));
    shown.quit = B(ui::MenuRowWords(quit.pen_x, quit.base_y, kOurRowWords[2], false, g_row.at == OurRow::kQuit, quit.alpha));
    shown.question = {};
    if (g_row.asks) {
        shown.question = B(DrawQuitQuestion(QuitEndsAll(), g_row.choice));
    }
    shown.choice = g_row.asks ? g_row.choice : -1;
    shown.refusal = g_row.refused ? B(ui::MenuMessage(kNoLeavingMessage)) : SettingsBox{};
    const CMenuPosDataForm *bottom = RowForm(*inter, inter->select_num - 1);
    shown.bottom = bottom != nullptr ? SettingsBox{bottom->x, bottom->y, 0.0f, 0.0f} : SettingsBox{};
}

// The game's menu ended (CoopSeamMenuExit: MenuMainExit, every end of the menu: its own close, or from outside, an event or a
// world move that ends a player's own menu, menu.cpp CoopSeamDngMenuEnded and CoopSeamTownMenuOver). The lobby page and
// our rows are the menu's: they end with it, however it ends. The page kept its marks past a menu ended under it, so
// the next Select Costume screen the game opened (the title's New Game) was taken as the lobby page (DC1 DCO-515: the screen
// closes itself as soon as the menu under it stops running it; DCO2-NEW-coop-s7-own-menu-outside). The game's own exit frees
// the page's screen and its model; only co-op's marks go here. The title's lobby is no page of a game menu: left alone.
void MenuPagesEnded() {
    lobby::RoomPieceDrop();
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
    g_quit_asked = g_quit_asked || g_row.quits;
    g_row = MenuRow{.shown = g_row.shown};
}

bool TakeQuitAsked() {
    return std::exchange(g_quit_asked, false);
}

void LobbyCostumeLast(int &mode, int &phase, int &chara, bool &lobby) {
    const ui::CostumeState last = ui::CostumeLast();
    mode = last.mode, phase = last.phase, chara = last.chara, lobby = last.lobby;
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
        ui::HeroModelsForget();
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

void CoopSeamCostumeWorn(int chara, short *items) {
    coop::LobbyScreenWorn(chara, items);
}

int CoopSeamCostumeKey(CMenuCostumeSel *screen, short *load_phase) {
    return coop::LobbyScreenKey(screen, load_phase);
}
