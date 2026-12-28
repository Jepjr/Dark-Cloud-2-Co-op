// town.cpp: another group's thing put into the record, and the town loaded made to follow it (things.hpp). Jep, 2026-12-16.
// The record is written as the game writes it (save_json.hpp TownLayout), so the game's own load puts it in the town: a group
// that stands there loads it again (EditDataLoad), one elsewhere as it comes. DC1's answers: coop_items.cpp PutTown (one too many: the
// lower id stays), TakeThing (gone once for good).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/switches.hpp"
#include "coop/sync-items/table.hpp"
#include "coop/sync-items/things.hpp"

namespace coop::sync {
TownLayout &LayoutOf(int town) {
    return PortTownLayout(GetSaveData()->edit_data[town]);
}

// The Georama town whose map is loaded and in hand, or -1 (a house's inside, another place, the dungeon).
int TownLoaded() {
    CScene    *scene = GetMainScene();
    const int  town = GetMainMapNo();
    CMap      *map = scene != nullptr ? scene->GetMap(scene->active_map) : nullptr;
    const bool here = town >= 0 && town < kTownsKept && InInterior() == 0 && map != nullptr && std::strcmp(map->Iam(), "CEditMap") == 0;
    return here ? town : -1;
}
int TownStood() { // (the same, and played now)
    return PortLoopNo == LOOP_EDIT ? TownLoaded() : -1;
}
CEditMap &LoadedMap() {
    CScene *scene = GetMainScene();
    return *static_cast<CEditMap *>(scene->GetMap(scene->active_map));
}

// The places of the loaded town's parts, in the record's order (CEditMap::SaveData's own: every named one).
std::vector<int> PlacesLoaded(CEditMap &map) {
    std::vector<int> slots;
    for (int slot = 0; slot < map.edit_parts_max; ++slot) {
        if (map.edit_parts[slot].name[0] != '\0' && map.edit_parts[slot].info != nullptr) {
            slots.push_back(slot);
        }
    }
    return slots;
}

namespace {

constexpr int kHeldMost = 9999;   // (the game's own: savedata.cpp SetBuildPartsNum)
constexpr int kOwedMost = 999999; // (a sum no play makes: a bound on what is told)
constexpr int kVillagersMost = 32; // (userdata.hpp party_chara)

void WritePart(TownLayout &layout, int place, const PartBytes &bytes) {
    TownPart &part = layout.parts[static_cast<std::size_t>(place)];
    part.id = bytes[kPartAt];
    part.state = static_cast<s8>(bytes[kStateAt]);
    part.angle = static_cast<s8>(bytes[kAngleAt]);
    std::memcpy(part.pos.data(), &bytes[kPosAt], sizeof part.pos);
    std::memcpy(part.color.data(), &bytes[kColourAt], sizeof part.color);
    if ((bytes[kMarksAt] & kMarkHouse) == 0) {
        part.house_no = 0;
        return;
    }
    if (part.house_no <= 0) { // (a house of its own: the first no part has)
        std::size_t house = 0;
        while (std::ranges::any_of(layout.parts, [&](const TownPart &each) { return each.house_no == static_cast<s32>(house) + 1; })) {
            ++house;
        }
        layout.houses.resize(std::max(layout.houses.size(), house + 1));
        part.house_no = static_cast<s32>(house) + 1;
    }
    layout.houses.resize(std::max(layout.houses.size(), static_cast<std::size_t>(part.house_no)));
    layout.houses[static_cast<std::size_t>(part.house_no) - 1].npc_no = static_cast<s16>(VillagerOf(bytes));
}

// What goes into the record together (SettleTown), and what is left to see to after the last of it: a part that has lost what it
// rested on, what a part was told to rest on, and the villagers a house was told of.
struct Going {
    struct Part {
        int           town;
        std::uint64_t id;
    };
    struct Told {
        int           town;
        std::uint64_t id, base, base_key;
    };
    ThingsSaid       &say;
    std::vector<Part> put{};   // told whole this time: not loose
    std::vector<Part> loose{};
    std::vector<Told> told{};
    std::vector<int>  villagers{};
    bool              loaded = false; // the town this group stands in is another than its record now
    void              Touch(int town) {
        loaded = loaded || town == TownStood();
    }
};

// So many more or fewer of a part, by another group's doing: the plain sum, so that the order of hearing changes nothing. What is
// below none is owed (Table::owed), and the game shows none.
void Count(int part, int more) {
    g_things.owed[part] = std::clamp(g_things.owed[part] + more, -kOwedMost, kOwedMost);
    OwedToHeld();
}

// Out of the record: its villager, its place in the list, what it rests on; what rests on it is loose.
void TakeOut(Going &going, int town, int place) {
    TownLayout         &layout = LayoutOf(town);
    TownTable          &table = g_things.towns[town];
    const std::uint64_t id = table.entries[place].id;
    TownPart           &part = layout.parts[static_cast<std::size_t>(place)];
    if (part.house_no > 0 && static_cast<std::size_t>(part.house_no) <= layout.houses.size()) {
        s16 &villager = layout.houses[static_cast<std::size_t>(part.house_no) - 1].npc_no;
        going.villagers.push_back(villager);
        villager = 0;
    }
    for (const EditPlaceLog &rests : layout.place_log) {
        if (rests.base_no == place && rests.parts_no != place && rests.parts_no >= 0 && rests.parts_no < table.count) {
            going.loose.push_back({town, table.entries[rests.parts_no].id});
        }
    }
    std::erase_if(layout.place_log, [&](const EditPlaceLog &rests) { return rests.base_no == place || rests.parts_no == place; });
    std::erase_if(going.told, [&](const Going::Told &told) { return told.town == town && told.id == id; });
    part = TownPart{};
    table.entries[place] = ThingEntry{};
    going.Touch(town);
}

// An id is gone for good; what it took and gave is counted once, whoever says it and however often.
void Gone(Going &going, int town, std::uint64_t id, int part, std::uint8_t did) {
    const int          at = GoneAt(id);
    std::uint8_t       before = at >= 0 ? g_things.gone_did[at] : 0;
    if (const int place = FindThing(town, id); place >= 0) {
        before |= kDidTake; // (it stands here: what it took, if anything, is counted here)
        part = g_things.towns[town].entries[place].part;
        did |= kDidTake;
        TakeOut(going, town, place);
    }
    MarkGone(id, did);
    if (const int more = ((did & ~before & kDidGive) != 0 ? 1 : 0) - ((did & ~before & kDidTake) != 0 ? 1 : 0); more != 0) {
        Count(part, more);
    }
}

// One of this group's goes back to the parts held, as the game takes it up, and the rest are told.
void GoBack(Going &going, int town, int place) {
    const ThingEntry entry = g_things.towns[town].entries[place];
    SayGone(going.say, town, entry, !entry.lost);
    Gone(going, town, entry.id, entry.part, entry.lost ? 0 : kDidGive);
}

// More used than there were: what stands is never more than the stock (DC1 coop_items.cpp PutTown, `stand >= info->stock`). Of the
// buildings put down apart the highest id goes back, alike in every group (DC1: the lower stays); with none left, the next
// of that part got pays it (OwedToHeld).
bool OneTooMany(Going &going) {
    for (int part = 0; part < kPartKinds; ++part) {
        if (g_things.owed[part] >= 0) {
            continue;
        }
        int           town = -1;
        int           place = -1;
        std::uint64_t highest = 0;
        for (int t = 0; t < kTownsKept; ++t) {
            for (int i = 0; i < g_things.towns[t].count; ++i) {
                const ThingEntry &entry = g_things.towns[t].entries[i];
                if (entry.id > highest && entry.part == part && entry.paid && !entry.lost) {
                    highest = entry.id;
                    town = t;
                    place = i;
                }
            }
        }
        if (town >= 0) {
            coop::LogLine("sync-items: one too many of part %d put down: the later one goes (town %d)\n", part, town);
            GoBack(going, town, place);
            return true;
        }
    }
    return false;
}

// A part that lost what it rested on goes back, as the game takes up what rests on a part taken up; one told with what it rests on
// stays where that stands as it was told (its base told gone or moved by another group: it would hang).
bool OneHanging(Going &going) {
    const std::vector<Going::Told> tolds = going.told; // (each is asked again: what it rests on may go as one too many)
    for (const Going::Told &told : tolds) {
        const int on = FindThing(told.town, told.id);
        const int under = FindThing(told.town, told.base);
        if (on >= 0 && (under < 0 || g_things.towns[told.town].entries[under].key != told.base_key)) {
            GoBack(going, told.town, on);
            return true;
        }
    }
    while (!going.loose.empty()) {
        const Going::Part loose = going.loose.back();
        going.loose.pop_back();
        const bool whole = std::ranges::any_of(going.put, [&](const Going::Part &put) { return put.town == loose.town && put.id == loose.id; });
        if (const int on = FindThing(loose.town, loose.id); on >= 0 && !whole) {
            GoBack(going, loose.town, on);
            return true;
        }
    }
    return false;
}

// One villager lives in one house: given one by two groups apart, the house with the lower id keeps it. And a villager is in a house by
// the game's word of it (PARTY_CHARA_STATUS_IN_HOUSE: the list of those who can move in leaves it out) as a house has it.
void Villagers(Going &going) {
    for (const int villager : going.villagers) {
        if (villager <= 0) {
            continue;
        }
        ThingEntry *keeps = nullptr;
        s16        *lives = nullptr;
        for (int t = 0; t < kTownsKept; ++t) {
            TownLayout &layout = LayoutOf(t);
            for (int i = 0; i < g_things.towns[t].count; ++i) {
                if (VillagerOf(PartAsBytes(layout, i)) != villager) {
                    continue;
                }
                ThingEntry &entry = g_things.towns[t].entries[i];
                s16        &here = layout.houses[static_cast<std::size_t>(layout.parts[static_cast<std::size_t>(i)].house_no) - 1].npc_no;
                if (keeps == nullptr) {
                    keeps = &entry;
                    lives = &here;
                    continue;
                }
                const bool leaves = entry.id > keeps->id; // (this one)
                *(leaves ? &here : lives) = 0;
                going.loaded = going.loaded || TownStood() >= 0;
                if (!leaves) {
                    keeps = &entry;
                    lives = &here;
                }
            }
        }
        for (int t = 0; t < kTownsKept; ++t) { // (a house left so is named as it is now)
            for (int i = 0; i < g_things.towns[t].count; ++i) {
                if (g_things.towns[t].entries[i].id != 0) {
                    NameEntry(g_things.towns[t].entries[i], PartAsBytes(LayoutOf(t), i));
                }
            }
        }
        CUserDataManager *user = GetUserDataMan();
        const bool        said = (user->GetPartyCharaStatus(villager) & PARTY_CHARA_STATUS_IN_HOUSE) != 0;
        if (keeps != nullptr && !said) {
            user->SetPartyCharaStatus(villager, PARTY_CHARA_STATUS_IN_HOUSE);
        } else if (keeps == nullptr && said) {
            user->LeaveHouse(villager);
        }
    }
}

void RestsOn(TownLayout &layout, int on, int under) {
    const auto same = [&](const EditPlaceLog &rests) { return rests.parts_no == on && rests.base_no == under; };
    if (std::ranges::none_of(layout.place_log, same)) {
        layout.place_log.push_back(EditPlaceLog{static_cast<s16>(on), static_cast<s16>(under)});
    }
}

// What a thing rests on, as it was told: the base's id and where it stood.
struct Base {
    std::uint64_t id;
    std::uint64_t key;
};
Base BaseAt(const WorldThing &thing, std::size_t at) {
    Base base{};
    static_assert(sizeof base == 2 * sizeof(std::uint64_t));
    std::memcpy(&base, &thing.bytes[at], sizeof base);
    return base;
}
// Neither here nor gone: told later (its group says it first, but a datagram may come late).
bool NotYet(int town, std::uint64_t id) {
    return id != 0 && FindThing(town, id) < 0 && GoneAt(id) < 0;
}

// False: what it rests on is not here yet, so it waits.
bool PutHere(Going &going, const WorldThing &thing) {
    const int           town = thing.town;
    TownLayout         &layout = LayoutOf(town);
    TownTable          &table = g_things.towns[town];
    const unsigned char marks = thing.bytes[kMarksAt];
    const int           part = thing.bytes[kPartAt];
    const bool          paid = (marks & kMarkPaid) != 0;
    PartBytes           bytes{};
    std::copy_n(thing.bytes.begin(), kPartBytes, bytes.begin());
    bytes[kMarksAt] &= kMarkHouse;
    if (bytes[kStateAt] > EDIT_PARTS_STATE_RIVER || VillagerOf(bytes) > kVillagersMost || part == 0 || thing.id == 0) {
        coop::LogLine("sync-items: town %d: another group's part %d is no part (state %d, villager %d): not put in\n", town, part, bytes[kStateAt], VillagerOf(bytes));
        return true;
    }
    if (const int at = GoneAt(thing.id); at >= 0) { // (gone for good; what it took is counted if nobody said it yet)
        if (paid && (g_things.gone_did[at] & kDidTake) == 0) {
            g_things.gone_did[at] |= kDidTake;
            Count(part, -1);
        }
        return true;
    }
    const Base base = BaseAt(thing, kPartBytes);
    if (NotYet(town, base.id)) {
        return false;
    }
    int place = FindThing(town, thing.id);
    if (place >= 0) { // (changed in both: the one changed more often, then the higher bytes; alike in every group)
        ThingEntry      &entry = table.entries[place];
        const PartBytes  mine = PartAsBytes(layout, place);
        if (thing.rev < entry.rev || (thing.rev == entry.rev && bytes <= mine)) {
            return true;
        }
        going.villagers.push_back(VillagerOf(mine));
    } else if (table.count >= static_cast<int>(kThingsMost)) {
        coop::LogLine("sync-items: town %d is full: another group's part %d is not put in\n", town, part);
        MarkGone(thing.id, kDidTake); // (gone for this group: what rests on it waits for nothing, and its part was used)
        if (paid) {
            Count(part, -1);
        }
        return true;
    } else {
        place = table.count++;
        layout.parts.emplace_back();
        table.entries[place] = ThingEntry{};
        table.entries[place].id = thing.id;
        table.entries[place].paid = paid;
        if (paid) {
            Count(part, -1);
        }
    }
    ThingEntry         &entry = table.entries[place];
    const std::uint64_t stood = entry.key;
    entry.rev = thing.rev;
    entry.lost = entry.lost || (marks & kMarkLost) != 0;
    WritePart(layout, place, bytes);
    NameEntry(entry, bytes);
    going.villagers.push_back(VillagerOf(bytes));
    if (stood != entry.key) { // (new, or moved: what rested on it where it stood is loose)
        entry.apart = entry.apart || (marks & kMarkApart) != 0;
        for (const EditPlaceLog &rests : layout.place_log) {
            if (rests.base_no == place && rests.parts_no != place && rests.parts_no >= 0 && rests.parts_no < table.count) {
                going.loose.push_back({town, table.entries[rests.parts_no].id});
            }
        }
    }
    // It is whole as told: it rests on what it was told with, and on nothing it rested on before.
    std::erase_if(layout.place_log, [&](const EditPlaceLog &rests) { return rests.parts_no == place; });
    std::erase_if(going.told, [&](const Going::Told &told) { return told.town == town && told.id == thing.id; });
    going.put.push_back({town, thing.id});
    going.Touch(town);
    if (base.id != 0) {
        going.told.push_back({town, thing.id, base.id, base.key});
        if (const int under = FindThing(town, base.id); under >= 0) {
            RestsOn(layout, place, under);
        }
    }
    return true;
}

bool PutRests(Going &going, const WorldThing &thing) {
    const int  town = thing.town;
    const int  on = FindThing(town, thing.id);
    const Base base = BaseAt(thing, 0);
    if (NotYet(town, thing.id) || NotYet(town, base.id)) {
        return false;
    }
    const bool now = std::ranges::any_of(going.put, [&](const Going::Part &put) { return put.town == town && put.id == thing.id; });
    if (on >= 0 && base.id != 0 && now && g_things.towns[town].entries[on].rev == thing.rev) { // (with the word it goes with, if that was the later one)
        going.told.push_back({town, thing.id, base.id, base.key});
        if (const int under = FindThing(town, base.id); under >= 0) {
            RestsOn(LayoutOf(town), on, under);
            going.Touch(town);
        }
    }
    return true;
}

void PutGrid(Going &going, const WorldThing &thing) {
    s16 head[5] = {};
    std::memcpy(head, thing.bytes.data(), sizeof head);
    TownLayout &layout = LayoutOf(thing.town);
    TownTable  &table = g_things.towns[thing.town];
    if (thing.id != layout.grids.size() || head[0] <= 0 || head[1] <= 0 || head[0] > kCellsMost || head[1] > kCellsMost / head[0] ||
        table.cells + head[0] * head[1] > kCellsMost) {
        return; // (this group has it, or it is no grid)
    }
    TownGrid grid{head[0], head[1], {head[2], head[3], head[4]}, {}};
    grid.cells.resize(static_cast<std::size_t>(head[0] * head[1]));
    layout.grids.push_back(std::move(grid));
    table.cells += head[0] * head[1];
    going.Touch(thing.town);
}

// A cell turned more often than here is the later one; as often, it is the same here: dug by both groups, one part is in it and the
// other is still held.
bool PutCells(Going &going, const WorldThing &thing) {
    CellBytes told;
    std::memcpy(&told, thing.bytes.data(), sizeof told);
    TownLayout       &layout = LayoutOf(thing.town);
    TownTable        &table = g_things.towns[thing.town];
    const std::size_t grid = static_cast<std::size_t>(thing.id >> 32);
    const std::size_t block = static_cast<std::uint32_t>(thing.id);
    if (grid >= layout.grids.size()) {
        return false; // (its grid is told later)
    }
    std::size_t at = block;
    for (std::size_t before = 0; before < grid; ++before) {
        at += layout.grids[before].cells.size();
    }
    std::vector<u8> &cells = layout.grids[grid].cells;
    int              more = 0;
    for (std::size_t k = 0; k < static_cast<std::size_t>(kCellsASay) && block + k < cells.size() && at + k < static_cast<std::size_t>(kCellsMost); ++k) {
        const int  cell = static_cast<int>(at + k);
        const auto ahead = static_cast<std::int8_t>(told.turns[k] - table.turns[cell]);
        if (ahead <= 0) {
            continue;
        }
        table.turns[cell] = told.turns[k];
        if ((ahead & 1) != 0) {
            const bool on = (cells[block + k] & 1) == 0;
            cells[block + k] = on ? 1 : 0;
            SetCell(table, cell, on);
            more += on ? -1 : 1;
            going.Touch(thing.town);
        }
    }
    if (told.free == 0 && more != 0) {
        Count(told.part, more);
    }
    return true;
}

// One of those waiting into the record. False: it waits on for what it rests on.
bool PutIn(Going &going, const WorldThing &thing) {
    const int town = thing.town;
    if (thing.say == ThingSay::kHeld) {
        int more = 0;
        std::memcpy(&more, thing.bytes.data(), sizeof more);
        if (thing.id < static_cast<std::uint64_t>(kPartKinds) && std::abs(more) <= kHeldMost) {
            Count(static_cast<int>(thing.id), more);
        }
        return true;
    }
    if (LayoutOf(town).parts.size() != static_cast<std::size_t>(g_things.towns[town].count)) {
        coop::LogLine("sync-items: town %d has more parts than are followed: another group's change is not put in\n", town);
        return true;
    }
    if (s32 &saves = GetSaveData()->edit_data[town].save_count; saves == 0) {
        saves = 1; // (another group began the town: its first parts are told, not put again: editmap.cpp InitialPlaceParts)
        g_things.towns[town].saves = 1;
    }
    switch (thing.say) {
        case ThingSay::kHere: return PutHere(going, thing);
        case ThingSay::kGone: Gone(going, town, thing.id, thing.bytes[0], thing.bytes[1] & (kDidTake | kDidGive)); return true;
        case ThingSay::kRests: return PutRests(going, thing);
        case ThingSay::kGrid: PutGrid(going, thing); return true;
        case ThingSay::kCell: return PutCells(going, thing);
        case ThingSay::kHeld:
        case ThingSay::kApart:
        case ThingSay::kOwnShot:
        case ThingSay::kOwnPicture:
        case ThingSay::kOwnPicturePart:
        case ThingSay::kOwnPictureOut:
        case ThingSay::kOwnPictureSort:
        case ThingSay::kFish:
        case ThingSay::kFishPart:
        case ThingSay::kFishGone:
        case ThingSay::kTalkSilent:
        case ThingSay::kCount: break;
    }
    return true;
}

// A part and everything that rests on it out of the checks' sight, for as long as it lives.
class Hidden {
public:
    explicit Hidden(CEditMap &map) : map_(map) {}
    ~Hidden() {
        for (const auto &[slot, state] : was_) {
            map_.edit_parts[slot].state = state;
        }
    }
    Hidden(const Hidden &) = delete;
    Hidden &operator=(const Hidden &) = delete;
    void Hide(int slot) {
        if (map_.edit_parts[slot].state == EDIT_PARTS_STATE_NONE) {
            return; // (hidden already: a ring of parts ends here)
        }
        was_.emplace_back(slot, map_.edit_parts[slot].state);
        map_.edit_parts[slot].state = EDIT_PARTS_STATE_NONE;
        for (int i = 0; i < map_.place_log_max; ++i) {
            const EditPlaceLog &rests = map_.place_log[i];
            if (rests.base_no == slot && rests.parts_no >= 0 && rests.parts_no < map_.edit_parts_max) {
                Hide(rests.parts_no);
            }
        }
    }

private:
    CEditMap                                                        &map_;
    std::vector<std::pair<int, decltype(CEditParts::state)>> was_;
};

// Whether the game would let the part be put where it stands (its own test, CheckEditParts), with those of others out of sight.
bool Fits(CEditMap &map, int slot, std::span<const int> without) {
    Hidden hidden(map);
    hidden.Hide(slot);
    for (const int left_out : without) {
        hidden.Hide(left_out);
    }
    CEditParts   &part = map.edit_parts[slot];
    EP_PLACE_INFO place{};
    float         spot[4];
    float         turn[4];
    part.GetPosition(spot);
    part.GetRotation(turn);
    return map.CheckEditParts(part.info, spot, turn[1], &place) != 0;
}

// Buildings put down or moved by groups apart onto one spot: in the order of their ids, one that does not fit beside one before it goes
// back to the parts held, as a player takes it up. Only where neither would fit with the other there: one a player put beside a
// building that stood fitted as it was put, and the game's test is not the same both ways (editmap2.cpp CheckEditParts).
void OneASpot(ThingsSaid &say, int town) {
    CEditMap              &map = LoadedMap();
    TownTable             &table = g_things.towns[town];
    const std::vector<int> slots = PlacesLoaded(map);
    std::vector<std::pair<std::uint64_t, int>> apart; // (id, slot)
    for (int i = 0; i < table.count && static_cast<std::size_t>(i) < slots.size(); ++i) {
        if (table.entries[i].apart && map.edit_parts[slots[static_cast<std::size_t>(i)]].state == EDIT_PARTS_STATE_PLACED) {
            apart.emplace_back(table.entries[i].id, slots[static_cast<std::size_t>(i)]);
        }
    }
    std::ranges::sort(apart);
    std::vector<int> order;
    for (const auto &[id, slot] : apart) {
        order.push_back(slot);
    }
    const auto fits = [&](std::size_t one, std::size_t beside) { // (with none of the others there but that one)
        std::vector<int> without;
        for (std::size_t i = 0; i < order.size(); ++i) {
            if (i != one && i != beside) {
                without.push_back(order[i]);
            }
        }
        return Fits(map, order[one], without);
    };
    bool taken = false;
    for (std::size_t i = 1; i < order.size(); ++i) {
        CEditParts &part = map.edit_parts[order[i]];
        if (part.name[0] == '\0' || Fits(map, order[i], std::span(order).subspan(i)) || !fits(i, i)) {
            continue;
        }
        bool clash = false;
        for (std::size_t before = 0; before < i && !clash; ++before) {
            clash = map.edit_parts[order[before]].name[0] != '\0' && !fits(i, before) && !fits(before, i);
        }
        if (!clash) {
            continue;
        }
        float spot[4];
        part.GetPosition(spot);
        coop::LogLine("sync-items: town %d: part %d was put on a taken spot while apart: back to the parts held\n", town, part.GetInfoID());
        taken = RemoveEditParts(GetMainScene(), order[i], spot) != 0 || taken;
    }
    if (taken) {
        SaveStanding(town);
        LookNow(say);
    }
    if (!Apart()) { // (everyone is here: what was put down apart is settled)
        for (int i = 0; i < table.count; ++i) {
            table.entries[i].apart = false;
        }
    }
}

} // namespace

PartBytes PartAsBytes(const TownLayout &layout, int place) {
    PartBytes bytes{};
    if (static_cast<std::size_t>(place) >= layout.parts.size()) { // (an anchor's table may count more than its record has)
        return bytes;
    }
    const TownPart &part = layout.parts[static_cast<std::size_t>(place)];
    if (part.id <= 0 || part.id >= kPartKinds) {
        return bytes;
    }
    bytes[kPartAt] = static_cast<unsigned char>(part.id);
    bytes[kMarksAt] = part.house_no > 0 ? kMarkHouse : 0;
    bytes[kStateAt] = static_cast<unsigned char>(part.state);
    bytes[kAngleAt] = static_cast<unsigned char>(part.angle);
    std::memcpy(&bytes[kPosAt], part.pos.data(), sizeof part.pos);
    std::memcpy(&bytes[kColourAt], part.color.data(), sizeof part.color);
    if (part.house_no > 0 && static_cast<std::size_t>(part.house_no) <= layout.houses.size()) {
        std::memcpy(&bytes[kVillagerAt], &layout.houses[static_cast<std::size_t>(part.house_no) - 1].npc_no, sizeof(s16));
    }
    return bytes;
}

int VillagerOf(const PartBytes &bytes) {
    s16 villager = 0;
    std::memcpy(&villager, &bytes[kVillagerAt], sizeof villager);
    return std::max<int>(villager, 0);
}

int RiverPart(int town) {
    const CEditPartsInfo *river = TownLoaded() == town ? LoadedMap().GetePartsInfoAtType(EDIT_PARTS_TYPE_RIVER) : nullptr;
    return river != nullptr && river->id > 0 && river->id < kPartKinds ? river->id : 0;
}

int FindThing(int town, std::uint64_t id) {
    const TownTable &table = g_things.towns[town];
    for (int i = 0; id != 0 && i < table.count; ++i) {
        if (table.entries[i].id == id) {
            return i;
        }
    }
    return -1;
}

bool NeverBack(int town, int part) {
    const CEditPartsInfo *info = part > 0 && TownLoaded() == town ? LoadedMap().GetePartsInfoAtID(part) : nullptr;
    return info != nullptr && (info->attr & EDIT_PARTS_ATR_NO_REFUND) != 0;
}

int GoneAt(std::uint64_t id) {
    const std::uint32_t kept = std::min(g_things.gone_count, kGoneKept);
    const std::uint64_t *const found = std::find(g_things.gone, g_things.gone + kept, id);
    return found != g_things.gone + kept ? static_cast<int>(found - g_things.gone) : -1;
}

void MarkGone(std::uint64_t id, std::uint8_t did) {
    if (const int at = GoneAt(id); at >= 0) {
        g_things.gone_did[at] |= did;
        return;
    }
    // (a ring: past its size the count stays in [size, 2 size), so it says both how many are kept and where the next goes)
    g_things.gone[g_things.gone_count % kGoneKept] = id;
    g_things.gone_did[g_things.gone_count % kGoneKept] = did;
    g_things.gone_count = g_things.gone_count + 1 < 2 * kGoneKept ? g_things.gone_count + 1 : kGoneKept;
}

// The parts held are the sum, shown from none to the game's most; the rest stays owed (or over).
void OwedToHeld() {
    CSaveData *save = GetSaveData();
    for (int part = 0; part < kPartKinds; ++part) {
        if (g_things.owed[part] == 0) {
            continue;
        }
        const int sum = save->build_parts_num[part] + g_things.owed[part];
        save->SetBuildPartsNum(part, std::clamp(sum, 0, kHeldMost));
        g_things.owed[part] = sum - save->build_parts_num[part];
        g_things.held[part] = save->build_parts_num[part];
    }
}

void PutThing(const WorldThing &thing) {
    if (!g_things.begun || thing.town >= kTownsKept) {
        return;
    }
    if (thing.say == ThingSay::kApart) {
        if (thing.id < 1ull << kMaxPlayers) {
            g_things.seen = g_things.group | static_cast<std::uint32_t>(thing.id);
            g_things.settle = true; // (who was waited for may have been the last one apart)
        }
        return;
    }
    if (OwnThing(thing.say)) {
        return; // (a player's own, in its own group's input: PutOwnPicture)
    }
    if (FishThing(thing.say)) {
        PutFish(thing);
        return;
    }
    if (LargeThing(thing.say) || thing.say == ThingSay::kPhotoGone) {
        PutPicture(thing);
        return;
    }
    if (g_things.waiting_count >= kWaitingMost) { // (the leader gives none past half of it; what stays longest waits for a base nobody told)
        coop::LogLine("sync-items: too many things wait: the oldest (say %d, town %d) is let go\n", static_cast<int>(g_things.waiting[0].say), g_things.waiting[0].town);
        std::copy(g_things.waiting + 1, g_things.waiting + g_things.waiting_count, g_things.waiting);
        --g_things.waiting_count;
    }
    g_things.waiting[g_things.waiting_count++] = thing;
    g_things.came = true;
    g_things.settle = true;
}

// What waited for a thing nobody told, with everyone together: it does not stand, and a part used for it is held again, so the count is
// as if it was never put down. One that stands here already stays as it is.
static void GiveUp(const WorldThing &thing) {
    coop::LogLine("sync-items: town %d: a thing told (say %d, part %d) rests on one nobody told: let go\n", thing.town, static_cast<int>(thing.say), thing.bytes[kPartAt]);
    if (thing.say == ThingSay::kHere && FindThing(thing.town, thing.id) < 0) {
        MarkGone(thing.id, kDidTake | kDidGive);
    }
}

// What nobody's hands are on is asked of what every copy of the group has alike (a map read beside the play is each copy's own).
// chest_open: a player of this group has one of the town's chests open (its part keeps its place).
static bool TownFree(bool chest_open) {
    const CScene *scene = GetMainScene();
    return PortLoopNo != LOOP_EDIT || (scene != nullptr && PortTownLoopMode == EDIT_LOOP_WALK && !TownBuilt() && PortTownControlMode == EDIT_CONTROL_PLAYER &&
                                       SubGameRunning() == 0 && InInterior() == 0 && scene->event_run == 0 &&
                                       EditEvent.state == EDIT_EVENT_STATE_IDLE && !chest_open); // (the town's own event, a door's from its press to the house: it keeps a part's place)
}

bool ThingsMayCome() {
    return g_things.waiting_count < kWaitingMost / 2;
}

// A town nobody has built in keeps no parts in the record, though its first ones stand (editmap.cpp InitialPlaceParts): a table begun
// while players stand in it has them nowhere, and each group would name them apart, as its own building. So they go into the record and are
// named by what they are, as at a load, on the first frame no hands are on the town, the same one on every copy of the group.
static bool FirstPartsUnnamed(bool chest_open) {
    const int town = TownStood();
    if (!g_things.begun || town < 0 || g_things.towns[town].count != 0 || SwitchOn(TestSwitch::kFirstPartsUnnamed)) {
        return false;
    }
    // (the count of saves is not asked: a friend who left first may have told that it began the town, with nothing in this record yet)
    return PortTownLayout(GetSaveData()->edit_data[town]).parts.empty() && TownFree(chest_open) && !PlacesLoaded(LoadedMap()).empty();
}

// CONST: the code's own, set once at the copy's start (SetTownReloads), the same on every copy of a build.
static void (*g_town_reloads)(bool begins) = nullptr;

void SetTownReloads(void (*reloads)(bool begins)) {
    g_town_reloads = reloads;
}

static void TownReloadTold(bool begins) {
    if (g_town_reloads != nullptr && !SwitchOn(TestSwitch::kRebuildUnrecorded)) {
        g_town_reloads(begins);
    }
}

void SettleTown(ThingsSaid &say, bool album_in_hands, bool chest_open) {
    SettlePictures(album_in_hands);
    SettleFish(album_in_hands);
    if (FirstPartsUnnamed(chest_open)) {
        ThingsTownLoaded(say);
    }
    const bool more = std::exchange(g_things.came, false) && g_things.waiting_count < kWaitingMost / 2;
    if (!g_things.begun || g_things.waiting_count == 0 || !g_things.settle || more || !TownFree(chest_open)) {
        return;
    }
    g_things.settle = false;
    const int stood = TownStood();
    if (stood >= 0) { // (what stands in the loaded town is the record's before another group's things go into it)
        SaveStanding(stood);
    }
    LookNow(say);
    Going going{say};
    std::vector<WorldThing> waiting(g_things.waiting, g_things.waiting + g_things.waiting_count);
    for (std::size_t before = waiting.size() + 1; !waiting.empty() && waiting.size() < before;) { // (one put in may be what another waits for)
        before = waiting.size();
        std::vector<WorldThing> still;
        for (const WorldThing &thing : waiting) {
            if (!PutIn(going, thing)) {
                still.push_back(thing);
            }
        }
        waiting = std::move(still);
    }
    if (!Apart() && !waiting.empty()) { // (nobody is left who could tell what these rest on)
        if (g_things.waiting_count < kWaitingMost / 2 || static_cast<int>(waiting.size()) == g_things.waiting_count) {
            std::ranges::for_each(waiting, GiveUp);
            waiting.clear();
        } else {
            g_things.settle = true; // (the leader may hold more back for want of room here: ThingsMayCome)
        }
    }
    std::ranges::copy(waiting, g_things.waiting);
    g_things.waiting_count = static_cast<int>(waiting.size());
    while (OneHanging(going) || OneTooMany(going)) {
    }
    Villagers(going);
    if (going.loaded) {
        TownReloadTold(true);
        EditDataLoad(); // (the seam at its end names what is new and asks the spots: ThingsTownLoaded)
        TownReloadTold(false);
        GeoUpdateNpcPos(GetMainScene());
    }
}

void ThingsTownLoaded(ThingsSaid &say) {
    const int town = TownLoaded();
    if (!g_things.begun || town < 0) {
        return;
    }
    LookNow(say); // (the record as it was loaded: what a player put just before is the player's)
    SaveStanding(town);
    LookNow(say, town);
    OneASpot(say, town);
}

} // namespace coop::sync
