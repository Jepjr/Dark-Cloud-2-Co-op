// shot.hpp: a Spheda shot is its player's alone (s10-spheda; decision 52; DC1's DCO-02: each player fishes for itself, the others go
// on). Internal to players and view. Jep, 2026-12-20.
// The game runs a shot as the floor's one event: the floor's mode, its active camera and its status bar are the shot's, so nobody
// walks, fights or opens a menu until it is over. Here those values are set aside for the player who shoots: they are in the
// game's globals inside that player's passes and around the draw of a copy that shows that player, and nowhere else. The world's
// stay the field's, so the floor's own field frame runs for everyone else. No rule of the game is here.
#pragma once

#include <functional>
#include <optional>

#include "coop/core/player_types.hpp"

class mgCCamera;

namespace coop {

// Whether shots are their players' own here: on a floor with members (not the plain game).
bool OwnShots();
// Whether a town's talks are: in a town with members.
bool OwnTalks();
// The player whose shot runs now, or nothing.
std::optional<PlayerNo> ShooterNow();
bool Shoots(PlayerNo player);
bool ShotOnScreen(PlayerNo player); // this copy's draw shows that player's shot (its values are in)

// In the pass whose step of the game's started a shot: the shot's values aside, the world's back.
void BeginShot(PlayerNo player);
// The shot's tick, in its player's pass (run: the game's RunMainEvent, with the view's part around it). A player who has fallen has
// its shot called off first, so its own defeat runs; an event's answer that is the whole floor's (a menu, a way out) is the world's.
void ShotTick(int (*run)());
// The shot ended where it stands, the ball back where it lay: its player left, dropped or fell.
void CallShotOff(const char *why);
// LeaveBody's first line: that player's shot ends while its body is still here.
void ShotLeaves(PlayerNo player);

// passes.cpp, around each step pass: the shot's values in for its player, and out, as the pass left them.
void ShotPassIn(PlayerNo player);
void ShotPassOut(PlayerNo player);
// Around the draw of a copy that shows the player: the shot's values in (its status bar's too, until that has slid back in).
bool ShotViewIn(PlayerNo player);
void ShotViewOut();
// DngStep's status bar, once for the world and once for a shot's own.
void ShotBarStep(const std::function<void()> &once);

// The game has one event script, and a shot runs in it. STOPGAP (the root: that one script; the cure is a script for each player, the
// task "two games at once"): an event asked while a shot runs is kept and asked again, as the same player's, when the shot is over.
// The presses that ask one (a chest, a gate, a talk, a geostone, a random circle) are not looked at meanwhile (QuietEventCheck).
void KeepAsked(std::optional<PlayerNo> player);
void AskKept();
void QuietEventCheck(void (*check)());

// The camera the shot is seen by (an event's): what its player's copy shows it by. Nothing with none running.
mgCCamera *ShotCamera();

void ResetShotHeld(); // the registry's line (start.cpp): a floor starts with no shot
void ResetShotIn();
void ShotStart();

} // namespace coop
