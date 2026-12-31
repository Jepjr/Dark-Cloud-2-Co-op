// acts.cpp: a player's own menu's acts on its items, run by every copy's step (players.hpp RunActs; plan.md a11;
// design-principles A3, B1, B2; DCO2-NEW-coop-s7-own-menu-acts). Jep, 2026-12-11.
// A player's own menu runs on the copy that draws it alone (view\own_part.cpp), and the game's item page acts on the world as
// it runs: its pick-up and drop are MenuDataSwap between two places (the bag's board, a hero's equipment and active items,
// the Ridepod's parts, the rod's bait, and the menu's hand), its Equip command the game's GameDataSwap between two, its Use
// CMenuItemUse::UseItem on a target. Each such act is told at its routine's top (CoopSeamMenuSwap, CoopSeamGameSwap but
// inside MenuDataSwap, CoopSeamMenuUse) and goes, as places every copy names alike (MenuPlaceOf
// here), to the player's own row (view\acts_view.cpp); it travels with the player's input (over a link a command, session
// kAct) and every copy's step runs the game's own routine for it in the player's pass at one tick (RunActs, from asks.cpp).
// Nothing of the routines is copied. The menu's own view of its acts on its copy, until they have run, is view's.
// The item page's Equip, Set Active Item, Unequip and Remove commands move items in two steps the menu animates: the lift
// (CommonSetMoveItemClass: each item copied aside, set on its way, its places emptied) and, frames later, each landing
// (CMenuMoveItem::CheckMove's landing block). Neither runs without the menu, so their lines are told one by one: each copy of a
// place into another, each Init and DeleteNum of a place, each item set on its way, each landing (the game's landing block,
// moved whole into a routine of its own: recipe 1221), and the bag's keep-one trim the game runs after a landing
// (CheckEnableHaveItemNum, told at its top). The lift's copies and the set-aside are the batch's own (a lift is one menu frame:
// its acts reach one tick together); an item on its way is the player's record (PlayerUserData::flights) until its landing.
// The hand and the flights are each player's record (PlayerUserData), with the count of its acts run (acts_run): summed (the
// part "hand") and carried in the anchor (link RowsBytes), so a copy that arrives while a menu holds an item has it.
// The rest of the menu's acts (DCO2-NEW-coop-s7-own-menu-rest): Spectrumise takes the item's count out of its place into the
// game's one set-aside (TransSpectolDataSave, at the break effect's end) and, frames later, makes the set-aside a spectrum in a
// place (the set-aside's ToSpectolTrans, which draws on the random stream for a low weapon); the set-aside between the two is the
// player's record (PlayerUserData::aside), the game's global holding it for a batch's run. Discard is the place's DeleteNum and
// the trim (the move acts' kinds). The build-up page rewrites the weapon as the build-up picked (BuildUpWeaponTrans); the act
// names the build-up by its place in the weapon's own list (CheckBuildUp: the game's item numbers outgrow the act's byte), so
// where the world's weapon no longer has that build-up the act does nothing and the world's stands.
// The Monster Transform page's transform (DCO2-NEW-coop-s7-own-transform) writes the badge's form and the player's
// (monster_id, a swap line) before it changes the hero: those two lines are the act kForm, named as the page names them (the
// badge's place in the box, the form's in the badge's list), and then the transform is the player's pick of the monster form,
// a word the act hands the trade (trade.hpp Heard), which its step decides after the act, where the game takes a change
// request (the request phase: never inside a sub game or an event; DCO2-NEW-coop-s7-trade-word-skip): the player's own change
// by the game's quick change, where the game's CheckQuickChange, which reads the form's badge, lets it then; the ask of the
// player who plays Monica, else.
// The same page's class change (DCO2-NEW-coop-s7-own-badge-class) writes three times over three of the menu's frames: the
// badge's class raised into the form picked (CLASS_EFFECT), the reward made from the badge in the bag (CLASS_DONE), the last
// class's item got (CLASS_REWARD). The first two are the page's lines moved whole into routines (recipe 1390), the third the
// game's GetItem; each is an act told before it runs (kClass, kClassReward, kClassItem), as the item page's are. kClass names
// the form by its place in the page's own list of the forms the badge may grow into (get_monster_tbl_bajjilevel, as the page
// makes it). Each act carries the badge's class as the page saw it, so it runs only on the badge the page decided on, and
// kClass only where the game offers the change (CheckClassChange) and that form: where the world is not as the menu saw it
// (another player's change landed first), the act does nothing and the world's stands. The page's two tables (the reward's
// and the last item's) are its function statics: the acts carry the badge's entries. The page's form list (its two lines
// at MOS_SELECT_ACTION_CLASS_CHANGE) cannot be moved into a routine unchanged (its first declares a local the page reads
// after them): kClass calls the same game routine with the page's arguments.
// The reward and the item come at a press each, some seconds after the class, and a scene or a friend's change may end the menu before them: the class
// change notes what it owes (PlayerUserData::class_owed), each is paid once, by its press's act or as what an ended menu held goes home, and a press whose
// reward is paid already pays nothing (DCO2-NEW-coop-s10-class-reward-kept).
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

#include "coop/players/acts.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/gear_stays.hpp"
#include "coop/players/item_rule.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/menu_user_lent.hpp"
#include "coop/players/menu_writes.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/rod.hpp"
#include "coop/players/own_life.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/house_acts.hpp"
#include "coop/players/shop_acts.hpp"
#include "coop/players/support.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/trade.hpp"
#include "coop/state/checksum.hpp"
#include "coop/core/log_line.hpp"

