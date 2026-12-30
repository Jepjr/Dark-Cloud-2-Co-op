// outfit.cpp: the two heroes' clothes as the lobby's boxes (core may_play.hpp OutfitOf). Jep, 2026-12-29.
// What may be worn is one question (Pieces): today the piece that is on, and the bag's with the change of it.
#include "coop/players/outfit.hpp"

#include <array>
#include <cstddef>
#include <iterator>
#include <string>
#include <vector>

#include "coop/core/may_play.hpp"
#include "coop/players/game_api.hpp"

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

std::vector<OutfitPiece> Pieces(Character character, int box, const WornItems &worn) {
    if (!character.Person() || box < 0 || box >= static_cast<int>(std::size(kBoxes)) || worn == kWornUnknown) {
        return {};
    }
    return {{ItemName(worn[kBoxes[box].slot]), true}};
}

} // namespace

void OutfitStart() {
    GameAnswersOutfit(Boxes, Pieces);
}

} // namespace coop
