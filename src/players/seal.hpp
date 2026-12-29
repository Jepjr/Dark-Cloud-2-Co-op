// seal.hpp: a floor that limits the hero, with more than one player (plan.md stage 10; s10-sealed-floors). Jep, 2026-12-20.
// DC1's answer: coop_zonechara.cpp:1 and coop_prompt.cpp LeaveFloorSwitch (FEATURES.md "Floors that limit the character", DCO-95):
// the rule asks for one player who plays the floor's hero; with one there everyone plays on as who they are ("everyone fights"), and a
// player alone with the rule becomes the floor's hero when nobody else plays it. Never two players on one hero.
// The game's own way (DNG_FLOOR_DISABLE_MAX, DNG_FLOOR_DISABLE_MONICA): the floor's opening script switches the one body, the hero
// change refuses the sealed hero, and the Seal-Breaking Scroll or the floor's end takes the seal off. Here the script switches nobody
// (CoopSeamSealSwitch); Step gives the hero change instead, as the player's own (trade::Changes), so its body and the Roster follow;
// the change's rule stands only while nobody here is the floor's hero (CoopSeamSealChange); the scroll is an act every copy's step runs.
// The way in (s10-limited-floor, world-map-seal; mockups limited-floor, 1228 2; decision 161; DC1 coop_worlds.cpp:14357 ForceRefuseApart, :13723 CallAnswered, DCO-96,
// DCO-97): the floor list's pick of a floor whose one hero another player plays in another place waits, and that player is asked (go there
// too, swap, cancel: sync-story story_ready.cpp). Nothing is asked where someone going plays that hero, nobody does, or its player stands on
// that floor already. A list is an event's (a gate's, a door's), the same on every copy, or the world map's in its player's own menu, on that copy
// alone, whose pick and Circle go to every copy as the act kFloorPick; what is held, asked and decided is one for both. A late arriver is told the floor's rule in one line (DCO-12): LateWord.
#pragma once

#include <cstdint>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/story_call.hpp"

class CGameDataUsed;

namespace coop::seal {

using MayChange = bool (*)(PlayerNo player, HeroId to);
// Once a floor tick, before the trade's step: where nobody here is the floor's hero and that one is free or kept by one who dropped (GivesKept), the lowest player the game lets
// change becomes it.
void Step(MayChange may);
// Whether this floor's rule gives the hero though one who dropped keeps it (DC1 coop_zonechara.cpp:379 LeaveFloorSwitch, MemberWhy::kZone): the
// floor lets on this hero alone, nobody here plays it and its holder dropped from here (one named gone that is only elsewhere plays it there: DC1 DCO-97). The holder keeps the taker's old hero, its own from then on.
bool GivesKept(Character hero);
// The scroll read (ActKind::kSeal), in the player's pass on every copy: the game's own two lines, while the floor is sealed and the
// place still holds the scroll; else nothing, and the scroll is kept.
void Break(PlayerNo player, CGameDataUsed *scroll);

// A player's pick held on its floor list, for its window (view ready_box.cpp CoopSeamSealPickDrawn): its goer, the floor's hero, who plays it,
// the call's number. And what its last one came to, for the 6 s it is told (kToldTicks, DC1's note): its answer (nothing: taken back by the goer,
// or the rule met meanwhile). A hero passed on while the pick waits: its new player is asked. Once agreed to a swap, the hold ends as before it: by the goer's Circle, by its hero's player gone or here, and by
// itself after a minute (kGoTicks), its ask taken back.
struct Held {
    PlayerNo      goer;
    HeroId        hero;
    PlayerNo      keeper;
    std::uint32_t number = 0;
    std::uint32_t floor = 0;     // (story_call Call::floor)
    bool          swaps = false; // its player said swap: the hero trade across places runs (trade.hpp), the pick goes at its yes
    bool          asked = false; // ... its ask is made
    bool          own = false;   // picked on the world map's list, in the goer's own menu: the goer goes alone
};
std::optional<Held> HeldOf(PlayerNo goer);
struct Outcome {
    Held                               held;
    std::optional<story_call::Answer> answer;
};
std::optional<Outcome> LastOutcome(PlayerNo goer);
void                   ResetPick(); // (its line in players' whole-record registry: start.cpp)

// The list's action this frame (coop_seam.hpp CoopSeamSealPick), by the list's own numbers.
struct ListActions {
    int jump, cancel, none;
};
void ListPick(int *action, int stage, int floor, const ListActions &does); // (an event's list; the world map's: view ready_box.cpp)
// A floor only one hero may enter, by its record's place (leave.hpp FloorRecord); nothing: any other floor. Read off the open list's table.
struct SealedFloor {
    HeroId        hero;
    std::uint32_t place = 0;
};
std::optional<SealedFloor> SealedFloorOf(int stage, int floor);
bool                       AsksFor(PlayerNo goer, const SealedFloor &floor, bool own); // whether somebody has to be asked first
// The pick, and its taking back, in the step on every copy: an event's list calls them, the world map's says them as acts (RunPick).
void      Ask(PlayerNo goer, const SealedFloor &floor, bool own);
void      Back(PlayerNo goer);
PlayerAct AskAct(const SealedFloor &floor);
PlayerAct BackAct();
void      RunPick(PlayerNo goer, const PlayerAct &act);
// What the world map's list reads: how many picks its player has asked with, whether the last one waits, and once it does not whether it goes.
struct PickNow {
    std::uint32_t asks = 0;
    bool          waits = false, goes = false;
};
PickNow PickOf(PlayerNo goer);
bool    AsksHere(PlayerNo goer); // its call is a world map's pick: also asked of who stands in the same town
bool    SwapGoes(PlayerNo player); // its swap's bodies wait for its list to close (free.cpp HoldsChange)

// The called player said "go there too": its way out onto the floor is asked as soon as its place lets it go. Nothing with another go of
// its own under way (Going). A frame of the group, every copy alike (sync-story FloorCalls): a go not taken in a minute is said lapsed (DC1
// coop-golapse, its 60 s), and one whose call ended another way than by its yes (the goer's Circle crossed it) is over with it; and at the goer's, a player who said it comes and is not there in 75 s, or lapsed: handed back once, to be told. Every held pick goes on here too.
// frame_ticks: the clock ticks (60 a second) the group's frame lasts: 2 on a floor, 1 where a menu is the world's (view WorldFrameRate).
void Goes(PlayerNo keeper, PlayerNo goer, const story_call::Call &call);
bool Going(PlayerNo keeper);
std::vector<Held> GoesFrame(int frame_ticks);
// Before each trade::Step: who said "swap" to a floor's call says the trade's yes to its goer's ask, once that ask is here.
void SwapsAgreed();
// The picks and goes as the story question's bytes carry them to an arriver, and sum them.
constexpr std::size_t      kBytes = 4 * 32 * kMaxPlayers;
std::vector<unsigned char> Bytes();
bool                       Take(std::span<const unsigned char> bytes, bool put = true); // false: malformed, nothing taken (put false: only whether they are)

// The line a player who arrives on a floor its group stands on already is told (it missed the floor's opening and its seal picture), or
// "": the floor limits no hero, or nobody here plays that one.
std::string LateWord(PlayerNo arriver);
// What a row does as the floor list's pick is about to ask the floor's seal (DC2_ROW_SEAL_PICK), where that list runs.
void OnPickForTest(void (*act)(int floor));

} // namespace coop::seal