namespace coop {

static_assert(sizeof(CGameDataUsed) == PlayerUserData::kPlaceBytes, "a hand is one of the game's places");
static_assert(sizeof(CMenuMoveItem::info) / sizeof(MENU_ITEM_MOVE_INFO) == PlayerUserData::kFlights, "the items a menu has on their way");

namespace {

constexpr int kHeroes = 2;      // the user data's heroes with places (chara_data: Max and Monica)
constexpr int kEquipSlots = 5;  // CHARA_DATA::equip
constexpr int kActiveSlots = 3; // CHARA_DATA::active_item
constexpr int kRoboParts = 4;   // ROBO_DATA::parts
constexpr int kBoardPlaces = PlayerUserData::kPlaces;
constexpr int kBuildUps = sizeof(BUILDUP_WEAPON_INFO::weapon_no) / sizeof(int); // a weapon's build-ups (the page's list)
static_assert(sizeof(BUILDUP_WEAPON_INFO::enable) / sizeof(int) == kBuildUps, "the build-up page's two lists");
static_assert(sizeof(CUserDataManager::used_data) / sizeof(CGameDataUsed) == kBoardPlaces, "the board's places");
static_assert(sizeof(CHARA_DATA::equip) / sizeof(CGameDataUsed) == kEquipSlots, "a hero's equipment slots");
static_assert(sizeof(CHARA_DATA::active_item) / sizeof(CGameDataUsed) == kActiveSlots, "a hero's active item slots");
static_assert(sizeof(ROBO_DATA::parts) / sizeof(CGameDataUsed) == kRoboParts, "the Ridepod's parts");
static_assert(sizeof(CUserDataManager::chara_data) / sizeof(CHARA_DATA) == kHeroes, "the heroes with places");

// SHARED, lifetime: tick (set and cleared around one act's run, alike on every copy). Whether a step runs an act now: its
// sounds are the menu's that made it (view's seams keep them quiet).
struct Running {
    bool act = false;
};
Running g_running;

// The places of a batch of a player's acts that are no place of the game's world: its hand and its items on their way (its
// records', in and out around the batch), the set-aside, the lift's two copies and the put-back's two (the batch's own: a lift
// and a put-back are one menu frame's).
struct OwnPlaces {
    CGameDataUsed hand;
    CGameDataUsed temp;
    CGameDataUsed lift[2];
    CGameDataUsed kept[2];
    CGameDataUsed flight[PlayerUserData::kFlights];
    bool          refused = false; // the batch's scrap found too few parts: its refund does not come either (georama_own.cpp)
};

// A place's address in the game's memory now (the player's values in: its bag is the game's board), or nullptr; the hand, the
// set-aside, the lift's copies and the items on their way are the batch's own objects.
CGameDataUsed *PlaceAddress(const ActPlace &place, OwnPlaces &own) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return nullptr;
    }
    const bool hero = place.hero >= 0 && place.hero < kHeroes;
    switch (place.kind) {
        case ActPlaceKind::kHand: return &own.hand;
        case ActPlaceKind::kTemp: return &own.temp;
        case ActPlaceKind::kLift: return place.no >= 0 && place.no < 2 ? &own.lift[place.no] : nullptr;
        case ActPlaceKind::kKept: return place.no >= 0 && place.no < 2 ? &own.kept[place.no] : nullptr;
        case ActPlaceKind::kFlight: return place.no >= 0 && place.no < PlayerUserData::kFlights ? &own.flight[place.no] : nullptr;
        case ActPlaceKind::kBoard: return place.no >= 0 && place.no < kBoardPlaces ? &user->used_data[place.no] : nullptr;
        case ActPlaceKind::kEquip: return hero && place.no >= 0 && place.no < kEquipSlots ? &user->chara_data[place.hero].equip[place.no] : nullptr;
        case ActPlaceKind::kActiveItem:
            return hero && place.no >= 0 && place.no < kActiveSlots ? &user->chara_data[place.hero].active_item[place.no] : nullptr;
        case ActPlaceKind::kRoboPart: return place.no >= 0 && place.no < kRoboParts ? &user->robo_data.parts[place.no] : nullptr;
        case ActPlaceKind::kEsa: return place.no == 1 || place.no == 2 ? &user->esa[place.no - 1] : user->GetActiveEsa(); // (0: the rod's that is on)
        case ActPlaceKind::kAside: return &SpectolTransBefore; // (the player's record's, in for the batch: RunActs)
        case ActPlaceKind::kNone:
        case ActPlaceKind::kHero:
        case ActPlaceKind::kRobo:
        case ActPlaceKind::kMonster:
        case ActPlaceKind::kCount: break;
    }
    return nullptr;
}

// A use's target as the game's routine takes it (nothing: no such target).
std::optional<CItemUseTarget> TargetOf(const ActPlace &place, OwnPlaces &own) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return std::nullopt;
    }
    CItemUseTarget target;
    switch (place.kind) {
        case ActPlaceKind::kHero:
            if (place.hero < 0 || place.hero >= kHeroes) {
                return std::nullopt;
            }
            target.type = ITEM_USE_TARGET_CHARA;
            target.target.data = &user->chara_data[place.hero];
            return target;
        case ActPlaceKind::kRobo:
            target.type = ITEM_USE_TARGET_ROBO;
            target.target.data = &user->robo_data;
            return target;
        case ActPlaceKind::kMonster:
            target.type = ITEM_USE_TARGET_MONSTER;
            target.target.data = &user->monster_box; // (the routine reads no target for the badge: Monica's own record)
            return target;
        default:
            if (CGameDataUsed *item = PlaceAddress(place, own)) {
                target.type = ITEM_USE_TARGET_ITEM;
                target.target.data = item;
                return target;
            }
            return std::nullopt;
    }
}

// The menu's statics the item use writes for the menu that called it (its last item and target): the step's run of an act
// leaves them as the menu had them (on the menu's copy the menu reads them after its own call).
struct UseStatics {
    CItemUseTarget target;
    int            item_no = 0;
    u32            item_type = 0;
    int            not_error = 0;
    int            use_item = 0;
    int            use_type = 0;
};
UseStatics KeepUseStatics() {
    return UseStatics{MenuUsedTarget, MenuUsedItemNo, MenuUsedItemType, MenuUsedNotErrorCode, MenuItemUse.item_no, MenuItemUse.target_type};
}
void PutUseStatics(const UseStatics &kept) {
    MenuUsedTarget = kept.target;
    MenuUsedItemNo = kept.item_no;
    MenuUsedItemType = kept.item_type;
    MenuUsedNotErrorCode = kept.not_error;
    MenuItemUse.item_no = kept.use_item;
    MenuItemUse.target_type = kept.use_type;
}

ActPlace PlaceOf(const PlayerUserData::Flight &flight) {
    return ActPlace{static_cast<ActPlaceKind>(flight.dest_kind), flight.dest_no, flight.dest_hero};
}

// The first free place of the bag in the game, or of those beyond a full one (the places the game's own finds go over to); nullptr: none is free.
CGameDataUsed *FreeInBag() {
    CUserDataManager *const user = GetUserDataMan();
    for (int i = 0; i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
        if (user->used_data[i].item_no <= 0) {
            return &user->used_data[i];
        }
    }
    return nullptr;
}

// Where an item goes whose menu chose the place earlier than it is written there: the world goes on under a menu here, so a find or a friend's item may
// lie there by now. That place while it is free, or holds the same kind with room for `pile` more; else the first free one; nullptr: none is. Every write
// to a place chosen before asks it (the list: DCO2-NEW-coop-s10-items-edges-2.md).
CGameDataUsed *PlaceNow(CGameDataUsed *chosen, int item_no, int pile = 0) {
    if (chosen == nullptr || chosen->item_no <= 0 || (pile > 0 && chosen->item_no == item_no && chosen->CheckStackRemain() >= pile)) {
        return chosen;
    }
    return FreeInBag();
}

// The bag's places as the player's menu meant them. A command chooses the bag's first free place at the press (Unequip, Remove Active Item, a bait off the
// rod) and its lines run some frames later: they read that place as the "nothing" it was, so a find there by then would be lifted into the hero's slot. Where
// its menu saw a place free as the batch first names it, and it is not, the whole batch names a free one no line of it names instead (none: as it was
// named). Decided once, before the first line runs: what is there then is somebody else's, what is there later may be the batch's own.
// hero of a board place: 0 from here on.
PlayerActs Chosen(const PlayerActs &acts) {
    PlayerActs              chosen = acts;
    CUserDataManager *const user = GetUserDataMan();
    std::vector<ActPlace *> named;
    for (int i = 0; user != nullptr && i < chosen.count && i < PlayerActs::kMost; ++i) {
        PlayerAct &act = chosen.list[static_cast<std::size_t>(i)];
        for (ActPlace *const place : {&act.a, &act.b, &act.c}) {
            if (act.kind < ActKind::kFishPut && place->kind == ActPlaceKind::kBoard && place->no >= 0 && place->no < kBoardPlaces) { // (from kFishPut on an act has a note, and its board
                named.push_back(place);                                                                                              // place, if any, is no menu's free one)
            }
        }
    }
    bool                          met[kBoardPlaces] = {}, taken[kBoardPlaces] = {}; // (named before in the batch; named at all, or given to it)
    std::array<int, kBoardPlaces> instead{};
    for (const ActPlace *const place : named) {
        taken[place->no] = true;
    }
    for (ActPlace *const place : named) {
        const int  no = place->no;
        const bool seen_free = std::exchange(place->hero, 0) == ActPlace::kSeenFree;
        if (!std::exchange(met[no], true)) {
            instead[static_cast<std::size_t>(no)] = no;
            for (int i = 0; seen_free && user->used_data[no].item_no > 0 && i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
                if (user->used_data[i].item_no <= 0 && !taken[i]) {
                    taken[i] = true;
                    instead[static_cast<std::size_t>(no)] = i;
                    break;
                }
            }
        }
        place->no = instead[static_cast<std::size_t>(no)];
    }
    return chosen;
}

