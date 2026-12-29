// free.cpp: the one answer to "is this player free" (free.hpp). Jep, 2026-12-27.
#include "coop/players/free.hpp"

#include <initializer_list>

#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/taker.hpp"

namespace coop {
namespace {

constexpr unsigned Bits(std::initializer_list<Question> questions) {
    unsigned bits = 0;
    for (Question question : questions) {
        bits |= 1u << static_cast<unsigned>(question);
    }
    return bits;
}

// CONST. The step judged these already, or they are of the player's own doing: they stand over whatever it does.
constexpr unsigned kOwnWord = Bits({Question::kReadyBox, Question::kTradeWaits});

// A shot at Spheda is an event script and its shooter's alone: the floor goes on beside it (shot.hpp), and what is asked meanwhile waits for its
// end. So it makes nobody else busy; the shooter is its taker (EventTakerNow).
bool ShotAlone() {
    return ShooterNow().has_value();
}

// What a player can be doing. over: the questions that come up over it all the same, and why.
struct Doing {
    const char *words;
    bool (*does)(PlayerNo player);
    unsigned over;
};

constexpr Doing kDoings[] = {
    // (a box's own copy reads the menu itself, some frames before the step hears of it: BoxFree)
    {"its menu", [](PlayerNo player) { return TickRow(player).held.menu; },
     kOwnWord | Bits({Question::kTrade, Question::kAlong, Question::kDown, Question::kRevive, Question::kGive})},
    {"its pause", [](PlayerNo player) { return TickRow(player).held.pause; },
     kOwnWord | Bits({Question::kTrade, Question::kAlong, Question::kDown, Question::kRevive, Question::kGive})},
    // (its own that runs: a talk, a chest, a shot; or one asked of the place this tick, everyone's: a player's own begins in the pass that asks it)
    {"a talk or a scene", [](PlayerNo player) { return (AskedNow().event && !ShotAlone()) || EventTakerNow() == player || HasEvent(player); }, kOwnWord},
    // (a story's question stands at an event of the place's, its starter's door: the others are asked beside it)
    {"an event of everyone's", [](PlayerNo) { return EventRuns() && !ShotAlone(); }, kOwnWord | Bits({Question::kStory, Question::kFloorCall})},
    // (a trade may end a fishing: the change puts the rod away first, bodies.cpp ChangeHero; DC1 DCO-02)
    {"its fishing", [](PlayerNo player) { return Fishes(player) || (AskedNow().sub_game && SubGameTakerNow() == player); }, kOwnWord | Bits({Question::kTrade})},
    {"its building", [](PlayerNo player) { return Builds(player); }, kOwnWord},
    // (its own box is what it is asked then; an asker who falls has that box in place of the waiting one)
    {"its fall", [](PlayerNo player) { return LiesDown(player); }, Bits({Question::kReadyBox, Question::kDown})},
};

bool Has(unsigned bits, Question question) {
    return (bits & Bits({question})) != 0;
}

} // namespace

const char *NotFree(PlayerNo player, Question asks) {
    for (const Doing &doing : kDoings) {
        if (Has(doing.over, asks)) {
            continue;
        }
        if (doing.does(player)) {
            return doing.words;
        }
    }
    return nullptr;
}

const char *HoldsChange(PlayerNo player) {
    if (!InPlace(player)) {
        return nullptr;
    }
    if (HasEvent(player)) {
        return "a talk or a chest of its own";
    }
    if (seal::SwapGoes(player)) {
        return "its pick on the world map"; // (its own change would shut the list its swap was for)
    }
    return Builds(player) ? "its building" : nullptr;
}

} // namespace coop
