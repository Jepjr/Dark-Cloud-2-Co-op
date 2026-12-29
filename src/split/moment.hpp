// moment.hpp: a moment that is everyone's in a split screen's window: the one word a copy says of it, the one rule by which the window shows one
// view across, and the change's steps in numbers (s11-scene-across; debug\notes\one-screen-across.md). Jep, 2026-12-27. DC1's last form
// (DCO-4240: coop_worlds.cpp CoopWorldsSceneSaid, coop_split_view.ipp ScenePump, coop_split_owner.ipp's dip): each copy says the kind of the
// moment and the players in it, the window goes by its lead's word alone, and nothing waits a number of ticks. No game in it.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/split/panes.hpp"

namespace coop::split {

// What the moment is. A story's scene and the way everyone takes into it are said today; the others have their number for the tasks
// that will say them.
enum class MomentKind : std::uint8_t { kNone, kScene, kWayIn, kFirstLoad, kTitle, kEveryoneDown, kLobby };

struct Moment {
    MomentKind    kind = MomentKind::kNone;
    std::uint32_t players = 0;  // who is in it, a bit each: player 1's is bit 0
    int           reader = 0;   // whose press turns its pages, by number; 0 nobody's
    bool          asks = false; // the copy's own player has a menu, a pause or a question of their own up (said in any moment, and in none)
    bool          operator==(const Moment &) const = default;
};
constexpr std::uint32_t MomentBit(int player) { return player > 0 ? 1u << (player - 1) : 0u; }
// The word as the ring holds it, one number: never read half.
std::uint32_t MomentWord(const Moment &moment);
Moment        MomentOf(std::uint32_t word);

// A pane as the rule sees it: its copy there, its player (0: in no session yet), its copy's last word and when it was said.
struct MomentPane {
    bool         there = false;
    int          player = 0;
    Moment       said;
    std::int64_t said_ns = 0;
    bool         still = false; // it gave no picture for a change of this moment in kBlackNs (StoodStill)
    bool         loading = false; // its game is in a load: it runs no frame, so it says nothing till the load's end
    std::int64_t loaded_ns = 0;   // when its last load ended, 0 none yet
};
// A copy that has said nothing for so long hangs, and its word is nobody's (DC1's FirstLoadPump: a view that stood 5 s is gone). In a load it
// says nothing, so there its word holds while every other pane's game loads too, and as long after the first of them is out: one that hangs in its load
// keeps the window from nobody who plays.
constexpr std::int64_t kWordNs = 5'000'000'000;
// The lobby in play is the window's, whatever else a player there has up: the view that says kLobby is across, everyone there with a player
// (window_lobby.hpp). Any other moment:
// The view shown across the window, -1: the panes. Across when two panes or more are there and the word of their lead, the lowest player's, names
// the player of every one; a pane with no player yet, or whose player has something of their own up, keeps the panes. The view already across
// stays while its copy goes on; a new one is the reader's, when that player has a pane, else the lead's. Nobody waits for a view that stands still:
// one whose own word is older than kWordNs, or that is `still`, is never the view across, and when the lead's is not either, the panes are back.
int AcrossPane(const std::vector<MomentPane> &panes, int across, std::int64_t now);

// Where each view stands: its pane of the layout, or with a view across the whole window for that one and nothing for the others.
std::vector<Rect> Places(const std::vector<bool> &there, int width, int height, Layout layout, int across);

// The dip to black over a lit picture: 0 none, kDipFull black; 8 frames of the window each way (DC1's).
constexpr int kDipFull = 128, kDipFrames = 8;
int Dipped(int dip, bool out);

// How lit a picture is, per mille of the pixels looked at (one in 16 each way), and the most a window can be lit and hide a change (DC1's
// LitPerMille and kDarkLit). -1: too small to say.
constexpr int kDarkLit = 10;
int LitPerMille(const std::uint8_t *rgba, std::uint32_t width, std::uint32_t height);

// When the window makes the change it told its games of at told_ns: every pane shown after it has its picture, or one has and the others had
// kSameDoorNs, so a game that hangs holds nobody. None has: the old shape stays, its pictures live.
bool MomentTurns(const std::vector<ChangingPane> &panes, std::int64_t told_ns, std::int64_t now);

// How long a change that is told, the window black, waits for the pictures of the views it is to show: DC1's 5 s here too. A game that played was seen
// to need 1.7 s for new targets on a loaded PC (DC1, coop-walkinnojoin); ours was never measured.
constexpr std::int64_t kBlackNs = kWordNs;
// The pane is one of them and has none that long after it was told, or after its load's end: a load is black by itself, one that hangs has no word.
bool StoodStill(const ChangingPane &pane, std::int64_t told_ns, std::int64_t now);

// The pane says why it stands still ("Waiting for <name>'s game..."): its game plays and has given no beat for kWordNs. Never in a load it said, and
// as long again after the load's end; the moment a beat comes it is over. Any number of them.
bool PaneWaits(const Ring &ring, int view, std::int64_t now);
// A game's process is gone. Its pane stays, to join again: nobody ended it (a quit, like every end the game makes itself, says Ring::Ending first)
// and its player was in a session; or it was started again from here and ended before it played.
bool PaneStops(bool said_it_ends, int player, bool again_in_vain);
// A stopped pane is worth keeping while somebody in the window plays the session it would join.
bool SessionHere(const Ring &ring);

// The first load is over: the game of every view in `views` (a bit each) plays (Ring::Plays), or is gone. Till then the first view has the window whole, so
// nobody sees a half that cannot be played (DC1 FirstLoadPump, DCO-404 and 658). One out of its load that has shown no life for kWordNs is not waited for.
bool EveryPanePlays(const Ring &ring, std::uint32_t views, std::int64_t now);

// The view across the window while the games of `views` come, -1 once every one plays. `beside`: they came to a window two or more played in, so it is the
// first pane's only while the lobby they sat down in is up (nothing: the panes' own words say); closed, those who play have their panes back, and the
// comer's is dark till it plays.
std::optional<int> LoadAcross(const Ring &ring, std::uint32_t views, bool beside, std::int64_t now);

// This copy's word, each frame, into its ring. True: it is another than the last.
bool SayMoment(const Moment &moment);

} // namespace coop::split
