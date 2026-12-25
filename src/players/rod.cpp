// rod.cpp: the fishing rod in any hero's hands (rod.hpp; s9-fishing-monica-rod; decisions 93, 142, 148). Jep, 2026-12-19.
// DC1's answer: each fishes as its own character (DCO-130, 218, 501) and the rod is everyone's (DCO-249). In DC2 the rod is a weapon whose
// item type is Max's melee weapon (userdata.cpp SearchEquipType's table), so every check of it names Max: the equip, the bait, the
// throw-away check, the fishing's start, its rod, bait and points, and the weapon put back. Here the one question they all ask is answered
// (Holder, Slot) and each place asks it: the game's routines run as they are on the record it names. With nobody seated every seam leaves
// the game's line: the plain game's rod is Max's alone.
// The weapon put back (FishGamePreEquip, each player's own: swap_set.cpp) goes to the hero whose weapon it is.
#include "coop/players/rod.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/rod_away.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop::rod {
namespace {
constexpr HeroId kGames{HeroId::Kind::Max}; // the game's own holder

bool IsRod(int item_no) {
    return item_no == ITEM_ID_FISHING_ROD || item_no == ITEM_ID_LURE_ROD;
}
// A weapon that fits the holder's slot by its own type.
bool IsHoldersWeapon(const CGameDataUsed &item) {
    return item.item_type == SearchEquipType(Holder().chr_no(), CHARA_EQUIP_MELEE);
}

// The holder's record read in the place of the game's own holder's, around one of the menu's reads (CoopSeamRodRecord).
struct RecordIn {
    bool        in = false;
    CHARA_DATA *games = nullptr;
    int         holder = 0;
};
// LOCAL, lifetime: tick. In and out within one routine of this copy's menu. Never summed, never read by the step.
RecordIn g_record;
} // namespace

HeroId Holder() {
    const CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || !ResidentHolds() || SwitchOn(TestSwitch::kRodMaxOnly)) {
        return kGames;
    }
    const std::optional<HeroId> hero = HeroId::FromChrNo(user->active_chr_no);
    return hero ? hero->GamesPerson() : kGames;
}

bool Elsewhere() {
    return !(Holder() == kGames);
}

CGameDataUsed *Slot() {
    return &GetUserDataMan()->chara_data[Holder().chr_no()].equip[CHARA_EQUIP_MELEE];
}

static_assert(sizeof(RodNote) <= PlayerAct::kNoteBytes, "a rod's note fits its act");

RodNote SeenRod(const CGameDataUsed &rod) {
    RodNote note;
    note.item = rod.item_no;
    note.points = rod.data.weapon.fusion_point;
    std::copy_n(rod.data.weapon.attribute, kRodParams, note.seen);
    return note;
}

PlayerAct PointsAct(const ActPlace &place, const RodNote &note) {
    PlayerAct act;
    act.kind = ActKind::kRodPoints;
    act.a = place;
    std::memcpy(act.note.data(), &note, sizeof note);
    return act;
}

CGameDataUsed *FindRod(const RodNote &note, CGameDataUsed *first) {
    const auto is = [&](CGameDataUsed &item) {
        return item.IsFishingRod() && item.item_no == note.item && item.data.weapon.fusion_point >= note.points &&
               std::equal(note.seen, note.seen + kRodParams, item.data.weapon.attribute);
    };
    if (first != nullptr && is(*first)) {
        return first;
    }
    auto &bag = GetUserDataMan()->used_data;
    if (CGameDataUsed *const found = std::find_if(std::begin(bag), std::end(bag), is); found != std::end(bag)) {
        return found;
    }
    return is(*Slot()) ? Slot() : nullptr;
}

void Spend(CGameDataUsed &rod, const RodNote &note) {
    for (int i = 0; i < kRodParams; ++i) {
        rod.data.weapon.attribute[i] = static_cast<s16>(rod.data.weapon.attribute[i] + note.add[i]);
    }
    rod.AddFusionPoint(-note.cost); // the game's own
}

