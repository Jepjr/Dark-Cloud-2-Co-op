// shop_acts.cpp: a purchase and a sale of a shop's page that a player's own talk opened, run by every copy's step (shop_acts.hpp; own-event.md).
// Jep, 2026-12-25. DC1's answer: the keeper's shop is its player's own (coop_townmenu.cpp), and what a menu takes from the world is applied on its
// tick, or refused (DCO-182, DCO-192). The lines are the game's own (menushop.cpp CShopMenu::KeyStep, moved into routines by recipe 2405); the page's
// questions are asked again of the world as it is at the tick: another may have bought the last one, or spent the money, since it was shown.
#include "coop/players/shop_acts.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/players.hpp"

namespace coop::shop {
namespace {

static_assert(sizeof(ShopNote) <= PlayerAct::kNoteBytes, "a shop's note fits its act");

// SHARED, lifetime: session. By the player's row, written by the step alone. sum: none: only its player's own page reads it (view own_shop.cpp).
Refused g_refused[kMaxPlayers];

PlayerAct ActWith(ActKind kind, const ActPlace &place, const ShopNote &note) {
    PlayerAct act;
    act.kind = kind;
    act.a = place;
    std::memcpy(act.note.data(), &note, sizeof note);
    return act;
}

// What the shop's routines read of an open page, for one act: what it is paid in and whose map it stands in.
class PageIn {
public:
    explicit PageIn(int mode) : mode_(std::exchange(NowSellMode, static_cast<short>(mode))), scene_(std::exchange(MenuMainScene, GetMainScene())) {}
    ~PageIn() {
        NowSellMode = mode_;
        MenuMainScene = scene_;
    }
    PageIn(const PageIn &) = delete;
    PageIn &operator=(const PageIn &) = delete;

private:
    short   mode_;
    CScene *scene_;
};

// Whether the shop still has it for this player: the game's own look at its goods (CShop::CheckEventItem), with this one alone on the list. (One before
// it: that look steps back from an item it takes off.)
bool StillOffered(CShop &shop, int item_no) {
    shop.item_no[0] = 0;
    shop.item_no[1] = item_no;
    shop.item_num = 2;
    shop.CheckEventItem();
    const int goods = std::clamp(static_cast<int>(shop.item_num), 0, static_cast<int>(SHOP_ITEM_MAX));
    return std::find(shop.item_no, shop.item_no + goods, item_no) != shop.item_no + goods;
}

// Why the page would refuse it now (its own SHOP_MENU_ERROR), in the page's order (the list's choice, then the yes).
int RefusedFor(CUserDataManager &user, CShop &shop, const ShopNote &note) {
    CDataCommon *const common = GameItemDataManage.GetCommonData(note.item);
    if (common == nullptr || note.count <= 0 || !StillOffered(shop, note.item)) {
        return SHOP_MENU_ERROR_ITEM_LIMIT;
    }
    int room = 0;
    CoopGameShopRoom(&user, common, note.item, room);
    if (room < note.count) {
        return SHOP_MENU_ERROR_BAG_FULL;
    }
    keys::Count();
    const int has = keys::OneForAll(note.item) ? keys::CountOf(note.item) : user.GetNumSameItem(note.item);
    if (common->max_num - has < note.count) {
        return SHOP_MENU_ERROR_ITEM_LIMIT;
    }
    return NowSellMode != SHOP_SELL_MODE_DONY && note.total > shop.CheckMoney() ? SHOP_MENU_ERROR_NO_MONEY : SHOP_MENU_ERROR_NONE;
}

} // namespace

PlayerAct BuyAct(const ShopNote &note) {
    return ActWith(ActKind::kBuy, {}, note);
}

PlayerAct SellAct(const ActPlace &place, const ShopNote &note) {
    return ActWith(ActKind::kSell, place, note);
}

const Refused &LastRefused(PlayerNo player) {
    return g_refused[player.row()];
}

void ResetRefused(PlayerNo player) {
    g_refused[player.row()] = Refused{};
}

void Run(PlayerNo player, const PlayerAct &act, CGameDataUsed *sold) {
    CUserDataManager *const user = GetUserDataMan();
    ShopNote                note;
    std::memcpy(&note, act.note.data(), sizeof note);
    if (user == nullptr || note.item <= 0 || GetItemDataType(note.item) == ITEM_DATA_NONE || note.count <= 0 || note.total < 0) {
        return;
    }
    const PageIn page(note.mode);
    CShop        shop;
    if (act.kind == ActKind::kSell) {
        if (sold == nullptr || sold->item_no != note.item || sold->GetNum() < note.count) {
            LogLine("players: acts: player %d sells %d of item %d: it is not there any more: nothing, the world's stands", player.number(), note.count, note.item);
            return;
        }
        CoopGameShopSell(&shop, sold, note.count, note.total);
        LogLine("players: acts: player %d sold %d of item %d for %d", player.number(), note.count, note.item, note.total);
        return;
    }
    if (const int why = SwitchOn(TestSwitch::kShopBuyUnasked) ? SHOP_MENU_ERROR_NONE : RefusedFor(*user, shop, note); why != SHOP_MENU_ERROR_NONE) {
        LogLine("players: acts: player %d's purchase of %d of item %d is refused (%d): the world's stands", player.number(), note.count, note.item, why);
        g_refused[player.row()] = Refused{g_refused[player.row()].times + 1, why, note.item};
        return;
    }
    CoopGameShopBuy(&shop, user, note.item, note.count, note.total);
    LogLine("players: acts: player %d bought %d of item %d for %d", player.number(), note.count, note.item, note.total);
}

} // namespace coop::shop
