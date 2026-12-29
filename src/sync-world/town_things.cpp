// town_things.cpp: see town_things.hpp. Jep, 2026-12-29.
#include "coop/sync-world/town_things.hpp"

#include <cstring>
#include <iterator>
#include <tuple>

#include "coop/sync-world/game_api.hpp"

namespace coop::sync {
namespace {

// Their scripts: s17.luau pick_up_handy_stick (510), s42.luau pick_up_repair_tool (520) and pick_up_memo (521), which hides the memo too.
struct Pickup {
    const char *map, *point, *part; // (part: what is seen of it, a placed part of the map; none: nothing)
};
constexpr Pickup kPickups[] = {{"s17", "branch", nullptr}, {"s42", "item1", nullptr}, {"s42", "item2", "memo"}};
static_assert(std::size(kPickups) == std::tuple_size_v<PickupsSeen>);

// Each loaded map of the place, with its name.
template <typename Do> void EachMap(Do &&each) {
    CScene *const scene = GetMainScene();
    if (scene == nullptr) {
        return;
    }
    for (const CSceneMap &held : scene->map) {
        if (held.status == 0 || held.map == nullptr || !held.ResourcesLive()) { // (GetSceneMap empties such a slot: a look changes nothing)
            continue;
        }
        char name[sizeof held.name + 1]{};
        std::memcpy(name, held.name, sizeof held.name);
        each(*held.map, name);
    }
}

template <typename Do> void AtPoint(const Pickup &pickup, Do &&at) {
    EachMap([&](CMap &map, char *name) {
        char point_name[16]{};
        std::strncpy(point_name, pickup.point, sizeof point_name - 1); // (the game's search takes no constant)
        if (CFuncPoint *const point = std::strcmp(name, pickup.map) == 0 ? map.func_point.Search(point_name) : nullptr; point != nullptr) {
            at(map, *point);
        }
    });
}

} // namespace

void ChestTaken(int map_no, int flag) {
    EachMap([&](CMap &map, char *name) {
        if (map.tr_box_num <= 0 || SearchMapNo(name) != map_no) {
            return;
        }
        for (int i = 0; i < map.tr_box_num; ++i) {
            if (const CMapTreasureBox *const box = map.GetTrBox(i); box != nullptr && flag > 0 && box->flag_no == flag) {
                map.DeleteTrBox(i, nullptr); // (its flag is set already: the word's)
            }
        }
    });
}

PickupsSeen PickupsNow() {
    PickupsSeen now{};
    for (std::size_t i = 0; i < now.size(); ++i) {
        AtPoint(kPickups[i], [&](CMap &, const CFuncPoint &point) { now[i] = point.enable != 0 ? 1 : 2; });
    }
    return now;
}

void PickupChanges(PickupsSeen &was, std::vector<WorldWord> &into) {
    const PickupsSeen now = PickupsNow();
    for (std::size_t i = 0; i < now.size(); ++i) {
        if (was[i] == 1 && now[i] == 2) {
            into.push_back(WorldWord{WorldWhat::kPickup, static_cast<std::uint16_t>(i), 1});
        }
    }
    was = now;
}

void PutPickup(int pickup) {
    const Pickup &taken = kPickups[pickup];
    AtPoint(taken, [&](CMap &map, CFuncPoint &point) {
        point.enable = 0;
        if (CMapParts *const part = taken.part != nullptr ? map.GetPlaceParts(taken.part) : nullptr; part != nullptr) {
            part->Show(0);
        }
    });
}

} // namespace coop::sync
