// trade.cpp: the hero trade's state and its one deciding step (trade.hpp). Jep, 2026-12-08.
#include "coop/players/trade.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <utility>

#include "coop/players/coop_settings.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/roster.hpp"
#include "coop/state/checksum.hpp"
#include "coop/core/log_line.hpp"

namespace coop::trade {
namespace {

// SHARED, lifetime: session. Each player's own ask (by the asker's row), its counts, the trade that is due and the words it
// said that no step has decided yet: carried to a joiner and summed (the part "trade"); sum: carried. Written only by Step, Heard, Asked,
// Request, Pick, Changes, ChangeRefused, Ran and the leave's reset.
struct Row {
    std::optional<PlayerNo> asked; // the player this one waits for
    Character               wants = Character::Max();
    Counts                  counts;
    bool                    due = false; // one of the two of the due trade
    std::optional<HeroId>   change;      // the player's own change, not run yet (Changes)
    PlayerTradeInput        kept[kKeptWords]; // its words not decided yet, in the order said (Heard)
    int                     kept_count = 0;
    // Across places (trade.hpp):
    bool                    across = false; // its ask is of a player in another place than it
    std::optional<PlayerNo> bound;          // whose group's answer to its last ask is not here yet
    bool                    heard = false;  // the due trade is another group's yes
    bool                    became = false; // the character said last (kTook) is taken once the due trade ran: it came after it (PutWord)
    std::optional<PlayerNo> answers;        // the due trade is this one's yes to the player's ask: whose, to be said as it runs
    std::uint32_t           answers_number = 0;
    std::uint32_t           answers_crossed = 0; // ... and the number of the asked's own ask of the player that had no answer here then (0: none)
    std::uint32_t           said[kWords] = {}; // WordOf
    std::optional<PlayerNo> needs; // whom its last pick refused for being elsewhere was of (Counts::apart)
    std::uint32_t                         bag_of = 0; // the number of the ask its bag was kept for (KeepBag); 0: none
    GearAsked                             gear{};     // ... and what it and the hero had then
    std::optional<HeroId>                 settles;    // the hero it gave in the yes just put in (TakeSettling)
    // One yes of another group's that came while a trade was due here (one runs at a time), the oldest in the first row, whoever that row's player is:
    // made due once that one ran (MakeLate), as `became` keeps a character said meanwhile. Forgotten, two groups differed on who plays whom.
    struct Late {
        std::optional<PlayerNo> asker, asked; // (both or none)
        std::uint32_t           word = 0;     // the answer: Word
    } late;
    std::optional<Character> was; // who it was as another's word took that character from it, its own word of it not here yet (Put)
};
Row g_trade[kMaxPlayers];

Row &RowOf(PlayerNo player) {
    return g_trade[player.row()];
}

// A word's bits. An ask: its number (11), up (1), the character wanted (4), the one offered (4), whom it is of (11). An answer: the ask's number (11), yes
// (1), the character the asked gives (4), the one it gets (4), the ask of the asked's own that it crossed (11).
// Two players who ask each other may both be answered yes, each by the other's group before it heard the other yes: that is one trade, and
// each yes names the ask of the other way it crossed. So a yes heard is that same trade where the yes to the ask it names is here already, and a
// new trade everywhere else: no count of trades is compared, which each group has its own of (a trade inside a group is told to no other).
constexpr std::uint32_t kNumbers = 1u << 11;
constexpr std::uint32_t kCharacters = 1u << 4;
static_assert(Character::kCount < static_cast<int>(kCharacters)); // (the last number is nobody's)
struct Word {
    std::uint32_t number = 0; // 1 to kNumbers - 1; 0: none
    bool          yes = false; // an ask: up
    std::uint32_t gives = 0, gets = 0; // an ask's: wanted, offered. Characters by number
    std::uint32_t whom = 0; // an ask's: the number of the player asked; an answer's: the crossed ask's number (0: none)
};
std::uint32_t Bits(const Word &word) {
    return word.number | (word.yes ? 1u << 11 : 0u) | word.gives << 12 | word.gets << 16 | word.whom << 20;
}
Word WordIn(std::uint32_t bits) {
    return Word{bits % kNumbers, (bits >> 11 & 1u) != 0, (bits >> 12) % kCharacters, (bits >> 16) % kCharacters, bits >> 20 & (kNumbers - 1)};
}
bool IsCharacter(std::uint32_t number) {
    return Character::FromNumber(static_cast<int>(number)).has_value();
}
std::uint32_t NumberOf(PlayerNo player) {
    const std::optional<Character> character = roster::CharacterAnywhere(player);
    return character ? static_cast<std::uint32_t>(character->number()) : kCharacters - 1;
}

// Whether the player is in this group's place (the group's own table: every copy of it alike).
bool Here(PlayerNo player) {
    return roster::In(player) && !SessionRow(player).away.away;
}

void TradePart(PlayerNo player, state::Fields &fields) {
    const Row          &row = RowOf(player);
    const unsigned char values[3] = {static_cast<unsigned char>(row.asked ? row.asked->number() : 0),
                                     static_cast<unsigned char>(row.asked ? row.wants.number() : 0),
                                     static_cast<unsigned char>((row.due ? 1 : 0) | (row.change ? (row.change->chr_no() + 1) << 1 : 0))};
    fields.Field("asked", &values[0], 1);
    fields.Field("wants", &values[1], 1);
    fields.Field("due", &values[2], 1);
    fields.Field("counts", &row.counts, sizeof row.counts);
    std::int16_t kept[1 + 2 * kKeptWords] = {static_cast<std::int16_t>(row.kept_count)};
    for (int i = 0; i < row.kept_count; ++i) {
        kept[1 + 2 * i] = static_cast<std::int16_t>(row.kept[i].what);
        kept[2 + 2 * i] = static_cast<std::int16_t>(row.kept[i].chr_no);
    }
    fields.Field("kept", kept, sizeof kept);
    std::uint32_t across[10 + kWords] = {(row.across ? 1u : 0u) | (row.became ? 2u : 0u), row.bound ? static_cast<std::uint32_t>(row.bound->number()) : 0u, row.heard ? 1u : 0u,
                                        row.answers ? static_cast<std::uint32_t>(row.answers->number()) : 0u, row.answers_number | row.answers_crossed << 11,
                                        row.needs ? static_cast<std::uint32_t>(row.needs->number()) : 0u,
                                        row.late.asker ? static_cast<std::uint32_t>(row.late.asker->number()) : 0u,
                                        row.late.asked ? static_cast<std::uint32_t>(row.late.asked->number()) : 0u, row.late.word,
                                        row.was ? static_cast<std::uint32_t>(row.was->number() + 1) : 0u};
    std::copy(std::begin(row.said), std::end(row.said), across + 10);
    fields.Field("across", across, sizeof across);
    fields.Field("bag of", &row.bag_of, sizeof row.bag_of);
    fields.Field("bag", row.gear.bag.data(), sizeof row.gear.bag);
    for (const gear::Piece &piece : row.gear.worn) {
        fields.Field("worn", &piece.no, sizeof piece.no);
        fields.Field("worn sum", &piece.sum, sizeof piece.sum);
    }
}

bool AnyDue() {
    for (const Row &row : g_trade) {
        if (row.due) {
            return true;
        }
    }
    return false;
}

// Whether the player is one of the two of a yes that waits for the due trade: from its hearing on it is who that yes says, as in a due one.
bool InLate(PlayerNo player) {
    return std::ranges::any_of(g_trade, [&](const Row &row) { return row.late.asker == player || row.late.asked == player; });
}

// This group's answer to the asker's ask of the asked, who is here.
void Answer(PlayerNo asked, PlayerNo asker, const Word &word) {
    RowOf(asked).said[1 + asker.row()] = Bits(word);
}

// The asker's ask is over, for whatever reason but a yes. Across places its other group is to know: the asked's here answers no, the
// asker's here says it is taken back, and waits for that group's answer.
void End(PlayerNo asker) {
    Row &row = RowOf(asker);
    if (row.asked && row.across) {
        Word ask = WordIn(row.said[0]);
        ask.yes = false;
        if (Here(*row.asked) && !Here(asker)) {
            Answer(*row.asked, asker, Word{ask.number});
        }
        row.said[0] = Bits(ask);
    }
    row.asked.reset();
    row.across = false;
}

// Whether a change to that body leaves the player the character it is (a form of its own).
bool Stays(PlayerNo player, HeroId to) {
    return roster::CharacterOf(player) == roster::WhoseBody(player, to);
}

// The player is the character its own group says it became: also where one gone keeps it here (that group's floor gave it, or knew it quit). Another elsewhere
// has it still: the two change places, as in their trade, and that one's own word says who it is. The words come in a line a player and one line may stand:
// so who was pushed out by a word long over has its character back once nobody holds it by a word of its own (Row::was).
void Put(PlayerNo player, Character now) {
    RowOf(player).was.reset();
    if (roster::Apply(roster::SetCharacter{player, now, true}) != roster::Refusal::kNone) {
        const std::optional<PlayerNo> holder = roster::PlayerOf(now);
        if (!holder || Here(*holder) || Here(player) || roster::Apply(roster::Trade{player, *holder}) != roster::Refusal::kNone) {
            coop::LogLine("players: player %d took character %d in its place: another's here\n", player.number(), now.number());
            return;
        }
        RowOf(*holder).was = RowOf(*holder).was.value_or(now);
    }
    for (PlayerNo out : AllPlayers()) {
        const std::optional<Character> was = RowOf(out).was;
        const std::optional<PlayerNo>  holder = was ? roster::PlayerOf(*was) : std::nullopt;
        if (holder && *holder != out && !Here(out) && !Here(*holder) && RowOf(*holder).was) {
            roster::Apply(roster::Trade{out, *holder});
        }
    }
    for (Row &row : g_trade) { // (back who it was)
        const auto of = PlayerNo::FromRow(static_cast<int>(&row - g_trade));
        row.was = of && row.was == roster::CharacterAnywhere(*of) ? std::nullopt : row.was;
    }
}

// Whether that the player became so comes after a trade still to run here: one of the two is the player, or who has the character now.
bool AfterTrade(PlayerNo player, Character now) {
    const auto                    trades = [](PlayerNo one) { return RowOf(one).due || InLate(one); };
    const std::optional<PlayerNo> holder = roster::PlayerOf(now);
    return trades(player) || (holder && trades(*holder));
}

// The character each of them became after the trade that was due here, now that it is over.
void PutBecame() {
    for (PlayerNo player : AllPlayers()) {
        Row &row = RowOf(player);
        const std::optional<Character> now = Character::FromNumber(static_cast<int>(WordIn(row.said[kTook]).gives));
        if (now && AfterTrade(player, *now)) {
            continue; // (it became so after the trade that is still to run)
        }
        if (std::exchange(row.became, false) && now) {
            Put(player, *now);
        }
    }
}

// The yes: the trade of the two is due and every ask of or to either ends, and so does a change of either's character not run yet: from here
// each is who the trade says, on every group.
void MakeDue(PlayerNo one, PlayerNo two) {
    for (PlayerNo player : {one, two}) {
        Row &row = RowOf(player);
        row.due = true;
        row.was.reset();
        if (row.change && !Stays(player, *row.change)) {
            row.change.reset();
        }
    }
    for (PlayerNo player : AllPlayers()) {
        Row &row = RowOf(player);
        if (player == one || player == two || row.asked == one || row.asked == two) {
            End(player);
        }
    }
}

// The asked's yes to the lowest asker's ask: due when the game lets both change, else refused as a no.
void Yes(const Ask &ask, MayChange may) {
    const std::optional<Character> gives = roster::CharacterOf(ask.asker);
    const Row                  &row = RowOf(ask.asker);
    const bool                  across = row.across;
    const std::uint32_t         number = WordIn(row.said[0]).number;
    // (its other group's answer may be a yes on its way: until it is here a player gives its hero to nobody but the one it asked)
    const auto free = [](PlayerNo player, PlayerNo with) { return !RowOf(player).bound || *RowOf(player).bound == with; };
    if (gives && !(across && Here(ask.asker)) && (across || free(ask.asker, ask.asked)) && free(ask.asked, ask.asker) &&
        (!across || WordIn(row.said[0]).gets == NumberOf(ask.asker)) && may(ask.asker, ask.wants.OwnBody()) && may(ask.asked, gives->OwnBody())) {
        if (across) { // (the yes is said as it runs: Ran)
            Row &asker = RowOf(ask.asker);
            asker.asked.reset();
            asker.across = false;
            asker.answers = ask.asked;
            asker.answers_number = number;
            const Row &asked = RowOf(ask.asked);
            asker.answers_crossed = asked.bound == ask.asker ? WordIn(asked.said[0]).number : 0;
        }
        MakeDue(ask.asker, ask.asked);
        return;
    }
    End(ask.asker);
    ++RowOf(ask.asker).counts.refused;
}

} // namespace

std::optional<Ask> AskOf(PlayerNo asker) {
    const Row &row = RowOf(asker);
    return row.asked ? std::optional<Ask>(Ask{asker, *row.asked, row.wants}) : std::nullopt;
}

std::optional<PlayerNo> AcrossWith(PlayerNo player) {
    const std::optional<Ask> own = AskOf(player), to = AskTo(player);
    return to && RowOf(to->asker).across ? std::optional<PlayerNo>(to->asker) : own && RowOf(player).across ? std::optional<PlayerNo>(own->asked) : std::nullopt;
}

bool EndByWord(PlayerNo player, PlayerTradeBox &box, PlayerHeld &held) {
    if (!AcrossWith(player) || box.over || box.said.what != TradeSay::kNone) {
        return false;
    }
    box.said = PlayerTradeInput{AskTo(player) ? TradeSay::kNo : TradeSay::kCancel, -1};
    box.over = true;
    held.asked = false;
    return true;
}

std::optional<Ask> AskTo(PlayerNo asked) {
    for (PlayerNo asker : AllPlayers()) {
        if (RowOf(asker).asked == asked) {
            return AskOf(asker);
        }
    }
    return std::nullopt;
}

Counts CountsOf(PlayerNo player) {
    return RowOf(player).counts;
}

std::optional<PlayerNo> NeedsHere(PlayerNo player) {
    return RowOf(player).needs;
}

void Asked(PlayerNo asker, Character wants) {
    Row                          &row = RowOf(asker);
    const std::optional<PlayerNo> holder = roster::PlayerOf(wants);
    if (!roster::In(asker) || !holder || *holder == asker || row.asked || AnyDue()) {
        return;
    }
    if (!Here(*holder)) {
        if (row.bound) {
            return; // (its last ask has no answer yet: a moment)
        }
        const std::uint32_t number = WordIn(row.said[0]).number % (kNumbers - 1) + 1;
        RowOf(*holder).said[1 + asker.row()] = 0; // (its last answer is over: one to this ask is another, whatever its number)
        row.said[0] = Bits(Word{number, true, static_cast<std::uint32_t>(wants.number()), NumberOf(asker),
                                static_cast<std::uint32_t>(holder->number())});
        row.across = true;
        row.bound = holder;
    }
    row.asked = holder;
    row.wants = wants;
    ++row.counts.asked;
}

namespace {
// One word of the player's, decided.
void Decide(PlayerNo player, const PlayerTradeInput &said, MayChange may) {
    switch (said.what) {
        case TradeSay::kNone:
            break;
        case TradeSay::kAsk: // (the Character page's pick in the player's own menu, a transform's form: as a quick-change key's)
            if (const std::optional<HeroId> wants = HeroId::FromChrNo(said.chr_no)) {
                Pick(player, *wants, may);
            }
            break;
        case TradeSay::kCancel:
            if (AskOf(player)) {
                End(player);
                ++RowOf(player).counts.cancelled;
            }
            break;
        case TradeSay::kNo:
            if (const std::optional<Ask> ask = AskTo(player)) {
                End(ask->asker);
                ++RowOf(ask->asker).counts.refused;
            }
            break;
        case TradeSay::kYes:
            if (const std::optional<Ask> ask = AskTo(player); ask && !AnyDue()) {
                Yes(*ask, may);
            }
            break;
    }
}

} // namespace

void Heard(PlayerNo player, const PlayerTradeInput &word) {
    Row &row = RowOf(player);
    if (word.what == TradeSay::kNone) {
        return;
    }
    if (row.kept_count >= kKeptWords) {
        coop::LogLine("players: trade: player %d said word %d (hero %d) with %d words not decided yet: dropped\n",
                      player.number(), static_cast<int>(word.what), word.chr_no, row.kept_count);
        return;
    }
    row.kept[row.kept_count++] = word;
}

bool CancelSaid(PlayerNo asker) {
    const Row &row = RowOf(asker);
    return std::any_of(row.kept, row.kept + row.kept_count, [](const PlayerTradeInput &word) { return word.what == TradeSay::kCancel; });
}

void TakeBack(PlayerNo asker) {
    Row &row = RowOf(asker);
    if (AskOf(asker)) {
        End(asker);
        ++row.counts.cancelled;
    }
    const PlayerTradeInput *const end = std::remove_if(row.kept, row.kept + row.kept_count, [](const PlayerTradeInput &word) { return word.what == TradeSay::kCancel; });
    row.kept_count = static_cast<int>(end - row.kept); // (said of this ask: not of its next one)
}

void Step(MayChange may) {
    Moved();
    for (PlayerNo asker : AllPlayers()) { // an ask whose asked no longer plays the character (it left, it changed) ends
        const std::optional<Ask> ask = AskOf(asker);
        if (ask && (!roster::In(asker) || (Here(ask->asked) && roster::PlayerOf(ask->wants) != ask->asked))) {
            End(asker);
        }
    }
    for (PlayerNo player : AllPlayers()) {
        Heard(player, TickRow(player).trade); // (unlinked, the read's: taken once, however often the tick's step asks)
        TickRow(player).trade = PlayerTradeInput{};
        Row                   &row = RowOf(player);
        const int              count = row.kept_count;
        PlayerTradeInput       words[kKeptWords];
        std::copy(row.kept, row.kept + count, words);
        row.kept_count = 0;
        for (int i = 0; i < count; ++i) {
            Decide(player, words[i], may);
        }
    }
    for (PlayerNo player : AllPlayers()) { // two players who ask each other have both said yes
        const std::optional<Ask> ask = AskOf(player);
        if (ask && !AnyDue() && Here(ask->asked) && RowOf(ask->asked).asked == player) {
            Yes(*ask, may);
        }
    }
    // An ask of a player in another place: the asked one's group asks the game for its own player alone, so whether the asker may change is
    // asked here, where the asker is (its floor for one hero, its state), after everything said this tick and before the look at the words: one
    // that may not never goes out, and one that may no more is taken back.
    for (PlayerNo player : AllPlayers()) {
        const std::optional<Ask> ask = AskOf(player);
        if (ask && RowOf(player).across && Here(player) && !Here(ask->asked) && !may(player, ask->wants.OwnBody())) {
            End(player);
            ++RowOf(player).counts.refused;
        }
    }
}

std::optional<Due> DueNow() {
    std::optional<PlayerNo> first;
    for (PlayerNo player : AllPlayers()) {
        if (!RowOf(player).due) {
            continue;
        }
        if (first) {
            return Due{*first, player};
        }
        first = player;
    }
    return std::nullopt;
}

std::optional<Due> DueToRun(Waits waits) {
    const std::optional<Due> due = DueNow();
    return due && !waits(due->first) && !waits(due->second) ? due : std::nullopt;
}

namespace {
void MakeLate();

// The character the player took unasked, or (with: the other of the two) by a trade in its own place.
void Took(PlayerNo player, std::optional<std::uint32_t> back = std::nullopt, std::optional<PlayerNo> with = std::nullopt) {
    std::uint32_t &word = RowOf(player).said[kTook];
    word = Bits(Word{WordIn(word).number % (kNumbers - 1) + 1, back.has_value(), NumberOf(player), back.value_or(0), with ? static_cast<std::uint32_t>(with->number()) : 0u});
}

// Whether somebody beside the two is in the session, who may be elsewhere now, or later with this trade among what it missed.
bool Third(const Due &two) {
    for (PlayerNo player : AllPlayers()) {
        if (player != two.first && player != two.second && roster::CharacterAnywhere(player)) {
            return true;
        }
    }
    return false;
}
} // namespace

void Ran() {
    const std::optional<Due> due = DueNow();
    const auto               across = [](PlayerNo player) { return RowOf(player).heard || RowOf(player).answers; };
    if (due && !across(due->first) && !across(due->second) && Third(*due)) { // (one across places is told by its yes)
        Took(due->first, NumberOf(due->first), due->second);
        Took(due->second, NumberOf(due->second), due->first);
    }
    for (PlayerNo player : AllPlayers()) {
        Row &row = RowOf(player);
        if (!row.due) {
            continue;
        }
        if (row.answers) { // (the Roster has both as they are from here)
            Answer(*row.answers, player, Word{row.answers_number, true, NumberOf(player), NumberOf(*row.answers), row.answers_crossed});
        }
        row.due = row.heard = false;
        row.answers.reset();
        row.answers_number = row.answers_crossed = 0;
        ++row.counts.traded;
    }
    MakeLate();
    PutBecame();
}

std::uint32_t WordOf(PlayerNo player, int index) {
    return index >= 0 && index < kWords ? RowOf(player).said[index] : 0;
}

bool SaysYes(int index, std::uint32_t word) {
    return index > 0 && index != kTook && WordIn(word).yes;
}

bool HeroWhole(int index, std::uint32_t word) {
    return SaysYes(index, word) || (index == kTook && WordIn(word).whom != 0);
}

roster::Refusal Becomes(PlayerNo player, Character now, bool from_gone) {
    const roster::Refusal refusal = roster::Apply(roster::SetCharacter{player, now, from_gone});
    if (refusal == roster::Refusal::kNone) {
        Took(player);
    }
    return refusal;
}

roster::Refusal BecomesHere(PlayerNo player, Character now) {
    const std::uint32_t   own = GoesBackTo(player) ? WordIn(RowOf(player).said[kTook]).gets : NumberOf(player);
    const roster::Refusal refusal = roster::Apply(roster::SetCharacter{player, now});
    if (refusal == roster::Refusal::kNone) {
        Took(player, own != NumberOf(player) ? std::optional(own) : std::nullopt);
    }
    return refusal;
}

std::optional<Character> GoesBackTo(PlayerNo player) {
    const Word took = WordIn(RowOf(player).said[kTook]);
    return took.number != 0 && took.yes && took.gives == NumberOf(player) && took.gets != took.gives ? Character::FromNumber(static_cast<int>(took.gets)) : std::nullopt;
}

roster::Refusal BecomesAgain(PlayerNo player, Character picked) {
    const roster::Refusal refusal = roster::Apply(roster::SetCharacter{player, picked});
    if (refusal == roster::Refusal::kNone) {
        Took(player, NumberOf(player));
    }
    return refusal;
}

std::optional<Character> BecameUnasked(PlayerNo player) {
    const Word took = WordIn(RowOf(player).said[kTook]);
    const bool again = took.yes && took.gets == took.gives; // (whom it picked)
    return took.number != 0 && !again ? Character::FromNumber(static_cast<int>(took.gives)) : std::nullopt;
}

bool InTrade(PlayerNo player) {
    const Row &row = RowOf(player);
    return row.due || row.bound || row.asked || AskTo(player) || InLate(player);
}

bool WordFits(int index, std::uint32_t word) {
    const Word said = WordIn(word);
    if (index == kTook) {
        return said.number != 0 && IsCharacter(said.gives) && (said.yes ? IsCharacter(said.gets) : said.gets == 0) &&
               (said.whom == 0 || (said.yes && said.gets == said.gives && said.whom <= static_cast<std::uint32_t>(kMaxPlayers))) && word >> 31 == 0;
    }
    const bool characters = IsCharacter(said.gives) && IsCharacter(said.gets) && said.gives != said.gets;
    return index >= 0 && index < kWords && said.number != 0 && word >> 31 == 0 && (index == 0 ? characters && said.whom != 0 && said.whom <= static_cast<std::uint32_t>(kMaxPlayers) : !said.yes || characters);
}

namespace {
// An ask of a player in another place, or its taking back.
void PutAsk(PlayerNo asker, const Word &said) {
    Row           &row = RowOf(asker);
    const Character wants = *Character::FromNumber(static_cast<int>(said.gives));
    const PlayerNo  asked = *PlayerNo::FromRow(static_cast<int>(said.whom) - 1);
    if (!said.yes) {
        if (row.asked && row.across) {
            End(asker);
            ++row.counts.cancelled;
        } else if (WordIn(row.said[0]).number != said.number && Here(asked) && !Here(asker)) {
            Answer(asked, asker, Word{said.number}); // (made and taken back between two looks: never heard up)
        }
        row.said[0] = Bits(said);
        return; // (one answered already: its answer is on its way)
    }
    if (WordIn(row.said[0]).number == said.number) {
        return; // (heard before, by another's telling)
    }
    End(asker); // (its last one, should its end never have been heard)
    RowOf(asked).said[1 + asker.row()] = 0; // (as in Asked)
    row.said[0] = Bits(said);
    if (Here(asker) || roster::PlayerOf(wants) != asked || NumberOf(asker) != said.gets) {
        if (Here(asked) && !Here(asker)) { // (a trade of one of the two crossed this ask)
            Answer(asked, asker, Word{said.number});
        }
        return; // (or the two met before the ask was heard: it is over)
    }
    row.asked = asked;
    row.wants = wants;
    row.across = true;
    ++row.counts.asked;
}

// Whether the yes to the asker's ask of that number is here already: heard, said, or due and still to be said as it runs (Ran).
bool YesHere(PlayerNo asked, PlayerNo asker, std::uint32_t number) {
    const Word last = WordIn(RowOf(asked).said[1 + asker.row()]);
    const Row &row = RowOf(asker);
    return number != 0 && ((last.yes && last.number == number) || (row.answers == asked && row.answers_number == number));
}

// Another group's yes, no trade being due here: the trade is due, if the two are still who it says.
void MakeHeard(PlayerNo asker, PlayerNo asked, const Word &said) {
    if (RowOf(asker).bound || NumberOf(asked) != said.gives || NumberOf(asker) != said.gets) { // (bound: it offered its character to another since)
        coop::LogLine("players: trade: player %d's yes to player %d is no trade here: characters %u and %u, theirs %u and %u\n", asked.number(), asker.number(),
                      NumberOf(asked), NumberOf(asker), said.gives, said.gets);
        // The asked was named gone, the asker was free and changed since: the asked's copy made the trade all the same, so there it plays what it
        // got; who the asker became its own group tells (kTook).
        if (const std::optional<Character> got = Character::FromNumber(static_cast<int>(said.gets)); got && !roster::In(asked) && roster::CharacterAnywhere(asked)) {
            Put(asked, *got);
        }
        return;
    }
    MakeDue(asker, asked);
    RowOf(asker).heard = RowOf(asked).heard = true;
}

// No trade is due any more: the oldest yes that waited for it is, and so on past one that is no trade by now.
void MakeLate() {
    while (!AnyDue() && g_trade[0].late.asker) {
        const Row::Late first = g_trade[0].late;
        for (int i = 0; i < kMaxPlayers; ++i) {
            g_trade[i].late = i + 1 < kMaxPlayers ? g_trade[i + 1].late : Row::Late{};
        }
        MakeHeard(*first.asker, *first.asked, WordIn(first.word));
    }
}

// The answer of the asked's group to the asker's ask.
void PutAnswer(PlayerNo asked, PlayerNo asker, const Word &said) {
    Row       &row = RowOf(asker);
    const bool heard = YesHere(asked, asker, said.number); // (by another's telling)
    // (The asker's own group. Bound no more where the asked was named gone meanwhile: the asker moved its gear freely then.)
    const bool own = Here(asker) && row.bag_of != 0 && row.bag_of == said.number && said.number == WordIn(row.said[0]).number;
    const auto settle = [&] {
        const std::optional<Character> gave = Character::FromNumber(static_cast<int>(said.gets));
        row.settles = own && gave ? gave->Person() : std::nullopt; // (a hero alone wears gear)
    };
    RowOf(asked).said[1 + asker.row()] = Bits(said);
    if (said.number == WordIn(row.said[0]).number) {
        if (row.bound == asked) {
            row.bound.reset();
        }
        if (row.asked == asked && row.across) {
            row.asked.reset();
            row.across = false;
            row.counts.refused += said.yes ? 0 : 1;
        }
    }
    if (said.yes && !heard && YesHere(asker, asked, said.whom)) {
        settle(); // (crossed: that yes brings the hero as its group knew it all the same)
    }
    if (!said.yes || heard || YesHere(asker, asked, said.whom)) {
        return; // (a no; or each group said yes to the other's ask: the same trade, done already)
    }
    if (AnyDue()) {
        const auto free = std::ranges::find_if(g_trade, [](const Row &one) { return !one.late.asker; });
        if (free == std::end(g_trade)) {
            coop::LogLine("players: trade: player %d's yes to player %d: %d wait here already: not kept\n", asked.number(), asker.number(), kMaxPlayers);
            return;
        }
        free->late = Row::Late{asker, asked, Bits(said)};
        settle();
        return;
    }
    const bool as_said = !row.bound && NumberOf(asked) == said.gives && NumberOf(asker) == said.gets;
    MakeHeard(asker, asked, said);
    if (const std::optional<Character> got = Character::FromNumber(static_cast<int>(said.gets)); as_said || (got && !roster::In(asked) && roster::HolderOf(*got) == asked)) {
        settle(); // (the hero is the asked's as it was at the ask, whatever the asker moved since)
    }
}
} // namespace

void PutWord(PlayerNo player, int index, std::uint32_t word) {
    const std::optional<PlayerNo> asker = PlayerNo::FromRow(index - 1);
    if (index == kTook) {
        RowOf(player).said[kTook] = word;
        if (const std::optional<Character> now = Character::FromNumber(static_cast<int>(WordIn(word).gives)); now && AfterTrade(player, *now)) {
            RowOf(player).became = true; // (its group ran that trade before it said this: Ran)
        } else if (now) {
            RowOf(player).became = false;
            Put(player, *now);
        }
    } else if (index == 0) {
        PutAsk(player, WordIn(word));
    } else if (asker && *asker != player) {
        PutAnswer(player, *asker, WordIn(word));
    }
}

std::optional<Settling> TakeSettling() {
    for (PlayerNo asker : AllPlayers()) {
        if (const std::optional<HeroId> hero = std::exchange(RowOf(asker).settles, std::nullopt)) {
            return Settling{asker, *hero};
        }
    }
    return std::nullopt;
}

void HandHome(PlayerNo player) {
    ++RowOf(player).counts.hand_home;
}

bool BagUnkept(PlayerNo player) {
    const Row &row = RowOf(player);
    return row.bound && Here(player) && row.bag_of != WordIn(row.said[0]).number;
}
void KeepBag(PlayerNo player, const GearAsked &gear) {
    RowOf(player).bag_of = WordIn(RowOf(player).said[0]).number;
    RowOf(player).gear = gear;
}
const GearAsked &BagKept(PlayerNo player) {
    return RowOf(player).gear;
}
bool GearStays(PlayerNo player) {
    const Row &row = RowOf(player);
    return Here(player) && (row.bound || (row.due && row.heard) || InLate(player));
}

std::optional<PlayerNo> KeeperOf(Character character) {
    std::optional<PlayerNo>  holder = roster::PlayerOf(character);
    const std::optional<Due> due = DueNow();
    if (holder && due && RowOf(due->first).heard && (*holder == due->first || *holder == due->second)) {
        holder = *holder == due->first ? due->second : due->first;
    }
    for (const Row &row : g_trade) { // (the yeses that wait for that trade, in their order: each says who has which from it on)
        const Word said = WordIn(row.late.word);
        if (const auto number = static_cast<std::uint32_t>(character.number()); row.late.asker && (number == said.gives || number == said.gets)) {
            holder = number == said.gives ? row.late.asker : row.late.asked;
        }
    }
    for (PlayerNo player : AllPlayers()) { // (... and a trade in another place, told here and put in after those)
        const Word took = WordIn(RowOf(player).said[kTook]);
        holder = RowOf(player).became && took.whom != 0 && took.gives == static_cast<std::uint32_t>(character.number()) ? player : holder;
    }
    return holder;
}

void Moved() {
    for (PlayerNo asker : AllPlayers()) {
        Row &row = RowOf(asker);
        if (row.asked && (row.across ? Here(asker) && Here(*row.asked) : Here(asker) != Here(*row.asked))) {
            End(asker);
            ++row.counts.cancelled; // (as its asker's taking back)
        }
        if (row.bound && Here(asker) && Here(*row.bound)) {
            row.bound.reset(); // (one group now: nothing is on its way that another could answer)
        }
    }
}

namespace {
constexpr std::size_t kRowFixed = 19; // (the words before the kept ones)
constexpr std::size_t kSaidEnd = kRowFixed + 2 * kKeptWords + kWords; // (then the bag kept: its ask, and two words a place)
constexpr std::size_t kWornAt = kSaidEnd + 1 + 2 * kBagPlaces;       // (what the hero wore then, three words a place)
constexpr std::size_t kRowWords = kWornAt + 3 * kWornPlaces + 1;      // (... and last the hand's count)
} // namespace

std::vector<unsigned char> Bytes() {
    std::vector<unsigned char> bytes;
    for (PlayerNo player : AllPlayers()) {
        const Row     &row = RowOf(player);
        const auto     number = [](const std::optional<PlayerNo> &one) { return one ? static_cast<std::uint32_t>(one->number()) : 0u; };
        std::uint32_t  words[kRowWords] = {number(row.asked), static_cast<std::uint32_t>(row.wants.number()), row.counts.asked, row.counts.refused,
                                           row.counts.cancelled, row.counts.traded,
                                           (row.due ? 1u : 0u) | (row.across ? 2u : 0u) | (row.heard ? 4u : 0u) | (row.became ? 8u : 0u),
                                           row.change ? static_cast<std::uint32_t>(row.change->chr_no() + 1) : 0u, number(row.bound), number(row.answers),
                                           row.answers_number, row.answers_crossed, static_cast<std::uint32_t>(row.kept_count), row.counts.apart, number(row.needs),
                                           number(row.late.asker), number(row.late.asked), row.late.word,
                                           row.was ? static_cast<std::uint32_t>(row.was->number() + 1) : 0u};
        std::uint32_t *at = words + kRowFixed;
        for (int i = 0; i < row.kept_count; ++i) {
            at[2 * i] = static_cast<std::uint32_t>(row.kept[i].what);
            at[2 * i + 1] = static_cast<std::uint32_t>(row.kept[i].chr_no + 1);
        }
        std::copy(std::begin(row.said), std::end(row.said), at + 2 * kKeptWords);
        words[kSaidEnd] = row.bag_of;
        words[kRowWords - 1] = row.counts.hand_home;
        for (std::size_t i = 0; i < row.gear.bag.size(); ++i) {
            words[kSaidEnd + 1 + 2 * i] = static_cast<std::uint32_t>(row.gear.bag[i]);
            words[kSaidEnd + 2 + 2 * i] = static_cast<std::uint32_t>(row.gear.bag[i] >> 32);
        }
        for (std::size_t i = 0; i < row.gear.worn.size(); ++i) {
            words[kWornAt + 3 * i] = static_cast<std::uint32_t>(row.gear.worn[i].no);
            words[kWornAt + 1 + 3 * i] = static_cast<std::uint32_t>(row.gear.worn[i].sum);
            words[kWornAt + 2 + 3 * i] = static_cast<std::uint32_t>(row.gear.worn[i].sum >> 32);
        }
        for (const std::uint32_t word : words) {
            for (int shift = 0; shift < 32; shift += 8) {
                bytes.push_back(static_cast<unsigned char>(word >> shift));
            }
        }
    }
    return bytes;
}

bool Take(const unsigned char *bytes, std::size_t size, bool put) {
    if (size != kMaxPlayers * kRowWords * 4) {
        return false;
    }
    Row  rows[kMaxPlayers];
    bool fits = true;
    for (Row &row : rows) {
        std::uint32_t words[kRowWords] = {};
        for (std::uint32_t &word : words) {
            for (int shift = 0; shift < 32; shift += 8) {
                word |= static_cast<std::uint32_t>(*bytes++) << shift;
            }
        }
        const auto player = [&](std::uint32_t number) {
            fits = fits && number <= static_cast<std::uint32_t>(kMaxPlayers);
            return fits && number != 0 ? PlayerNo::FromRow(static_cast<int>(number) - 1) : std::nullopt;
        };
        const auto hero = [&](std::uint32_t chr_no) {
            const std::optional<HeroId> one = chr_no < 0x100 ? HeroId::FromChrNo(static_cast<int>(chr_no)) : std::nullopt;
            fits = fits && one;
            return one.value_or(HeroId(HeroId::Kind::Max));
        };
        const std::optional<Character> wants = words[1] < 0x100 ? Character::FromNumber(static_cast<int>(words[1])) : std::nullopt;
        fits = fits && wants;
        row.asked = player(words[0]);
        row.wants = wants.value_or(Character::Max());
        row.counts = Counts{words[2], words[3], words[4], words[5], words[13], words[kRowWords - 1]};
        row.needs = player(words[14]);
        row.late = Row::Late{player(words[15]), player(words[16]), words[17]};
        fits = fits && row.late.asker.has_value() == row.late.asked.has_value() && (row.late.asker ? row.late.asker != row.late.asked && WordFits(1, row.late.word) : row.late.word == 0);
        row.was = words[18] != 0 && words[18] <= static_cast<std::uint32_t>(Character::kCount) ? Character::FromNumber(static_cast<int>(words[18]) - 1) : std::nullopt;
        fits = fits && row.was.has_value() == (words[18] != 0);
        row.due = (words[6] & 1u) != 0;
        row.across = (words[6] & 2u) != 0;
        row.heard = (words[6] & 4u) != 0;
        row.became = (words[6] & 8u) != 0;
        row.change = words[7] != 0 ? std::optional<HeroId>(hero(words[7] - 1)) : std::nullopt;
        row.bound = player(words[8]);
        row.answers = player(words[9]);
        row.answers_number = words[10];
        row.answers_crossed = words[11];
        fits = fits && words[6] < 16 && words[10] < kNumbers && words[11] < kNumbers && words[12] <= static_cast<std::uint32_t>(kKeptWords);
        row.kept_count = fits ? static_cast<int>(words[12]) : 0;
        for (int i = 0; i < row.kept_count; ++i) {
            const std::uint32_t what = words[kRowFixed + 2 * i], chr_no = words[kRowFixed + 1 + 2 * i];
            fits = fits && what <= static_cast<std::uint32_t>(TradeSay::kCancel) && chr_no <= 0x100;
            row.kept[i] = fits ? PlayerTradeInput{static_cast<TradeSay>(what), static_cast<int>(chr_no) - 1} : PlayerTradeInput{};
        }
        std::copy_n(words + kRowFixed + 2 * kKeptWords, kWords, row.said);
        for (int i = 0; i < kWords; ++i) {
            fits = fits && (row.said[i] == 0 || WordFits(i, row.said[i]));
        }
        row.bag_of = words[kSaidEnd];
        fits = fits && row.bag_of < kNumbers;
        for (std::size_t i = 0; i < row.gear.bag.size(); ++i) {
            row.gear.bag[i] = words[kSaidEnd + 1 + 2 * i] | static_cast<std::uint64_t>(words[kSaidEnd + 2 + 2 * i]) << 32;
        }
        for (std::size_t i = 0; i < row.gear.worn.size(); ++i) {
            fits = fits && words[kWornAt + 3 * i] <= 0xFFFF;
            row.gear.worn[i].no = fits ? static_cast<int>(words[kWornAt + 3 * i]) : 0;
            row.gear.worn[i].sum = words[kWornAt + 1 + 3 * i] | static_cast<std::uint64_t>(words[kWornAt + 2 + 3 * i]) << 32;
        }
    }
    if (fits && put) {
        std::copy(std::begin(rows), std::end(rows), std::begin(g_trade));
    }
    return fits;
}

namespace {
// Whose the character is for a pick of it: also one gone who keeps it for its return.
std::optional<PlayerNo> PickedFrom(Character whose) {
    return roster::HolderOf(whose);
}
} // namespace

bool Request(PlayerNo player, HeroId wants) {
    const Character               whose = roster::WhoseBody(player, wants);
    const std::optional<PlayerNo> holder = PickedFrom(whose);
    if (!holder || *holder == player) { // a hero nobody else holds (a form, a player alone): the game's change, the player's own
        Changes(player, wants);
        return false;
    }
    if (!roster::In(*holder)) { // (nobody is there to say yes: refused, as DC1's pick of a held member, coop_members.cpp MemberRefused)
        coop::LogLine("players: trade: player %d may not take hero %d: player %d is gone and keeps it for its return\n", player.number(), whose.number(),
                      holder->number());
        ++RowOf(player).counts.refused;
        return true;
    }
    // The host's Trade only together (DC1 coop_prompt.cpp:1572 SwapSameZone, :1616): refused at once, on the asker's screen alone. Asked as the pick
    // is decided and never again: an ask that is up stands when the host turns it on, and is answered as it was asked.
    if (!Here(*holder) && TradeOnlyTogether()) {
        coop::LogLine("players: trade: player %d may not ask player %d for hero %d: in another place, and trades are only together\n", player.number(),
                      holder->number(), whose.number());
        Row &row = RowOf(player);
        ++row.counts.refused;
        ++row.counts.apart;
        row.needs = holder;
        return true;
    }
    Asked(player, whose);
    return true;
}

void Pick(PlayerNo player, HeroId wants, MayChange may) {
    const std::optional<PlayerNo> holder = PickedFrom(roster::WhoseBody(player, wants));
    if ((holder && *holder != player) || may(player, wants)) { // (a change at once: the game lets it, now)
        Request(player, wants);
    }
}

void Changes(PlayerNo player, HeroId to) {
    Row &row = RowOf(player);
    if (roster::In(player) && !row.change && ((!row.bound && !row.due && !InLate(player)) || Stays(player, to))) { // (one bound or in a due trade is who that trade says)
        row.change = to;
    }
}

std::optional<Change> ChangeToRun(Waits waits) {
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<HeroId> to = RowOf(player).change; to && !waits(player)) {
            return Change{player, *to};
        }
    }
    return std::nullopt;
}

