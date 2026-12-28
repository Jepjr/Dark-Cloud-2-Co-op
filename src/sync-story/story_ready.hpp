// story_ready.hpp: the one ready question of the session, at a door with a story scene behind it (s9-ready-box; SD 140, 141, 144; DC1
// coop_worlds.cpp CoopWorldsStoryStartHeld, CoopWorldsReadyBox). Jep, 2026-12-17.
// The question is SHARED: every copy of the group has the same table, number and door, summed (link OwnStaticsPart) and carried to an
// arriver (link RowsBytes), so a copy that comes in meanwhile has the same box. Written in the step and as a frame is taken, never by a draw.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/session/command.hpp"
#include "coop/session/ready.hpp"

namespace coop::sync {

// A session's link opens (the record registry's line with it): no question, and the next one is number 1 again.
void StoryStart();

// After the town's event stepped, on every copy: a door that has just named its place is judged once. With a story scene to come there and
// anyone else here, everyone else is asked and the door stands. On the step a door opens: who goes in to the story scene, everyone else
// staying; nothing: no question was asked at it. (One call: the game ends its event on that same step, and an ended event's door is
// forgotten; asked for apart, the answer was lost and the opener went in alone.)
std::optional<wire::PlayerSet> StoryDoorStepped(int event_result);
// In place of the event's step, with its player's camera in: true while the door stands (event_result: goes on), and once as the question
// ended with nothing started (event_result: over; nobody moved).
bool StoryDoorHeld(int &event_result);

// A way out with a story scene behind it (a floor picked, a town's edge, a floor's gate: players leave.hpp LeaveToStory), between two steps
// on every copy alike, its goer held there (DC1 coop_worlds.cpp:14312 PickRefuseApart, :14333 GatherRefuseApart). The first call asks
// everyone in the session, as at a door (no Georama, no door: nothing of the town's event); kAsks while they answer; then kGoes with who
// goes (the goer and those here who said yes; everyone here: the game's own way, nobody parts), or kEnds: cancelled, nobody goes.
// StoryWayTaken: the link acted on the answer.
enum class WayAsk : std::uint8_t { kAsks, kGoes, kEnds };
WayAsk StoryWay(PlayerNo goer, wire::PlayerSet &goes);
void   StoryWayTaken();

// What the players said with the frame, in the group's order.
struct StorySay {
    PlayerNo              player;
    session::ReadyCommand word;
};
// Each frame the group takes, the world held or not: who is gone or busy, what was said, and what it comes to.
void StoryFrame(std::span<const StorySay> said, int frame_ticks); // (frame_ticks: players seal.hpp GoesFrame)

// The question as it stands, for the boxes: its table (closed: none is up) and its number.
const session::ReadyTable &StoryTable();
std::uint32_t              StoryNumber();
// The player has the box or the question on its own screen: its own group's, or a call from a starter in another place (s9-story-apart).
bool StoryAsks(PlayerNo player);
// Who asks the player, and the number its word names: the group's starter, or the caller in another place.
std::optional<PlayerNo> StoryAskerOf(PlayerNo player);
std::uint32_t           StoryNumberOf(PlayerNo player);
// The goer in another place whose floor's call (players seal.hpp; mockup limited-floor frame 02) is up on the player's screen now: none while
// its story question asks it or it is busy (a busy one's answer is said for it). Its number: story_call::CallOf(goer).number.
std::optional<PlayerNo> FloorAskerOf(PlayerNo player);

// A word for a player's row, from the step (every copy alike; its copy shows it, never in a frame it replays): in the row of `about` on
// the screen of `to` (mockup 4b, decision 145; questions 08b, decision 140). sync-story may not reach view: the link says it.
enum class StoryWord : std::uint8_t {
    kStartedWithout, // "Started the Story Scene Without You": the starter began it, `to` was asked and is not with it (DC1 W:17535)
    kDidNotCome,     // a line, no row's: "<about> didn't make it.": `about` said it goes to the floor `to` picked, and is not there
    kCancelled,      // a line, no row's: "<about> cancelled the invite.": `about` left the place it asked in, and `to` was asked or on its way
    kWaitingForYou,  // "Waiting for You": `to` said yes from another place; `about` waits there (its row says where)
};
struct StoryTold {
    PlayerNo  to;
    PlayerNo  about;
    StoryWord word;
};
// The words the last StoryFrame told, once.
std::vector<StoryTold> TakeStoryTold();

// The question ended with a start in the last StoryFrame: whose door or way out it was, and who goes. Once.
struct StoryGo {
    PlayerNo        starter;
    wire::PlayerSet goes;
};
std::optional<StoryGo> TakeStoryGo();

std::vector<unsigned char> StoryBytes();
bool                       TakeStory(std::span<const unsigned char> bytes, bool put = true); // false: not this build's, nothing changed (put false: only whether it is)

} // namespace coop::sync
