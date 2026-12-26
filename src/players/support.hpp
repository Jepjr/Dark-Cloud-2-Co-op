// support.hpp: each player's own support character (setup-decisions 59, 156-160; s10-support-own). Jep, 2026-12-20.
// The pick is each player's IN_PARTY bit (swap_set.hpp party bits); the townsfolk's ability points are the world's, one gauge a
// townsperson. Where the game reads one pick for something every player's pick decides, the game's own routine runs for each.
#pragma once

#include <cstdint>
#include <optional>

#include "coop/core/player_types.hpp"

class CGameDataUsed;
class ClsMes;
namespace coop {
struct PlayerAct;
}

namespace coop::support {

// The game's own answer to "who is the support character" (CUserDataManager::NowPartyCharaID) for the player, -1 for none.
int PickOf(PlayerNo player);
// The world's townsfolk refresh owes the hours it counted to the players whose values were not in it (CoopSeamNpcRefreshHours):
// asks.cpp runs each one's own refresh in its pass after the asks (RunOwedRefresh), so a picker's own part of it (Adel's repair
// of its bag) counts the same hours.
bool Owed(PlayerNo player);
void RunOwedRefresh(PlayerNo player);
// The party bits a player new to the session starts with, from the globals' (live): none where another player in has that pick and
// no two may have the same (160).
unsigned StartBits(PlayerNo player, unsigned live);
// Whether the townsperson is the support character of another player than the one a script picks for now (the event's starter, else the
// player in), and no two may have the same (160). No, where the game has its own refusal: Lin is with that one.
bool TakenByAnother(int npc);
// A talk's "Add To Party" confirmed for one of those (170; support_talk.cpp): TalkPress, the event's button read (leave.cpp
// CoopSeamEventButton); WordsTo, the player whose refusal the event's window shows now; IsWordsWindow, the window it is said in.
void TalkPress(int button, int *pressed);
std::optional<PlayerNo> WordsTo(const ClsMes *window);
bool IsWordsWindow(const ClsMes *window);
void ResetTalkPick();
void TalkPickToPlace(PlayerNo player); // (its own talk is the place's event from here: event_slot.hpp EventToPlace)
void TalkScriptStarts(); // (an event's script starts: nothing of an earlier talk's pick)
void TalkPickStart();
// Pau's map (159): the player is on the floor from here (its load's first, or one who comes later): the game's own lines with the
// player's pick in, so the floor shows its unexplored rooms to everyone on it once one of them has Pau.
void FloorReveals(PlayerNo player);
// Mina, Dr. Dell and Olivie act on the hero of the player who picked them alone (157), Priest Bruno on those of every player on that
// player's floor (163): while this stands, every other hero is out of the ability's reach: well (or, for Olivie's, who skips the fallen, fallen), its own condition put back at the end.
class HeroAlone {
public:
    HeroAlone(PlayerNo player, int npc);
    ~HeroAlone();
    HeroAlone(const HeroAlone &) = delete;
    HeroAlone &operator=(const HeroAlone &) = delete;

private:
    static constexpr int kPersons = Character::kHeroes; // (a badge's own life is not the user data's: none of its here)
    struct Kept {
        bool          kept = false;
        float         life = 0.0f;
        std::uint16_t conditions = 0;
        std::int16_t  times[4]{};
    };
    Kept kept_[kPersons];
};
// The ability used in the player's own menu (ActKind::kAbility), in its pass on every copy: nothing where the world has another pick
// or too few points. The note's item and count: a gift's.
struct AbilityNote {
    std::int32_t item = 0;
    std::int32_t count = 0;
};
// Priest Bruno's one ability (its command on the page), and whether the player, lying down, may use it on itself from its own box now (163,
// 165): he is its pick, his points are enough by the game's own test, its own hero has no life, and this is no boss floor.
inline constexpr int kReviveCommand = 0;
bool MayReviveSelf(PlayerNo player);
void RunAbility(PlayerNo player, const PlayerAct &act, CGameDataUsed *item);
// The record registry's line (start.cpp): nothing owed.
void ResetSupport(PlayerNo player);
void ResetScript(PlayerNo player); // (its script call closed: none is open between two ticks)

} // namespace coop::support