// An item on its way lands: the game's own landing block (menucls1.cpp CMenuMoveItem::CheckMove's, moved whole into a routine
// of its own by recipe 1221) on the flight, its landing place's address now. Its place was emptied as it took off, or holds the pile it joins: if another
// item is there by now it goes to a free one (PlaceNow), and nothing on its way writes nothing. None free: it stays on its way. (A bait's one goes over the last.)
void Land(PlayerNo player, PlayerUserData::Flight &flight, CGameDataUsed &item, OwnPlaces &own) {
    MENU_ITEM_MOVE_INFO entry;
    entry.active = flight.active;
    entry.mode = flight.mode;
    entry.dest = PlaceAddress(PlaceOf(flight), own);
    if (entry.active != 0 && gear::OnHero(PlaceOf(flight)) && trade::GearStays(player)) { // (lifted before the go: the hero went without it, so it is the bag's)
        entry.dest = FreeInBag();
        entry.mode = MENU_MOVE_ITEM_STACK;
    }
    dc2::memory::CopyTrackedBytes(&entry.item, &item, sizeof(CGameDataUsed));
    if (entry.active != 0 && entry.dest != nullptr && entry.dest->item_no > 0 && entry.mode != MENU_MOVE_ITEM_ONE) {
        if (item.item_no <= 0) {
            flight.active = 0;
            return;
        }
        CGameDataUsed *const chosen = std::exchange(entry.dest, PlaceNow(entry.dest, item.item_no, item.GetNum()));
        if (entry.dest != nullptr && rod::KeptOf(player) == chosen) {
            rod::PutKept(player, entry.dest); // (the weapon its rod took the place of: the game puts it back from where it is)
        }
        entry.mode = MENU_MOVE_ITEM_STACK; // (onto its own kind, or into the free place, whole)
    }
    if (entry.active != 0 && entry.dest != nullptr) {
        CoopGameMenuMoveItemLand(&entry);
        dc2::memory::CopyTrackedBytes(&item, &entry.item, sizeof(CGameDataUsed));
        flight.active = entry.active;
    }
}

// The badge a page's act names (kMonster, its place in the box as the page's select), when the box holds it as the page
// lists it (a badge with a family of forms, enabled) and, given the class the page saw it at (kNone, its no), at that class;
// else nullptr: the world is not as the menu saw it and the world's stands (DC1 DCO-192: applied on its tick, or refused).
constexpr int kRewardStats = 10; // the reward's ten values, as the page writes them (its loop: from status on, into the field after)
MOS_CHANGE_PARAM *BadgeOf(const ActPlace &place, const ActPlace *seen = nullptr) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || place.kind != ActPlaceKind::kMonster || place.no < 0 || place.no >= MOS_SELECT_BADGE_KIND_NUM) {
        return nullptr;
    }
    MOS_CHANGE_PARAM *badge = user->GetMonsterBajjiDataPtr(place.no + 1); // (the page's badge[select])
    const bool        listed = badge != nullptr && badge->enable != 0 && badge->progress >= 0 && badge->progress < MONSTER_PROGRESS_NUM &&
                        badge->class_level >= 0 && badge->class_level < MONSTER_PROGRESS_LEVEL_NUM;
    return listed && (seen == nullptr || seen->no == badge->class_level) ? badge : nullptr;
}

// kClass's quantity and c: the form's place and the reward's entry; the item's number (an act place's no ends below 150: its hundreds are c's hero).
constexpr int kClassPicks = 16; // (a quantity's low part)
static_assert(MOS_SELECT_LEVEL_MAX <= kClassPicks, "a pick's place in the page's list");
constexpr int kClassItems = 5; // (the page's count of the last class's item, its GetItem's own number: menuchr.cpp CLASS_REWARD)
using ClassOwed = PlayerUserData::ClassOwed;

// The class change's reward, paid from what it noted: the class as it was raised to, whatever the badge is by now. A bag with no free place gets none, as the
// page has it (CLASS_DONE). The last class's item is owed after it. (The player's bag is the game's board.)
void PayClassReward(PlayerNo player, ClassOwed &owed, bool page_saw_none, bool said) {
    CGameDataUsed *const place = page_saw_none ? nullptr : GetUserDataMan()->SearchSpaceUsedDataPtr();
    if (place != nullptr) {
        MOS_CHANGE_PARAM raised{};
        raised.class_level = owed.class_level;
        s8  table[1] = {static_cast<s8>(owed.entry)};
        int last = 0; // (the page's last-class mark: its menu's own)
        CoopGameMosClassReward(place, 0, &raised, table, last); // the page's own lines (recipe 1390: MosClassReward)
    }
    if (said) {
        if (place != nullptr) {
            coop::LogLine("players: player %d's class reward: value %d at class %d\n", player.number(), owed.entry, owed.class_level);
        } else {
            coop::LogLine("players: player %d's class reward: no free place: nothing\n", player.number());
        }
    }
    owed.what = owed.class_level == MONSTER_PROGRESS_LEVEL_NUM - 1 ? ClassOwed::kItem : ClassOwed::kNothing;
}

void PayClassItem(ClassOwed &owed, int count) {
    GetUserDataMan()->GetItem(owed.item, count); // the game's own, as the page's last class gets its item (CLASS_REWARD)
    owed = ClassOwed{};
}

bool OwesClass(const PlayerUserData &user) {
    return user.class_owed.what != ClassOwed::kNothing;
}

// All a class change owes still, at once: its menu is over.
void PayClass(PlayerNo player, bool said) {
    PlayerUserData &user = SessionRow(player).user;
    if (!OwesClass(user)) {
        return;
    }
    if (user.class_owed.what == ClassOwed::kReward) {
        PayClassReward(player, user.class_owed, false, said);
    }
    if (user.class_owed.what == ClassOwed::kItem) {
        PayClassItem(user.class_owed, kClassItems);
    }
    user.class_owed = ClassOwed{};
}

// The item to the bag's first free place. nullptr: none is free.
CGameDataUsed *ToBag(CGameDataUsed &item) {
    CGameDataUsed *const place = FreeInBag();
    if (place != nullptr) {
        place->CopyGameData(&item);
        item.Init();
    }
    return place;
}

constexpr int kSortKinds = 36; // (menucommon.cpp sort_type_count, its file's own)
// SHARED, lifetime: tick (one call long, as pictures.cpp's of the album). The bag's sort's act that runs: the kind its order starts from, and where the game keeps it.
struct BagSort {
    int    first = 0; // (0: none runs)
    short *at = nullptr;
    short  world = 0;
};
BagSort g_bag_sort;

