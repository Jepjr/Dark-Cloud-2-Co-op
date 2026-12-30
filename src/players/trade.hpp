// trade.hpp: the hero trade (plan.md stage 6; design-principles F2, B4; mockup 3, debug\notes\mockups\hero-trade; DC1's
// "Trade characters", DCO-78). Jep, 2026-12-08.
// Each player plays a different character, so a player who wants another's asks that player, and nothing changes until it says
// yes. An ask stands until the asked answers, the asker cancels, or either leaves; the asker stands meanwhile, its pad at
// rest but its Circle, which takes the ask back (players pads.cpp; DC1 DCO-156, DCO-454).
// One place decides: Step, once a tick on every copy, from what each player said (PlayerTickRow.trade: the ask, the answer
// and the cancel are player inputs, as its pad is; each kept as the trade's until a step decides it, Heard) and from the
// game's own request block (a quick-change key whose hero another player plays: Asked). A yes makes the trade due; the place's frame then runs it between two ticks
// (RunDue, bodies.cpp): the Roster's one command for both and the game's own hero change for each of the two.
// Two players who ask each other have both said yes.
// Across places (s9-trade-apart; DC1 coop_prompt.cpp:718): the asked player's group makes the trade first, and the line may be cut at any word. So
// its yes is said in two: the player's yes says it is willing, and nothing is traded; the asker's group, if the ask still stands there, says go; on
// that the asked's group trades and says yes, and the asker's trades as it hears it. The last two are the copies' own, with no player waited for.
// Before the go nothing is traded anywhere, however long the line was cut: either may be named gone, take the ask back and do as it likes. From the go
// to its answer the asker cannot know, so it asks, gives and changes character no more and its gear stays (GearStays), also while the asked is gone:
// a yes always finds it as the asked's group took it, and nothing is put right afterwards. (No order of words does without that wait on one side.)
// From an ask to its answer the asker asks nobody else elsewhere. Whether the game lets the asker change is its own group's to ask, each tick the ask
// stands (Step): one it does not let is taken back. The words go as the players' own among the world's (core world_word.hpp kTrade). An ask between
// two who part or meet ends (Moved).
// Game-free: built into the selftest.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/roster.hpp"

namespace coop {
struct PlayerTradeInput;
struct PlayerTradeBox;
struct PlayerHeld;
}

