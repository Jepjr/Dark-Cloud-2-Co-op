// loan.cpp: the hero loan (loan.hpp). Jep, 2026-12-09.
#include "coop/players/loan.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/item_rule.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/place_lead.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/ship_battle.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/arrival_document.hpp"
#include "coop/state/checksum.hpp"
#include "coop/core/log_line.hpp"

namespace coop::loan {
namespace {

constexpr int kPersons = static_cast<int>(std::extent_v<decltype(CUserDataManager::chara_data)>); // the persons with a record
constexpr int kEquips = static_cast<int>(std::extent_v<decltype(CHARA_DATA::equip)>);
static_assert(HeroId(HeroId::Kind::Max).chr_no() < kPersons && HeroId(HeroId::Kind::Monica).chr_no() < kPersons);
// A lent person's own items are known by its kept record, never by a mark written into the game's record: the loan changes
// nothing of the world while it lasts (a saved moment's replay sums the whole record each tick). An equip slot whose item
// number is not the kept record's holds an item that came from a bag; the person's own item for that slot is the bag item
// equal to the kept one in every byte (an item in a bag does not change), else the first with its number (its experience grew
// while it was equipped).

// SHARED, lifetime: session. The loans: each person lent now, its own record as the story left it when its loan began (put
// back at the loan's end and into every save image), and the player who plays it (whose bag takes back what came from a bag).
// Carried to a joiner and summed (the part "loan"); sum: carried. Written only by Step and SaveLoaded; a copy with no player in holds none.
// With them Monica's own monster form (MonicaForm): a joiner's is its document's, which every save image has.
struct Loans {
    bool          lent[kPersons]{};
    CHARA_DATA    own[kPersons]{};
    unsigned char player[kPersons]{}; // its number, 0: none
    bool          had[kPersons]{};    // the story has had it before (StoryHad): its record stays as it is played, none is kept
    bool          stepped = false; // Step has run in this world: before, who is lent is what it will find (LentBits)
    bool          form_known = false;
    s16           form = -1;
};
Loans g_loans;

// SHARED, lifetime: tick. Around one game call that runs alike on every copy, nothing kept between two calls: the story's
// change check open (CoopSeamStoryPartyRead: nothing is lent to the reads inside); a party read inside a condition
// (CoopSeamHeroLoanLend: the party bits it lends to and the story's, put back after); while a save's image is built and its
// bags are taken (CoopSeamSaveImageLoans), the game's record and every bag as they were, put back after.
struct Bracket {
    int                        story_reads = 0;
    std::optional<u16>         change; // the game's change bits, while a defeat's check runs without the heroes others play
    bool                       lending = false;
    u16                        party = 0;
    bool                       image = false;
    bool                       live_kept[kPersons]{};
    CHARA_DATA                 live[kPersons]{};
    s16                        active = 0;
    s16                        form = 0;
    CGameDataUsed              worn[kPersons][std::extent_v<decltype(CHARA_DATA::active_item)>]{}; // each person's active places
    std::vector<unsigned char> in_game;            // the item board the game's record holds
    std::vector<unsigned char> boards[kMaxPlayers]; // each player's own bag record
    std::vector<std::int16_t>  keys;                // the world's key items, as this save holds them
    std::unique_ptr<MenusAsHome> menus;             // ... and what the players' menus have off their bags, home for the image
};
Bracket g_bracket;

// Which records a list of pieces has: each person's, and the item board.
struct Follows {
    bool hero[kPersons]{};
    bool board = false;
};
// LOCAL, lifetime: tick (written by the image one MakeAnchor builds, read right after it: AsPlayed). What this copy's last image was given otherwise
// than as it is played; each image writes it whole.
Follows g_image_differs;

template <class... Args> void Say(const char *format, Args... args) {
    coop::LogLine(format, args...);
}

void CopyRecord(CHARA_DATA &to, const CHARA_DATA &from) {
    std::memcpy(static_cast<void *>(&to), static_cast<const void *>(&from), sizeof to);
}

bool SameItem(const CGameDataUsed &a, const CGameDataUsed &b) {
    return std::memcmp(static_cast<const void *>(&a), static_cast<const void *>(&b), sizeof a) == 0;
}

// The persons whose bit of the story's party a read sees lent: each person lent now, unless the story itself reads.
unsigned Lent() {
    return g_bracket.story_reads > 0 ? 0u : LentBits();
}

// Whether the player plays in another place: its bag and its hero's record are written by its own copy alone, which tells what a loan's end changed of
// them. So does the copy of one named gone that did not say it quit: it may play on, and tells what its player did as it returns.
bool Elsewhere(std::optional<PlayerNo> player) {
    if (!player) {
        return false;
    }
    const roster::Entry row = roster::Of(*player);
    return row.state == roster::Member::kGone ? !row.said_quit : roster::In(*player) && SessionRow(*player).away.away;
}

// Whether the place holds the person's own item: the kept one in every byte, or by its number.
bool IsOwn(const CGameDataUsed &place, const CGameDataUsed &own, bool exact) {
    return exact ? SameItem(place, own) : place.used_type == own.used_type && place.item_no == own.item_no;
}
bool InBagOf(PlayerNo player, const CGameDataUsed &own, bool exact) {
    const std::optional<LiveBag> bag = LiveBagOf(player);
    for (std::size_t i = 0; bag && i < std::extent_v<decltype(CUserDataManager::used_data)>; ++i) {
        CGameDataUsed place;
        std::memcpy(static_cast<void *>(&place), bag->board + i * sizeof place, sizeof place);
        if (IsOwn(place, own, exact)) {
            return true;
        }
    }
    return false;
}

// One equip slot of a lent person whose item came from a bag, on its way back (with a bag in the game's record): exact, the
// pass that looks for the kept item byte for byte (every bag first), else for its number.
struct Back {
    int  person;
    int  slot;
    bool exact = true;
    bool done = false;
};

// The person's own item for the slot is in the bag in game: the game's own swap, as the equip made it, the other way.
void SwapBack(void *arg) {
    Back                &back = *static_cast<Back *>(arg);
    CUserDataManager    *user = GetUserDataMan();
    const CGameDataUsed &own = g_loans.own[back.person].equip[back.slot];
    for (CGameDataUsed &place : user->used_data) {
        if (IsOwn(place, own, back.exact)) {
            GameDataSwap(&place, &user->chara_data[back.person].equip[back.slot], 0);
            back.done = true;
            return;
        }
    }
}

// The person's own item is in no bag (sold, used up): the slot's item goes to a free place of the bag in game.
void PutInBag(void *arg) {
    Back             &back = *static_cast<Back *>(arg);
    CUserDataManager *user = GetUserDataMan();
    if (CGameDataUsed *place = user->SearchSpaceUsedDataPtr()) {
        place->CopyGameData(&user->chara_data[back.person].equip[back.slot]);
        user->chara_data[back.person].equip[back.slot].Init();
        back.done = true;
    }
}

// Monica's active items go to the bag in game by the game's own rule for her leaving the party (LeaveMonicaItemCheck, the
// story's _LEAVE_MONICA_ITEM_CHECK).
void ActiveBack(void *) {
    LeaveMonicaItemCheck();
}

// Monica out of the story's party with quick items on her as her loan begins: the story took her out in another place, whose scene gave back only what
// it knew of (its own record of her), so here they go to her player's bag as in that scene, before her record is kept (else they come back with it).
void QuickItemsBack(const CUserDataManager *user, PlayerNo player) {
    const auto &items = user->chara_data[HeroId(HeroId::Kind::Monica).chr_no()].active_item;
    if (std::ranges::any_of(items, [](const CGameDataUsed &item) { return item.item_no > 0; })) {
        keys::Moved(); // (moved: nothing is spent or found)
        WithBagInGame(player, ActiveBack, nullptr);
    }
}

// Items are game progress and save as usual (DC1's rule): before a lent person's own record goes back (its loan's end, a
// save's image), each item that came to it from a bag goes back to a bag: an equip slot holding another item number than the
// kept record's swaps back with the person's own item where that is (any player's bag), else goes to a free place of the bag
// of the player who plays it; its active items go to that player's bag. What is left on the record is the loan's alone.
// ends: the loan is over (else a save's image, whose bags are all put back after). Then a bag of a player in another place is not written: where the
// person's own item lies in one, it is that player's from here, and the person keeps what they have on, so neither is lost or there twice.
void ReturnItems(int person, bool ends) {
    CUserDataManager *user = GetUserDataMan();
    const std::optional<PlayerNo> keeper = PlayerNo::FromNumber(g_loans.player[person]);
    for (int slot = 0; slot < kEquips; ++slot) {
        CGameDataUsed &item = user->chara_data[person].equip[slot];
        CGameDataUsed &own = g_loans.own[person].equip[slot];
        if (item.item_no <= 0 || item.item_no == own.item_no) {
            continue;
        }
        Back      back{person, slot};
        const int item_no = item.item_no;
        bool      stays = false; // (its own item is in a bag elsewhere)
        for (const bool exact : {true, false}) {
            back.exact = exact;
            for (PlayerNo player : AllPlayers()) {
                if (!back.done && !stays && own.item_no > 0 && !(ends && Elsewhere(player))) {
                    WithBagInGame(player, SwapBack, &back);
                }
            }
            for (PlayerNo player : AllPlayers()) {
                stays = stays || (!back.done && own.item_no > 0 && ends && Elsewhere(player) && InBagOf(player, own, exact));
            }
        }
        if (stays) {
            own.CopyGameData(&item); // (the record that goes back has it on)
            Say("players: hero %d keeps item %d (slot %d): its own is in a bag in another place", person, item_no, slot);
            continue;
        }
        if (!back.done && keeper) {
            WithBagInGame(*keeper, PutInBag, &back);
        }
        if (!back.done) {
            Say("players: hero %d's item %d (slot %d) found no place in a bag", person, item_no, slot);
        }
    }
    if (keeper && person == HeroId(HeroId::Kind::Monica).chr_no()) {
        WithBagInGame(*keeper, ActiveBack, nullptr);
    }
}

// The story has had this person in its party before and took it out for a while (Monica, from Mount Gundor's floor 16 and from chapter 7's
// end): what it wins on loan is its own. By the story's own progress, which Monica's joining sets to 4 (s02b's cutscene_monica_joins) and
// nothing after sets lower. Max is never taken out.
// Asked as a loan begins, for the whole of it: her first joining in another place moves the progress here before her own copy meets it.
bool StoryHad(int person) {
    constexpr int kMonicaJoined = 4;
    return person == HeroId(HeroId::Kind::Monica).chr_no() && GetSaveData()->game_progress >= kMonicaJoined;
}

void SaveBoard(std::vector<unsigned char> &to, const void *from, std::size_t size) {
    to.assign(static_cast<const unsigned char *>(from), static_cast<const unsigned char *>(from) + size);
}

void LoanPart(PlayerNo player, state::Fields &fields) {
    const std::optional<HeroId> hero = roster::Of(player).character.Person(); // (one who dropped has its loan still)
    const int                   person = hero && roster::HolderOf(Character::Hero(*hero)) == player ? hero->chr_no() : -1;
    const unsigned char         lent = person >= 0 && person < kPersons && g_loans.lent[person] ? 1 : 0;
    fields.Field("lent", &lent, 1);
    fields.Field("Monica's form", &g_loans.form, sizeof g_loans.form);
    if (lent != 0) {
        fields.Field("own record", &g_loans.own[person], sizeof g_loans.own[person]);
        fields.Field("player", &g_loans.player[person], 1);
        fields.Field("had", &g_loans.had[person], 1);
    }
}

} // namespace

// The loops a player plays a person in (Step).
static bool InWorld() {
    return PortLoopNo == LOOP_DUNGEON || PortLoopNo == LOOP_EDIT;
}

bool MonicaMet() {
    const int               monica = HeroId(HeroId::Kind::Monica).chr_no();
    const CUserDataManager *user = GetUserDataMan();
    return StoryHad(monica) || (user != nullptr && (user->party_member >> monica & 1u) != 0);
}

bool MonicaLeaves(bool ends) {
    const std::optional<PlayerNo> holder = roster::HolderOf(Character::Monica()); // (one who dropped keeps her, and its bag is still the session's)
    if (!holder) {
        return false;
    }
    if (!ends && Elsewhere(holder)) {
        return true; // (they stay on her: QuickItemsBack, as her loan begins where her player is)
    }
    bool ran = false; // (a player with no bag: the act is not run)
    WithBagInGame(*holder, [](void *arg) {
        LeaveMonicaItemCheck();
        *static_cast<bool *>(arg) = true;
    }, &ran);
    return ran;
}

std::int16_t MonicaForm() {
    const CUserDataManager       *user = GetUserDataMan();
    const std::optional<PlayerNo> hers = roster::PlayerOf(Character::Monica());
    if (user == nullptr) {
        return g_loans.form;
    }
    if (!g_loans.form_known) { // (the session's or the loaded save's first ask: nobody's body has written over it yet)
        g_loans.form_known = true;
        g_loans.form = user->monster_id;
    } else if (const unsigned char *held = hers && BodyOf(*hers) != nullptr ? swap::ValueAt(*hers, &user->monster_id) : nullptr) {
        std::memcpy(&g_loans.form, held, sizeof g_loans.form);
    }
    return g_loans.form;
}

namespace {
// The loans under way, as party bits.
unsigned UnderWay() {
    unsigned bits = 0;
    for (int person = 0; person < kPersons; ++person) {
        bits |= g_loans.lent[person] ? 1u << person : 0u;
    }
    return bits;
}
} // namespace

unsigned LentBits() {
    if (const CUserDataManager *user = GetUserDataMan(); !g_loans.stepped) {
        return user != nullptr && InWorld() ? lead::Lends(user->party_member, UnderWay()) : 0u;
    }
    return UnderWay();
}

namespace {
// Each loan that begins or ends now; elsewhere: those alone of heroes whose players are in another place.
void Settle(CUserDataManager *user, bool elsewhere) {
    const unsigned lends = lead::Lends(user->party_member, UnderWay());
    int            in = 0;
    unsigned char  whose[kPersons]{};
    for (PlayerNo player : AllPlayers()) {
        in += roster::In(player) ? 1 : 0;
        const std::optional<HeroId> hero = roster::Of(player).character.Person(); // (a badge has no record of the story's to lend)
        if (hero && roster::HolderOf(Character::Hero(*hero)) == player) {
            whose[hero->chr_no()] = static_cast<unsigned char>(player.number());
        }
    }
    for (int person = 0; person < kPersons; ++person) {
        const bool joined = (user->party_member & (1u << person)) != 0;
        const bool lend = (lends & (1u << person)) != 0;
        // (whose the loan is, or is to be)
        const bool away = Elsewhere(PlayerNo::FromNumber(g_loans.lent[person] ? g_loans.player[person] : whose[person]));
        if (elsewhere && !away) {
            continue;
        }
        if (lend && !g_loans.lent[person]) {
            if (const std::optional<PlayerNo> hers = PlayerNo::FromNumber(whose[person]); hers && !away && person == HeroId(HeroId::Kind::Monica).chr_no()) {
                QuickItemsBack(user, *hers);
            }
            g_loans.had[person] = StoryHad(person);
            if (!g_loans.had[person]) {
                CopyRecord(g_loans.own[person], user->chara_data[person]);
            }
            g_loans.lent[person] = true;
            Say("players: hero %d lent (players in %d, story party %d)", person, in, static_cast<int>(user->party_member));
        } else if (!lend && g_loans.lent[person]) {
            const bool had = g_loans.had[person];
            if (!had) {
                keys::Moved(); // (a record put back spends and finds nothing)
            }
            if (!had && !away) { // (away: as its player's copy last told it, till that copy ends the loan and tells what changed: its bag and its record agree throughout)
                ReturnItems(person, true);
                CopyRecord(user->chara_data[person], g_loans.own[person]); // the story's record stands from now on
            }
            g_loans.lent[person] = false;
            g_loans.own[person] = CHARA_DATA{};
            g_loans.player[person] = 0;
            g_loans.had[person] = false;
            Say("players: hero %d's loan ends (%s): its own record %s", person, joined ? "the story joined it" : "nobody's any more",
                had ? "stays as it was played" : away ? "is as its player's copy tells it" : "is back");
        }
        if (g_loans.lent[person] && whose[person] != 0) {
            g_loans.player[person] = whose[person];
        }
    }
}
} // namespace

std::uint32_t PartyWord(int chr_no) {
    const CUserDataManager &user = *GetUserDataMan();
    const std::uint32_t     change = chr_no < kPersons ? user.chara_change >> chr_no & 1u : 0u;
    return (user.party_member >> chr_no & 1u) | change << 1;
}

void PartyHeard(int chr_no, std::uint32_t word) {
    CUserDataManager *user = GetUserDataMan();
    (word & 1u) != 0 ? user->JoinPartyMember(chr_no) : user->LeavePartyMember(chr_no);
    if (chr_no < kPersons) {
        (word & 2u) != 0 ? user->EnableCharaChange(chr_no) : user->DisableCharaChange(chr_no);
    }
    if (InWorld() && g_loans.stepped) {
        Settle(user, true);
    }
}

void Step() {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    // A loan is of the game's world: a town or a floor (the loops a player plays a person in). Outside it (the title, before
    // a New Game's InitSaveData makes the world and its story sets the party) nothing is lent, and a loan of a world the game
    // left goes with it, nothing written: the record it kept is that world's, and every save of it holds that record already
    // (CoopSeamSaveImageLoans).
    if (!InWorld()) {
        if (LentBits() != 0) {
            Say("players: loans %u dropped: the game left its world (loop %d), nothing written", LentBits(), static_cast<int>(PortLoopNo));
        }
        Loans none;
        none.form_known = g_loans.form_known; // (Monica's form stays hers: the globals may hold a badge's as the world begins again)
        none.form = g_loans.form;
        g_loans = none;
        return;
    }
    (void)MonicaForm(); // (as it is now, before a trade or a badge player's lead)
    g_loans.stepped = true;
    Settle(user, false);
}

void SaveLoaded() {
    ResetLoans();
}

void ResetLoans() {
    g_loans = Loans{};
}

std::vector<std::int16_t> KeysForSave() {
    return g_bracket.image ? g_bracket.keys : keys::ForSave();
}

namespace {
constexpr std::size_t kLentBytes = 3 * static_cast<std::size_t>(kPersons) + 1; // each person's player, whether the story had it and whether its record follows, then whether the board does

// Each piece that follows, in order, as its place in the user data, and whether it is a hero's record (else the board).
template <class Each> void Pieces(CUserDataManager &user, const Follows &differs, Each each) {
    for (int person = 0; person < kPersons; ++person) {
        if (differs.hero[person]) {
            each(reinterpret_cast<unsigned char *>(&user.chara_data[person]), sizeof user.chara_data[person], true);
        }
    }
    if (differs.board) {
        each(reinterpret_cast<unsigned char *>(user.used_data), sizeof user.used_data, false);
    }
}
// Every item of a piece's bytes is one an anchor may bring (item_rule.hpp ItemInReach).
bool PieceFits(const unsigned char *bytes, std::size_t size, bool hero) {
    const auto fits = [](const CGameDataUsed &item) { return ItemInReach(&item); };
    if (hero) {
        CHARA_DATA record;
        std::memcpy(static_cast<void *>(&record), bytes, sizeof record);
        return std::ranges::all_of(record.equip, fits) && std::ranges::all_of(record.active_item, fits);
    }
    for (std::size_t at = 0; at < size; at += sizeof(CGameDataUsed)) {
        if (!ItemInReach(bytes + at)) {
            return false;
        }
    }
    return true;
}
Follows DiffersOf(std::span<const unsigned char> bytes) {
    Follows differs;
    for (int person = 0; person < kPersons; ++person) {
        differs.hero[person] = bytes[static_cast<std::size_t>(2 * kPersons + person)] != 0;
    }
    differs.board = bytes[kLentBytes - 1] != 0;
    return differs;
}
} // namespace

std::vector<unsigned char> AsPlayed() {
    std::vector<unsigned char> bytes;
    for (int person = 0; person < kPersons; ++person) {
        bytes.push_back(g_loans.lent[person] ? g_loans.player[person] : 0);
    }
    for (int person = 0; person < kPersons; ++person) {
        bytes.push_back(g_loans.lent[person] && g_loans.had[person] ? 1 : 0);
    }
    for (int person = 0; person < kPersons; ++person) {
        bytes.push_back(g_image_differs.hero[person] ? 1 : 0);
    }
    bytes.push_back(g_image_differs.board ? 1 : 0);
    if (CUserDataManager *user = GetUserDataMan(); user != nullptr) {
        Pieces(*user, g_image_differs, [&](const unsigned char *at, std::size_t size, bool) { bytes.insert(bytes.end(), at, at + size); });
    }
    return bytes;
}

bool AsPlayedFits(std::span<const unsigned char> bytes) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || bytes.size() < kLentBytes) {
        return false;
    }
    for (std::size_t i = 0; i < kLentBytes; ++i) {
        if (bytes[i] > (i < static_cast<std::size_t>(kPersons) ? kMaxPlayers : 1)) {
            return false;
        }
    }
    for (int person = 0; person < kPersons; ++person) { // (had before: Monica alone, and only while she is lent)
        if (bytes[static_cast<std::size_t>(kPersons + person)] != 0 && (bytes[static_cast<std::size_t>(person)] == 0 || person != HeroId(HeroId::Kind::Monica).chr_no())) {
            return false;
        }
    }
    std::size_t at = kLentBytes;
    bool        fits = true;
    Pieces(*user, DiffersOf(bytes), [&](const unsigned char *, std::size_t size, bool hero) {
        fits = fits && at + size <= bytes.size() && PieceFits(bytes.data() + at, size, hero);
        at += size;
    });
    return fits && at == bytes.size();
}