bool LoadDue(PlayerNo player) {
    return RowOf(player).due || RowOf(player).change.has_value();
}

std::optional<Change> ChangeNow() {
    return ChangeToRun([](PlayerNo) { return false; });
}

bool Changing(PlayerNo player) {
    return RowOf(player).change.has_value();
}

void ChangeRan(PlayerNo player) {
    RowOf(player).change.reset();
}

bool PlayedByAnother(PlayerNo player, int kind, bool (*lets)(Character)) {
    const std::optional<Character> character = Character::FromNumber(Character::kHeroes + kind);
    return character && !roster::CharacterFree(*character, player) && lets(*character);
}

void PickRefused(PlayerNo player) {
    ++RowOf(player).counts.refused;
}

void ChangeRefused(PlayerNo player) {
    RowOf(player).change.reset();
    ++RowOf(player).counts.refused;
}

void Start() {
    state::AddPlayerPart("trade", TradePart);
}

void AsksOver(PlayerNo player) {
    for (PlayerNo asker : AllPlayers()) {
        Row &row = RowOf(asker);
        if (asker == player || row.asked == player) {
            End(asker);
        }
        if (row.bound == player) {
            row.bound.reset(); // (a yes that comes after all is judged by who the two are then: PutAnswer)
        }
    }
}