void SpendPoints(PlayerNo player, const PlayerAct &act, CGameDataUsed *place) {
    RodNote note;
    std::memcpy(&note, act.note.data(), sizeof note);
    CGameDataUsed *const rod = FindRod(note, place);
    int                  levels = 0;
    bool                 fits = true;
    for (int i = 0; i < kRodParams; ++i) { // (the page's own rule: its price, and no parameter past the most)
        fits = fits && note.add[i] >= 0 && note.add[i] <= kRodMost && note.seen[i] + note.add[i] <= std::max<int>(kRodMost, note.seen[i]);
        levels += note.add[i];
    }
    fits = fits && note.cost == levels * kRodLevelPoints;
    if (rod == nullptr || !fits || rod->data.weapon.fusion_point < note.cost) {
        coop::LogLine("players: acts: player %d's rod points: %s: nothing, the world's stands\n", player.number(), rod == nullptr ? "no such rod of its own" : !fits ? "not the page's price" : "not so many");
        return;
    }
    Spend(*rod, note);
}

CGameDataUsed *KeptOf(PlayerNo player) {
    CGameDataUsed *kept = nullptr;
    if (const unsigned char *const at = swap::ValueNamed(player, "FishGamePreEquip"); at != nullptr) {
        std::memcpy(&kept, at, sizeof kept);
    }
    return kept;
}
void PutKept(PlayerNo player, CGameDataUsed *place) {
    if (const unsigned char *const at = swap::ValueNamed(player, "FishGamePreEquip"); at != nullptr) {
        std::memcpy(const_cast<unsigned char *>(at), &place, sizeof place); // (the place is not const: swap_set.cpp PlaceOf)
    }
}

namespace {
// The hand of the player's menu, as every copy's step has it (acts.cpp RunActs), and whether a place of the bag is free (the game's own test).
CGameDataUsed *HandOf(PlayerNo player) {
    return reinterpret_cast<CGameDataUsed *>(SessionRow(player).user.hand.data());
}
bool IsFree(const CGameDataUsed &place) {
    return place.item_no <= 0;
}
} // namespace

void StopFishing(PlayerNo player) {
    if (SubGameTakerNow() == player && SubGameRunning() != 0 && GetSubGameNo() == SUBGAME_FISHING) {
        AsSubGameTaker([] { return sgBreakSubGame(); });
    }
}

void PutAway(PlayerNo player) {
    if (KeptOf(player) == nullptr) {
        return;
    }
    CGameDataUsed *const hand = HandOf(player);
    const bool           by_hand = KeptOf(player) == hand; // (put on by hand, its menu still open: the weapon is in that menu's hand)
    ReEquipFishingGameWeapon();                            // the game's own
    CGameDataUsed *const place = by_hand ? FreePlace(GetUserDataMan()->used_data, GetNowBagMax(ITEM_BOARD_ALL), IsFree) : nullptr;
    if (place != nullptr) {
        GameDataSwap(place, hand, 0); // (AsPutAway reckons the same place)
    }
}

void Leaves(PlayerNo player) {
    if (SwitchOn(TestSwitch::kRodLeavesOn)) {
        return;
    }
    StopFishing(player);
    if (KeptOf(player) == nullptr) {
        return;
    }
    const bool in = BeginOwnPass(player);
    if (in) {
        PutAway(player);
        EndOwnPass();
    }
    coop::LogLine("players: player %d leaves with its fishing rod on: %s\n", player.number(), in ? "put away" : "not put away (no pass)");
}

AsPutAway::AsPutAway() {
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr || SwitchOn(TestSwitch::kRodLeavesOn)) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        const CGameDataUsed *const kept = KeptOf(player);
        const auto *const          chr = swap::ValueAt(player, &user->active_chr_no);
        const auto                 bag = LiveBagOf(player);
        const bool                 in_bag = kept >= std::begin(user->used_data) && kept < std::end(user->used_data);
        CGameDataUsed *const       hand = HandOf(player);
        if ((!in_bag && kept != hand) || chr == nullptr || !bag) {
            continue;
        }
        s16 chr_no = 0; // (the field's own width)
        std::memcpy(&chr_no, chr, sizeof chr_no);
        const std::optional<HeroId> hero = HeroId::FromChrNo(chr_no);
        if (!hero) {
            continue;
        }
        CGameDataUsed &slot = user->chara_data[hero->GamesPerson().chr_no()].equip[CHARA_EQUIP_MELEE];
        if (slot.IsFishingRod()) {
            auto *const board = reinterpret_cast<CGameDataUsed *>(bag->board);
            for (const auto &[one, two] : AwaySwaps(&slot, in_bag ? board + (kept - std::begin(user->used_data)) : hand, hand, board, GetNowBagMax(ITEM_BOARD_ALL), IsFree)) {
                swapped_.emplace_back(reinterpret_cast<unsigned char *>(one), reinterpret_cast<unsigned char *>(two));
                std::swap_ranges(swapped_.back().first, swapped_.back().first + sizeof slot, swapped_.back().second);
            }
        }
    }
}

