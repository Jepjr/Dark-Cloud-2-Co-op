// roster.cpp: the Roster's rows and commands (roster.hpp). Jep, 2026-12-08.
#include "coop/players/roster.hpp"

#include <utility>

#include "coop/core/may_play.hpp"
#include "coop/players/records.hpp"
#include "coop/players/trade.hpp"
#include "coop/state/checksum.hpp"

namespace coop::roster {
namespace {

// SHARED, lifetime: session. The membership rows, row 1 player 1: carried to a joiner and summed (the part "roster"); sum: carried. Written
// only by the commands below; a row is not reset by the leave (the leave writes it: gone, said it quit).
struct Row {
    Member    state = Member::kOut;
    bool      said_quit = false;
    Character character = Character::Max(); // (gone: the one it played last, for its bag, bags.cpp PlayedBy; it holds it as Holds says)
    bool      elsewhere = false;            // gone, its records kept (Leave::elsewhere): carried by GoneByte: who is apart by then may say another thing
    std::optional<Character> comes = std::nullopt; // out, and on its way in: its pick (ComesAs)
};
Row g_roster[kMaxPlayers];
// LOCAL, lifetime: process. Set once at the copy's start (GameSaysWhose, from PlayersStart), the same on every copy.
std::optional<Character> (*g_monster)(PlayerNo, HeroId) = nullptr;

Row &RowOf(PlayerNo player) {
    return g_roster[player.row()];
}

// Whether the row holds its character against another player's pick.
bool Holds(const Row &row) {
    return row.state == Member::kIn || (row.state == Member::kGone && !row.said_quit);
}

// The checksum's per-player part "roster": the row's values as every copy holds them.
void RosterPart(PlayerNo player, state::Fields &fields) {
    const Row          &row = RowOf(player);
    const unsigned char values[5] = {static_cast<unsigned char>(row.state), static_cast<unsigned char>(row.said_quit ? 1 : 0),
                                     static_cast<unsigned char>(row.state != Member::kOut ? row.character.number() : 0), static_cast<unsigned char>(row.elsewhere ? 1 : 0),
                                     static_cast<unsigned char>(row.comes ? row.comes->number() + 1 : 0)};
    fields.Field("member", &values[0], 1);
    fields.Field("said quit", &values[1], 1);
    fields.Field("hero", &values[2], 1);
    fields.Field("elsewhere", &values[3], 1);
    fields.Field("comes as", &values[4], 1);
}

} // namespace

Entry Of(PlayerNo player) {
    const Row &row = RowOf(player);
    return Entry{player, row.state, row.state == Member::kGone && row.said_quit, row.character};
}

bool In(PlayerNo player) {
    return RowOf(player).state == Member::kIn;
}

std::optional<PlayerNo> LowestIn() {
    for (PlayerNo player : AllPlayers()) {
        if (In(player)) {
            return player;
        }
    }
    return std::nullopt;
}

std::optional<Character> CharacterOf(PlayerNo player) {
    return In(player) ? std::optional<Character>(RowOf(player).character) : std::nullopt;
}

std::optional<Character> CharacterAnywhere(PlayerNo player) {
    const bool elsewhere = RowOf(player).elsewhere;
    return elsewhere ? std::optional<Character>(RowOf(player).character) : CharacterOf(player);
}

std::optional<HeroId> PersonOf(PlayerNo player) {
    return In(player) ? RowOf(player).character.Person() : std::nullopt;
}

Character WhoseBody(PlayerNo player, HeroId body) {
    if (const std::optional<Character> monster = g_monster != nullptr ? g_monster(player, body) : std::nullopt) {
        return *monster; // (first: the monster the player is to be may be another character than the one it plays)
    }
    const std::optional<Character> plays = CharacterOf(player);
    return plays && !plays->Person() && body == plays->OwnBody() ? *plays : Character::Hero(body);
}

void GameSaysWhose(std::optional<Character> (*monster)(PlayerNo, HeroId)) {
    g_monster = monster;
}

std::optional<PlayerNo> PlayerOf(Character character) {
    for (PlayerNo player : AllPlayers()) {
        if (In(player) && RowOf(player).character == character) {
            return player;
        }
    }
    return std::nullopt;
}

std::optional<PlayerNo> HolderOf(Character character) {
    for (PlayerNo player : AllPlayers()) {
        if (Holds(RowOf(player)) && RowOf(player).character == character) {
            return player;
        }
    }
    return std::nullopt;
}

bool CharacterFree(Character character, PlayerNo for_player) {
    for (PlayerNo player : AllPlayers()) {
        if (player != for_player && Holds(RowOf(player)) && RowOf(player).character == character) {
            return false;
        }
    }
    return true;
}

std::optional<Character> FreeCharacter(PlayerNo for_player, Character first) {
    const Row &row = RowOf(for_player);
    if (row.state == Member::kGone && !row.said_quit) {
        return row.character;
    }
    Playing game{1, first == Character::Monica()}; // (whom the game itself is played as, its story has)
    for (PlayerNo player : AllPlayers()) {
        game.in += player != for_player && (In(player) || PickOf(player)) ? 1 : 0;
    }
    const auto may = [&](Character character) {
        const std::optional<PlayerNo> picker = PickerOf(character);
        return MayPlay(character, game) && CharacterFree(character, for_player) && (!picker || picker == for_player);
    };
    if (may(first)) {
        return first;
    }
    for (int number = 0; number < Character::kCount; ++number) {
        if (const Character character = *Character::FromNumber(number); may(character)) {
            return character;
        }
    }
    return std::nullopt;
}

void ComesAs(PlayerNo player, std::optional<Character> pick) {
    if (Row &row = RowOf(player); row.state == Member::kOut) {
        row.comes = pick;
    }
}

void ComesNoMore(PlayerNo player) {
    RowOf(player).comes.reset();
}

std::optional<Character> PickOf(PlayerNo player) {
    return RowOf(player).comes;
}

std::optional<PlayerNo> PickerOf(Character character) {
    for (PlayerNo player : AllPlayers()) {
        if (RowOf(player).comes == character) {
            return player;
        }
    }
    return std::nullopt;
}

Refusal Apply(const TakeIn &command) {
    Row &row = RowOf(command.player);
    if (row.state == Member::kIn) {
        return Refusal::kAlreadyIn;
    }
    if (!CharacterFree(command.character, command.player)) {
        return Refusal::kCharacterTaken;
    }
    const bool from_outside = row.state == Member::kOut;
    row = Row{Member::kIn, false, command.character}; // (the one way in clears "said it quit")
    if (from_outside) {
        EnterStep(command.player);
    }
    return Refusal::kNone;
}

Refusal Apply(const Leave &command) {
    Row &row = RowOf(command.player);
    const bool in = row.state == Member::kIn, kept = row.elsewhere;
    const bool quits = row.state == Member::kGone && !row.said_quit && command.said_quit; // (it dropped, and quit after: its hero is free)
    if (!in && !quits) {
        return Refusal::kNotIn;
    }
    row.elsewhere = command.elsewhere && !command.said_quit;
    if (row.elsewhere) {
        trade::AsksOver(command.player); // (a question between it and one here ends, its numbers go on; a trade made with it runs)
    } else if (in || kept) { // (one that dropped here had its leave step then)
        LeaveStep(command.player); // (while the row still says in: a record's reset may ask what the player held)
    }
    row.state = Member::kGone;
    row.said_quit = command.said_quit;
    return Refusal::kNone;
}

Refusal Apply(const SetCharacter &command) {
    Row &row = RowOf(command.player);
    if (row.state != Member::kIn && !row.elsewhere) { // (one elsewhere says who it became as any parted player's copy does)
        return Refusal::kNotIn;
    }
    if (!CharacterFree(command.character, command.player)) {
        const std::optional<PlayerNo> holder = HolderOf(command.character);
        if (!command.from_gone || !holder || In(*holder) || RowOf(*holder).elsewhere) {
            return Refusal::kCharacterTaken;
        }
        RowOf(*holder).character = row.character;
    }
    row.character = command.character;
    return Refusal::kNone;
}

Refusal Apply(const Trade &command) {
    Row &first = RowOf(command.first);
    Row &second = RowOf(command.second);
    if (command.first == command.second || !CharacterAnywhere(command.first) || !CharacterAnywhere(command.second)) {
        return Refusal::kNotIn;
    }
    std::swap(first.character, second.character);
    return Refusal::kNone;
}

unsigned char GoneByte(PlayerNo player) {
    const Row &row = RowOf(player);
    return static_cast<unsigned char>(row.state != Member::kGone ? 0 : row.said_quit ? 1 : row.elsewhere ? 2 : 0);
}

std::optional<Leave> LeaveOf(PlayerNo player, unsigned char gone) {
    if (gone > 2) {
        return std::nullopt;
    }
    return Leave{player, gone == 1, gone == 2};
}

void StartSession() {
    state::AddPlayerPart("roster", RosterPart);
    for (Row &row : g_roster) {
        row = Row{};
    }
    StartLifetime(Lifetime::kSession);
}

// records.hpp's line for the rows themselves (players\start.cpp lists it).
void ResetRow(PlayerNo player) {
    RowOf(player) = Row{};
}

} // namespace coop::roster
