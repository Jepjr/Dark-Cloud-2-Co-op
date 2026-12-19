// rod_points.cpp: a fishing rod's points page in a player's own menu (seam CoopSeamRodPoints; s10-rod-points). Jep, 2026-12-21. Nothing here draws.
// DC1's answer: DCO-182, a menu that showed a total and wrote it lost what was won meanwhile; the act carries the change and it is applied to the
// points as they are on its tick (players rod.cpp SpendPoints). In DC2 the points are the rod's own (userdata.cpp AddFp), so the rod is named too.
// The game's page writes the rod in place at each press (menusys.cpp MENU_ASK_MODE_ROD_POINTS), and a part of a player's own ends with the
// world's bytes put back, so a press was undone at once. What the page changed so far is this copy's alone until its YES: it is put on the rod as
// each part begins, the page's lines run on it, and it is taken off as the part ends. The YES tells it, as one act; anything else forgets it. So a
// page thrown away changes nothing, and points a catch brings while it is open are the rod's either way.
// The rod is found anew at each part by its own values: it may have gone from the hero to the bag meanwhile (a trade puts it away).
#include <array>
#include <optional>

#include "coop/core/switches.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/rod.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

struct RodRow {
    std::optional<rod::RodNote> page;          // the page that is open: its rod as it opened, what it changed so far
    CGameDataUsed              *rod = nullptr; // (a part's: where the rod lies; nullptr outside one)
    CGameDataUsed               was;           // (a part's: the rod before the page's change was put on it)
    bool                        told = false;  // (a part's: its YES was told)
};
// LOCAL, lifetime: session. Each player's own points page on this copy. Never summed, never read by the step.
std::array<RodRow, kMaxPlayers> g_own_rod;

RodRow &RowOf(PlayerNo player) {
    return g_own_rod[static_cast<std::size_t>(player.row())];
}

bool PageOpen(PlayerNo player) {
    return OwnRow(player).menu.open && class_menu_item_info.mode == MENU_ASK_MODE_ROD_POINTS && !SwitchOn(TestSwitch::kRodPointsOwn);
}

// What the page changed on the rod, its values now beside those before its change was put on.
rod::RodNote ChangeOf(const RodRow &row) {
    rod::RodNote note = *row.page;
    note.cost = row.was.data.weapon.fusion_point - row.rod->data.weapon.fusion_point;
    for (int i = 0; i < rod::kRodParams; ++i) {
        note.add[i] = static_cast<std::int16_t>(row.rod->data.weapon.attribute[i] - note.seen[i]);
    }
    return note;
}

} // namespace

void BeginOwnRod(PlayerNo player) {
    RodRow &row = RowOf(player);
    row.rod = nullptr;
    row.told = false;
    if (!row.page || !PageOpen(player)) {
        row.page.reset();
        return;
    }
    row.rod = rod::FindRod(*row.page, class_menu_item_info.view_weapon);
    if (row.rod != nullptr) {
        class_menu_item_info.view_weapon = row.rod;
        row.was = *row.rod;
        rod::Spend(*row.rod, *row.page);
    }
}

void EndOwnRod(PlayerNo player) {
    RodRow    &row = RowOf(player);
    const bool open = PageOpen(player);
    if (row.rod != nullptr && !row.told) { // (told: the change stays the acts' view's until every copy has run it)
        if (open) {
            row.page = ChangeOf(row);
        }
        *row.rod = row.was;
    }
    if (!open || row.told) {
        row.page.reset();
    } else if (!row.page) { // (opened in this part: nothing changed yet)
        row.page = rod::SeenRod(SpectolInfoStay);
    }
    row.rod = nullptr;
    row.told = false;
}

void ResetOwnRod(PlayerNo player) {
    RowOf(player) = RodRow{};
}

} // namespace coop

using namespace coop;

void CoopSeamRodPoints(CGameDataUsed *rod) {
    const std::optional<PlayerNo> owner = SwitchOn(TestSwitch::kRodPointsOwn) ? std::nullopt : ActOwner();
    if (!owner) {
        return;
    }
    RodRow                       &row = RowOf(*owner);
    const std::optional<ActPlace> place = MenuPlaceOf(rod);
    if (row.rod != rod || !row.page || !place) {
        SayUnnamedAct(*owner, "rod points");
        return;
    }
    row.told = AskAct(*owner, rod::PointsAct(*place, ChangeOf(row)));
}
