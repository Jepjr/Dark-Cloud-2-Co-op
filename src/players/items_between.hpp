// items_between.hpp: an item given to a player, or asked of one (s10-items-pages; decision 166; mockup debug\notes\mockups\send-items, A).
// Jep, 2026-12-21. DC1's answer: coop_inventory.cpp's Send (DCO-184: one step on one tick, refused and nothing moves; DCO-679: a send to a
// player elsewhere lands there) and, for the ask, which DC1 has not, the hero trade's question (trade.hpp).
// An item on its way is a parcel: it has an id of its own and lies in its giver's record, whole, from the act that takes it out of the
// giver's hand or bag. The receiver's record keeps a receipt for each id: landed, or full. Both are acts, run by every copy at one tick:
//   - The give, or a yes: the receiver's room is looked at first; none, and nothing moves. Else the item is in the parcel, in no bag.
//   - The landing: asked by the receiver's own copy, by the game's own bag routines, whole or not at all. A parcel with a receipt never
//     lands again. The receiver's copy asks only once its own last words are in here (SetWordsWait), so a bag that comes with its player
//     from another group is that player's before anything is laid into it.
//   - Back: a parcel whose receipt says full, or whose receiver said it quit, goes back into its giver's bag, asked by the giver's copy (one who
//     quit too: by the step). To a receiver who is gone without a word, a link that dropped, it stays on its way: that copy plays on by itself,
//     may have landed it, and comes back with its bag and its receipt. One who never comes back has it in its bag from the next load on.
//   - A cut: the frames around it are played on both sides, each with the other's players gone, so an act ends the same whoever is gone.
//   - A save: a parcel that has not landed is in no bag, so it goes into the bags file by itself (bags.cpp TakeBags), and that save's load lays it
//     into its receiver's bag, or its giver's where there is no room; what was on its way in the world before the load is that world's (Forget).
// So an item is in one bag or on its way, whoever leaves, whatever a cut link's two sides had of it (DC1 DCO-788); what is left open is in the
// ledger (DCO2-NEW-coop-s10-items-pages, DCO2-NEW-coop-s10-items-away).
// A Resurrection Powder used on a fallen player from anywhere (s10-revive-from-afar) is a parcel too, marked so (items_words.hpp kToRevive): it lands by
// the game's own use of it on that player's hero, in no bag; and where the player lies down no more it goes back as one with no room does (DC1 DCO-4206).
// An ask is its asker's record (whose bag, the item, how many), the owner's answer the owner's record, by the ask's id: a question is open
// while the owner's last answer to that asker has another id. The item is followed by what it is, not by its place (things have ids).
// A weapon taken from a profile that is away (s10-items-away; decision 167): nobody is asked, but one player's group decides: the take names the
// lowest player in the session as it is asked (but none who was gone with a take of the same taker's before), so one take is decided once, whoever comes in meanwhile. (Two takes of one weapon may name two, if a lower player comes in
// beside the second taker in the frames before the first is answered: then the lower giver's stands and the other is taken back, items_words.hpp GivenTwice.) That player quits:
// the take is over, and may be asked anew. It is gone without a word (a crash, a link that dropped): the taker's group names the next lowest, under the same id, and
// what the one gone had decided of it, should it come back with that, counts no more (items_words.hpp TakeMoves). A take is its taker's record (whose bag, the weapon, who decides), the
// answer the deciding player's, and the weapon goes as a parcel of that player's that names the profile it came from. A group that hears
// the parcel's id takes the weapon out of its own copy of that bag, and puts it back as it hears the id go (it had no room).
// Every player's record goes to the other groups as its own words (core world_word.hpp kItems), so near and far are one path.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "coop/core/player_types.hpp"

class CGameDataUsed;

namespace coop {
struct PlayerAct;
}

