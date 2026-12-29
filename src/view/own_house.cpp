// own_house.cpp: a house's window (the town's Building Info) that its player alone has open, on that player's copy: who it moves is told as its act
// (players house_acts.cpp runs it in every copy's step), and the page follows what another player moved meanwhile (seams coop_seam.hpp CoopSeamHouseMove,
// CoopSeamHousePage). Jep, 2026-12-29. Nothing here draws; the page's words and lists are made by its own routines.
#include <algorithm>
#include <optional>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/house_acts.hpp"
#include "coop/players/player_table.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

using namespace coop;

namespace {

constexpr int kPeople = 25;
constexpr int kModelWait = 0x10; // the page's own wait before it loads the person its cursor came to

// LOCAL, lifetime: session. The world as the open window's last frame had it. Never read by the step.
struct OwnHouse {
    int      lives = 0;
    unsigned housed = 0; // a bit each person who has a house
    friend bool operator==(const OwnHouse &, const OwnHouse &) = default;
};
OwnHouse g_own_house;

OwnHouse HouseNow(const CRemovalMenu &page) {
    OwnHouse now;
    now.lives = std::max<int>(page.house->npc_no[0], 0);
    for (int npc = 1; npc <= kPeople; ++npc) {
        now.housed |= (MenuUserDataManPtr->GetPartyCharaStatus(npc) & PARTY_CHARA_STATUS_IN_HOUSE) != 0 ? 1u << npc : 0u;
    }
    return now;
}

// The page's list of people, left as its own Back leaves it.
void LeaveList(CRemovalMenu &page) {
    page.key_arg_no = 0;
    page.ExeScript(const_cast<char *>("BACK_FROM_NPCSEL"));
    page.model_state = 0;
}

} // namespace

void coop::ResetOwnHouse(PlayerNo) {
    g_own_house = OwnHouse{};
}

void CoopSeamHouseMove(int part, int lives, int moves_in) {
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    LogLine("players: own menu: player %d's house %d is told yes: %d there, %d to move in", owner->number(), part, lives, moves_in);
    AskAct(*owner, house::MoveAct(part, lives, moves_in));
}

void CoopSeamHousePage(CRemovalMenu &page, int &remake, int &reload) {
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner || page.house == nullptr || MenuUserDataManPtr == nullptr || page.mode == MENU_ASK_MODE_CLOSE) {
        return;
    }
    const OwnHouse now = HouseNow(page);
    const OwnHouse was = std::exchange(g_own_house, now);
    if (page.mode == MENU_ASK_MODE_OPEN || now == was) {
        return;
    }
    LogLine("players: own menu: player %d's house page has %d there now", owner->number(), now.lives);
    page.MakeNPCList(); // (its own change comes here too, and finds nothing left to do)
    remake = 1;
    const auto shut_question = [&page] {
        page.ExeScript(const_cast<char *>(page.step == 2 ? "NOT_\x88\xDA\x8FZEND" : "MSG_ISMOVE_END")); // (it reads it alone)
        page.step = 0;
    };
    if (page.key_arg_no == 0) {
        if (page.step == 1 && now.lives != was.lives) { // (it asked whether another one leaves)
            MenuDCMsg[1]->cursor_on = 1;
            shut_question();
        }
        return;
    }
    const bool listed = std::find(page.npc_list, page.npc_list + page.npc_num, page.select_npc) != page.npc_list + page.npc_num;
    const bool over = now.lives > 0 || page.npc_num == 0;
    if (page.step != 0 && (over || (page.step == 1 && !listed))) {
        shut_question();
    }
    if (over) {
        LeaveList(page);
        return;
    }
    page.select = std::clamp<int>(page.select, 0, page.npc_num - 1);
    page.top = std::clamp<int>(page.top, 0, page.select);
    page.model_wait = kModelWait;
    reload = 1;
}
