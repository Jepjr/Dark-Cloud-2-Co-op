// downs.hpp: a player with no life lies down while another of its group stands, and the others play on (debug\notes\death-rule.md
// rules 1, 2 and 5; decision 117). Internal to players. Jep, 2026-12-20.
// DC1's answer: coop_combat_attack.ipp's down (down only while a reviver stands; with everyone down the game's own death), DCO-428
// (every player by one rule, player 1 too), DCO-513 (life given back while lying down gets the player up), DCO-284 (one game over).
// DC2's fall is the hero's own death program (actionchara.cpp: ACTION_PROG_DEAD, max.luau on_death) and the floor script's event
// 1200, the defeat sequence (lib\event\dungeon.luau run_defeat_sequence), which pauses the floor and ends at the title. Here the
// death program still runs in the player's pass; the event is written only when nobody of the place stands, and its way out then
// goes to the dungeon's town with half of each purse, by the floor menu's own way there (DngMenuMove).
// A fallen player's own box and the question beside it are view's (down_box.cpp, mockup downs 01, 01b, 02; decision 161): what they
// take is the player's act (kDownLeave, kRevive, kHelp), run here by every copy's step in the player's pass.
// A Ridepod or monster form at its end is no down: its player goes back to its own hero (rule 4, DCO2-NEW-coop-s10-breakdown),
// after the game's own breakdown (DCO2-NEW-coop-s10-breakdown-show).
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "coop/core/player_types.hpp"

class CEffectScriptMan;

namespace coop {

// Whether the player lies down now (its hero fell while another member stood, and has no life yet).
bool LiesDown(PlayerNo player);
// ... or, of a player in another place, as its own word says (PlayerAway::down). DownWordOf: that word of any player, its calls for help in it.
bool          LiesAnywhere(PlayerNo player);
std::uint32_t DownWordOf(PlayerNo player);
// Whether a friend may use a Resurrection Powder on the player from the Items page wherever the two are: Revive from anywhere is on, it lies down
// with no defeat running, and has a life a powder reaches (own_life.hpp).
bool RevivedFromAnywhere(PlayerNo fallen);
// Whether the player's Ridepod or monster form stands broken down, its hero about to take over; and whether its breakdown message is up,
// waiting for its player's press (the view's).
bool BreaksDown(PlayerNo player);
bool HeroSafe(PlayerNo player); // at rest while the others play on: no monster's target, and no hit counts
void SafePass(PlayerNo player, void (*pass)()); // a pass of the step for a player; no poison and no drain of a form takes life of a safe hero in it
bool BreakdownWaits(PlayerNo player);
// Whether the form the player is in now is the monster form (else the Ridepod or its hero): the Roster's HeroOf names the person only.
bool InMonsterForm(PlayerNo player);
// Whether the player lying down is up at its next pass: its hero has life again, or its broken form's own hero can take over. Its box goes
// then, not at that pass: a box holds the world while everyone else here is in a menu (players.hpp HoldFrame), and a held world runs no pass.
bool GetsUp(PlayerNo player);
// Whether the player lying down has nobody standing for it any more: the defeat runs at its next pass, and its box goes first, for the same reason.
bool LiesForNobody(PlayerNo player);
// Whether the defeat of everyone down runs (its event written, its way out not taken yet): nobody's box is up then.
bool DefeatRuns();
// An event's script asked for GAME OVER's picture (CoopSeamEventFileAsked): on a floor of a session it is the defeat, whoever is down, and nobody sees
// it. DefeatPicturePast: a script names the picture's file or its sheet; true: a defeat's, which is passed over (CoopSeamEventScriptRan). SetDefeatWord: what the view says of it, run as the floor ends (players includes no view).
void DefeatPictureAsked();
bool DefeatPicturePast(std::string_view name);
void SetDefeatWord(void (*word)());
// A script set the place's exit flag, with no ending playing (link CoopSeamSceneExit): a loss of its own (debug\test\selftest\test_scene_exits.py names every
// such script). On a floor it is the defeat, its way out decision 117's. In the train's chase (map s03) everyone goes to the locomotive before it (map
// s08): true, the flag is taken back.
bool SceneLost();
// The fallen player's calls for help on the floor it is on (kHelp), here or in another place: a count, the same on every copy (view shows each new one).
std::uint32_t HelpCalls(PlayerNo player);
// Whether the player's bag holds one of the game's item item_no (its board and overflow places, as SearchItemOnItemBrd reads them).
bool BagHolds(PlayerNo player, int item_no);
// The fallen player a standing member of the place may revive now: lying down, in the place, within the game's check reach of its body.
std::optional<PlayerNo> FallenBeside(PlayerNo reviver);
// What a revive is offered by: the fallen player beside, and what else would have the press (the eye view, a blow, a talk, a box or menu of the
// player's own). ReviveOffer: the one answer for the mark over the head and for the press, so the mark is there exactly when a press would revive
// (DC1 DCO-280, coop_interact_marks.ipp ReviveOffered: the red "!" and the Cross by one rule).
struct ReviveLook {
    std::optional<PlayerNo> beside;
    bool                    eye_view = false;
    bool                    may_act = false; // the game's own CheckRunEvent
    bool                    busy = false;    // free.hpp NotFree
    bool                    held = false;    // its own menu, pause or question has its pad (PlayerHeld)
};
struct ReviveOffer {
    bool                    mark = false;
    std::optional<PlayerNo> asks; // the press is the revive's, of this one
};
constexpr ReviveOffer OfferRevive(const ReviveLook &look, bool press) {
    if (!look.beside || look.eye_view || !look.may_act || look.busy || look.held) {
        return {};
    }
    return press ? ReviveOffer{false, look.beside} : ReviveOffer{true, std::nullopt};
}
// In the passing player's event check (taker.cpp), where the game's own check found nothing for a press: beside a fallen player the game's own mark
// is asked for, and a confirm press is the revive question's and nothing else's, never on to the hero's blow; its own copy brings the question
// up (view down_box.cpp).
void ReviveCheck(PlayerNo player);

// What a fallen player's box pays for its way out (kDownLeave's quantity).
enum class DownPay : int { kHalf = 1, kEscapePowder = 2 };
// The acts' (acts.cpp, in the player's pass, every copy at one tick): a fallen player's way out to the dungeon's town, as the escape
// item's (menusys.cpp: the menu's close on MENU_END_DNG_MOVE, floor 0), paying for it; a standing player's Resurrection Powder used on
// the fallen hero beside it (fallen: its number; the hero's index, or nothing: no revive now); a call for help.
void DownLeave(PlayerNo player, int pay);
std::optional<int> ReviveHero(PlayerNo reviver, int fallen);
// A friend's powder is here (items_between.cpp Land, in the fallen player's pass): the hero it goes to; nothing: the player lies down no more, or the
// defeat runs, and the powder goes back.
std::optional<int> PowderReaches(PlayerNo fallen);
void CallForHelp(PlayerNo player);

// The record registry's lines (start.cpp) and the checksum's part (DownsStart).
void ResetDown(PlayerNo player);
void ResetDefeat();
void DownsStart();

} // namespace coop
