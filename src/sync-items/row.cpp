// row.cpp: what a test row does in a town and says of it (things.hpp, the last part): never called in play. Jep, 2026-12-16.
// Each act is the Georama mode's own: BuildEditParts and PlaceEditParts with one fewer held, RemoveEditParts, the villagers'
// menu's status and house, and the town saved as the mode ends (EditDataSave).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include "coop/sync-items/table.hpp"
#include "coop/sync-items/things.hpp"

namespace coop::sync {
namespace {
bool RowPut(CEditMap &map, int part, float (&at)[4], EP_PLACE_INFO &on) {
    float     turn[4] = {};
    const int slot = map.BuildEditParts(part);
    if (slot < 0 || map.PlaceEditParts(slot, &on, at, turn, nullptr) == nullptr) {
        return false;
    }
    GetSaveData()->AddBuildPartsNum(part, -1);
    return true;
}

struct Spot {
    float         at[4];
    EP_PLACE_INFO on;
};
// Every spot the town has for the part now, in one order on every copy.
std::vector<Spot> SpotsFor(CEditMap &map, int part) {
    CEditPartsInfo   *info = map.GetePartsInfoAtID(part);
    std::vector<Spot> spots;
    constexpr int     kAway = 800;
    for (int x = -kAway; info != nullptr && x <= kAway; x += 40) {
        for (int z = -kAway; z <= kAway; z += 40) {
            Spot one{{static_cast<float>(x), 0.0f, static_cast<float>(z), 1.0f}, {}};
            one.at[1] = map.GetEditPartsAlt(info, one.at, 0.0f);
            if (map.CheckEditParts(info, one.at, 0.0f, &one.on) != 0) {
                spots.push_back(one);
            }
        }
    }
    return spots;
}

// The first part there is that rests on what stands in none of the slots before: put on top of it; its number, or 0.
int PutOnTop(CEditMap &map, int part, const float (&under)[4], const std::vector<int> &before) {
    const std::vector<int> after = PlacesLoaded(map);
    for (int upper = 1; upper < kPartKinds; ++upper) {
        CEditPartsInfo *on_it = map.GetePartsInfoAtID(upper);
        if (on_it == nullptr || upper == part || (on_it->attr & (EDIT_PARTS_ATR_NO_REFUND | EDIT_PARTS_ATR_RIVER | EDIT_PARTS_ATR_WALL)) != 0) {
            continue;
        }
        Spot top{{under[0], 0.0f, under[2], 1.0f}, {}};
        top.at[1] = map.GetEditPartsAlt(on_it, top.at, 0.0f);
        const bool fits = map.CheckEditParts(on_it, top.at, 0.0f, &top.on) != 0;
        const bool rests = fits && std::any_of(top.on.base, top.on.base + std::clamp(top.on.num, 0, static_cast<int>(EP_PLACE_BASE_MAX)), [&](int base) {
            return std::ranges::find(after, base) != after.end() && std::ranges::find(before, base) == before.end();
        });
        if (rests && RowPut(map, upper, top.at, top.on)) {
            return upper;
        }
    }
    return 0;
}

// test_items_moved_town's scene. A part put on the spot so many eighths into the list of them: its place, or -1.
constexpr int kMover = 3;   // a villager who moves out
constexpr int kSettler = 4; // ... and one who moves in
constexpr std::uint64_t kRaised = 0xFFFFull << 48;
int  PutAt(CEditMap &map, int part, int eighths) {
    std::vector<Spot> spots = SpotsFor(map, part);
    if (spots.empty()) {
        return -1;
    }
    Spot                  &here = spots[std::min(spots.size() - 1, spots.size() * static_cast<std::size_t>(eighths) / 8)];
    const std::vector<int> before = PlacesLoaded(map);
    if (!RowPut(map, part, here.at, here.on)) {
        return -1;
    }
    for (const int slot : PlacesLoaded(map)) {
        if (std::ranges::find(before, slot) == before.end()) {
            return slot;
        }
    }
    return -1;
}
int NthOf(CEditMap &map, int part, int nth) {
    for (const int slot : PlacesLoaded(map)) {
        if (map.edit_parts[slot].info->id == part && nth-- == 0) {
            return slot;
        }
    }
    return -1;
}
bool TakeUp(CEditMap &map, int slot) {
    float at[4] = {};
    if (slot < 0) {
        return false;
    }
    map.edit_parts[slot].GetPosition(at);
    return RemoveEditParts(GetMainScene(), slot, at) != 0;
}
// The first part a town puts on its ground that is no house and nothing the row uses besides.
int SmallPart(CEditMap &map, int house, int besides = 0) {
    for (int part = 2; part < kPartKinds; ++part) {
        const CEditPartsInfo *info = map.GetePartsInfoAtID(part);
        if (info != nullptr && part != house && part != besides && (info->attr & (EDIT_PARTS_ATR_NO_REFUND | EDIT_PARTS_ATR_RIVER | EDIT_PARTS_ATR_WALL)) == 0 &&
            SpotsFor(map, part).size() > 8) {
            return part;
        }
    }
    return 0;
}
void House(CEditMap &map, int slot, int villager) {
    CEditHouse *house = slot >= 0 ? map.edit_parts[slot].house : nullptr;
    if (house == nullptr) {
        return;
    }
    if (house->npc_no[0] > 0) {
        GetUserDataMan()->LeaveHouse(house->npc_no[0]);
    }
    house->npc_no[0] = static_cast<s16>(villager);
    if (villager > 0) {
        GetUserDataMan()->SetPartyCharaStatus(villager, PARTY_CHARA_STATUS_IN_HOUSE);
    }
}
} // namespace

namespace {
Spot &SpotOf(std::vector<Spot> &spots, RowSpot spot) {
    return spot == RowSpot::kFirst ? spots.front() : spot == RowSpot::kLast ? spots.back() : spots[spots.size() / 2];
}
} // namespace

bool RowMakes(int part, int made, RowSpot spot) {
    if (TownStood() < 0) {
        return false;
    }
    std::vector<Spot> spots = SpotsFor(LoadedMap(), part);
    GetSaveData()->AddBuildPartsNum(part, made);
    if (spots.empty()) {
        return false;
    }
    Spot &here = SpotOf(spots, spot);
    return RowPut(LoadedMap(), part, here.at, here.on);
}

bool RowPaints(int part, bool again) {
    if (TownStood() < 0) {
        return false;
    }
    CEditMap &map = LoadedMap();
    const int slot = NthOf(map, part, 0);
    float     colour[4] = {again ? 0.25f : 0.75f, 0.5f, 0.5f, 1.0f};
    if (slot < 0 || map.edit_parts[slot].SetColor(0, colour) == 0) {
        return false;
    }
    map.edit_parts[slot].UpdateColor();
    EditDataSave(); // (players georama_own.cpp CoopSeamTownEdit: the cursor's lock began)
    return true;
}

RowPutting RowBuild(int part, RowSpot spot) {
    RowPutting put;
    if (TownStood() < 0) {
        return put;
    }
    CEditMap         &map = LoadedMap();
    std::vector<Spot> spots = SpotsFor(map, part);
    if (spots.empty()) {
        return put;
    }
    Spot                  &here = SpotOf(spots, spot);
    const std::vector<int> before = PlacesLoaded(map);
    put.put = RowPut(map, part, here.at, here.on);
    put.upper = put.put && spot == RowSpot::kSame ? PutOnTop(map, part, here.at, before) : 0;
    EditDataSave(); // (as the Georama mode ends)
    return put;
}

int RowHouse() {
    if (TownStood() < 0) {
        return 0;
    }
    CEditMap &map = LoadedMap();
    for (int part = 1; part < kPartKinds; ++part) {
        CEditPartsInfo *info = map.GetePartsInfoAtID(part);
        if (info != nullptr && (info->attr & EDIT_PARTS_ATR_TYPE_ONE) != 0 && (info->attr & (EDIT_PARTS_ATR_NO_REFUND | EDIT_PARTS_ATR_NO_REMOVE)) == 0 &&
            SpotsFor(map, part).size() > 16) {
            return part;
        }
    }
    return 0;
}

int RowOld(int house) {
    return TownStood() < 0 ? 0 : SmallPart(LoadedMap(), house, SmallPart(LoadedMap(), house));
}

std::string RowMove(RowAct act, int house, bool cut) {
    if (TownStood() < 0) {
        return "no town";
    }
    CEditMap   &map = LoadedMap();
    CSaveData  *save = GetSaveData();
    const int   small = SmallPart(map, house);
    const int   old = RowOld(house);
    const auto  said = [](const char *what, int value) { return std::string(" ") + what + "=" + std::to_string(value); };
    std::string line;
    switch (act) {
        case RowAct::kTogether: { // a small part, then two houses, a villager in the second
            for (const int villager : {kMover, kSettler}) {
                GetUserDataMan()->SetPartyCharaStatus(villager, PARTY_CHARA_STATUS_JOINED);
            }
            line = said("small", PutAt(map, small, 1)) + said("first", PutAt(map, house, 3));
            const int second = PutAt(map, house, 4);
            House(map, second, kMover);
            line += said("second", second) + said("old", PutAt(map, old, 2));
            break;
        }
        case RowAct::kRaises: // the old part's id above every one the groups will give (ids are hashes: any may be the highest)
            for (TownTable &table : g_things.towns) {
                for (int i = 0; i < table.count; ++i) {
                    if (table.entries[i].part == old && table.entries[i].id != 0) {
                        table.entries[i].id |= kRaised;
                        line = said("raised", table.entries[i].paid ? 1 : 0);
                    }
                }
            }
            return line;
        case RowAct::kMoves: // each group takes the first house up and puts it on a spot of its own, and destroys three of another part
            line = said("up", TakeUp(map, NthOf(map, house, 0)) ? 1 : 0) + said("down", PutAt(map, house, cut ? 8 : 0));
            line += said("last", PutAt(map, old, cut ? 7 : 5)); // (... and uses the last one held of the old part's kind)
            save->AddBuildPartsNum(kRowDestroyed, -3);
            break;
        case RowAct::kBuilds: // one group: a third house, then the small part's lower place taken by what goes on top of it
            if (!cut) {
                return line;
            }
            {
                const std::vector<int> before = PlacesLoaded(map);
                const int              third = PutAt(map, house, 6);
                float                  at[4] = {};
                if (third >= 0) {
                    map.edit_parts[third].GetPosition(at);
                }
                line = said("third", third) + said("small_up", TakeUp(map, NthOf(map, small, 0)) ? 1 : 0);
                line += said("upper", third >= 0 ? PutOnTop(map, house, at, before) : 0);
                for (const int slot : PlacesLoaded(map)) { // the villager leaves the second house, and another moves into the third
                    if (map.edit_parts[slot].house != nullptr && map.edit_parts[slot].house->npc_no[0] == kMover) {
                        House(map, slot, 0);
                    }
                }
                House(map, third, kSettler);
            }
            break;
        case RowAct::kMakes: // ... and makes two of the part it destroyed
            if (!cut) {
                return line;
            }
            save->AddBuildPartsNum(kRowDestroyed, 2);
            return line + " made=2";
    }
    map.GroundBalance(1); // (as the mode does after each putting and taking up)
    map.UpdateHouse();
    EditDataSave();
    return line;
}

std::string RowTown(int house, int old) {
    const int town = TownStood();
    if (town < 0) {
        return "";
    }
    const TownLayout &layout = LayoutOf(town);
    CEditMap         &map = LoadedMap();
    int               stand = 0;
    int               houses = 0;
    unsigned          living = 0;
    unsigned          housed = 0;
    for (std::size_t i = 0; i < layout.parts.size(); ++i) {
        stand += layout.parts[i].id != 0 ? 1 : 0;
        houses += layout.parts[i].id == house ? 1 : 0;
        living |= 1u << (VillagerOf(PartAsBytes(layout, static_cast<int>(i))) & 31);
    }
    int hidden = 0;
    for (const int slot : PlacesLoaded(map)) {
        hidden += map.edit_parts[slot].state == EDIT_PARTS_STATE_NONE ? 1 : 0;
    }
    for (const int villager : {kMover, kSettler}) {
        housed |= (GetUserDataMan()->GetPartyCharaStatus(villager) & PARTY_CHARA_STATUS_IN_HOUSE) != 0 ? 1u << villager : 0;
    }
    int olds = 0;
    int raised = 0;
    for (int i = 0; i < g_things.towns[town].count; ++i) {
        const ThingEntry &entry = g_things.towns[town].entries[i];
        olds += entry.id != 0 && entry.part == old ? 1 : 0;
        raised += entry.id >= kRaised && entry.part == old ? 1 : 0;
    }
    char line[200];
    std::snprintf(line, sizeof line, " parts=%d houses=%d hidden=%d held=%d destroyed=%d living=%02x housed=%02x old=%d/%d/%d", stand, houses, hidden,
                  GetSaveData()->GetBuildPartsNum(house), GetSaveData()->GetBuildPartsNum(kRowDestroyed), living & ~1u, housed, raised, olds,
                  GetSaveData()->GetBuildPartsNum(old));
    return line;
}

void RowHold(int part, int count) {
    GetSaveData()->SetBuildPartsNum(part, count);
}

int RowHeld(int part) {
    return GetSaveData()->GetBuildPartsNum(part);
}

bool RowRoom(int part, float (&at)[4]) {
    if (TownStood() < 0) {
        return false;
    }
    constexpr float         kClear = 200.0f; // (nothing is put on who stands there already)
    const std::vector<Spot> spots = SpotsFor(LoadedMap(), part);
    const auto              away = [&](const Spot &spot) { return std::hypot(spot.at[0] - at[0], spot.at[2] - at[2]); };
    const Spot             *best = nullptr;
    for (const Spot &spot : spots) {
        const auto round = std::ranges::count_if(spots, [&](const Spot &near) {
            return std::abs(near.at[0] - spot.at[0]) <= 40.0f && std::abs(near.at[2] - spot.at[2]) <= 40.0f;
        });
        float stand[4]{spot.at[0], spot.at[1], spot.at[2], 1.0f};
        if (round == 9 && away(spot) >= kClear && (best == nullptr || away(spot) < away(*best)) && CheckWalkToEdit(GetMainScene(), stand) != 0) {
            best = &spot;
        }
    }
    if (best != nullptr) {
        std::copy(std::begin(best->at), std::end(best->at), std::begin(at));
    }
    return best != nullptr;
}

int RowLeft(int part) {
    const CEditPartsInfo *info = TownStood() < 0 ? nullptr : LoadedMap().GetePartsInfoAtID(part);
    return info == nullptr ? 0 : std::min<int>(info->max_num - LoadedMap().GetePlacePartsAtInfoID(part, nullptr, 0), RowHeld(part));
}

std::string RowStand(int part) {
    std::string line = " at=";
    int         stand = 0;
    if (TownStood() >= 0) {
        for (const int slot : PlacesLoaded(LoadedMap())) {
            if (LoadedMap().edit_parts[slot].info->id == part) {
                float at[4] = {};
                char  text[60];
                LoadedMap().edit_parts[slot].GetPosition(at);
                std::snprintf(text, sizeof text, "%s%.1f,%.1f,%.1f", stand++ > 0 ? "/" : "", at[0], at[1], at[2]);
                line += text;
            }
        }
    }
    return " stand=" + std::to_string(stand) + " held=" + std::to_string(RowHeld(part)) + line;
}

std::string RowRequests() {
    if (TownStood() < 0) {
        return "";
    }
    std::string met;
    for (int entry = 0; entry < EDIT_ANALYZE_DATA_MAX; ++entry) { // (what the mode's end compares: editloop.cpp EditAnalyzeChanged)
        met += GetSaveData()->GetEditData(TownStood())->GetAnalyzeFlag(TownStood(), entry) != 0 ? (met.empty() ? "" : ",") + std::to_string(entry) : "";
    }
    return met.empty() ? "none" : met;
}

int RowNearRequest() {
    if (TownStood() < 0) {
        return 0;
    }
    CEditMap  &map = LoadedMap();
    const auto save = [&map] {
        map.GroundBalance(1); // (as the mode does after each putting and taking up)
        map.UpdateHouse();
        EditDataSave();
    };
    save();
    const std::string before = RowRequests();
    for (const int tree : {0x07, 0x13, 0x1D, 0x23}) { // (a town's plain trees: editanalyze.cpp GetTreeNum; a request asks for so many)
        const CEditPartsInfo *info = map.GetePartsInfoAtID(tree);
        while (info != nullptr && map.GetePlacePartsAtInfoID(tree, nullptr, 0) < info->max_num) {
            std::vector<Spot>      spots = SpotsFor(map, tree);
            const std::vector<int> stood = PlacesLoaded(map);
            GetSaveData()->AddBuildPartsNum(tree, 1);
            if (spots.empty() || !RowPut(map, tree, spots.back().at, spots.back().on)) {
                break;
            }
            save();
            if (RowRequests() == before) {
                continue;
            }
            for (const int slot : PlacesLoaded(map)) {
                if (std::ranges::find(stood, slot) == stood.end() && TakeUp(map, slot)) {
                    break;
                }
            }
            save();
            return RowRequests() == before ? tree : 0;
        }
    }
    return 0;
}

std::string RowParts() {
    if (TownStood() < 0) {
        return "";
    }
    CEditMap              &map = LoadedMap();
    const std::vector<int> slots = PlacesLoaded(map);
    int                    twice = 0;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        float at[4] = {};
        map.edit_parts[slots[i]].GetPosition(at);
        twice += std::any_of(slots.begin(), slots.begin() + static_cast<std::ptrdiff_t>(i), [&](int before) {
            float there[4] = {};
            map.edit_parts[before].GetPosition(there);
            return map.edit_parts[before].info->id == map.edit_parts[slots[i]].info->id && std::hypot(at[0] - there[0], at[2] - there[2]) < 1.0F;
        }) ? 1 : 0;
    }
    return "town=" + std::to_string(TownStood()) + " stand=" + std::to_string(slots.size()) + " twice=" + std::to_string(twice) +
           " record=" + std::to_string(PortTownLayout(GetSaveData()->edit_data[TownStood()]).parts.size());
}

