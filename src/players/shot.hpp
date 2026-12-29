// shot.hpp: Spheda, a ball for each player (s10-spheda, s10-spheda-two; decision 52; DC1's DCO-02, DCO-04: each player fishes for itself, all
// at once). Internal to players and view. Jep, 2026-12-25.
// Each plays its own ball to the end: one in the hole ends nobody else's try (Jep, 12-26). Each who gets in has a prize by the game's count;
// the floor's are the pin, the one medal, and the fewest hits a ball went in with. What the game keeps once beside it (the gauge, the panel,
// the ball and the par left) is one player's, so each player's row has its own, in the game's one CSphida and its two ball models while that
// player's step, event or picture runs, and nowhere else. The shot is an own event (event_slot.hpp), started by the game's own
// CSphida::Step. No rule of the game is here.
#pragma once

#include <functional>
#include <memory>
#include <optional>

#include "coop/core/player_types.hpp"

class CRunScript;
class CSphida;

namespace coop {

// Whether shots are their players' own here: on a floor with members (not the plain game).
bool OwnShots();
// Whether a town's talks are: in a town with members.
bool OwnTalks();
// Balance Valley (s17), where Spheda is the story's: a try is rounds of three strokes, and its end is a scene, gifts and the next floor for everyone,
// once everyone there who has begun a try is done (valley_tries.hpp). ValleysOwn: a character of the scene that is the place's there, not an event's.
bool ValleyHere();
bool ValleysOwn(int slot);
bool TryEnds(PlayerNo player);    // its tick has run, its slot in: its try is over here, and the script goes no further as its own
// One Monica asks about another round. A hold: who comes to it while a friend is there waits before the screen goes out, and sees the valley.
bool RoundWaits(PlayerNo player); // before its tick, its slot in: whether that is so
void RoundAsks(PlayerNo player);  // its tick has run, its slot in: its par is used up and its screen begins to go out
bool TryHolds(PlayerNo player, int event_no); // that press would take everyone on, and somebody is in a shot: it asks nothing
std::shared_ptr<void> AnswersAhead(const CRunScript &script, int event_no); // the same answers for that script as it is asked ahead (story_place.cpp); null: none are due
bool WayOnAsked(int event_no);    // the floor's event of that number is the scene their tries end in
void AsAnswered(int event_no, const std::function<void()> &start); // ... begun: the script's shot answered, for it was played
bool IsSphedaEvent(int event_no);
bool IsSpheda(PlayerNo player); // one of Spheda's events is that player's own now: a shot, or the ball asked over
bool Shoots(PlayerNo player);   // ... a shot
std::optional<PlayerNo> ShooterNow(); // the lowest who shoots

// Each member's step of the game's Spheda, in its pass, its own ball in; and the course's end, once nobody has a ball.
void SphedaSteps(CSphida *sphida, const std::function<void(PlayerNo, const std::function<void()> &)> &with_camera);
// With no player's own shots here (the plain game again): the ball of who stays is the game's one.
void SphedaAlone();
// RunEvent inside that step: the slot is made, so the script begins in it. False: it cannot start (and is not to be run).
bool SphedaStarts(int event_no);
bool SphedaStarting();

// The player's ball in the game's values, and out again (event_slot.cpp, with the whole slot). Nothing while no course stands.
void BallIn(PlayerNo player);
void BallOut();
// The work with that player's ball in, whatever is in now; what was in is back after it. False: that player has no ball here.
bool AsBallOf(PlayerNo player, const std::function<void()> &work);
bool HasBall(PlayerNo player);
// Once more for each ball that is not in, with nothing else of the scene's event characters: the floor's step and draw of them.
void WithBallsAside(const std::function<void()> &once);

void NoteBallBefore(PlayerNo player);          // its shot begins: a shot called off never happened
void SphedaCut(PlayerNo player);               // it is called off, its slot in
void SphedaTicked(PlayerNo player);            // its tick has run, its slot in: whether its ball is in the hole

// What a row reads: the ball's place, colour and par by the player's row (none: no course, or no ball left).
struct BallSeen {
    float at[3]{};
    int   color = 0, par = 0;
    float gauge = 0.0f;
};
std::optional<BallSeen> BallSeenOf(PlayerNo player);
// What a friend sees of a player's play (the party's rows; decision 228): the hits it has used of the par it was given, from its first shot on. Its last
// count stays when its ball or the course is gone, until the floor ends or has another course. Nothing before its first shot.
struct HitsSeen {
    int                hits = 0, par = 0;
    std::optional<int> color; // its ball's now, as the game numbers them (0 red, 1 blue); none: its play is over
};
std::optional<HitsSeen> HitsSeenOf(PlayerNo player);
bool Holed(PlayerNo player); // its ball is in this course's hole
int  FewestHits();           // ... with the fewest hits yet on this floor (0: none is in)

void ResetBall(PlayerNo player); // the registry's lines (start.cpp)
void ResetCourse();
void ResetBallIn();
void ShotStart();

} // namespace coop