void ResetPlayer(PlayerNo player) {
    const bool was_due = RowOf(player).due;
    for (PlayerNo asker : AllPlayers()) { // (its own, and those of it, as a taking back: DC1 coop_prompt.cpp QuestionGone)
        Row &row = RowOf(asker);
        if (asker == player || row.asked == player) {
            End(asker);
        }
        if (row.bound == player) {
            row.bound.reset(); // (nobody is there to answer)
        }
        if (was_due) {
            row.due = row.heard = false;
            row.answers.reset();
        }
    }
    for (Row &row : g_trade) {
        row.said[1 + player.row()] = 0; // (its next asks are numbered from 1)
    }
    std::array<Row::Late, static_cast<std::size_t>(kMaxPlayers)> late; // (those of the others go on waiting, in their order)
    std::size_t                                                  waits = 0;
    for (Row &row : g_trade) {
        if (const Row::Late one = std::exchange(row.late, Row::Late{}); one.asker && one.asker != player && one.asked != player) {
            late[waits++] = one;
        }
    }
    RowOf(player) = Row{};
    for (std::size_t i = 0; i < waits; ++i) {
        g_trade[i].late = late[i];
    }
    if (was_due) {
        MakeLate();
        PutBecame(); // (no trade is due any more: who the one who stays became since)
    }
}

} // namespace coop::trade
