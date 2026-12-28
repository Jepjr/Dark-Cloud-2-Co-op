// boxes.cpp: a box of ours comes up here and nowhere else (players free.hpp; player_table.hpp BoxOnScreen). Jep, 2026-12-27.
#include <utility>

#include "coop/players/free.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/roster.hpp"
#include "coop/view/view.hpp"

namespace coop {

bool BoxFree(PlayerNo player, Question asks) {
    const PlayerOwnRow &own = OwnRow(player);
    if (!own.PlaysNow() || !roster::In(player) || own.menu.open || own.menu.paused) {
        return false;
    }
    const std::pair<Question, bool> boxes[] = {{Question::kReadyBox, own.ready.up}, {Question::kTrade, own.trade.question}, {Question::kTradeWaits, own.trade.waits},
                                               {Question::kAlong, own.along.up},    {Question::kDown, own.down.up},         {Question::kRevive, own.revive.up},
                                               {Question::kGive, own.give.up}};
    for (const auto &[box, up] : boxes) {
        if (up && box < asks) { // (one thing at a time, the first named first)
            return false;
        }
    }
    return NotFree(player, asks) == nullptr;
}

bool BoxComesUp(PlayerNo player, Question asks, BoxOnScreen &box, bool wanted) {
    box.up_ = wanted && BoxFree(player, asks);
    return box.up_;
}

} // namespace coop
