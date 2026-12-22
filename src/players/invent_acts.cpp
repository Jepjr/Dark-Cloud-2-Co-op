// invent_acts.cpp: what a player's own inventions page does to the world, run by every copy's step (players.hpp RunInventAct; acts.cpp RunAct;
// s10-inventions; debug\\notes\\inventions-page.md; the owner, 51: ideas and inventions are everyone's; 54: a recipe spends from the maker's own bag
// and what is made goes there). Jep, 2026-12-21. DC1's answer: none (no photos, no inventions); the shape is the aquarium's (fish_acts.cpp).
// An act carries what the page decided, by number: the album may change, and the recipes are read from the disc only while a page is open, so
// the step has neither. It runs in the player's pass (its own bag in) by the game's own routines and the page's own lines (recipe 2061).
// A making is one act, all or nothing, at the frame the page puts the item: the game takes the materials some 110 menu frames before, and an
// act for each half would leave a maker who goes between them with neither.
#include <array>
#include <cstring>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/players.hpp"

namespace coop {
namespace {

static_assert(INVENT_NETA_ID_SCOOP_END == 10000, "the lockstep's range of an idea's number (session kActIdeaNumbers)");
static_assert(sizeof(IdeasNote) == PlayerAct::kNoteBytes && sizeof(MakeNote) <= PlayerAct::kNoteBytes, "a page's note fits its act");

template <class Note> Note NoteOf(const PlayerAct &act) {
    Note note;
    std::memcpy(&note, act.note.data(), sizeof note);
    return note;
}
template <class Note> PlayerAct ActWith(ActKind kind, const Note &note, int quantity) {
    PlayerAct act;
    act.kind = kind;
    act.quantity = quantity;
    std::memcpy(act.note.data(), &note, sizeof note);
    return act;
}

bool IsItem(int item_no) {
    return item_no > 0 && GetItemDataType(item_no) != ITEM_DATA_NONE;
}

// How many of it the maker has, as the page counts it (GetNumSameItem: its bag and its own hero), or of an item everyone shares the world's:
// a board does not have it laid while its menu is open, nor yet one another's act made earlier in this step (keys::Count takes that in).
int HasOf(CUserDataManager &user, int item_no) {
    if (!keys::OneForAll(item_no)) {
        return user.GetNumSameItem(item_no);
    }
    keys::Count();
    return keys::CountOf(item_no);
}

// Why the maker cannot make it now, or nullptr: the page's own three questions (the most there may be, all of each material, a free place;
// inventmn.cpp INVENT_KEY_COMMAND_MAKE and IsMakeObject), asked again of the world.
const char *CannotMake(CUserDataManager &user, const MakeNote &make) {
    if (!IsItem(make.item)) {
        return "no such item";
    }
    const CDataCommon *common = GetCommonItemData(make.item);
    if (!SwitchOn(TestSwitch::kMakesPastMost) && make.count > (common != nullptr ? static_cast<int>(common->max_num) : 1) - HasOf(user, make.item)) {
        return "the most there may be";
    }
    for (const MakeNote::Material &one : make.material) {
        if (one.item != 0 && (!IsItem(one.item) || user.GetNumSameItem(one.item) < one.amount)) {
            return "a material short";
        }
    }
    return user.SearchSpaceUsedData() < 0 ? "no free place" : nullptr;
}

} // namespace

PlayerAct IdeasAct(const IdeasNote &note) {
    return ActWith(ActKind::kIdea, note, 0);
}

PlayerAct InventAct(int card, int item_no) {
    return ActWith(ActKind::kInvent, static_cast<std::int16_t>(item_no), card);
}

PlayerAct MakeAct(const MakeNote &note) {
    return ActWith(ActKind::kMake, note, 0);
}

void RunInventAct(PlayerNo player, const PlayerAct &act) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    CInventUserData &invent = user->invent_data;
    switch (act.kind) {
        case ActKind::kIdea:
            for (const std::int16_t idea : NoteOf<IdeasNote>(act).idea) {
                if (idea > 0 && idea < INVENT_NETA_ID_SCOOP_END && invent.CheckNetaFlag(idea) < 0) { // (the page's own question)
                    invent.SetNetaFlag(idea);
                }
            }
            break;
        case ActKind::kInvent:
            if (const int item = NoteOf<std::int16_t>(act); IsItem(item) && invent.IsAlreadyCreatedItem(item) < 0) { // (two at once: there once)
                invent.SetCreateItemFlag(act.quantity, item);
            }
            break;
        case ActKind::kMake: {
            const MakeNote make = NoteOf<MakeNote>(act);
            if (const char *const why = CannotMake(*user, make)) {
                LogLine("players: acts: player %d makes %d of item %d: %s: nothing, the world's stands\n", player.number(), make.count, make.item, why);
                break;
            }
            CoopGameInventMarks(make.item);
            for (const MakeNote::Material &one : make.material) {
                if (one.item != 0) {
                    user->DeleteItem(one.item, one.amount);
                }
            }
            CoopGameInventPut(make.item, make.count);
            keys::Made(player, make); // (another group may be making the one there is: s10-unique-made-apart)
            break;
        }
        default: break;
    }
}

} // namespace coop
