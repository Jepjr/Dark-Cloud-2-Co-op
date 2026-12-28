// menu_writes.cpp: what a menu writes into an item in place, run by every copy's step (menu_writes.hpp; s10-spectrum-act). Jep, 2026-12-25.
// DC1's answer: DCO-182, a menu's write is an act that carries the change, applied on its tick. The game's menu calls these routines on the item where it
// lies (menusys.cpp IsSpectolFusion and its Boil command, nameregi.cpp's name taken), and a part of a player's own menu ends with the world's bytes put
// back, so without an act the write was undone. The act names the place and the item seen there; where the world's is another one, the world's stands.
// The spectrum: the menu empties its own hand at the YES and writes the weapon when its effect is over, seconds later. The act is that later moment's and
// does both: till then the spectrum is in the player's hand in every copy's record, and a menu ended from outside gives it back (acts.cpp MenuItemsHome).
#include "coop/players/menu_writes.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/own_marks.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop::writes {
namespace {

static_assert(sizeof(WriteNote) <= PlayerAct::kNoteBytes, "a write's note fits its act");

PlayerAct Make(ActKind kind, const ActPlace &place, const WriteNote &note) {
    PlayerAct act;
    act.kind = kind;
    act.a = place;
    std::memcpy(act.note.data(), &note, sizeof note);
    return act;
}

bool IsWeapon(CGameDataUsed &item) {
    return item.used_type == USED_ITEM_TYPE_WEAPON && item.IsFishingRod() == 0;
}

bool Fuse(CGameDataUsed &weapon, CGameDataUsed *spectrum) {
    if (!IsWeapon(weapon) || spectrum == nullptr || spectrum->item_no != ITEM_ID_SPECTOL || weapon.RemainFusion() < spectrum->data.attach.spectol_value) {
        return false; // (the menu's own conditions: menusys.cpp CheckSpectolFusion)
    }
    AfterSpectolFusion(&weapon, spectrum); // the game's own
    spectrum->Init();
    return true;
}

bool Boil(CGameDataUsed &fish, const WriteNote &note) {
    if (fish.used_type != USED_ITEM_TYPE_FISH) {
        return false;
    }
    fish.Boiled(); // the game's own
    static_assert(sizeof fish.data.boiled.name <= WriteNote::kName);
    std::memcpy(fish.data.boiled.name, note.name, sizeof fish.data.boiled.name); // (its name in the language of the copy it was boiled on)
    fish.data.boiled.name[sizeof fish.data.boiled.name - 1] = 0;
    return true;
}

bool Name(CGameDataUsed &item, const WriteNote &note, char *name) {
    CUserDataManager *const user = GetUserDataMan();
    const bool              ticket = CheckDeleteNameRegisteItem(&item) != 0; // (what the game takes a ticket for)
    const bool              turns = note.becomes != 0;
    if ((ticket && user->GetNumSameItem(ITEM_ID_NAME_CHANGE_TICKET) <= 0) ||
        (turns && (!IsWeapon(item) || ConvertUsedItemType(GetItemDataType(note.becomes)) != USED_ITEM_TYPE_WEAPON))) {
        return false;
    }
    if (turns) { // the game's own lines, in its order (nameregi.cpp)
        item.CopyDataWeapon(note.becomes);
    }
    if (ticket) {
        user->DeleteItem(ITEM_ID_NAME_CHANGE_TICKET, 1);
    }
    item.SetName(name);
    item.rename_flag = 1;
    return true;
}

} // namespace

PlayerAct FuseAct(const ActPlace &weapon, const CGameDataUsed &seen) {
    WriteNote note;
    note.was = seen.item_no;
    PlayerAct act = Make(ActKind::kFuse, weapon, note);
    act.b = ActPlace{ActPlaceKind::kHand, 0, 0};
    return act;
}

PlayerAct BoilAct(const ActPlace &place, const CGameDataUsed &fish) {
    CGameDataUsed boiled = fish; // (the name it gets here)
    boiled.Boiled();
    WriteNote note;
    note.was = fish.item_no;
    std::memcpy(note.name, boiled.data.boiled.name, sizeof boiled.data.boiled.name);
    return Make(ActKind::kBoil, place, note);
}