// Whether a press finds the bag as its menu saw it: each bag's place it takes from, as the press first names it, holds the item its menu
// saw there (a copy's: as many too, since the lines after it count on them). The world may be another by the press's tick: a sort of the same
// menu not run yet, a gift, a friend's hand.
bool PressFits(PlayerNo player, const PlayerActs &acts, int from, int count) {
    CUserDataManager *const user = GetUserDataMan();
    bool                    named[kBoardPlaces] = {};
    const bool              stays = trade::GearStays(player);
    for (int i = from; stays && i < from + count; ++i) {
        if (gear::MovesGear(acts.list[static_cast<std::size_t>(i)])) {
            coop::LogLine("players: player %d's press is refused: its hero's gear stays until its question is answered\n", player.number());
            return false;
        }
    }
    for (int i = from; user != nullptr && i < from + count; ++i) {
        const PlayerAct       &act = acts.list[static_cast<std::size_t>(i)];
        const ActPlace *const  place = ActTakesFrom(act);
        if (place != nullptr && place->no >= 0 && place->no < kBoardPlaces && !named[place->no] && act.seen.item > 0) {
            const CGameDataUsed &there = user->used_data[place->no];
            const int            many = std::min(there.item_no > 0 ? user->used_data[place->no].GetNum() : 0, 255);
            if (there.item_no != act.seen.item || (act.kind == ActKind::kCopy && many != act.seen.count)) {
                coop::LogLine("players: player %d's press is refused: place %d has item %d x%d, its menu saw item %d x%d\n", player.number(), place->no,
                              static_cast<int>(there.item_no), many, act.seen.item, act.seen.count);
                return false;
            }
        }
        for (const ActPlace *const one : {&act.a, &act.b, &act.c}) {
            if (one->kind == ActPlaceKind::kBoard && one->no >= 0 && one->no < kBoardPlaces) {
                named[one->no] = true;
            }
        }
    }
    return true;
}