void TakeAsPlayed(std::span<const unsigned char> bytes) {
    if (!AsPlayedFits(bytes)) {
        return;
    }
    CUserDataManager *user = GetUserDataMan();
    for (int person = 0; person < kPersons; ++person) {
        if (bytes[static_cast<std::size_t>(person)] != 0) {
            g_loans.had[person] = bytes[static_cast<std::size_t>(kPersons + person)] != 0;
            g_loans.own[person] = CHARA_DATA{};
            if (!g_loans.had[person]) {
                CopyRecord(g_loans.own[person], user->chara_data[person]);
            }
            g_loans.lent[person] = true;
            g_loans.player[person] = bytes[static_cast<std::size_t>(person)];
        }
    }
    std::size_t from = kLentBytes;
    Pieces(*user, DiffersOf(bytes), [&](unsigned char *at, std::size_t size, bool) {
        std::memcpy(at, bytes.data() + from, size);
        from += size;
    });
}

void Start() {
    state::AddPlayerPart("loan", LoanPart);
}

void ResetBracket(PlayerNo player) {
    g_bracket.boards[player.row()] = {};
}

void StoryPartyRead(bool start) {
    Bracket &bracket = g_bracket;
    bracket.story_reads += start ? 1 : -1;
    // The defeat asks whether the other hero can go on (dungeon.luau run_defeat_sequence). One another player plays, in whatever place, cannot:
    // the fallen player was offered it in the hero menu, and its defeat never ended.
    CUserDataManager *const       user = GetUserDataMan();
    const std::optional<PlayerNo> fallen = PassingPlayer();
    if (start && user != nullptr && fallen && DefeatRuns() && !bracket.change) {
        bracket.change = static_cast<u16>(user->chara_change);
        for (PlayerNo player : AllPlayers()) {
            if (const std::optional<HeroId> hero = roster::PersonOf(player); player != *fallen && roster::In(player) && hero) {
                user->chara_change = static_cast<u16>(user->chara_change & ~(1u << hero->chr_no()));
            }
        }
    } else if (!start && user != nullptr && bracket.change) {
        user->chara_change = *std::exchange(bracket.change, std::nullopt);
    }
}

} // namespace coop::loan

