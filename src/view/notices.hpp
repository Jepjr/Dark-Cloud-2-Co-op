// notices.hpp: the words a copy shows its players about the others and its session (s7-leave-release, s8-notices; mockup 8,
// debug\notes\mockups\notices, the owner's approval decision 130). Jep, 2026-12-15.
// DC1's notices (netplay.cpp SetNotice, SetPlayerNotice, NetplayRowNotice, NetplayDrawNotice, StallNotice): a word about a
// player stands in that player's own party row, in white, in the place of its name ("Joined Area", "Waiting...", "Left Game");
// one about no row ("The host quit: the session has ended.") is a line at the foot of the screen, in the game's own small
// message (ui_native SmallMessage), one line above the game's. 6 seconds, fading over the last one; one at a time, the newest
// takes the place; the waiting word stands as long as it is true, and comes back after a newer word if it still is. While the
// rows are hidden (a talk, the menu, a shop, a scene) the word waits and its clock stands (DCO-384). Nobody is told of their
// own moves. Local and draw-only (a wall clock, never the step's): copies may show a word at different moments.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "coop/core/player_types.hpp"

namespace coop {

inline constexpr long long kNoticeMs = 6000;     // a word's time on screen (DC1's)
inline constexpr long long kNoticeFadeMs = 1000; // ... the last of it, fading (DC1's)
// The most a session's end waits for its line, a menu left open over it: twice the word's time.
inline constexpr long long kNoticeHeldMs = 2 * kNoticeMs;
// The row's words (DC1's).
inline constexpr const char *kRowJoined = "Joined Area";
inline constexpr const char *kRowWaiting = "Waiting...";
inline constexpr const char *kRowLeft = "Left Game";
inline constexpr const char *kRowLeftArea = "Left Area";
// A story scene's (mockup 4b, decision 145; questions 08b, decision 140): in the starter's row, to whoever was asked and is not with it;
// in the row of who waits at a scene's door, to who said yes from another place (its row says where).
inline constexpr const char *kRowStartedWithout = "Started the Story Scene Without You";
inline constexpr const char *kRowWaitingForYou = "Waiting for You";
// In the row of whoever plays a held story scene's hero now (a scene waits for a hero, not a player), to who set it off (mockup 4b, decision 145).
inline constexpr const char *kRowNeeded = "Needed for a Story Scene";

// In a fallen player's row: its call for help, and, from another place with Revive from anywhere on, as long as it lies there (DC1's kPartyRowRequest).
inline constexpr const char *kRowHelp = "Needs Revive";

// A line of no row's (DC1 SetNotice), said in the log.
void ShowNotice(const std::string &text);
// A word about one player (DC1 SetPlayerNotice): row, in its party row; text, the whole sentence, the log's. Nothing for the
// player this copy draws: nobody is told of their own moves.
void ShowPlayerNotice(PlayerNo player, const std::string &text, const char *row);
// The word about the player goes now, if it is this one and still up: what it said is over (a fallen player got up). DC1 lets it run out.
void EndPlayerNotice(PlayerNo player, const char *row);
// A find of a player elsewhere that the others hear of (s9-notices-apart; DC1 coop_message.cpp ApartNoticeHeard, mockup 8's line as 06):
// "<name> found <item>.", a line of no row's. floor: 0 every player's, else only a player of this copy on that floor (its record's place
// plus one) hears of it. The link tells it once the word is in, never on a replayed frame: once, never twice at a meeting.
void ShowFindNotice(PlayerNo finder, int item_no, std::uint32_t floor);
// The players this copy waits for, by row, said each frame while it holds (DC1's StallNotice, which named one): each one's row says so; none: it
// goes at once.
using WaitedPlayers = std::array<bool, kMaxPlayers>;
void SayWaitingNotice(const WaitedPlayers &players);
// Whether the word last shown is still to be seen, kNoticeHeldMs at most from when it was said: a copy whose session ended goes
// to its title after.
bool NoticeUp();
// The words forgotten: this copy leaves its session itself, or is at its title.
void ForgetNotices();

// What a player's row says in the place of its name now, and how much of it is left (1 to 0); nothing: its name.
struct RowNotice {
    const char *words = "";
    float       fade = 1.0f;
};
std::optional<RowNotice> RowNoticeOf(PlayerNo player);
// The row drew it, in this box (the HUD's own places).
void RowNoticeDrawn(PlayerNo player, float x, float y, float w, float h);

// What was last drawn (a row's numbers): the words (empty: none in the last frame the HUD drew), whose row (nothing: the line; the first, where several wait),
// the box, the fade, how long this word has been on screen, and how many frames drew one.
struct NoticeShown {
    char                    text[128] = {};
    std::optional<PlayerNo> player;
    bool                    waiting = false;
    float                   x = 0, y = 0, w = 0, h = 0;
    float                   fade = 1.0f;
    double                  shown_ms = 0;
    long                    frames = 0;
};
const NoticeShown &NoticesShown();

// The HUD's draw (CoopSeamViewPartyRows, before the rows): the clock, and the line when the HUD is shown and no menu is open.
void NoticesDraw(bool shown);

} // namespace coop
