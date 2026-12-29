// house_acts.cpp: somebody moves into a house or out of it, by a player's own window of it (house_acts.hpp). Jep, 2026-12-29.
// DC1's answer: what a menu takes from the world is applied on its tick, or refused (DCO-182, DCO-192). The two changes are the page's own lines
// (editmenu.cpp CRemovalMenu::KeyStep, moved into routines by recipe 3001); what the page asked of the world is asked again of it as it is at the tick.
#include "coop/players/house_acts.hpp"

#include <algorithm>
#include <cstring>

#include "coop/core/log_line.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/players.hpp"

namespace coop::house {

constexpr int kPeople = 25; // the townspeople the page lists (CRemovalMenu::MakeNPCList)
static_assert(sizeof(HouseNote) <= PlayerAct::kNoteBytes, "a house's note fits its act");

CEditParts *PartAt(int part) {
    CEditMap *const   map = EditMapOf(GetMainScene());
    CEditParts *const at = map != nullptr ? map->GetePlaceParts(part) : nullptr;
    return at != nullptr && at->info != nullptr && at->house != nullptr ? at : nullptr;
}

CEditHouse *HouseAt(int part) {
    CEditParts *const at = PartAt(part);
    return at != nullptr ? at->house : nullptr;
}

PlayerAct MoveAct(int part, int lives, int moves_in) {
    PlayerAct act;
    act.kind = ActKind::kHouse;
    const HouseNote note{GetMainMapNo(), part, std::max(lives, 0), moves_in};
    std::memcpy(act.note.data(), &note, sizeof note);
    return act;
}

void Run(PlayerNo player, const PlayerAct &act) {
    HouseNote note;
    std::memcpy(&note, act.note.data(), sizeof note);
    CUserDataManager *const user = GetUserDataMan();
    CEditHouse *const       at = CurrentPlace() == Place::kTown && note.map == GetMainMapNo() ? HouseAt(note.part) : nullptr;
    const auto status = [user](int npc) { return npc > 0 && npc <= kPeople ? user->GetPartyCharaStatus(npc) : 0; };
    const bool stands = user != nullptr && at != nullptr && std::max<int>(at->npc_no[0], 0) == note.lives && (note.lives == 0) != (note.moves_in == 0);
    if (!stands || (note.moves_in != 0 && (status(note.moves_in) == 0 || (status(note.moves_in) & PARTY_CHARA_STATUS_IN_HOUSE) != 0))) {
        LogLine("players: acts: player %d's house %d: %d there, %d to move in: it is not so any more: nothing, the world's stands", player.number(), note.part,
                note.lives, note.moves_in);
        return;
    }
    if (note.moves_in != 0) {
        CoopGameHouseMoveIn(user, at, note.moves_in);
    } else {
        CoopGameHouseLeave(user, at);
    }
    EditDataSave();
    LogLine("players: acts: player %d's house %d: %d lived there, %d does now", player.number(), note.part, note.lives, note.moves_in);
}

} // namespace coop::house
