// seal.hpp: a floor that limits the hero, with more than one player (plan.md stage 10; s10-sealed-floors). Jep, 2026-12-20.
// DC1's answer: coop_zonechara.cpp:1 and coop_prompt.cpp LeaveFloorSwitch (FEATURES.md "Floors that limit the character", DCO-95):
// the rule asks for one player who plays the floor's hero; with one there everyone plays on as who they are ("everyone fights"), and a
// player alone with the rule becomes the floor's hero when nobody else plays it. Never two players on one hero.
// The game's own way (DNG_FLOOR_DISABLE_MAX, DNG_FLOOR_DISABLE_MONICA): the floor's opening script switches the one body, the hero
// change refuses the sealed hero, and the Seal-Breaking Scroll or the floor's end takes the seal off. Here the script switches nobody
// (CoopSeamSealSwitch); Step gives the hero change instead, as the player's own (trade::Changes), so its body and the Roster follow;
// the change's rule stands only while nobody here is the floor's hero (CoopSeamSealChange); the scroll is an act every copy's step runs.
// The way in (s10-limited-floor; mockup limited-floor, decision 161; DC1 coop_worlds.cpp:14357 ForceRefuseApart, :13723 CallAnswered, DCO-96,
// DCO-97): the floor list's pick of a floor whose one hero another player plays in another place waits, and that player is asked (go there
// too, swap, cancel: sync-story story_ready.cpp). Nothing is asked where someone going plays that hero, nobody does, or its player stands on
// that floor already. A late arriver is told the floor's rule in one line (DCO-12): LateWord.
#pragma once

#include <cstdint>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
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

// A pick held on the floor list (Pick), for the goer's window (view ready_box.cpp CoopSeamSealPickDrawn, mockup frame 01): its goer, the floor's hero, who plays it,
// the call's number. And what the last one came to, for the 6 s it is told (kToldTicks, DC1's note): its answer (nothing: taken back by the goer,
// or the rule met meanwhile). Once agreed to a swap, the hold ends as before it: by the goer's Circle, by its hero's player gone or here, and by
// itself after a minute (kGoTicks), its ask taken back.
struct Held {
    PlayerNo      goer;
    HeroId        hero;
    PlayerNo      keeper;
    std::uint32_t number = 0;
    std::uint32_t floor = 0;     // (story_call Call::floor)
    bool          swaps = false; // its player said swap: the hero trade across places runs (trade.hpp), the pick goes at its yes
    bool          asked = false; // ... its ask is made
};
std::optional<Held> HeldNow();
struct Outcome {
    Held                               held;
    std::optional<story_call::Answer> answer;
};
std::optional<Outcome> LastOutcome();
void                   ResetPick(); // (its line in players' whole-record registry: start.cpp)

// The called player said "go there too": its way out onto the floor is asked as soon as its place lets it go. Nothing with another go of
// its own under way (Going). A frame of the group, every copy alike (sync-story FloorCalls): a go not taken in a minute is said lapsed (DC1
// coop-golapse, its 60 s), and one whose call ended another way than by its yes (the goer's Circle crossed it) is over with it; and at the goer's, a player who said it comes and is not there in 75 s, or lapsed: handed back once, to be told.
// frame_ticks: the clock ticks (60 a second) the group's frame lasts: 2 on a floor, 1 where a menu is the world's (view WorldFrameRate).
void Goes(PlayerNo keeper, PlayerNo goer, const story_call::Call &call);
bool Going(PlayerNo keeper);
std::optional<Held> GoesFrame(int frame_ticks);
// Before each trade::Step: who said "swap" to a floor's call says the trade's yes to its goer's ask, once that ask is here.
void SwapsAgreed();
// The picks and goes as the story question's bytes carry them to an arriver, and sum them.
constexpr std::size_t      kBytes = 4 * (3 * 8 + 1 + 5 * kMaxPlayers);
std::vector<unsigned char> Bytes();
bool                       Take(std::span<const unsigned char> bytes, bool put = true); // false: malformed, nothing taken (put false: only whether they are)

// The line a player who arrives on a floor its group stands on already is told (it missed the floor's opening and its seal picture), or
// "": the floor limits no hero, or nobody here plays that one.
std::string LateWord(PlayerNo arriver);
// What a row does as the floor list's pick is about to ask the floor's seal (DC2_ROW_SEAL: the floor the save names is the one picked), on
// every copy of the goer's group.
void OnPickForTest(void (*act)(int floor));

} // namespace coop::seal
