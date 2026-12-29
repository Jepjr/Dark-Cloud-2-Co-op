// panes.hpp: a split screen window's panes: the one layout table, whose controller is whose, and which players share this copy's
// window (plan.md stage 11; s11-split-window). Jep, 2026-12-20. The layouts and the table are DC1's (coop_split.hpp SplitLayout,
// coop_split_view.ipp SplitPanes and SplitLayoutsFor, DCO-309; the owner's decision 164 on split-layouts 01 to 03). No game in it.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop/core/player_types.hpp"

namespace coop::split {

class Ring;

// The panes are the views still there, in view order: 0, 1, 2, ... Two: side by side (the default) or one over the other. Three:
// quarters, the last left empty (the default), or one of them across a full-width strip (Wide) or a full-height one (Tall). Four: quarters.
// More, however many: a grid of places of one size, as many across as the next square has, its last places empty; no other to choose.
enum class Layout : int { kSide, kStacked, kQuarters, kWide0, kWide1, kWide2, kTall0, kTall1, kTall2, kCount };

struct Rect {
    int  x = 0, y = 0, w = 0, h = 0;
    bool operator==(const Rect &) const = default;
};

// The layouts a count of panes offers, its default first; a layout's name in logs and settings ("side", "stacked", "quarters",
// "wide0" ...), and the layout of a name (nothing: no such name).
std::vector<Layout>   LayoutsFor(int panes);
const char           *LayoutKey(Layout layout);
std::optional<Layout> LayoutOf(std::string_view key);

// The panes of a width x height window, one a view, covering it with no gap (but a grid's last places, as three quarters leave one). A layout the
// count does not offer is the count's default (DC1 DCO-735). Nothing for no pane or no window.
std::vector<Rect> Panes(int panes, int width, int height, Layout layout);

// Whose controller is whose: for each pane the controller it opens (by its device path, the same in every process) and the last one it
// had, from what each has now and the controllers there are (one with no path no game can open: it counts for nobody). A pane keeps the
// one it has while it is there. One that comes back goes to the pane that had it last, before any other rule. The free ones go in
// order to the panes that never had one, then to those whose own is away, at once: a player with a dead battery picks up another, and
// it is that player's from then on. When they are fewer than such panes, to the last of them: the first pane has the keyboard. A pane
// that is gone has none and is owed none.
struct PanePad {
    bool        there = false;
    std::string has;  // "": none
    std::string last; // the one it has, or had until it went; "": it never had one
    bool        operator==(const PanePad &) const = default;
};
std::vector<PanePad> AssignPads(std::vector<PanePad> panes, const std::vector<std::string> &there);

// Whether a copy hears its controllers while another program is in front. DC1's launcher turns that on for every copy (DCO-613) and its windows tell
// their controllers apart by who claimed which; a lone game here opens every controller, so two games started side by side would both play on one
// press: they hear theirs only in front.
// The players' copies on this PC, a row each in one small shared table: its process, and the game its picture is in (PcClaims::Family: a lobby, its split
// screens and its Multiwindow windows are one, a controller only ever one copy's there). A row is free again when its process is gone, however it ended.
class PadCopies {
public:
    explicit PadCopies(const std::string &name = "dc2coop-pads");
    ~PadCopies();
    PadCopies(const PadCopies &) = delete;
    PadCopies &operator=(const PadCopies &) = delete;
    // Says this copy's row, and whether a copy in another window is there. False when there is no table to ask.
    bool MoreWindows(std::uint32_t pid, std::uint32_t window);

private:
    struct Table;
    void  *mapping_ = nullptr;
    Table *table_ = nullptr;
    int    row_ = -1;
};

// Who has what on this PC, one owner at a time: a controller by its device path, a save folder by its own (DC1 coop_split_view.ipp PadClaims, SplitPadClaim,
// SplitPadHand). A small shared table under a name; an owner is a process, and what it has is free again when it is gone, however it ended.
class PcClaims {
public:
    explicit PcClaims(const std::string &name);
    ~PcClaims();
    PcClaims(const PcClaims &) = delete;
    PcClaims &operator=(const PcClaims &) = delete;
    std::uint32_t OwnerOf(const std::string &what) const;                         // 0: nobody
    bool          Claim(const std::string &what, std::uint32_t pid);              // false: another's. True too when there is no table to ask
    void          Hand(const std::string &what, std::uint32_t from, std::uint32_t to); // in one step, never free between
    void          Free(const std::string &what, std::uint32_t pid);               // (another's stays)
    // Which window seats a new controller's Start (DC1 SplitNoteFront, SplitMainTakesStart): the game's window in front; with another program in front, the
    // main one, which made the table, or any once that is gone. A copy that never said whether it is in front (a test's, with no window) always does.
    void SayFront(std::uint32_t pid, bool front);
    bool SeatsStarts(std::uint32_t pid) const;
    std::uint32_t Family() const; // the process that made the table: one number for every copy that reads it, however many windows they have

private:
    struct Table;
    class Writing;
    void *mapping_ = nullptr;
    void *lock_ = nullptr;
    Table *table_ = nullptr;
    bool  said_front_ = false;
};

// The rule: always in front, and behind another program too unless a copy in another window would play on the same press.
bool HearsPads(bool in_front, bool more_windows);

// This copy's pane: its session's ring and its view there (present\split_view.cpp, once it has one); nullptr and -1 otherwise.
struct Pane {
    Ring *ring = nullptr;
    int   view = -1;
};
void        SetThisPane(const Pane &pane);
const Pane &ThisPane();

// The first pane: the lowest view whose copy is there, -1 none. It has the window's keyboard, its lobby and the word of the game the others join; when it
// goes, the next is the first. This copy's is it, or there is no split window to ask.
int  FirstView(const Ring &ring);
bool IsFirstPane();
// Whether the window ends as a pane goes: whether that was the first, whether its copy hosts the session (ring.hpp SayHosts), and the players of the panes
// left (0: in no session). DC1's rule (coop_split_owner.ipp SplitWindowOwnerRun, coop-v03pt2-g13d): the host's does, whose session the others are in, and
// the first when nobody left plays; any other is a pane like the rest.
bool WindowEnds(bool first, bool hosts, const std::vector<int> &left);

// The word a pane says for its player, each frame (nothing: its player is in no session), and the one question about it: is that
// player's pane in this copy's own window (DC1 SplitSameScreen, DCO-305). False with no split screen.
void SayMyPlayer(std::optional<PlayerNo> player);
void SayIHost(bool hosts);
void SayIPlay(bool plays); // (ring.hpp SayPlays: its game can be played, not its player's name alone)
bool InMyWindow(PlayerNo player);

// The layout of this copy's window, chosen by any player in it (DC1 SplitPanePlayers, SplitLayoutNow, SplitSetLayout): the panes there
// are (0: no split screen, or nobody to share it), the one chosen (a kept one their count does not offer is the count's default,
// DCO-735), and this player's choice, false when it is not offered. Every pane reads the new choice at once; the window itself
// takes it in the next load all its panes are in or just came out of (PanesInOneLoad; design-principles H4), and turns to it with the
// first pictures of the new size (TurnsNow).
int    PanesInMyWindow();
int    PlayerOfPane(int pane); // the player's number of the nth pane there (0: in no session, or no such pane)
Layout LayoutNow();
bool   ChooseLayout(Layout layout);
Layout OfferedOr(Layout layout, int panes);

// The panes in one load, for the window to take a new layout in: those loading now, and those whose load ended so shortly before that it was
// the same door. The games of one group go through a door at the same frame of the game, each at its own moment: a house's door loads for 23 ms,
// and one game's load has begun 1 ms after the other's end (job 00639335238573653096-107696), so no look ever finds both in it.
struct LoadingPane {
    bool         there = false, loading = false;
    std::int64_t loaded_ns = 0; // when its last load ended, 0 none yet
};
constexpr std::int64_t kSameDoorNs = 100'000'000; // six frames: the copies' few apart, and a late frame of the window
int PanesInOneLoad(const std::vector<LoadingPane> &panes, std::int64_t now);

// A pane while the window changes to a layout taken: where it stands and where it goes, its game's load, and what its game has shown since.
struct ChangingPane {
    bool         there = false, loading = false;
    std::int64_t loaded_ns = 0; // when its last load ended, 0 none yet
    Rect         at, turn;
    std::int64_t shown_ns = 0;  // the first picture its game showed since the layout was taken, by the game's word; 0 none yet
    std::int64_t given_ns = 0;  // when the window had it
    bool         ready = false; // a picture of the size of its new place has come
};

// The pane with one more picture. One of any size counts as shown: after a second choice the games still draw for the first one's places
// (told, not yet turned), and a pane whose pictures did not count would keep every other from being told, for ever.
ChangingPane WithPicture(ChangingPane pane, int width, int height, std::int64_t shown_ns, std::int64_t taken_ns, std::int64_t now);

// It has shown a picture since the layout was taken, and since its load once that has ended (while it loads, one from just before the load still counts).
bool Gave(const ChangingPane &pane);

// When the window tells its games their new sizes: every pane there gave a picture, or one gave its own kSameDoorNs ago, so a game that
// hangs keeps no choice from those that play (one whose load ends later than that is told inside it). Told before its first picture after a
// door, a game makes its targets again first and that picture comes late; told each at its own moment, one waits for the other (jobs
// 00639335507307702711-82864 and 00639335610846334011-119800).
bool TellsNow(const std::vector<ChangingPane> &panes, std::int64_t now);

// When the window turns: every pane there has a picture for its new place, or, the games told, one whose game is out of its load has (told:
// after a second choice a game can still draw, for the first one's place, just the size of its new one). So nobody who plays
// waits for another's game, hung (in its load for ever, no picture) or gone (not there). A pane that keeps its size (three panes, a layout
// next to another) has one from the start and never turns the window alone: the slower pane would be black for the rest of its load. So when
// every pane that changes its size hangs, the window keeps the old layout, every other pane's picture live in its place, till one of them goes
// on or its process ends. Else the other panes are black till their own pictures: a frame at most in 16 samples of two panes, and as long as a
// game that hangs after the telling draws nothing. Waiting for the second kept the first still for 35 ms, not 19 (job
// 00639335773253992743-115760).
bool TurnsNow(const std::vector<ChangingPane> &panes, bool told);

// This copy's game is in a load, told where each begins and ends (a load in a load is the outer one's).
void LoadBegins();
void LoadEnds();

// A profile's name as a folder's (DC1 netplay_slots.cpp FolderName, DCO-292): letters, digits, '-', '_' and a space inside it as they
// are, any other byte as %XX, so two names never share a folder (but by their letters' case: one profile, lobby SameProfile) and none
// climbs out of it. More than DC1's: a space at an end and the first letter of a name Windows keeps for a device (CON, NUL, COM1 ...)
// go as %XX too, as Windows drops the one and opens the other. "" for "".
std::string ProfileFolder(const std::string &name);

} // namespace coop::split