PlayerAct NameAct(const ActPlace &place, int was, int becomes, const char *name) {
    WriteNote note;
    note.was = static_cast<std::int16_t>(was);
    note.becomes = static_cast<std::int16_t>(becomes);
    std::strncpy(note.name, name, sizeof note.name - 1); // (the last byte stays zero)
    return Make(ActKind::kName, place, note);
}

PlayerAct VoiceAct(bool on) {
    PlayerAct act;
    act.kind = ActKind::kRidepodVoice;
    act.quantity = on ? 1 : 0;
    return act;
}

PlayerAct SeenAct(const USER_PICTURE_INFO *photo, int place) {
    PlayerAct act;
    act.kind = ActKind::kPhotosSeen;
    if (photo != nullptr) {
        const std::uint64_t whole = PictureWhole(*photo);
        act.quantity = place + 1;
        std::memcpy(act.note.data(), &whole, sizeof whole);
    }
    return act;
}

void ShowOwnMarks(PlayerNo player) {
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    s8 &voice = user->robo_data.voice_flag;
    voice = marks::Has(voice, player) ? voice : static_cast<s8>(0);
    for (USER_PICTURE_INFO &photo : user->invent_data.photo) {
        photo.is_new = marks::Has(photo.is_new, player) ? photo.is_new : static_cast<s8>(0);
    }
}

bool IsOwnMark(const unsigned char *at) {
    const CUserDataManager *const user = GetUserDataMan();
    const auto                    is = [at](const s8 &mark) { return at == reinterpret_cast<const unsigned char *>(&mark); };
    return user != nullptr && (is(user->robo_data.voice_flag) || std::ranges::any_of(user->invent_data.photo, [&](const USER_PICTURE_INFO &photo) { return is(photo.is_new); }));
}

void MarksOfOne() {
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    const PlayerNo first = *PlayerNo::FromRow(0);
    const auto     one = [first](s8 &mark) { mark = marks::Has(mark, first) ? 1 : 0; };
    one(user->robo_data.voice_flag);
    for (USER_PICTURE_INFO &photo : user->invent_data.photo) {
        one(photo.is_new);
    }
}

void RunMark(PlayerNo player, const PlayerAct &act) {
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    if (act.kind == ActKind::kRidepodVoice) {
        s8 &voice = user->robo_data.voice_flag;
        voice = marks::Put(voice, player, act.quantity != 0);
        coop::LogLine("players: acts: player %d's Ridepod voice is %s\n", player.number(), act.quantity != 0 ? "on" : "off");
        return;
    }
    unsigned in = 0;
    for (const PlayerNo one : AllPlayers()) {
        in |= roster::In(one) ? marks::BitOf(one) : 0u;
    }
    const auto looked = [&](USER_PICTURE_INFO &photo) { photo.is_new = marks::Looked(photo.is_new, player, in); };
    if (act.quantity == 0) {
        std::ranges::for_each(user->invent_data.photo, looked);
        return;
    }
    std::uint64_t whole = 0;
    std::memcpy(&whole, act.note.data(), sizeof whole);
    if (const int place = PicturePlace(act.quantity - 1, whole); place >= 0) { // (-1: thrown away meanwhile)
        looked(user->invent_data.photo[place]);
    }
}

void Run(PlayerNo player, const PlayerAct &act, CGameDataUsed *a, CGameDataUsed *b) {
    WriteNote note;
    std::memcpy(&note, act.note.data(), sizeof note);
    note.name[sizeof note.name - 1] = 0;
    bool done = false;
    if (a != nullptr && a->item_no > 0 && a->item_no == note.was) {
        done = act.kind == ActKind::kFuse ? Fuse(*a, b) : act.kind == ActKind::kBoil ? Boil(*a, note) : Name(*a, note, note.name);
    }
    if (!done) {
        coop::LogLine("players: acts: player %d's %s: not as its menu saw it: nothing, the world's stands\n", player.number(),
                      act.kind == ActKind::kFuse ? "spectrum" : act.kind == ActKind::kBoil ? "boiled fish" : "new name");
    }
}

} // namespace coop::writes

// CUserDataManager::CheckRoboVoiceFlag (userdata.cpp), once the voice part is fitted: the byte is a set of players in a session; the one whose pass it is.
void CoopSeamRidepodVoiceOn(int flag, int *on) {
    if (const std::optional<coop::PlayerNo> player = coop::PassingPlayer(); player && on != nullptr) {
        *on = coop::marks::Has(static_cast<signed char>(flag), *player) ? 1 : 0;
    }
}