std::string RowCultureUp(int wanted) {
    if (TownStood() < 0) {
        return "";
    }
    CEditMap &map = LoadedMap();
    int       put = 0;
    for (int part = 2; part < kPartKinds && map.CultureAnalyze(0) < wanted; ++part) {
        const CEditPartsInfo *info = map.GetePartsInfoAtID(part);
        if (info == nullptr || info->cpoint[1] <= 0 ||
            (info->attr & (EDIT_PARTS_ATR_NO_REFUND | EDIT_PARTS_ATR_RIVER | EDIT_PARTS_ATR_WALL | EDIT_PARTS_ATR_BURN)) != 0) {
            continue; // (one that burns may go on the way out: BurnEditParts)
        }
        constexpr int kOfOne = 4; // (of one part: the town keeps room for the row's others)
        for (int nth = 0; nth < kOfOne && map.CultureAnalyze(0) < wanted; ++nth) {
            std::vector<Spot> spots = SpotsFor(map, part);
            const int         had = map.CultureAnalyze(0);
            if (spots.empty()) {
                break;
            }
            GetSaveData()->AddBuildPartsNum(part, 1);
            if (!RowPut(map, part, spots.front().at, spots.front().on)) {
                break;
            }
            ++put;
            if (map.CultureAnalyze(0) <= had) { // (its points count only beside another part)
                break;
            }
        }
    }
    map.GroundBalance(1); // (as the mode does after each putting)
    map.UpdateHouse();
    EditDataSave();
    return "put=" + std::to_string(put) + " town=" + std::to_string(map.CultureAnalyze(0));
}