// One act, in the player's pass (its bag is the game's board): the game's own routine, or its own line, on the places named.
void RunAct(PlayerNo player, const PlayerAct &act, OwnPlaces &own) {
    PlayerUserData &record = SessionRow(player).user;
    CGameDataUsed  *a = PlaceAddress(act.a, own);
    CGameDataUsed  *b = PlaceAddress(act.b, own);
    switch (act.kind) {
        case ActKind::kSwap:
            if (a != nullptr && b != nullptr) {
                // (A lift takes no more than is there: the game's routine gives the hand the number it is told.)
                const bool lifts = b->item_no <= 0 && a->item_no > 0;
                CoopGameMenuDataSwap(a, b, lifts ? std::min(act.quantity, a->GetNum()) : act.quantity); // the game's own (menusys.cpp MenuDataSwap)
            }
            break;
        case ActKind::kExchange:
            if (a != nullptr && b != nullptr) {
                GameDataSwap(a, b, act.quantity); // the game's own (userdata.cpp)
            }
            break;
        case ActKind::kUse:
            if (a != nullptr) {
                if (std::optional<CItemUseTarget> target = TargetOf(act.b, own)) {
                    const UseStatics kept = KeepUseStatics();
                    MenuItemUse.UseItem(a, &*target); // the game's own (menucls1.cpp CMenuItemUse::UseItem)
                    PutUseStatics(kept);
                }
            }
            break;
        case ActKind::kCopy:
            if (a != nullptr && b != nullptr && act.quantity == 1) {
                a->CopyGameData(b); // the game's own (the item page's put-back: a Ridepod pack's energy with it)
            } else if (a != nullptr && b != nullptr && act.quantity == 2) {
                if (b->item_no > 0 && act.a.kind == ActPlaceKind::kBoard) {
                    a = PlaceNow(a, b->item_no, 1); // (the bait that comes off the rod: its place was chosen as the command was given)
                    a = a == nullptr ? PlaceNow(&SpectolTransBefore, b->item_no, 1) : a; // (none free: set aside, it goes home as the menu shuts)
                }
                if (a != nullptr && b->item_no > 0) {
                    a->CopyDataItem(b->item_no); // the game's own (the bait commands: one more of the kind, or the first of it)
                }
            } else if (a != nullptr && b != nullptr) {
                dc2::memory::CopyTrackedBytes(a, b, sizeof(CGameDataUsed)); // the game's line (the lift's copy, the set-aside)
            }
            break;
        case ActKind::kInit:
            if (a != nullptr) {
                a->Init(); // the game's own (the lift's emptied places)
            }
            break;
        case ActKind::kDelete:
            if (a != nullptr) {
                a->DeleteNum(act.quantity); // the game's own (the bait's one, the set-aside's, an item on its way kept to one)
            }
            break;
        case ActKind::kTake:
            if (act.a.kind == ActPlaceKind::kFlight && a != nullptr && b != nullptr) { // SetMoveItemInfo's copy of the request
                PlayerUserData::Flight &flight = record.flights[static_cast<std::size_t>(act.a.no)];
                if (flight.active != 0) { // (one its menu never landed here: its player left with it on its way. It lands as the
                    Land(player, flight, *a, own); // game lands every item it sets on its way, before the menu's next takes its place)
                    if (flight.active != 0 && a->item_no > 0 && SpectolTransBefore.item_no <= 0) { // (no place free: set aside, it goes home as the menu shuts)
                        SpectolTransBefore.CopyGameData(a);
                    }
                }
                dc2::memory::CopyTrackedBytes(a, b, sizeof(CGameDataUsed));
                flight.active = 1;
                flight.mode = static_cast<std::uint8_t>(act.quantity);
                flight.dest_kind = static_cast<std::uint8_t>(act.c.kind);
                flight.dest_no = static_cast<std::uint8_t>(act.c.no);
                flight.dest_hero = static_cast<std::uint8_t>(act.c.hero);
            }
            break;
        case ActKind::kLand:
            if (act.a.kind == ActPlaceKind::kFlight && a != nullptr) {
                Land(player, record.flights[static_cast<std::size_t>(act.a.no)], *a, own);
            }
            break;
        case ActKind::kTrim:
            CheckEnableHaveItemNum(); // the game's own (menusys.cpp: the bag's keep-one trim)
            break;
        case ActKind::kAside:
            // (One whose spectrum found no place is there still, whole: it goes home first, or, the bag full still, nothing more is broken down.)
            if (SpectolTransBefore.item_no > 0 && ToBag(SpectolTransBefore) == nullptr) {
                coop::LogLine("players: player %d's bag is full: item %d is set aside still, no other is broken down\n", player.number(), static_cast<int>(SpectolTransBefore.item_no));
            } else if (a != nullptr) {
                TransSpectolDataSave(a, act.quantity); // the game's own (menusys.cpp: the set-aside is the player's, in for the batch)
            }
            break;
        case ActKind::kSpectrum:
            // (Its menu chose the place at the YES, seconds before: PlaceNow. None free: it stays set aside, whole, and goes home as the menu shuts.)
            if (b != nullptr) {
                b = PlaceNow(b, ITEM_ID_SPECTOL);
                if (b == nullptr && a != nullptr && a->item_no > 0) {
                    coop::LogLine("players: player %d's bag is full: item %d stays set aside, no spectrum made\n", player.number(), static_cast<int>(a->item_no));
                }
            }
            if (a != nullptr && b != nullptr && a->item_no > 0) { // (none set aside: its menu was ended before this, and it went home)
                a->ToSpectolTrans(b, -1); // the game's own (userdata.cpp), as Spectrumise's gather calls it
                a->Init();                // (one that is there has no spectrum yet: MenuItemsHome)
            }
            break;
        case ActKind::kBuildUp:
            if (a != nullptr) {
                int count = 0, numbers[kBuildUps] = {}, enabled[kBuildUps] = {};
                CheckBuildUp(a, &count, numbers, enabled); // the game's own list of the weapon's build-ups, as its page reads it
                if (act.quantity < kBuildUps && enabled[act.quantity] != 0) { // (the list's places are the weapon's three: count only counts)
                    BuildUpWeaponTrans(a, numbers[act.quantity]); // the game's own (menusys.cpp)
                }
            }
            break;
        case ActKind::kForm:
            if (MOS_CHANGE_PARAM *chosen = BadgeOf(act.a); chosen != nullptr && act.quantity <= chosen->class_level &&
                act.quantity < MONSTER_PROGRESS_LEVEL_NUM) { // (the page lists the badge's forms to its class)
                CUserDataManager *user = GetUserDataMan();
                const s16         monster_no = monster_progress_tbl[chosen->progress][1 + act.quantity]; // the page's form, as its transform reads it
                if (trade::PlayedByAnother(player, act.a.no, life::GameLets)) { // (before a line is written: that monster is its player's)
                    coop::LogLine("players: acts: player %d may not become monster %d: another player's\n", player.number(), static_cast<int>(monster_no));
                    trade::PickRefused(player);
                    break;
                }
                const s16 chosen_was = std::exchange(chosen->monster_id, monster_no); // the transform's own two lines (menuchr.cpp MOS_SELECT_ACTION_TRANSFORM),
                const s16 own_was = std::exchange(user->monster_id, monster_no);      // the player's values in
                if (const std::optional<Character> plays = roster::CharacterOf(player); plays && !plays->Person() && !MayChangeHero(player, plays->OwnBody())) {
                    chosen->monster_id = chosen_was; // (a monster who may not change now stays who it is; a hero's number names nobody till it changes)
                    user->monster_id = own_was;
                    trade::PickRefused(player);
                    break;
                }
                // the transform: the player's pick of the form, decided by the trade's step where the game takes
                // a change request (never inside a sub game or an event: DCO2-NEW-coop-s7-trade-word-skip)
                trade::Heard(player, PlayerTradeInput{TradeSay::kAsk, HeroId(HeroId::Kind::MonsterForm).chr_no()});
            }
            break;
        case ActKind::kClass:
            if (MOS_CHANGE_PARAM *chosen = BadgeOf(act.a, &act.b); chosen != nullptr && chosen->CheckClassChange()) { // (the page offers it)
                int       forms[MOS_SELECT_LEVEL_MAX] = {};
                const int now = monster_progress_tbl[chosen->progress][1 + chosen->class_level]; // the page's list, as it makes it
                const int count = get_monster_tbl_bajjilevel(forms, act.a.no, now, chosen->class_level + 1); // (MOS_SELECT_ACTION_CLASS_CHANGE)
                if (const int pick = act.quantity % kClassPicks; pick < count) {
                    PayClass(player, true); // (a change before this one whose menu ended, and a new one opened on the same tick)
                    int shown = 0; // (the page's shown monster: its menu's own)
                    CoopGameMosClassUp(chosen, forms, pick, shown); // the page's own lines (recipe 1390: MosClassUp)
                    record.class_owed = ClassOwed{ClassOwed::kReward, static_cast<std::uint8_t>(chosen->class_level), static_cast<std::uint8_t>(act.quantity / kClassPicks),
                                                  static_cast<std::uint8_t>(act.c.no + 100 * act.c.hero)};
                }
            }
            break;
        case ActKind::kClassReward: // (owed no more: paid as its menu ended, or its class change was refused: another player's landed first)
            if (record.class_owed.what == ClassOwed::kReward) {
                PayClassReward(player, record.class_owed, act.c.no != 0, true);
            } else {
                coop::LogLine("players: acts: player %d's class reward: none is owed: nothing\n", player.number());
            }
            break;
        case ActKind::kClassItem:
            if (record.class_owed.what == ClassOwed::kItem) {
                PayClassItem(record.class_owed, act.c.no);
            }
            break;
        case ActKind::kLeave: LeaveByMenu(player, act.quantity, act.a.no + 100 * (act.b.no % 10), act.c.no - 1, WayPriceOf(act.b.no / 10), act.c.hero != 0); break;
        case ActKind::kSort: { // the game's own (menucommon.cpp MenuSeiton) on the bag as it is now, from the order the menu's started at
            g_bag_sort = BagSort{act.quantity};
            MenuSeiton(GetUserDataMan()->used_data, MENU_BAG_PLACE_MAX);
            if (g_bag_sort.at != nullptr) {
                *g_bag_sort.at = g_bag_sort.world; // (the world's own start is no player's: a town's bag-full page)
            }
            g_bag_sort = BagSort{};
            break;
        }
        case ActKind::kAgain: LeaveToLoadAgain(player, act.a.no + 100 * act.b.no); break;
        case ActKind::kGoIn:
            if (const std::optional<PlayerNo> to = PlayerNo::FromNumber(act.quantity); to && SessionRow(*to).away.house != 0) {
                Follow(player, *to);
            }
            break;
        case ActKind::kParts:
        case ActKind::kPay:
        case ActKind::kGeoStone:
        case ActKind::kPartsAnswer:
        case ActKind::kPartsPaint: RunPartsAct(player, act, own.refused); break;
        case ActKind::kSeal:
            if (a != nullptr) {
                seal::Break(player, a);
            }
            break;
        case ActKind::kRodAway:                                          // (the swap before it is an exchange's: ReEquipFishingGameWeapon's other lines)
            if (CBattleCharaInfo *const battle = GetBattleCharaInfo()) { // SetChrEquip's, after its swap
                battle->RefreshParamater();
            }
            SetFishingGamePreEquip(nullptr);
            break;
        case ActKind::kFishPut:
        case ActKind::kFishTaken:
        case ActKind::kFishMoved:
        case ActKind::kFishFed:
        case ActKind::kFishTrained:
        case ActKind::kFishHp:
        case ActKind::kFishDead:
        case ActKind::kFishBred:
        case ActKind::kFishNamed: RunFishAct(player, act, a); break;
        case ActKind::kItemGive:
        case ActKind::kItemRevive:
        case ActKind::kItemAsk:
        case ActKind::kItemAskBack:
        case ActKind::kItemAnswer:
        case ActKind::kItemLand:
        case ActKind::kItemBack:
        case ActKind::kItemTake:
        case ActKind::kQuitHeard: between::Run(player, act, &own.hand); break;
        case ActKind::kIdea:
        case ActKind::kInvent:
        case ActKind::kMake: RunInventAct(player, act); break;
        case ActKind::kAbility: support::RunAbility(player, act, a); break;
        case ActKind::kDownLeave: DownLeave(player, act.quantity); break;
        case ActKind::kRevive:
            if (const std::optional<int> hero = ReviveHero(player, act.quantity)) { // (the fallen one beside it now, as its question saw)
                CGameDataUsed *powder = GetUserDataMan()->SearchItemOnItemBrd(ITEM_ID_RESURRECTION_POWDER, ITEM_BOARD_ALL);
                if (powder != nullptr) {
                    UseOnHero(*powder, *hero, *PlayerNo::FromNumber(act.quantity)); // (full life, one used)
                }
            }
            break;
        case ActKind::kHelp: CallForHelp(player); break;
        case ActKind::kSaved: LeaveSaveScreen(player); break;
        case ActKind::kRodPoints: rod::SpendPoints(player, act, a); break;
        case ActKind::kEventMenu: AnswerEventMenu(player, act.c.no, act.a.no + 100 * act.b.no - 1); break;
        case ActKind::kFuse:
        case ActKind::kBoil:
        case ActKind::kName: writes::Run(player, act, a, b); break;
        case ActKind::kEventSilent: LetSilentGo(act); break;
        case ActKind::kBuy:
        case ActKind::kSell: shop::Run(player, act, a); break;
        case ActKind::kHouse: house::Run(player, act); break;
        case ActKind::kEditor: AskEditorBack(player, act); break;
        case ActKind::kRidepodVoice:
        case ActKind::kPhotosSeen: writes::RunMark(player, act); break;
        case ActKind::kFloorPick: seal::RunPick(player, act); break;
        case ActKind::kCount: break;
    }
}

} // namespace

