// mod_numbers.cpp: see mod_numbers.hpp. Jep, 2026-12-23.
#include "coop/players/mod_numbers.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/game_api.hpp" // (players.hpp names its types)
#include "coop/players/roster.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/mod_door.hpp"
#include "coop/state/rand_streams.hpp"

namespace coop {
namespace {

using mods::Number;
constexpr int kCount = static_cast<int>(Number::kCount);

struct NumberLine {
    const char  *name;
    std::int32_t least, most; // (least is over 0: 0 is "none of its own")
};
// CONST: a line a number, in Number's order.
constexpr NumberLine kNumbers[] = {
    {"walk speed", 100, 3000},    // (3: the game's own fastest walk, its debug run in town, editctrl.cpp CharaControl)
    {"damage taken", 1, 10000},
};
static_assert(std::size(kNumbers) == static_cast<std::size_t>(kCount));

struct Everyones {
    std::int32_t of[kCount];
};
consteval Everyones Untouched() {
    Everyones all{};
    for (std::int32_t &one : all.of) {
        one = mods::kUntouched;
    }
    return all;
}
// Both LOCAL, lifetime: process, by our marks, as any mod's: the door alone makes them the session's (exchanged, summed, carried, reset),
// and it leaves alone what our own list of the state holds. With no mod that uses them nobody writes them.
constinit Everyones g_everyones = Untouched();
// LOCAL, lifetime: process. The own numbers of the player whose turn it is.
constinit PlayerRules g_own{};
// The one way to each.
Everyones &OfEveryone() {
    return g_everyones;
}
PlayerRules &OwnInTurn() {
    return g_own;
}

// CONST: what was asked before the first place, the same on every copy with the same mods, and nothing after (Register).
struct Use {
    bool asked = false;
    bool shut = false;
    bool everyones = false, own = false; // the door took it
};
constinit Use g_use;

// LOCAL, lifetime: process. What the log said already: a number held at its bound, and last a refusal.
struct NumbersSaid {
    bool of[kCount + 1]{};
};
constinit NumbersSaid g_numbers_said;
bool FirstSaid(int what) {
    return !std::exchange(g_numbers_said.of[what], true);
}

bool Refuse(const char *why) {
    if (FirstSaid(kCount)) {
        LogLine("mods: a number is not set: %s\n", why);
    }
    return false;
}

std::int32_t Bounded(int which, std::int32_t thousandths) {
    return std::clamp(thousandths, kNumbers[which].least, kNumbers[which].most);
}
std::int32_t Held(int which, std::int32_t thousandths) {
    const std::int32_t held = Bounded(which, thousandths);
    if (held != thousandths && FirstSaid(which)) {
        LogLine("mods: %s %d is out of its bounds (%d to %d thousandths): held at %d\n", kNumbers[which].name, static_cast<int>(thousandths),
                static_cast<int>(kNumbers[which].least), static_cast<int>(kNumbers[which].most), static_cast<int>(held));
    }
    return held;
}

bool Known(Number number) {
    return static_cast<int>(number) >= 0 && static_cast<int>(number) < kCount;
}

// The number that counts, of a player's own and everybody's. (Bounded again: a word between groups brings another PC's bytes.)
std::int32_t Counts(const PlayerRules &own, int which) {
    return Bounded(which, own.own[which] != 0 ? own.own[which] : OfEveryone().of[which]);
}

// The game's value as the player whose turn it is has it: its own numbers are in the block (the swap set; in the plain game, the one there is).
void Apply(Number number, float *value) {
    const std::int32_t thousandths = Counts(OwnInTurn(), static_cast<int>(number));
    if (thousandths != mods::kUntouched && !SwitchOn(TestSwitch::kPlayerNumbersUnread)) {
        *value *= static_cast<float>(thousandths) / 1000.0f;
    }
}

} // namespace

PlayerRules RulesOf(PlayerNo player) {
    const unsigned char *held = roster::LowestIn() ? swap::ValueAt(player, &OwnInTurn()) : nullptr;
    PlayerRules          rules = OwnInTurn(); // (nobody in, or no place yet: the one there is)
    if (held != nullptr) {
        std::memcpy(&rules, held, sizeof rules);
    }
    return rules;
}

void mods::UseNumbers() {
    if (g_use.shut) {
        Refuse("UseNumbers is called before the first place");
        return;
    }
    g_use.asked = true;
}

bool mods::SetNumber(Number number, std::int32_t thousandths) {
    if (!Known(number)) {
        return Refuse("there is no such number");
    }
    if (g_use.shut ? !g_use.everyones : !g_use.asked) {
        return Refuse("call UseNumbers first, before the first place");
    }
    if (g_use.shut && InOwnScope()) {
        return Refuse("from a menu or a draw, which runs on one PC: say an act, and set it in the act's routine");
    }
    OfEveryone().of[static_cast<int>(number)] = Held(static_cast<int>(number), thousandths);
    return true;
}

bool mods::SetNumber(PlayerNo player, Number number, std::int32_t thousandths) {
    if (!Known(number)) {
        return Refuse("there is no such number");
    }
    if (!g_use.own) {
        return Refuse("one player's own is set in play, after UseNumbers before the first place");
    }
    if (InOwnScope()) {
        return Refuse("from a menu or a draw, which runs on one PC: say an act, and set it in the act's routine");
    }
    const bool alone = !roster::LowestIn();
    if (!alone && !roster::In(player)) {
        return Refuse("that player is not in the session");
    }
    if (!alone && swap::ValueAt(player, &OwnInTurn()) == nullptr) {
        return Refuse("no place has begun");
    }
    PlayerRules rules = RulesOf(player);
    rules.own[static_cast<int>(number)] = thousandths == 0 ? 0 : Held(static_cast<int>(number), thousandths);
    if (alone) {
        OwnInTurn() = rules;
        return true;
    }
    return swap::PutModOwn(player, &OwnInTurn(), &rules); // (the door's one way: its own from now on, also before it stands in a place)
}

std::int32_t mods::NumberOf(PlayerNo player, Number number) {
    return Known(number) ? Counts(RulesOf(player), static_cast<int>(number)) : kUntouched;
}

bool mods::Leads(PlayerNo player) {
    return SetsCoopSettings(player);
}

void numbers::Register() {
    if (g_use.shut) {
        return;
    }
    g_use.shut = true;
    if (!g_use.asked) {
        return;
    }
    g_use.everyones = mods::Say(mods::Value("coop.numbers:everyones", OfEveryone(), mods::Whose::kWorld, mods::Lasts::kSession));
    if (!g_use.everyones) {
        OfEveryone() = Untouched(); // (a number no PC compares is none)
    }
    g_use.own = mods::Say(mods::Value("coop.numbers:own", OwnInTurn(), mods::Whose::kPlayer, mods::Lasts::kSession));
}

} // namespace coop

// The game's reads, each beside its own literal, in its own routine (recipes 2152 and 2290).
void CoopSeamWalkSpeed(float *speed) {
    coop::Apply(coop::mods::Number::kWalkSpeed, speed);
}

void CoopSeamDamageTaken(float *damage) {
    coop::Apply(coop::mods::Number::kDamageTaken, damage);
}