using namespace coop;

void CoopSeamHeroLoanParty(int *party) {
    if (party != nullptr) {
        *party |= static_cast<int>(loan::Lent());
    }
}

void CoopSeamHeroLoanChange(int *change, int change_mask) {
    if (change != nullptr) {
        const CUserDataManager *const user = GetUserDataMan();
        const bool                    opens = user != nullptr && ship_battle::Opens(); // (the mask is the ship battle's script's: none here)
        *change |= opens ? user->chara_change | static_cast<int>(loan::Lent()) : static_cast<int>(loan::Lent()) & change_mask;
    }
}

void CoopSeamHeroLoanLend(int lend) {
    CUserDataManager *user = GetUserDataMan();
    loan::Bracket    &bracket = loan::g_bracket;
    if (user == nullptr) {
        return;
    }
    if (lend != 0 && !bracket.lending) {
        bracket.lending = true;
        bracket.party = user->party_member;
        user->party_member = static_cast<u16>(user->party_member | loan::Lent());
    } else if (lend == 0 && bracket.lending) {
        user->party_member = bracket.party;
        bracket.lending = false;
    }
}

bool CoopSeamMonicaLeaves() {
    return loan::MonicaLeaves(false);
}

void CoopSeamStoryPartyRead(int start) {
    loan::StoryPartyRead(start != 0);
}

