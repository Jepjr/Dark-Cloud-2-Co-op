// chase.hpp: the buggy chase on the train, played by everyone in it (s11-buggy-chase; pbuggy.cpp). Jep, 2026-12-27.
// The chase is a scene's own sub game, nobody's: it has no taker (taker.cpp NoteAsked). The game's own control routine runs once for each
// member in its pass (view camera.cpp CoopSeamChaseControl), with the player's bomb state its own (swap_set.cpp "CharaStatus"). The bomb, the
// buggy and the train are one for all: whoever presses lift first has the bomb, and in one tick the lowest number, whose pass is first.
#pragma once

#include "coop/core/player_types.hpp"

class CActionChara;
class CCharacter2;

namespace coop {

bool ChaseForAll();                              // each member plays it (not the plain game)
void ChaseControlled(PlayerNo player, int status); // after the player's control, in its pass: its bomb state as that left it
CActionChara *ChaseMover(PlayerNo player);        // whose motions the player's chase is played by: its stand-in, or its own body
void ChasePosed(CCharacter2 *character);         // (fish_body.cpp CoopSeamCharaPosed: the body takes its stand-in's pose)

// The player's slot holds its stand-in while this lives, in the player's pass, when it plays by one.
class ChaseBodyIn {
public:
    explicit ChaseBodyIn(PlayerNo player);
    ~ChaseBodyIn();
    ChaseBodyIn(const ChaseBodyIn &) = delete;
    ChaseBodyIn &operator=(const ChaseBodyIn &) = delete;

private:
    PlayerNo player_;
    bool     in_ = false;
};

// No state is taken while somebody lifts, holds or throws the bomb (a moment): that player's unseen body, whose motion times it, is each copy's own.
bool ChaseBombBusy();
void ChasePut(PlayerNo player);                  // a state was put in here: the player's unseen body made for the body that came with it
// A player's body joined the place, on every copy at one frame: one back in the chase after a cut stands where its start puts everyone, and every
// unseen body begins its motion anew, alike on the copy the state went into and on the one that gave it.
void ChaseJoined(PlayerNo player);
void ResetChase(PlayerNo player);                // (the registry's line: start.cpp)

} // namespace coop
