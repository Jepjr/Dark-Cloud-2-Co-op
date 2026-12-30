// outfit.cpp: the two heroes' clothes as the lobby's boxes (core may_play.hpp OutfitOf). Jep, 2026-12-29.
// What may be worn is one question (Pieces), and putting it on one act (Step), before the game begins, on the copy that has it.
#include "coop/players/outfit.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/may_play.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/trade.hpp"

namespace coop {
namespace {

// CONST. A box and the slot of the hero's equipment it is (CHARA_EQUIP_SLOT), with each hero's frames there: a hat's are the ones the game hangs it on
// (charasetup.cpp SetupMints, SetupMonica).
struct HeroBox {
    const char                 *name;
    std::size_t                 slot;
    std::array<const char *, 2> part[Character::kHeroes];
    float                       shows, wide;
};
constexpr HeroBox kBoxes[] = {
    {"Hat", 2, {{"hat", nullptr}, {"ac", nullptr}}, 0.40f, 0.21f},
    {"Clothes", 4, {{"neck", "hip"}, {"neck", "hip"}}, 0.74f, 0.35f},
    {"Shoes", 3, {{"L_foot", "R_foot"}, {"L_foot", "R_foot"}}, 0.52f, 0.31f},
};

std::vector<OutfitBox> Boxes(Character character) {
    std::vector<OutfitBox> boxes;
    for (const HeroBox &box : kBoxes) {
        if (character.Person()) {
            boxes.push_back({box.name, box.part[character.number()], box.shows, box.wide});
        }
    }
    return boxes;
}

std::string ItemName(int item) {
    CGameDataUsed used;
    if (GetUserDataMan() == nullptr || item <= 0) {
        return "None";
    }
    GetUserDataMan()->CopyGameData(&used, item);
    const char *const name = used.GetName(ITEM_NAME_TYPE_PLAIN);
    return name != nullptr ? name : "";
}

// The box's slot of the character's record (nullptr: no such box).
CGameDataUsed *Place(Character character, int box) {
    CUserDataManager *const user = GetUserDataMan();
    return user == nullptr || !character.Person() || box < 0 || box >= static_cast<int>(std::size(kBoxes)) ? nullptr
                                                                                                           : &user->GetCharaDataPtr(character.number())->equip[kBoxes[box].slot];
}

bool Fits(Character character, int box, int item) {
    int slot = -1;
    return item > 0 && IsItemtypeWhoisEquip(item, &slot) == character.number() && slot == static_cast<int>(kBoxes[box].slot);
}

// What a New Game offers for the box, as its own Select Costume screen lists it (menuchr.cpp MenuCostumeInit; copies.tsv).
std::vector<int> Offered(Character character, int box, int worn) {
    constexpr unsigned long long kNewGames = 0x1274521CBULL; // CONST.
    std::vector<int>             items;
    std::array<short, 64>        list{};
    const int                    count = GetCostumeList(kNewGames | (MenuArg.param[0] == 1 ? CostumeOptionEnv : 0), GetItemDataType(worn), list.data());
    for (int i = 0; i < count; ++i) {
        if (Fits(character, box, list[static_cast<std::size_t>(i)])) {
            items.push_back(list[static_cast<std::size_t>(i)]);
        }
    }
    return items;
}

void WithBagOf(const Wearer &who, const std::function<void()> &act) {
    if (who.in_play > 0) {
        act();
    } else {
        WithProfileBag(who.profile, who.host, act);
    }
}

// Which pieces the character may wear in this box, by their numbers in order, what it has on among them: a new game's offer, else what its player's bag has.
// One who is cursed, stopped or turned to stone changes nothing, as on the game's own Item page (menusys.cpp EquipDirect).
std::vector<int> Pieces(Character character, int box, const Wearer &who) {
    const CGameDataUsed *const place = Place(character, box);
    if (place == nullptr) {
        return {};
    }
    std::vector<int> items;
    if ((GetUserDataMan()->GetCharaStatusAttirbute(character.number()) & (CHARA_STATUS_CURSE | CHARA_STATUS_STOP | CHARA_STATUS_STONE)) != 0) {
        return {place->item_no};
    }
    if (who.new_game) {
        items = Offered(character, box, place->item_no);
    } else {
        WithBagOf(who, [&] {
            for (const CGameDataUsed &item : GetUserDataMan()->used_data) {
                if (Fits(character, box, item.item_no)) {
                    items.push_back(item.item_no);
                }
            }
        });
    }
    items.push_back(place->item_no);
    std::ranges::sort(items);
    items.erase(std::ranges::unique(items).begin(), items.end());
    return items;
}

std::string WornName(Character character, int box, const WornItems &worn) {
    return Place(character, box) == nullptr || worn == kWornUnknown ? std::string() : ItemName(worn[kBoxes[box].slot]);
}

bool MayChange(Character character, int box, const Wearer &who) {
    return Pieces(character, box, who).size() > 1;
}

// The piece so many on from what is on (0: no such box).
int Next(Character character, int box, int steps, const Wearer &who) {
    const std::vector<int> pieces = Pieces(character, box, who);
    if (pieces.empty()) {
        return 0;
    }
    const auto count = static_cast<int>(pieces.size()), at = static_cast<int>(std::ranges::find(pieces, Place(character, box)->item_no) - pieces.begin());
    return pieces[static_cast<std::size_t>(((at + steps) % count + count) % count)];
}

WornItems After(Character character, int box, int steps, const Wearer &who, const WornItems &worn) {
    WornItems after = worn;
    if (const int next = Next(character, box, steps, who); next > 0 && worn != kWornUnknown) {
        after[kBoxes[box].slot] = static_cast<WornItems::value_type>(next);
    }
    return after;
}

bool Step(Character character, int box, int steps, const Wearer &who) {
    const int next = Next(character, box, steps, who);
    if (next <= 0 || (who.in_play > 0 && trade::GearStays(*PlayerNo::FromNumber(who.in_play)))) {
        return false;
    }
    CGameDataUsed *const place = Place(character, box);
    const int            was = place->item_no;
    if (next == was) {
        return false;
    }
    if (who.new_game) {
        GetUserDataMan()->SetChrEquipDirect(character.number(), next);
        GetUserDataMan()->GetCharaDataPtr(character.number())->keep_costume_on_equip_change = 1; // (as that screen sets it: Monica comes in what was picked)
    } else {
        WithBagOf(who, [&] { // (the game's own exchange, as the Item page's: the piece taken off goes where the new one was; in its
                                 // player's own menu every copy hears of it as an act: seam CoopSeamGameSwap)
            const std::span<CGameDataUsed> bag(GetUserDataMan()->used_data);
            if (const auto from = std::ranges::find_if(bag, [&](const CGameDataUsed &item) { return item.item_no == next; }); from != bag.end()) {
                GameDataSwap(place, &*from, 1);
            }
        });
    }
    LogLine("players: character %d's %s in the lobby: %d for %d, of %s\n", character.number(), kBoxes[box].name, place->item_no, was, who.new_game ? "a new game's offer" : who.in_play > 0 ? "its own menu" : who.profile.c_str());
    return place->item_no != was;
}

} // namespace

void OutfitStart() {
    GameAnswersOutfit(Boxes, WornName, MayChange, Step, After);
}

} // namespace coop