void UseOnHero(CGameDataUsed &item, int hero, PlayerNo of) {
    OwnPlaces            own;
    const life::InRecord own_life(of);
    if (std::optional<CItemUseTarget> target = TargetOf(ActPlace{ActPlaceKind::kHero, 0, hero}, own)) {
        const UseStatics kept = KeepUseStatics();
        MenuItemUse.UseItem(&item, &*target); // the game's own (menucls1.cpp)
        PutUseStatics(kept);
    }
}

std::optional<ActPlace> MenuPlaceOf(const void *address) {
    CUserDataManager *user = GetUserDataMan();
    if (address == nullptr || user == nullptr) {
        return std::nullopt;
    }
    const auto in = [address](const CGameDataUsed *first, int count) -> std::optional<int> {
        for (int i = 0; i < count; ++i) {
            if (address == &first[i]) {
                return i;
            }
        }
        return std::nullopt;
    };
    if (MenuCommonInfo != nullptr && address == &MenuCommonInfo->have_item) {
        return ActPlace{ActPlaceKind::kHand, 0, 0};
    }
    if (address == &MenuMoveTempGameDataUsed) {
        return ActPlace{ActPlaceKind::kTemp, 0, 0};
    }
    if (address == &SpectolTransBefore) {
        return ActPlace{ActPlaceKind::kAside, 0, 0};
    }
    for (int k = 0; MenuMoveItemPtr != nullptr && k < PlayerUserData::kFlights; ++k) {
        if (address == &MenuMoveItemPtr->info[k].item) {
            return ActPlace{ActPlaceKind::kFlight, k, 0};
        }
    }
    if (const std::optional<int> no = in(user->used_data, kBoardPlaces)) {
        return ActPlace{ActPlaceKind::kBoard, *no, user->used_data[*no].item_no <= 0 ? ActPlace::kSeenFree : 0};
    }
    for (int hero = 0; hero < kHeroes; ++hero) {
        if (const std::optional<int> no = in(user->chara_data[hero].equip, kEquipSlots)) {
            return ActPlace{ActPlaceKind::kEquip, *no, hero};
        }
        if (const std::optional<int> no = in(user->chara_data[hero].active_item, kActiveSlots)) {
            return ActPlace{ActPlaceKind::kActiveItem, *no, hero};
        }
    }
    if (const std::optional<int> no = in(user->robo_data.parts, kRoboParts)) {
        return ActPlace{ActPlaceKind::kRoboPart, *no, 0};
    }
    if (address == user->GetActiveEsa()) {
        return ActPlace{ActPlaceKind::kEsa, 0, 0};
    }
    if (const std::optional<int> no = in(user->esa, 2)) { // (a rod's that is not on)
        return ActPlace{ActPlaceKind::kEsa, 1 + *no, 0};
    }
    return std::nullopt;
}

std::optional<ActPlace> MenuTargetOf(int type, const void *target) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return std::nullopt;
    }
    switch (type) {
        case ITEM_USE_TARGET_CHARA:
            for (int hero = 0; hero < kHeroes; ++hero) {
                if (target == &user->chara_data[hero]) {
                    return ActPlace{ActPlaceKind::kHero, 0, hero};
                }
            }
            return std::nullopt;
        case ITEM_USE_TARGET_ITEM: return MenuPlaceOf(target);
        case ITEM_USE_TARGET_ROBO: return target == &user->robo_data ? std::optional<ActPlace>(ActPlace{ActPlaceKind::kRobo, 0, 0}) : std::nullopt;
        case ITEM_USE_TARGET_MONSTER: return ActPlace{ActPlaceKind::kMonster, 0, 0};
        default: return std::nullopt;
    }
}

std::optional<int> MenuBuildUpOf(const void *weapon, int item_no) {
    const std::optional<ActPlace> place = MenuPlaceOf(weapon);
    if (!place) {
        return std::nullopt;
    }
    int count = 0, numbers[kBuildUps] = {}, enabled[kBuildUps] = {};
    CheckBuildUp(static_cast<CGameDataUsed *>(const_cast<void *>(weapon)), &count, numbers, enabled);
    for (int i = 0; i < kBuildUps; ++i) { // (IsBuildUp fills each of the three by its own place; count counts them)
        if (numbers[i] == item_no && enabled[i] != 0) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<KeptForm> KeptFormOf(PlayerNo player) {
    const std::optional<HeroId> hero = HeroId::FromChrNo(BodyChrOf(player));
    CUserDataManager           *user = GetUserDataMan();
    if (!hero || !hero->IsForm() || user == nullptr) {
        return std::nullopt;
    }
    KeptForm kept{*hero, {}};
    if (*hero != HeroId(HeroId::Kind::MonsterForm)) {
        return kept;
    }
    if (const std::optional<Character> plays = roster::CharacterOf(player); plays && plays->badge()) {
        return std::nullopt; // (a badge's own body, loaded as its form everywhere: no transform to say again)
    }
    int monster = 0;
    if (const unsigned char *const held = swap::ValueAt(player, &user->monster_id); held != nullptr) {
        s16 id = 0; // (the field's own width)
        std::memcpy(&id, held, sizeof id);
        monster = id;
    }
    for (int no = 0; no < MOS_SELECT_BADGE_KIND_NUM; ++no) {
        const ActPlace                place{ActPlaceKind::kMonster, no, 0};
        const MOS_CHANGE_PARAM *const badge = BadgeOf(place);
        for (int form = 0; badge != nullptr && form <= badge->class_level; ++form) {
            if (monster_progress_tbl[badge->progress][1 + form] == monster) {
                kept.act = PlayerAct{ActKind::kForm, place, {}, {}, form};
                return kept;
            }
        }
    }
    return std::nullopt; // (no badge of its box makes it)
}

std::optional<PlayerAct> ClassAct(const ActPlace &of, const ActPlace &seen, int pick, int entry, int item_no) {
    if (pick < 0 || pick >= kClassPicks || entry < 0 || entry >= kRewardStats || item_no <= 0 || item_no > 255) {
        return std::nullopt;
    }
    return PlayerAct{ActKind::kClass, of, seen, ActPlace{ActPlaceKind::kNone, item_no % 100, item_no / 100}, pick + kClassPicks * entry};
}

// LOCAL, lifetime: process. A row's own act before a player's acts run (OnActsForTest); none in a player's copy.
static void (*g_on_acts)(PlayerNo player, const PlayerActs &acts) = nullptr;
void OnActsForTest(void (*act)(PlayerNo player, const PlayerActs &acts)) {
    g_on_acts = act;
}

void SortStarts(short *first) {
    if (first == nullptr || g_bag_sort.first <= 0) {
        return;
    }
    g_bag_sort.at = first;
    g_bag_sort.world = std::exchange(*first, static_cast<short>(g_bag_sort.first < kSortKinds ? g_bag_sort.first : 1));
}

bool BeginsPress(const PlayerAct &act) {
    return act.seen.first || act.kind >= ActKind::kFishPut;
}

int PressLength(const PlayerActs &acts, int from) {
    int to = from + 1;
    while (to < acts.count && to < PlayerActs::kMost && !BeginsPress(acts.list[static_cast<std::size_t>(to)])) {
        ++to;
    }
    return to - from;
}

const ActPlace *ActTakesFrom(const PlayerAct &act) {
    const ActPlace *place = nullptr;
    switch (act.kind) {
        case ActKind::kSwap:
        case ActKind::kUse:
        case ActKind::kDelete:
        case ActKind::kAside:
        case ActKind::kBuildUp:
        case ActKind::kSeal: place = &act.a; break;
        case ActKind::kExchange:
        case ActKind::kCopy: place = &act.b; break;
        default: break;
    }
    return place != nullptr && place->kind == ActPlaceKind::kBoard ? place : nullptr;
}

void RunActs(PlayerNo player, const PlayerActs &asked) {
    if (asked.count <= 0) {
        return;
    }
    if (g_on_acts != nullptr) {
        g_on_acts(player, asked);
    }
    const PlayerActs acts = Chosen(asked);
    PlayerUserData &record = SessionRow(player).user;
    OwnPlaces       own;
    std::memcpy(static_cast<void *>(&own.hand), record.hand.data(), sizeof own.hand);
    for (int k = 0; k < PlayerUserData::kFlights; ++k) {
        std::memcpy(static_cast<void *>(&own.flight[k]), record.flights[static_cast<std::size_t>(k)].item.data(), sizeof own.flight[k]);
    }
    const MenuUserLent lent; // (the routines read the menu's user data)
    CGameDataUsed      menu_aside; // (Spectrumise's routines write and read the game's one set-aside: the player's is in for the batch,
    dc2::memory::CopyTrackedBytes(&menu_aside, &SpectolTransBefore, sizeof menu_aside); // the menu's on this copy kept)
    std::memcpy(static_cast<void *>(&SpectolTransBefore), record.aside.data(), sizeof SpectolTransBefore);
    // A rod put on by hand leaves the weapon it took the place of in the hand, and the game keeps that place to put the weapon back from
    // (GameDataSwap mode 1): this batch's hand, which ends with it, so between batches the player's record stands for it.
    auto *const kept_hand = reinterpret_cast<CGameDataUsed *>(record.hand.data());
    if (CheckFishingWeapon(kept_hand) != 0) {
        SetFishingGamePreEquip(&own.hand);
    }
    g_running.act = true;
    for (int i = 0, press = 0; i < acts.count && i < PlayerActs::kMost; i += press) {
        press = std::max(1, PressLength(acts, i));
        const bool runs = PressFits(player, acts, i, press);
        for (int k = i; runs && k < i + press; ++k) {
            RunAct(player, acts.list[static_cast<std::size_t>(k)], own);
        }
        record.acts_run += static_cast<std::uint32_t>(press); // (a refused one is over too: its menu shows the world then)
    }
    g_running.act = false;
    if (CheckFishingWeapon(&own.hand) != 0) {
        SetFishingGamePreEquip(kept_hand);
    }
    std::memcpy(record.aside.data(), static_cast<const void *>(&SpectolTransBefore), sizeof SpectolTransBefore);
    dc2::memory::CopyTrackedBytes(&SpectolTransBefore, &menu_aside, sizeof menu_aside);
    std::memcpy(record.hand.data(), static_cast<const void *>(&own.hand), sizeof own.hand);
    for (int k = 0; k < PlayerUserData::kFlights; ++k) {
        std::memcpy(record.flights[static_cast<std::size_t>(k)].item.data(), static_cast<const void *>(&own.flight[k]), sizeof own.flight[k]);
    }
}

bool RunningAct() {
    return g_running.act;
}

// An item of a player's record (its bytes lie anywhere: no address of the game's item) as the game's, and put back after `act`.
static int ItemNoOf(const HeldPlace &place) {
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), place.data(), sizeof item);
    return item.item_no;
}
template <class Fn> static void WithItem(HeldPlace &place, Fn &&act) {
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), place.data(), sizeof item);
    act(item);
    std::memcpy(place.data(), static_cast<const void *>(&item), sizeof item);
}