namespace coop::trade {

// An ask that stands: who asks, who is asked, the character the asker wants.
struct Ask {
    PlayerNo  asker;
    PlayerNo  asked;
    Character wants;
};
// The asker's own ask, or nothing.
std::optional<Ask> AskOf(PlayerNo asker);
// The ask the asked answers now: the lowest asker's (one question at a time), or nothing.
std::optional<Ask> AskTo(PlayerNo asked);

// The player in another place the player's question, or its own ask, is with; nothing when neither is across places.
std::optional<PlayerNo> AcrossWith(PlayerNo player);

// Whether the player's ask still holds it as a question does: until the asked has said its yes. From there the ask waits for the asker's group's go, which is
// said by its step (Step), and no step runs in a place whose every player is held: an asker alone in its place never said it, and the swap never came.
bool AskHolds(PlayerNo asker);

// An own player's question across places ended by its copy, the one it is with answering nothing any more: its word (a no, or the taking
// back) and the end of its hold, in this frame's input together, as a key's are (view QuestionsFrame): the step that decides a word does not
// run in a held place. box, held: the player's, as its copy's next input reads them. Once a question; false: no such question, or its word is said already.
bool EndByWord(PlayerNo player, PlayerTradeBox &box, PlayerHeld &held);

// What has happened to a player's asks and trades, counted (every copy counts alike): a copy's own boxes and sounds follow
// a count that moved.
struct Counts {
    unsigned asked = 0;     // asks the player made that stood
    unsigned refused = 0;   // ... that the asked answered no, or whose yes the game's own rule refused; and picks of a hero somebody gone keeps
    unsigned cancelled = 0; // ... that the player took back
    unsigned traded = 0;    // trades the player was one of the two of
    unsigned apart = 0;     // ... of the refused: picks of a character whose player is in another place, the host's Trade only together on
    unsigned hand_home = 0; // times what its open menu held went to its bag as a yes came in (TakeYesPutIn): the menu reads its hand anew
    friend constexpr bool operator==(const Counts &, const Counts &) = default;
};
Counts CountsOf(PlayerNo player);
// Whom the last of its picks counted in apart was of: who the asker is told to have here (view trade.cpp).
std::optional<PlayerNo> NeedsHere(PlayerNo player);

// The step's own ask: the game's request block, run for the player, answered a character that another player in plays.
void Asked(PlayerNo asker, Character wants);
// Whether the player has said to take its ask back and no step has decided it (Step runs in the field's and the town's own requests alone, never
// at a floor list); and its ask taken back now, in the step, every copy alike (seal.cpp: a held pick's).
bool CancelSaid(PlayerNo asker);
void TakeBack(PlayerNo asker);

// Whether the game lets the player change to the body now (its own rule, asked with the player's actor in).
using MayChange = bool (*)(PlayerNo player, HeroId to);
// The one deciding place, once a tick after every member's request block ran: each player's kept words, in the order said.
void Step(MayChange may);

// A word a player said, kept as the trade's until the step decides it: a frame's input hands it here (players pads.cpp
// PutFrameInputs; a monster form's transform, acts.cpp kForm), so a frame whose step skips the place's request phase (an
// event's start, the event, a sub game, a held frame) loses none, and none is decided where the game takes no change
// request (DCO2-NEW-coop-s7-trade-word-skip; DC1's DCO-336: a command kept, never lost). At most kKeptWords a player: one
// more is dropped, said.
constexpr int kKeptWords = 4;
void Heard(PlayerNo player, const PlayerTradeInput &word);

// A player's words to the other groups, as the look finds them (sync-world tell.cpp): 0 its last ask across places (kTrade's value;
// up, or taken back), 1 and up its group's answer to that row's player's last, and last the character it took unasked (Becomes) or by a trade in its own place, told where a third player is in the session (DC1 coop_worlds.cpp:2177 MemberWordsTick). 0: none said.
// Whether an answer is a yes.
constexpr int kTook = 1 + kMaxPlayers;
constexpr int kWords = 2 + kMaxPlayers;
std::uint32_t WordOf(PlayerNo player, int index);
bool          SaysYes(int index, std::uint32_t word);
bool          HeroWhole(int index, std::uint32_t word); // the player has another's hero by it: a yes, or a trade in its own place (kTook); the hero is said whole beside it
// Another group's word put in, on every copy of this one at one tick. WordFits: one a player can have said.
bool WordFits(int index, std::uint32_t word);
void PutWord(PlayerNo player, int index, std::uint32_t word);
// The asker of this group's own whose ask had its yes put in just now, once: what its open menu holds goes to its bag before the heroes change
// (sync-world words.cpp).
std::optional<PlayerNo> TakeYesPutIn();
void HandHome(PlayerNo player); // (counted: Counts::hand_home)
// Whether what the player's hero wears stays where it is: its group said go and has no answer yet, or the yes is here and the two have not changed yet.
// Asked by whatever moves or uses up gear (acts.cpp, bags.cpp, view menu.cpp).
bool GearStays(PlayerNo player);
// Who has the hero's numbers from here: the Roster's player, or, once another group's yes is in, the one it gave the hero to
// (the bodies change some frames later).
std::optional<PlayerNo> KeeperOf(Character character);
inline std::optional<PlayerNo> KeeperOf(HeroId person) {
    return KeeperOf(Character::Hero(person));
}
// The player becomes the character by no trade, in a place of its own group's (its own quick change; bodies.cpp PlaceBody's hold): the Roster's
// command, and the other groups are told, so it is the same player's there too. The hold never takes one InTrade: its ask or its trade is of the
// character it has (a quick change: Changes, and an ask of it is answered no).
// from_gone: the floor's rule gives it (roster::SetCharacter).
roster::Refusal Becomes(PlayerNo player, Character now, bool from_gone = false);
// The same till the next place starts, where a scene's fight is written for that hero alone (scene_hero.ipp); GoesBackTo: whom its player picked, while it
// is so (the same word carries it).
roster::Refusal          BecomesHere(PlayerNo player, Character now);
std::optional<Character> GoesBackTo(PlayerNo player);
roster::Refusal          BecomesAgain(PlayerNo player, Character picked); // ... and it is
// The character it last took that way, by the word every copy has of it; nothing: it never did, and plays whom it picked or traded for.
std::optional<Character> BecameUnasked(PlayerNo player);
bool InTrade(PlayerNo player);
// Who is in this place changed (bodies.cpp StepOut, JoinPlace): an ask that was up between two who part ends there (DC1
// coop_prompt.cpp:260 EndQuestionApart), and one made across places between two who are in one now (StepApartTrade).
void Moved();
// The trade's rows as an anchor carries them (link RowsBytes), and an arriver's take of them; false: malformed, none taken (`put` false: only whether they are).
std::vector<unsigned char> Bytes();
bool                       Take(const unsigned char *bytes, std::size_t size, bool put = true);

// The trade a yes made due and that has not run yet: its two players, the lower first.
struct Due {
    PlayerNo first;
    PlayerNo second;
};
std::optional<Due> DueNow();
// The due trade, and the lowest pending change, that can run now: nothing while a player it changes waits (players free.hpp HoldsChange). One
// player's wait holds no other's own change; a due trade that waits lets no other trade be asked or said yes to until it ran (AnyDue).
using Waits = bool (*)(PlayerNo player);
std::optional<Due> DueToRun(Waits waits);
// The due trade ran (the Roster's command and the two changes).
void Ran();

// A quick change to a body no other player's character is (one player alone; the Ridepod, a monster form) is the player's own:
// the game's change for that player alone, run as a due trade is (on every copy, between two ticks, the player's actor in).
// Changes: the step's request pass found one (the game's own request block, run for the player, answered it). ChangeNow: the
// lowest player's pending change. ChangeRan: it ran. ChangeRefused: it may not run, the hero another's since the pick (counted as refused).
struct Change {
    PlayerNo player;
    HeroId   to;
};
void Changes(PlayerNo player, HeroId to);
// A player's pick of a hero or form, in the step (the game's request block answered it, or its Character page said it):
// an ask of the player whose character it is, or a refusal: that player gone and the character kept for its return, or in another place with the host's Trade
// only together on (true: nothing changes now), else the player's own change (false). A sealed floor's agreed swap asks by Asked, past that
// setting, as in DC1 (coop_worlds.cpp:14885): it is the called player's own answer to the floor's rule.
bool Request(PlayerNo player, HeroId wants);
// A player's pick in its own menu, in the step (the Character page's hero, the Monster Transform's form): an ask of the player
// whose character it is (gone: refused, as Request), else, where the game lets the player change now (may), its own change; else nothing.
void Pick(PlayerNo player, HeroId wants, MayChange may);
std::optional<Change> ChangeNow();
// A trade or a change of its own is due for the player: its body is loaded by that.
bool LoadDue(PlayerNo player);
std::optional<Change> ChangeToRun(Waits waits);
bool                  Changing(PlayerNo player); // a change of the player's is pending
void ChangeRan(PlayerNo player);
void ChangeRefused(PlayerNo player);
// A pick refused before it was asked of anybody (counted as refused: the game's refusal sound on the player's own screen).
void PickRefused(PlayerNo player);
// Whether the monster at that place in the game's box is a character (`lets`: the game's own rule, own_life.hpp GameLets) whom another player plays, or
// keeps for its return.
bool PlayedByAnother(PlayerNo player, int kind, bool (*lets)(Character));

// The copy's start: the checksum's part "trade". The record registry's line (players\start.cpp): a leaving player's asks,
// the asks to it and a due trade it is one of end.
void Start();
// A player named gone while elsewhere: every ask of its, and of it, ends as one taken back or answered no, and who was bound to it is free (its
// group may never answer), but one whose group said go. The words' numbers go on, and a trade that is due runs: a yes was said, and its copy has or will have the same.
void AsksOver(PlayerNo player);
void ResetPlayer(PlayerNo player);

} // namespace coop::trade