AsPutAway::~AsPutAway() {
    for (auto at = swapped_.rbegin(); at != swapped_.rend(); ++at) { // (the last first: a rod out of the hand moved twice)
        std::swap_ranges(at->first, at->first + sizeof(CGameDataUsed), at->second);
    }
}

} // namespace coop::rod

using namespace coop;

CGameDataUsed *CoopSeamRodPlace() {
    return rod::Elsewhere() ? rod::Slot() : nullptr;
}

void CoopSeamRodSlot(CGameDataUsed **slot) {
    if (rod::Elsewhere()) {
        *slot = rod::Slot();
    }
}

int CoopSeamRodStatus(int *out) {
    if (!rod::Elsewhere()) {
        return 0;
    }
    const WEAPON_USED &weapon = rod::Slot()->data.weapon;
    for (int i = 0; i < 5; ++i) { // (the five the game's lines read of Max's)
        out[i] = weapon.attribute[i];
    }
    return 1;
}

void CoopSeamRodOwner(int item_no, int *category, int *slot) {
    if (rod::IsRod(item_no) && rod::Elsewhere()) {
        *category = rod::Holder().chr_no();
        *slot = CHARA_EQUIP_MELEE;
    }
}

void CoopSeamRodType(int item_no, int *type) {
    if (rod::IsRod(item_no) && rod::Elsewhere()) {
        *type = SearchEquipType(rod::Holder().chr_no(), CHARA_EQUIP_MELEE);
    }
}

void CoopSeamRodSeek(int *chara_no, int item_no) {
    if (*chara_no == USER_CHARA_MAX && rod::IsRod(item_no) && rod::Elsewhere()) {
        *chara_no = rod::Holder().chr_no();
    }
}

void CoopSeamRodPutBack(int *chara_no, CGameDataUsed *weapon) {
    if (SwitchOn(TestSwitch::kRodMaxOnly) || *chara_no != USER_CHARA_MAX || CheckFishingWeapon(weapon) == 0) {
        return;
    }
    int       slot = -1;
    const int owner = IsItemtypeWhoisEquip(weapon->item_no, &slot);
    if (owner >= 0 && slot == CHARA_EQUIP_MELEE) { // (a weapon of nobody's stays the game's refusal)
        *chara_no = owner;
    }
}

int CoopSeamRodNoAbs(int chr_no, int slot, CGameDataUsed *equip) {
    return rod::Elsewhere() && equip != nullptr && chr_no == rod::Holder().chr_no() && slot == CHARA_EQUIP_MELEE && equip->IsFishingRod() ? 1 : 0;
}

int CoopSeamRodSpare(CGameDataUsed *place, CGameDataUsed *item) {
    return rod::Elsewhere() && place != item && rod::IsHoldersWeapon(*place) && !place->IsFishingRod() ? 1 : 0;
}

int CoopSeamRodTrush(CGameDataUsed *item, int *show) {
    if (!rod::Elsewhere()) {
        return 0;
    }
    *show = 1;
    if ((rod::IsHoldersWeapon(*item) || item->IsFishingRod()) && rod::Slot()->IsFishingRod()) { // (as the game's count of his: two, or it stays)
        CGameDataUsed *const first = CheckTrushWeapon(nullptr);
        *show = first != nullptr && CheckTrushWeapon(first) != nullptr ? 1 : 0;
    }
    return 1;
}

void CoopSeamRodRecord(int *chara_no, int in) {
    rod::RecordIn &now = rod::g_record;
    if (in != 0) {
        const int holder = rod::Holder().chr_no();
        if (!now.in && rod::Elsewhere() && (chara_no == nullptr || *chara_no == holder)) {
            now = rod::RecordIn{true, MenuUserParam.chara[USER_CHARA_MAX], holder};
            MenuUserParam.chara[USER_CHARA_MAX] = MenuUserParam.chara[holder];
            if (chara_no != nullptr) {
                *chara_no = USER_CHARA_MAX;
            }
        }
    } else if (now.in) {
        MenuUserParam.chara[USER_CHARA_MAX] = now.games;
        if (chara_no != nullptr) {
            *chara_no = now.holder;
        }
        now = {};
    }
}