bool MenuHolds(PlayerNo player) {
    return TickRow(player).held.any() && ItemNoOf(SessionRow(player).user.hand) > 0;
}

bool FlightLandsAt(PlayerNo player, int place) {
    return std::ranges::any_of(SessionRow(player).user.flights, [&](const PlayerUserData::Flight &flight) {
        return flight.active != 0 && flight.dest_kind == static_cast<std::uint8_t>(ActPlaceKind::kBoard) && flight.dest_no == place;
    });
}

// Every item on its way in the player's menu lands as the game lands it, or goes to the bag where its place is none now (the player's bag is the game's board here).
// own: a landing's places: the hand is one, what lay where the hand's item goes comes to the cursor.
static void FlightsLand(PlayerNo player, OwnPlaces &own, bool said) {
    PlayerUserData &record = SessionRow(player).user;
    std::memcpy(static_cast<void *>(&own.hand), record.hand.data(), sizeof own.hand);
    for (PlayerUserData::Flight &flight : record.flights) {
        if (const int item_no = ItemNoOf(flight.item); flight.active != 0) {
            WithItem(flight.item, [&](CGameDataUsed &item) {
                Land(player, flight, item, own);
                flight.active = flight.active != 0 && ToBag(item) == nullptr ? 1 : 0;
            });
            if (flight.active == 0 && said) {
                coop::LogLine("players: player %d's item %d on its way in its menu landed\n", player.number(), item_no);
            }
        }
    }
    std::memcpy(record.hand.data(), static_cast<const void *>(&own.hand), sizeof own.hand);
}

void FlightsLandHere() {
    for (PlayerNo player : AllPlayers()) {
        const auto &flights = SessionRow(player).user.flights;
        if (InPlace(player) && std::ranges::any_of(flights, [](const PlayerUserData::Flight &flight) { return flight.active != 0; })) {
            WithBagInGame(player, [](void *arg) {
                OwnPlaces own;
                FlightsLand(*static_cast<const PlayerNo *>(arg), own, true);
            }, &player);
        }
    }
}

// What the player's menu has off the bag goes home: an item on its way lands as the game lands it, then the hand's and the one Spectrumise broke and made no
// spectrum of go to the bag, and a class change's reward and item not given yet come (its board is the game's here: WithBagInGame). Where the hand's went, or nullptr. One with no place to go to stays.
static CGameDataUsed *ItemsHome(PlayerNo player, bool said = true) {
    struct Home {
        PlayerNo       player;
        bool           said = true; // (not where it is put back at once: MenusAsHome)
        CGameDataUsed *hand = nullptr;
    } home{player, said};
    WithBagInGame(player, [](void *arg) {
        Home           &to = *static_cast<Home *>(arg);
        const int       number = to.player.number();
        PlayerUserData &record = SessionRow(to.player).user;
        OwnPlaces       own;
        FlightsLand(to.player, own, to.said);
        if (const int item_no = ItemNoOf(record.hand); item_no > 0) {
            WithItem(record.hand, [&](CGameDataUsed &item) { to.hand = ToBag(item); });
            if (to.hand != nullptr && to.said) {
                coop::LogLine("players: player %d's item %d goes back from its menu's hand to its bag\n", number, item_no);
            }
        }
        if (const int item_no = ItemNoOf(record.aside); item_no > 0) {
            WithItem(record.aside, [](CGameDataUsed &item) { (void)ToBag(item); });
            if (ItemNoOf(record.aside) <= 0 && to.said) {
                coop::LogLine("players: player %d's item %d, broken by Spectrumise and no spectrum made, goes back to its bag\n", number, item_no);
            }
        }
        PayClass(to.player, to.said);
    }, &home);
    return home.hand;
}

void MenuItemsHome(PlayerNo player) {
    (void)ItemsHome(player);
}

// Whether the player's record has something that is in no bag (a class change's reward not given yet too).
static bool OffItsBag(const PlayerUserData &user) {
    const bool flies = std::ranges::any_of(user.flights, [](const PlayerUserData::Flight &flight) { return flight.active != 0; });
    return ItemNoOf(user.hand) > 0 || flies || ItemNoOf(user.aside) > 0 || OwesClass(user);
}

bool MenuLeft(PlayerNo player) {
    return !TickRow(player).held.any() && OffItsBag(SessionRow(player).user);
}

