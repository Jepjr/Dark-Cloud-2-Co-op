// rod.hpp: who holds a fishing rod, in which slot and in whose record: one question for every place that asks it (rod.cpp). Jep, 2026-12-19.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"

class CGameDataUsed;

namespace coop::rod {

// The hero a rod goes to where this is asked: the person the player plays whose values the game's globals hold (a step pass, its own
// menu's part, a view pass). Nobody seated (the plain game), or the twin rod-max-only: the game's own, Max.
HeroId Holder();
// The holder is another than the game's own: its seams answer; else every game line stays as it is.
bool Elsewhere();
// The holder's slot a rod goes in (its melee weapon's), in its own record.
CGameDataUsed *Slot();

// The rod's points page (s10-rod-points; DC1 DCO-182: the act carries the change, and it is applied to the points as they are on its tick).
// Which rod, by its own values as the page opened on it, never by its place alone; and what the page changed: the levels each parameter went
// up and the points that took. The act kRodPoints' note.
constexpr int kRodParams = 5;
constexpr int kRodLevelPoints = 100; // (menusys.cpp MENU_ROD_POINTS_PER_LEVEL, MENU_ROD_PARAM_MAX: in no header)
constexpr int kRodMost = 100;
struct RodNote {
    std::int32_t item = 0;
    std::int32_t points = 0; // as the page opened: a rod's only grow while it is open
    std::int32_t cost = 0;
    std::int16_t seen[kRodParams] = {};
    std::int16_t add[kRodParams] = {};
};
RodNote   SeenRod(const CGameDataUsed &rod);
PlayerAct PointsAct(const ActPlace &place, const RodNote &note);
// Where that rod lies now, the player's values in: `first` if it is still the one, else in its bag or on the hero it plays; or nullptr.
CGameDataUsed *FindRod(const RodNote &note, CGameDataUsed *first);
void           Spend(CGameDataUsed &rod, const RodNote &note);
void           SpendPoints(PlayerNo player, const PlayerAct &act, CGameDataUsed *place); // the act, on its tick (acts.cpp)

// Where the player's weapon is while its rod is on (the game's FishGamePreEquip, each player's own), or nullptr; and set, as that weapon goes to another place.
CGameDataUsed *KeptOf(PlayerNo player);
void           PutKept(PlayerNo player, CGameDataUsed *place);
// The player's fishing, if it is the one that runs, ends by the game's own way out in its pass.
void StopFishing(PlayerNo player);
// The player leaves this place's group (a leave, a drop, a cut: bodies.cpp LeaveBody and StepOut): its fishing ends and the weapon its rod took
// the place of goes back to its own hero, the rod into the player's bag, by the game's own put-back in its pass.
void Leaves(PlayerNo player);
// ... the weapon's part of it alone, inside the player's own pass: its rod, if one is on, put away.
void PutAway(PlayerNo player);

// The record as it is with every player's rod put away, for a look at what changed (sync-world tell.cpp): each rod that is on and the weapon in
// the bag, or in the menu's hand, change places as Leaves changes them (rod_away.hpp), and back at the end. So a group that put a leaver's rod away and the leaver who still fishes name the same places.
class AsPutAway {
public:
    AsPutAway();
    ~AsPutAway();
    AsPutAway(const AsPutAway &) = delete;
    AsPutAway &operator=(const AsPutAway &) = delete;

private:
    std::vector<std::pair<unsigned char *, unsigned char *>> swapped_;
};

} // namespace coop::rod
