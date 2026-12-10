// own_invent.cpp: a player's own inventions page, what it registers, invents and makes told as its acts (seams coop_seam.hpp CoopSeamIdea to
// CoopSeamMake; s10-inventions; debug\\notes\\inventions-page.md). Jep, 2026-12-21. Nothing here draws. DC1's answer: none (no inventions).
// Each is told before the page's own line runs (players invent_acts.cpp runs it in every copy's step), and the line runs on here, on the
// menu's view (acts_view.cpp), so the page goes on at once.
// A making is one act, told where the page puts the item. The page takes the materials some 110 of its frames before: from there to the act
// the menu's view is held by one more act counted than asked, or the materials would come back to the page as its effect plays. A menu that
// ends in between never asks: nothing was taken, nothing is made, and the count goes back with the menu (CloseMenu).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

#include "coop/core/switches.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: session. Whose own page on this copy plays a making's effect now, its act counted and not yet asked. Never read by the step.
struct OwnInvent {
    bool making[kMaxPlayers] = {};
};
OwnInvent g_own_invent;

} // namespace

void AskIdea(PlayerNo player, int idea) {
    if (SwitchOn(TestSwitch::kIdeasOwn)) {
        return;
    }
    // (the page registers up to 30 in one frame: they go together, in the last act asked while it has room)
    PlayerActs &acts = OwnRow(player).acts;
    if (acts.count > 0) {
        if (PlayerAct &last = acts.list[static_cast<std::size_t>(acts.count - 1)]; last.kind == ActKind::kIdea) {
            IdeasNote note;
            std::memcpy(&note, last.note.data(), sizeof note);
            if (const auto room = std::find(note.idea.begin(), note.idea.end(), 0); room != note.idea.end()) {
                *room = static_cast<std::int16_t>(idea);
                last = IdeasAct(note);
                return;
            }
        }
    }
    IdeasNote note;
    note.idea[0] = static_cast<std::int16_t>(idea);
    AskAct(player, IdeasAct(note));
}

void AskInvention(PlayerNo player, int card, int item_no) {
    if (!SwitchOn(TestSwitch::kInventionsOwn)) {
        AskAct(player, InventAct(card, item_no));
    }
}

void AskMaking(PlayerNo player, const MakeNote &note) {
    if (!SwitchOn(TestSwitch::kMakesOwn)) {
        AskAct(player, MakeAct(note));
    }
}

void CloseOwnInvent(PlayerNo player) {
    if (g_own_invent.making[player.row()] && !SwitchOn(TestSwitch::kMakeCutKept)) {
        --OwnRow(player).acts_until;
    }
    g_own_invent.making[player.row()] = false;
}

void ResetOwnInvent(PlayerNo player) {
    g_own_invent.making[player.row()] = false;
}

} // namespace coop

using namespace coop;

void CoopSeamIdea(int idea) {
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskIdea(*owner, idea);
    }
}

void CoopSeamInvent(int card, int item_no) {
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskInvention(*owner, card, item_no);
    }
}

void CoopSeamMakeBegins() {
    if (const std::optional<PlayerNo> owner = ActOwner(); owner && !SwitchOn(TestSwitch::kMakesOwn)) {
        CountAct(*owner);
        g_own_invent.making[owner->row()] = true;
    }
}

void CoopSeamMake(int item_no, int count) {
    const std::optional<PlayerNo> owner = ActOwner();
    INVENT_DATA_INFO *const       recipe = owner && InventManagePt != nullptr ? InventManagePt->GetInventDataInfoByItemID(item_no) : nullptr;
    if (owner) {
        CloseOwnInvent(*owner); // (the act itself is counted as it is asked)
    }
    if (recipe == nullptr) {
        return;
    }
    MakeNote note;
    note.item = static_cast<std::int16_t>(item_no);
    note.count = static_cast<std::int16_t>(count);
    for (int i = 0; i < recipe->materials.num && i < static_cast<int>(note.material.size()); ++i) { // (as the page's own taking reads them)
        const INVENT_MATERIAL &one = recipe->materials.material[i];
        note.material[static_cast<std::size_t>(i)] = {static_cast<std::int16_t>(one.item_id), static_cast<std::int16_t>(one.num * count)};
    }
    AskMaking(*owner, note);
}

void CoopSeamMakeOwned(int item_no, int *owned) {
    if (owned != nullptr && keys::OneForAll(item_no) && !SwitchOn(TestSwitch::kMakesPastMost)) {
        *owned = keys::CountOf(item_no);
    }
}