std::vector<HeldPlace> MenuTakeLeft(PlayerNo player) {
    std::vector<HeldPlace> left;
    PlayerUserData        &user = SessionRow(player).user;
    const auto             take = [&](const HeldPlace &place) {
        if (ItemNoOf(place) > 0) {
            left.push_back(place);
        }
    };
    for (const PlayerUserData::Flight &flight : user.flights) {
        if (flight.active != 0) {
            take(flight.item);
        }
    }
    take(user.hand);
    take(user.aside);
    MenuForget(player);
    return left;
}

bool MenuNoRoom(PlayerNo player) {
    const MenusAsHome home;
    return OffItsBag(SessionRow(player).user);
}

struct MenusAsHome::Was {
    struct Of {
        HeldPlace                         hand{}, aside{};
        decltype(PlayerUserData::flights) flights{};
        ClassOwed                         class_owed;
        CGameDataUsed                    *rods = nullptr; // (where the weapon its rod took the place of is)
        std::vector<unsigned char>        board;
    } of[kMaxPlayers];
    // (every place an item on its way may land in)
    std::vector<unsigned char> in_game;
    struct Person {
        CGameDataUsed equip[std::extent_v<decltype(CHARA_DATA::equip)>]{};
        CGameDataUsed active[std::extent_v<decltype(CHARA_DATA::active_item)>]{};
    } persons[std::extent_v<decltype(CUserDataManager::chara_data)>]{};
    CGameDataUsed robo[std::extent_v<decltype(ROBO_DATA::parts)>]{};
    CGameDataUsed bait[std::extent_v<decltype(CUserDataManager::esa)>]{};
};

MenusAsHome::MenusAsHome() {
    CUserDataManager *const user = GetUserDataMan();
    bool any = false;
    for (PlayerNo player : AllPlayers()) {
        any = any || OffItsBag(SessionRow(player).user);
    }
    if (user == nullptr || !any) {
        return;
    }
    const auto board = [](std::vector<unsigned char> &into, const void *from) {
        const auto *const at = static_cast<const unsigned char *>(from);
        into.assign(at, at + sizeof user->used_data);
    };
    was_ = std::make_unique<Was>();
    board(was_->in_game, user->used_data);
    for (std::size_t i = 0; i < std::size(was_->persons); ++i) {
        dc2::memory::CopyTrackedBytes(was_->persons[i].equip, user->chara_data[i].equip, sizeof was_->persons[i].equip);
        dc2::memory::CopyTrackedBytes(was_->persons[i].active, user->chara_data[i].active_item, sizeof was_->persons[i].active);
    }
    dc2::memory::CopyTrackedBytes(was_->robo, user->robo_data.parts, sizeof was_->robo);
    dc2::memory::CopyTrackedBytes(was_->bait, user->esa, sizeof was_->bait);
    for (PlayerNo player : AllPlayers()) { // (every bag before any item goes home)
        const PlayerUserData &row = SessionRow(player).user;
        Was::Of              &of = was_->of[player.row()];
        of.hand = row.hand;
        of.aside = row.aside;
        of.flights = row.flights;
        of.class_owed = row.class_owed;
        of.rods = rod::KeptOf(player);
        if (const std::optional<LiveBag> bag = LiveBagOf(player)) {
            board(of.board, bag->board);
        }
    }
    for (PlayerNo player : AllPlayers()) {
        (void)ItemsHome(player, false);
    }
}

MenusAsHome::~MenusAsHome() {
    CUserDataManager *const user = GetUserDataMan();
    if (!was_ || user == nullptr) {
        return;
    }
    std::memcpy(static_cast<void *>(user->used_data), was_->in_game.data(), was_->in_game.size());
    for (std::size_t i = 0; i < std::size(was_->persons); ++i) {
        dc2::memory::CopyTrackedBytes(user->chara_data[i].equip, was_->persons[i].equip, sizeof was_->persons[i].equip);
        dc2::memory::CopyTrackedBytes(user->chara_data[i].active_item, was_->persons[i].active, sizeof was_->persons[i].active);
    }
    dc2::memory::CopyTrackedBytes(user->robo_data.parts, was_->robo, sizeof was_->robo);
    dc2::memory::CopyTrackedBytes(user->esa, was_->bait, sizeof was_->bait);
    for (PlayerNo player : AllPlayers()) {
        PlayerUserData &row = SessionRow(player).user;
        const Was::Of  &of = was_->of[player.row()];
        row.hand = of.hand;
        row.aside = of.aside;
        row.flights = of.flights;
        row.class_owed = of.class_owed;
        rod::PutKept(player, of.rods);
        if (const std::optional<LiveBag> bag = LiveBagOf(player); bag && !of.board.empty()) {
            std::memcpy(bag->board, of.board.data(), of.board.size());
        }
    }
}

void MenuParts(PlayerNo player) {
    MenuItemsHome(player);
}

void MenuLeftHome(PlayerNo player) {
    // (the weapon its rod took the place of: the game puts it back from where it is: RunActs)
    const bool           of_rod = CheckFishingWeapon(reinterpret_cast<CGameDataUsed *>(SessionRow(player).user.hand.data())) != 0;
    CGameDataUsed *const place = ItemsHome(player);
    if (of_rod && place != nullptr) {
        SetFishingGamePreEquip(place);
    }
}

void MenuForget(PlayerNo player) {
    PlayerUserData &user = SessionRow(player).user;
    user.hand = {};
    user.flights = {};
    user.aside = {};
    user.class_owed = {};
}

// The player's part "hand": its hand's bytes and the count of its acts run, as every copy's step has them.
void HandPart(PlayerNo player, state::Fields &fields) {
    const PlayerUserData &record = SessionRow(player).user;
    fields.Field("hand", record.hand.data(), record.hand.size());
    fields.Field("acts_run", &record.acts_run, sizeof record.acts_run);
    for (const PlayerUserData::Flight &flight : record.flights) {
        const std::uint8_t head[] = {flight.active, flight.mode, flight.dest_kind, flight.dest_no, flight.dest_hero};
        fields.Field("flight", head, sizeof head);
        fields.Field("flight item", flight.item.data(), flight.item.size());
    }
    fields.Field("aside", record.aside.data(), record.aside.size());
    const ClassOwed   &owed = record.class_owed;
    const std::uint8_t owes[] = {owed.what, owed.class_level, owed.entry, owed.item};
    fields.Field("class owed", owes, sizeof owes);
}

void ActsStart() {
    state::AddPlayerPart("hand", HandPart);
}

bool HandFits(const unsigned char *bytes) {
    if (!ItemRecordFits(bytes)) {
        return false;
    }
    const unsigned char *flight = bytes + PlayerUserData::kPlaceBytes + 4;
    for (int k = 0; k < PlayerUserData::kFlights; ++k, flight += 5 + PlayerUserData::kPlaceBytes) {
        if (flight[0] > 1 || flight[1] > MENU_MOVE_ITEM_ONE || flight[2] >= static_cast<unsigned char>(ActPlaceKind::kCount) || !ItemRecordFits(flight + 5)) {
            return false;
        }
    }
    if (!ItemRecordFits(flight)) { // (the set-aside, after the flights)
        return false;
    }
    const unsigned char *const owed = flight + PlayerUserData::kPlaceBytes; // (what a class change owes: ClassOwed's four)
    return owed[0] <= ClassOwed::kItem && owed[1] < MONSTER_PROGRESS_LEVEL_NUM && owed[2] < kRewardStats && (owed[0] == ClassOwed::kNothing || IsGameItem(owed[3]));
}

} // namespace coop