namespace coop::between {

inline constexpr int kParcels = 4;   // a player's items on their way at one time; one more waits in the hand
inline constexpr int kReceipts = kParcels * (kMaxPlayers + 1); // more than the parcels every player can have on their way to one, its own of an away bag's too (kMaxPlayers of them)
inline constexpr int kCells = 27;    // an item's bytes, in fours
inline constexpr int kParcelWords = kCells + 3;
inline constexpr int kAskWords = 5;
inline constexpr int kTakeWords = 6;
inline constexpr int kWords = kParcels * kParcelWords + kReceipts + kAskWords + kTakeWords + 3 * kMaxPlayers;
static_assert(kReceipts > kParcels * kMaxPlayers, "a receipt is kept as long as its parcel is there");

// How an ask, a give or a parcel ended.
enum class End : std::uint8_t { kNone, kGiven, kKept, kGone, kFull, kBusy, kUp, kCount }; // kBusy: every parcel of the giver's is on its way still; kUp: the player it was to get up lies down no more
struct Ended {
    std::uint32_t id = 0;
    End           end = End::kNone;
};

// Whether the game lets the item go at all (else it is dimmed: a key item, one the game never lets be thrown away). The owner's values in the game.
bool MayGo(CGameDataUsed *item);
// A new id's range: made by the giver's or the asker's own copy (view).
inline constexpr std::uint32_t kIdMost = (1u << 29) - 1;

// The acts, as a player's own menu or box asks them.
PlayerAct GiveAct(PlayerNo to, int place, int count, std::uint32_t id);                                // the hand's, at that place if it is free
PlayerAct ReviveAct(PlayerNo fallen, std::uint32_t id);                                                    // one Resurrection Powder of the hand's, used on that player wherever it lies
PlayerAct AskAct(PlayerNo of, int place, const CGameDataUsed &item, int count, std::uint32_t id);      // count: how many at most
PlayerAct TakeAct(std::uint32_t profile, int place, const CGameDataUsed &item, std::uint32_t id);        // a weapon of a bag that is away (bags.hpp AwayBags)
// Whether the item may be taken from a bag that is away: a weapon the game lets go. The bag in the game.
bool MayTake(CGameDataUsed *item);
PlayerAct TakeBackAct(std::uint32_t id);
std::uint32_t IdOf(const PlayerAct &act); // the id an act names
PlayerAct AnswerAct(PlayerNo asker, std::uint32_t id, bool yes);
// In the step, in the player's pass (acts.cpp).
void Run(PlayerNo player, const PlayerAct &act, CGameDataUsed *hand);

// A player's ask that is not answered; the one an owner answers now, the lowest asker's.
struct Ask {
    PlayerNo      asker;
    PlayerNo      of;
    std::uint32_t id = 0;
    int           item_no = 0;
    int           count = 0;
};
std::optional<Ask> AskOf(PlayerNo asker);
std::optional<Ask> AskTo(PlayerNo owner);
// Where the item of an ask is in its owner's bag now, and how many of it a yes gives; nothing: it is gone.
struct Found {
    int place = 0;
    int count = 0;
};
std::optional<Found> Find(const Ask &ask);
// How the player's last ask, and its last give, ended.
Ended AskEnded(PlayerNo asker);
Ended GiveEnded(PlayerNo giver);
Ended TakeEnded(PlayerNo taker);
bool  Takes(PlayerNo taker); // its last take is not answered yet
// The last parcel that landed in the player's bag, for its notice.
struct Landed {
    std::uint32_t                        id = 0;
    std::optional<PlayerNo>              from; // (nothing: an away bag's)
    std::span<const std::uint32_t>       item; // (its bytes in fours, while its giver has given no other since)
};
Landed LastLanded(PlayerNo player);

// Once a tick on every copy, after the acts: an ask whose item its owner no longer has is over; asks of who is gone too.
void Step();

// What the player's own copy has to ask now: a parcel's landing, or its way back. Once a frame, for a player of this copy.
std::optional<PlayerAct> ActToAsk(PlayerNo player);
// Whether words of the player's own are still on their way into this copy's group (the link's; none: never).
void SetWordsWait(bool (*waits)(PlayerNo player));

// The player's words, as sync-world tells and puts them (tell.cpp, words.cpp).
std::uint32_t WordOf(PlayerNo player, int index);
bool          WordFits(int index, std::uint32_t word);
void          PutWord(PlayerNo player, int index, std::uint32_t word);

std::vector<unsigned char> Bytes();
bool                       Take(const unsigned char *bytes, std::size_t size, bool put = true); // false: not this build's, nothing taken (put false: only whether they are)
void                       Start();
// The parcels that have not landed now, for a save; the bag in the game takes the item whole (overflow: the places past the bag's own too), or
// stays as it was: false; the world is another now (a save's load, a new game).
struct OnItsWay {
    PlayerNo                     from;
    PlayerNo                     to;
    std::uint32_t                away = 0; // the profile it came from, away (0: `from` gave it)
    const std::uint32_t         *item = nullptr; // (kCells of them)
};
std::vector<OnItsWay> OnTheirWay();
bool                  PutInGame(CGameDataUsed &item, bool overflow);
// A thing of the player's own back into its bag, the places past it too (s9-trade-gear). No room, or an item in its open menu's hand: it is a
// parcel of the player's to itself, on its way back (GoesBack) till there is room, saved and told as every parcel. False: neither, four are on
// their way. id: alike on every copy, never used before.
enum class Returned : std::uint8_t { kIn, kOwed, kNo };
Returned              GiveBack(PlayerNo player, CGameDataUsed &item, std::uint32_t id);
// A thing the player's bag had no place for is the player's own from here, a parcel owed till there is room (items_words.hpp WaitsInBag, with the rule of who lands
// it). alike: its number among those of its bytes that wait for this profile, so every group names it by one id, whenever it hears of it; nothing: it is one more.
// False: four are on their way.
bool                  Waits(PlayerNo player, std::span<const unsigned char> item, std::optional<int> alike = std::nullopt);
// The same, one more of the player's: past the four, keep() has it.
void                  WaitsElse(PlayerNo player, std::span<const unsigned char> item, const std::function<void()> &keep);
void                  Forget();
// The seat's profile has another seat now, or none (bags.cpp Give): what is on its way to it goes there; none: those items, on their way no more.
std::vector<std::array<std::uint32_t, kCells>> Reseat(PlayerNo seat, std::optional<PlayerNo> now);
void                       ResetPlayer(PlayerNo player);

} // namespace coop::between