std::string RowCulture() {
    const int town = TownStood();
    if (town < 0) {
        return "";
    }
    const CEditData &data = GetSaveData()->edit_data[town];
    std::string      met;
    for (int i = 0; i < EDIT_ANALYZE_CONDITION_MAX; ++i) {
        met += data.analyze.condition[i] != 0 ? (met.empty() ? "" : ",") + std::to_string(i) : std::string();
    }
    return "at=" + std::to_string(town) + " record=" + std::to_string(data.culture_point) + " town=" + std::to_string(LoadedMap().CultureAnalyze(0)) +
           " met=" + (met.empty() ? "none" : met);
}

std::string RowThings(int part) {
    std::string line;
    char        text[80];
    for (int town = 0; town < kTownsKept; ++town) {
        const TownTable &table = g_things.towns[town];
        int              stand = 0;
        std::uint64_t    sum = 0; // (the same buildings under the same ids, whatever their places)
        for (int i = 0; i < table.count; ++i) {
            stand += table.entries[i].id != 0 ? 1 : 0;
            sum += table.entries[i].id ^ table.entries[i].whole;
        }
        if (stand > 0) {
            std::snprintf(text, sizeof text, " town%d=%d:%016llx", town, stand, static_cast<unsigned long long>(sum));
            line += text;
        }
    }
    line += " held=" + std::to_string(GetSaveData()->build_parts_num[part]);
    return line;
}

} // namespace coop::sync