// The save's image and the bags taken with it: each lent person's items that came from a bag back in their bags and its kept
// record in place of its lent one, and a lent active person (or its form), or a badge player's body, saved as the story's first person
// (party_member's lowest bit), as the game's record held them before the session; the record and every bag as they were, put back after.
void CoopSeamSaveImageLoans(int start) {
    CUserDataManager *user = GetUserDataMan();
    loan::Bracket    &bracket = loan::g_bracket;
    if (user == nullptr) {
        return;
    }
    if (start != 0 && !bracket.image) {
        bracket.image = true;
        bracket.keys = keys::ForSave(); // (before a lent hero's items go elsewhere)
        bracket.active = user->active_chr_no;
        loan::SaveBoard(bracket.in_game, user->used_data, sizeof user->used_data);
        for (PlayerNo player : AllPlayers()) {
            const std::optional<LiveBag> bag = LiveBagOf(player); // (where it is: a save made in another player's pass has the holder's kept aside)
            bracket.boards[player.row()].clear();
            if (bag) {
                loan::SaveBoard(bracket.boards[player.row()], bag->board, sizeof user->used_data);
            }
        }
        for (int person = 0; person < loan::kPersons; ++person) {
            dc2::memory::CopyTrackedBytes(bracket.worn[person], user->chara_data[person].active_item, sizeof bracket.worn[person]);
        }
        if (!state::TakingAnchor()) { // (an arrival's document: what a menu has off its bag goes there by itself)
            bracket.menus = std::make_unique<MenusAsHome>();
        }
        for (int person = 0; person < loan::kPersons; ++person) {
            bracket.live_kept[person] = loan::g_loans.lent[person] && !loan::g_loans.had[person]; // (one the story had is saved as it is played)
            if (bracket.live_kept[person]) {
                loan::CopyRecord(bracket.live[person], user->chara_data[person]);
                loan::ReturnItems(person, false);
                loan::CopyRecord(user->chara_data[person], loan::g_loans.own[person]);
            }
        }
        keys::AsOneRecord(); // (a hero wears the Camera, and the board in the game has one too: one of one in a save)
        const std::optional<HeroId>   active = HeroId::FromChrNo(user->active_chr_no);
        const std::optional<HolderNo> holder = swap::Holder();
        const std::optional<PlayerNo> whose = PassingPlayer() ? PassingPlayer() : holder ? std::optional<PlayerNo>(holder->player()) : std::nullopt;
        const bool                    badge = whose && roster::CharacterOf(*whose) && roster::CharacterOf(*whose)->badge();
        bracket.form = user->monster_id;
        if (whose) { // (a badge's form, or a hero's from before Monica's player chose another, is not hers)
            user->monster_id = loan::MonicaForm();
        }
        if (badge || (active && (loan::LentBits() & (1u << active->GamesPerson().chr_no())) != 0)) {
            for (int person = 0; person < loan::kPersons; ++person) {
                if ((user->party_member & (1u << person)) != 0) {
                    user->active_chr_no = static_cast<s16>(person);
                    break;
                }
            }
        }
    } else if (start == 0 && bracket.image) {
        std::vector<unsigned char> image[loan::kPersons]; // (each hero's record as the image has it)
        for (int person = 0; person < loan::kPersons; ++person) {
            loan::SaveBoard(image[person], &user->chara_data[person], sizeof user->chara_data[person]);
        }
        loan::g_image_differs.board = std::memcmp(user->used_data, bracket.in_game.data(), bracket.in_game.size()) != 0;
        for (int person = 0; person < loan::kPersons; ++person) {
            dc2::memory::CopyTrackedBytes(user->chara_data[person].active_item, bracket.worn[person], sizeof bracket.worn[person]);
            if (bracket.live_kept[person]) {
                loan::CopyRecord(user->chara_data[person], bracket.live[person]);
            }
        }
        for (int person = 0; person < loan::kPersons; ++person) {
            loan::g_image_differs.hero[person] = std::memcmp(&user->chara_data[person], image[person].data(), image[person].size()) != 0;
        }
        std::memcpy(static_cast<void *>(user->used_data), bracket.in_game.data(), bracket.in_game.size());
        for (PlayerNo player : AllPlayers()) {
            const std::optional<LiveBag> bag = LiveBagOf(player);
            if (bag && !bracket.boards[player.row()].empty()) {
                std::memcpy(bag->board, bracket.boards[player.row()].data(), bracket.boards[player.row()].size());
            }
        }
        bracket.menus.reset(); // (last: a lent record has what landed on its hero as the image was built)
        user->active_chr_no = bracket.active;
        user->monster_id = bracket.form;
        bracket = loan::Bracket{};
    }
}
