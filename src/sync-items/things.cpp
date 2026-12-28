// things.cpp: the table of the towns' things and what is found changed in it (things.hpp). Jep, 2026-12-16.
// The table and the record are kept place for place: entry i of a town is the record's part i. A building taken out leaves its
// place empty (the game's own "unused entry", packed at its next save), so no place moves under another.
#include "coop/sync-items/things.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <memory>
#include <new>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/beside_save.hpp"
#include "coop/players/records.hpp"
#include "coop/sync-items/table.hpp"

namespace coop::sync {

// SHARED, lifetime: session (the anchor carries it: ThingsBytes; the state set as it lies).
Table g_things;

void ResetTable() {
    std::destroy_at(&g_things);
    ::new (static_cast<void *>(&g_things)) Table();
}

namespace {

struct Unsettled {
    std::uint8_t  town;
    std::uint64_t whole;
};
// SHARED, lifetime: process (set whole at each load of a save and emptied by a new game: players beside_save.hpp; read as the table
// begins, on the copy that opens the session: an arriver takes the table). The buildings put down apart before the save whose spot is not asked.
std::vector<Unsettled> g_unsettled;

} // namespace

std::uint64_t Mix(std::uint64_t h, const void *data, std::size_t size) {
    const auto *bytes = static_cast<const unsigned char *>(data);
    for (std::size_t i = 0; i < size; ++i) {
        h = (h ^ bytes[i]) * 0x100000001B3ull;
    }
    h ^= h >> 32; // (FNV-1a, then spread: a low bit moves every bit)
    h *= 0x9E3779B97F4A7C15ull;
    return h ^ h >> 29;
}

namespace {

// A part as its town has it: the same in every group that has the same town. The nth of several alike.
std::uint64_t KeyOf(const PartBytes &bytes) { // (which part, where and how turned: what it is, not its paint or who lives in it)
    const unsigned char key[] = {bytes[kPartAt], bytes[kAngleAt], bytes[kPosAt], bytes[kPosAt + 1], bytes[kPosAt + 4], bytes[kPosAt + 5]};
    return Mix(kHashFrom, key, sizeof key);
}
std::uint64_t ContentId(int town, const PartBytes &bytes) {
    for (std::uint32_t nth = 0;; ++nth) {
        const std::uint64_t parts[] = {KeyOf(bytes), static_cast<std::uint64_t>(town), nth};
        const std::uint64_t id = Mix(kHashFrom, parts, sizeof parts) | 1;
        if (FindThing(town, id) < 0 && GoneAt(id) < 0) {
            return id;
        }
    }
}
std::uint64_t NextId(int place) {
    if (SwitchOn(TestSwitch::kIdsOff)) {
        return static_cast<std::uint64_t>(place) + 1; // (the twin: named by its place, as the record has it)
    }
    g_things.chain = Mix(g_things.chain, "next", 4) | 1;
    return g_things.chain;
}

// What a look has of each part held: how many more or fewer than at the last, what the things took and gave back taken off.
struct Held {
    int moved[kPartKinds];
};
// Who made a look's changes: the game, as it loaded the town; a player in the Georama mode, where each part put down takes one held
// and each taken up gives one back (editmode.cpp:1053, :1192); or an event (Heim's fire: editloop.cpp BurnEditParts), whose own count says.
enum class By : std::uint8_t { kGame, kMode, kEvent };

// What each part rests on, so that a base is told before it.
std::vector<int> DepthsOf(const TownLayout &layout, int count) {
    std::vector<int> depth(static_cast<std::size_t>(count), 0);
    for (int pass = 0; pass < count; ++pass) { // (a ring of parts ends with the passes)
        bool moved = false;
        for (const EditPlaceLog &rests : layout.place_log) {
            if (rests.parts_no < 0 || rests.parts_no >= count || rests.base_no < 0 || rests.base_no >= count || rests.parts_no == rests.base_no) {
                continue;
            }
            if (const int under = depth[static_cast<std::size_t>(rests.base_no)] + 1; depth[static_cast<std::size_t>(rests.parts_no)] < under && under <= count) {
                depth[static_cast<std::size_t>(rests.parts_no)] = under;
                moved = true;
            }
        }
        if (!moved) {
            break;
        }
    }
    return depth;
}

// A part that stands, said: as it is, and with what it rests on.
void SayHere(ThingsSaid &say, int town, int place, const PartBytes &bytes, const TownLayout &layout) {
    const TownTable  &table = g_things.towns[town];
    const ThingEntry &entry = table.entries[place];
    WorldThing        here{ThingSay::kHere, static_cast<std::uint8_t>(town), entry.rev, entry.id, {}};
    std::copy(bytes.begin(), bytes.end(), here.bytes.begin());
    here.bytes[kMarksAt] |= static_cast<unsigned char>((entry.paid ? kMarkPaid : 0) | (entry.apart ? kMarkApart : 0) | (entry.lost ? kMarkLost : 0));
    const std::size_t at = say.size();
    say.push_back(here);
    bool told = false;
    for (const EditPlaceLog &rests : layout.place_log) {
        if (rests.parts_no != place || rests.base_no < 0 || rests.base_no >= table.count || rests.base_no == place || table.entries[rests.base_no].id == 0) {
            continue;
        }
        const ThingEntry   &base = table.entries[rests.base_no];
        const std::uint64_t under[] = {base.id, base.key};
        if (!std::exchange(told, true)) {
            std::memcpy(&say[at].bytes[kPartBytes], under, sizeof under);
            continue;
        }
        WorldThing more{ThingSay::kRests, static_cast<std::uint8_t>(town), entry.rev, entry.id, {}};
        std::memcpy(more.bytes.data(), under, sizeof under);
        say.push_back(more);
    }
}

// A town's places after the game saved it again: each keeps its entry where it is the same part (the same whole, then the same
// but for its paint, villager or state); one of the old ones left and a new one of the same part are one part moved (a player takes
// it up and puts it down); the rest of the old ones are gone, the rest of the new ones are new.
void LookParts(int town, By by, Held &held, ThingsSaid &say) {
    TownTable        &table = g_things.towns[town];
    const TownLayout &layout = PortTownLayout(GetSaveData()->edit_data[town]);
    const int         count = static_cast<int>(std::min<std::size_t>(layout.parts.size(), kThingsMost));
    if (layout.parts.size() > kThingsMost && table.count < static_cast<int>(kThingsMost)) {
        coop::LogLine("sync-items: town %d has %zu parts: those past %zu are not carried between groups\n", town, layout.parts.size(), kThingsMost);
    }
    const std::vector<ThingEntry> old(table.entries, table.entries + table.count);
    std::vector<PartBytes>        now(static_cast<std::size_t>(count));
    std::vector<int>              from(static_cast<std::size_t>(count), -1);
    std::vector<bool>             kept(old.size(), false);
    for (int i = 0; i < count; ++i) {
        now[static_cast<std::size_t>(i)] = PartAsBytes(layout, i);
    }
    const auto keep = [&](std::size_t i, std::size_t was) {
        from[i] = static_cast<int>(was);
        kept[was] = true;
    };
    const auto match = [&](auto same) {
        for (std::size_t i = 0; i < now.size(); ++i) {
            for (std::size_t was = 0; from[i] < 0 && now[i][kPartAt] != 0 && was < old.size(); ++was) {
                if (!kept[was] && old[was].id != 0 && same(old[was], now[i])) {
                    keep(i, was);
                }
            }
        }
    };
    for (std::size_t i = 0; i < std::min(now.size(), old.size()); ++i) {
        if (old[i].id != 0 && old[i].whole == WholeOf(now[i])) {
            keep(i, i);
        }
    }
    match([](const ThingEntry &was, const PartBytes &is) { return was.whole == WholeOf(is); });
    match([](const ThingEntry &was, const PartBytes &is) { return was.key == KeyOf(is); });
    if (by != By::kGame && !SwitchOn(TestSwitch::kMovesAnew)) { // (the twin moves-anew: a part moved is one gone and a new one)
        match([](const ThingEntry &was, const PartBytes &is) { return was.part == is[kPartAt]; });
    }
    for (std::size_t was = old.size(); was-- > 0;) {
        if (old[was].id != 0 && !kept[was]) {
            int       &moved = held.moved[old[was].part];
            const bool back = by == By::kMode ? !old[was].lost : moved > 0;
            moved -= back ? 1 : 0;
            MarkGone(old[was].id, static_cast<std::uint8_t>(kDidTake | (back ? kDidGive : 0))); // (it stood here: what it took is counted)
            SayGone(say, town, old[was], back);
        }
    }
    table.count = count;
    for (std::size_t i = 0; i < now.size(); ++i) {
        table.entries[i] = from[i] >= 0 ? old[static_cast<std::size_t>(from[i])] : ThingEntry{};
    }
    struct Changed {
        int  depth;
        bool lived_in; // (a house left is told before the one moved to)
        int  place;
        auto operator<=>(const Changed &) const = default;
    };
    std::vector<Changed>   changed;
    const std::vector<int> depth = DepthsOf(layout, count);
    for (int i = 0; i < count; ++i) {
        ThingEntry      &entry = table.entries[i];
        const PartBytes &bytes = now[static_cast<std::size_t>(i)];
        entry.lost = entry.lost || NeverBack(town, bytes[kPartAt]);
        if (bytes[kPartAt] == 0 || (entry.id != 0 && entry.whole == WholeOf(bytes))) {
            continue;
        }
        if (entry.id == 0) {
            int &moved = held.moved[bytes[kPartAt]];
            entry.id = by == By::kGame ? ContentId(town, bytes) : NextId(i);
            entry.apart = by != By::kGame && Apart();
            entry.paid = by == By::kMode || (by == By::kEvent && moved < 0);
            moved += entry.paid ? 1 : 0;
        } else {
            ++entry.rev;
            entry.apart = entry.apart || (entry.key != KeyOf(bytes) && Apart()); // (its new spot)
        }
        NameEntry(entry, bytes);
        changed.push_back({depth[static_cast<std::size_t>(i)], VillagerOf(bytes) > 0, i});
    }
    std::ranges::sort(changed);
    for (const Changed &one : changed) {
        SayHere(say, town, one.place, now[static_cast<std::size_t>(one.place)], layout);
    }
}

// The river: a new grid told whole, then the turns of each 16 cells of which one changed.
void LookRiver(int town, By by, Held &held, ThingsSaid &say) {
    TownTable        &table = g_things.towns[town];
    const TownLayout &layout = PortTownLayout(GetSaveData()->edit_data[town]);
    const int         part = RiverPart(town);
    int               at = 0; // (the grids' cells one after another)
    for (std::size_t grid = 0; grid < layout.grids.size(); ++grid) {
        const TownGrid &river = layout.grids[grid];
        const int       cells = static_cast<int>(river.cells.size());
        if (at + cells > kCellsMost) {
            coop::LogLine("sync-items: town %d's river has more than %d cells: the rest are not carried between groups\n", town, kCellsMost);
            return;
        }
        if (at + cells > table.cells) {
            table.cells = at + cells;
            WorldThing thing{ThingSay::kGrid, static_cast<std::uint8_t>(town), 0, grid, {}};
            const s16  head[] = {static_cast<s16>(river.num_x), static_cast<s16>(river.num_z), river.pos[0], river.pos[1], river.pos[2]};
            std::memcpy(thing.bytes.data(), head, sizeof head);
            say.push_back(thing);
        }
        for (int block = 0; block < cells; block += kCellsASay) {
            CellBytes said{};
            bool      turned = false;
            said.part = static_cast<std::uint8_t>(part);
            said.free = part == 0 || by == By::kGame ? 1 : 0;
            for (int k = 0; k < std::min(kCellsASay, cells - block); ++k) {
                const int  cell = at + block + k;
                const bool on = (river.cells[static_cast<std::size_t>(block + k)] & 1) != 0;
                if (on != CellOn(table, cell)) {
                    SetCell(table, cell, on);
                    ++table.turns[cell];
                    turned = true;
                    held.moved[part] += said.free != 0 ? 0 : on ? 1 : -1; // (a part a cell: editmap.cpp PlaceRiverParts, RemoveRiver)
                }
                said.turns[k] = table.turns[cell];
            }
            if (turned) {
                WorldThing thing{ThingSay::kCell, static_cast<std::uint8_t>(town), 0, static_cast<std::uint64_t>(grid) << 32 | static_cast<std::uint32_t>(block), {}};
                std::memcpy(thing.bytes.data(), &said, sizeof said);
                say.push_back(thing);
            }
        }
        at += cells;
    }
}

} // namespace

std::uint64_t WholeOf(const PartBytes &bytes) {
    return Mix(kHashFrom, bytes.data(), bytes.size());
}

void NameEntry(ThingEntry &entry, const PartBytes &bytes) {
    entry.whole = WholeOf(bytes);
    entry.key = KeyOf(bytes);
    entry.part = bytes[kPartAt];
}

bool Apart() {
    return g_things.group != g_things.seen;
}

void SayGone(ThingsSaid &say, int town, const ThingEntry &entry, bool back) {
    WorldThing thing{ThingSay::kGone, static_cast<std::uint8_t>(town), 0, entry.id, {}};
    thing.bytes[0] = entry.part;
    thing.bytes[1] = static_cast<unsigned char>((entry.paid ? kDidTake : 0) | (back ? kDidGive : 0));
    say.push_back(thing);
}

// Every town, and the parts held: what they moved by past what the buildings and the river took and gave back is told by itself.
void LookNow(ThingsSaid &say, int loaded_town) {
    CSaveData *save = GetSaveData();
    Held       held;
    for (int part = 0; part < kPartKinds; ++part) {
        held.moved[part] = save->build_parts_num[part] - g_things.held[part];
    }
    const std::size_t from = say.size();
    for (int town = 0; town < kTownsKept; ++town) {
        // (a town with an empty table, saved now by the game itself as its players leave it: its first parts, the game's own)
        const bool first = g_things.towns[town].count == 0 && !g_things.by_mode && !SwitchOn(TestSwitch::kFirstPartsUnnamed);
        const By   by = first || town == loaded_town || loaded_town == kEveryTown ? By::kGame : g_things.by_mode ? By::kMode : By::kEvent;
        LookParts(town, by, held, say);
        LookRiver(town, by, held, say);
        g_things.towns[town].saves = save->edit_data[town].save_count;
    }
    for (int part = 0; part < kPartKinds; ++part) {
        g_things.held[part] = save->build_parts_num[part];
        if (held.moved[part] != 0) {
            WorldThing thing{ThingSay::kHeld, 0, 0, static_cast<std::uint64_t>(part), {}};
            std::memcpy(thing.bytes.data(), &held.moved[part], sizeof(int));
            say.insert(held.moved[part] > 0 ? say.begin() + static_cast<std::ptrdiff_t>(from) : say.end(), thing); // (what was got is said before what used it)
        }
    }
    g_things.by_mode = false;
    OwedToHeld(); // (what is got pays what is owed)
}

// CONST: the code's own, set once at the copy's start (SetTownBuilt), the same on every copy of a build.
bool (*g_town_built)() = nullptr;

void SetTownBuilt(bool (*built)()) {
    g_town_built = built;
}

bool TownBuilt() {
    return g_town_built != nullptr && g_town_built();
}

bool ModeOpen() {
    return PortLoopNo == LOOP_EDIT && TownBuilt();
}

bool ThingsLooked() {
    return !ModeOpen();
}

// The twins of what is built with the mode open and counted twice: each has nothing looked at while it is open, as before; the first two also leave out the look
// at a cut copy's parting (ThingsCut) and at a way out's (link DoorWords), which stand where a third player is apart already.
static bool OpenUnlooked() {
    return SwitchOn(TestSwitch::kCutModeTwice) || SwitchOn(TestSwitch::kDoorModeTwice) || SwitchOn(TestSwitch::kHeldModeTwice);
}

namespace {
bool Alike(const TownPart &a, const TownPart &b) {
    return a.id == b.id && a.state == b.state && a.angle == b.angle && a.pos == b.pos && a.color == b.color && a.house_no == b.house_no;
}
bool Alike(const TownHouse &a, const TownHouse &b) {
    return a.npc_no == b.npc_no;
}
bool Alike(const EditPlaceLog &a, const EditPlaceLog &b) {
    return a.parts_no == b.parts_no && a.base_no == b.base_no;
}
bool Alike(const TownGrid &a, const TownGrid &b) {
    return a.num_x == b.num_x && a.num_z == b.num_z && a.pos == b.pos && a.cells == b.cells;
}
bool Alike(const TownLayout &a, const TownLayout &b) {
    const auto same = [](const auto &one, const auto &two) { return std::ranges::equal(one, two, [](const auto &x, const auto &y) { return Alike(x, y); }); };
    return same(a.parts, b.parts) && same(a.houses, b.houses) && same(a.place_log, b.place_log) && same(a.grids, b.grids);
}
} // namespace

// The game's own save of a town (editdata.cpp SaveData), but its layout alone goes into the record: SaveData sets the record's culture points to 0, which the
// game reckons again only in its own save (editloop.cpp EditDataSave). Till then a load of the town, a save and the words to another group had the 0.
// The town is compared whole with the record: false too when the game's own save put the change there before (the save's count tells that: LookThings).
bool SaveStanding(int town) {
    if (SwitchOn(TestSwitch::kCultureZeroed)) {
        LoadedMap().SaveData(&GetSaveData()->edit_data[town]);
        return true;
    }
    static const std::unique_ptr<CEditData> aside = std::make_unique<CEditData>(); // LOCAL, lifetime: process. Written before each read.
    LoadedMap().SaveData(aside.get());
    TownLayout &now = PortTownLayout(*aside);
    TownLayout &had = PortTownLayout(GetSaveData()->edit_data[town]);
    if (Alike(now, had)) {
        return false;
    }
    had = std::move(now);
    return true;
}

void LookThingsOpen(ThingsSaid &say) {
    const int town = TownStood();
    if (!g_things.begun || !ModeOpen() || town < 0) {
        LookThings(say);
        return;
    }
    LookPictures(say);
    LookFish(say);
    SaveStanding(town); // (as the mode's end does: the record of this copy's world alone)
    g_things.by_mode = true;
    LookNow(say);
}

void ThingsCut() {
    if (ModeOpen() && !SwitchOn(TestSwitch::kCutModeTwice)) {
        ThingsSaid both;
        LookThingsOpen(both);
        coop::LogLine("sync-items: cut off with the Georama mode open: %zu changes are in both worlds\n", both.size());
    }
}

void LookThings(ThingsSaid &say) {
    CSaveData *save = GetSaveData();
    if (!g_things.begun || save == nullptr) {
        return;
    }
    LookPictures(say);
    LookFish(say);
    bool moved = std::memcmp(g_things.held, save->build_parts_num, sizeof g_things.held) != 0;
    if (ModeOpen()) { // (the Georama mode takes a part held as it is put down, and saves the town as it ends)
        // Together, what is built is found on the frame it is built: a friend's copy may be cut off at any frame, and what was built before that one is in both worlds.
        // Nobody knows the frame as it comes (the silence hold's first is not it), so every one is looked at. Asked of the table, the same on every copy of the group.
        // The builder's step saves the town itself when a part held or its cursor's lock moved (players georama_own.cpp CoopSeamTownEdit: a paint), and the record
        // then has the change already: the save's own count tells it.
        // Apart, all of it is told as the mode ends, once: a part taken up and put down is one moved then, and one gone and a new one if looked at in between.
        if (const int town = TownStood(); town >= 0 && !Apart() && !OpenUnlooked()) {
            const bool saved = g_things.towns[town].saves != save->edit_data[town].save_count && !SwitchOn(TestSwitch::kModeSaveUnlooked);
            if (SaveStanding(town) || moved || saved) {
                g_things.by_mode = true;
                LookNow(say);
            }
        }
        g_things.by_mode = true;
        return;
    }
    for (int town = 0; town < kTownsKept; ++town) {
        moved = moved || g_things.towns[town].saves != save->edit_data[town].save_count;
    }
    if (moved) {
        LookNow(say);
    }
}

void FollowThings(std::uint32_t group) {
    if (GetSaveData() == nullptr || GetUserDataMan() == nullptr) {
        return;
    }
    if (!g_things.begun) {
        ResetTable();
        g_things.begun = true;
        g_things.chain = kHashFrom;
        ThingsSaid none;
        LookNow(none, kEveryTown); // (what stands now is every group's alike: named by what it is)
        BeginPictures();
        BeginFish();
        for (const Unsettled &one : g_unsettled) { // (put down apart in an earlier session, in a town nobody has been to since)
            TownTable &town = g_things.towns[one.town];
            for (int i = 0; i < town.count; ++i) {
                town.entries[i].apart = town.entries[i].apart || (town.entries[i].id != 0 && town.entries[i].whole == one.whole);
            }
        }
    }
    const bool was_apart = Apart();
    if (group != g_things.group) {
        g_things.group = group;
        g_things.seen |= group;
        g_things.settle = true;
        g_things.chain = Mix(g_things.chain, &group, sizeof group) | 1;
    }
    const bool done = !Apart() && g_things.waiting_count == 0;
    const bool settled = done && (g_things.parting || std::ranges::any_of(g_things.owed, [](std::int32_t owed) { return owed != 0; }));
    if (settled) { // (everyone has everything and nothing waits to go in: nothing is owed any more)
        std::ranges::fill(g_things.owed, 0);
    }
    if (settled || (Apart() && !was_apart)) { // (... and of what stood before a parting no building is one too many: each group has it)
        for (TownTable &town : g_things.towns) {
            for (int i = 0; i < town.count; ++i) {
                town.entries[i].paid = false;
            }
        }
    }
    g_things.parting = !done;
}

std::optional<WorldThing> ApartToSay(std::uint32_t apart) {
    if (!g_things.begun || g_things.seen == (g_things.group | apart)) {
        return std::nullopt;
    }
    return WorldThing{ThingSay::kApart, 0, 0, apart, {}};
}

namespace {
std::vector<unsigned char> TakeUnsettled() {
    std::vector<Unsettled> now = g_unsettled;
    if (g_things.begun) {
        now.clear();
        for (int town = 0; town < kTownsKept; ++town) {
            for (int i = 0; i < g_things.towns[town].count; ++i) {
                if (const ThingEntry &entry = g_things.towns[town].entries[i]; entry.id != 0 && entry.apart) {
                    now.push_back({static_cast<std::uint8_t>(town), entry.whole});
                }
            }
        }
    }
    std::vector<unsigned char> bytes;
    for (const Unsettled &one : now) {
        const auto *whole = reinterpret_cast<const unsigned char *>(&one.whole);
        bytes.push_back(one.town);
        bytes.insert(bytes.end(), whole, whole + sizeof one.whole);
    }
    SaveFish(bytes); // (before the pictures, which go to the end)
    SavePictures(bytes);
    return bytes;
}

// False: not all of it could be read (cut, or a later build's).
bool GiveUnsettled(std::span<const unsigned char> bytes) {
    bool whole = true;
    g_unsettled.clear();
    GivePictures({});
    GiveFish({});
    for (; bytes.size() >= kUnsettledBytes && g_unsettled.size() < kTownsKept * kThingsMost; bytes = bytes.subspan(kUnsettledBytes)) {
        if (bytes[0] == kFishFollow) {
            const std::size_t took = GiveFish(bytes);
            if (took == 0) { // (nothing after them can be read)
                return false;
            }
            bytes = bytes.subspan(took - kUnsettledBytes); // (the loop's step takes the marker's own)
            continue;
        }
        if (bytes[0] == kPicturesFollow) {
            return GivePictures(bytes.subspan(kUnsettledBytes)) && whole;
        }
        Unsettled one{bytes[0], 0};
        std::memcpy(&one.whole, &bytes[1], sizeof one.whole);
        if (one.town < kTownsKept) {
            g_unsettled.push_back(one);
        } else {
            whole = false;
        }
    }
    return whole && bytes.empty();
}

void ResetThings() {
    if (g_things.begun) { // (the session is over: what it left unsettled is saved still)
        GiveUnsettled(TakeUnsettled());
    }
    ResetTable();
}
} // namespace

void StartThings() {
    beside::Keep({TakeUnsettled, [](std::span<const unsigned char> bytes) {
                      const bool whole = GiveUnsettled(bytes);
                      PicturesLoaded();
                      FishLoaded();
                      return whole;
                  }});
    static constexpr WholeRecord kRecords[] = {{"g_things", Lifetime::kSession, ResetThings}};
    AddWholeRecords(kRecords, static_cast<int>(std::size(kRecords)));
}

// The table's used part, in order: its head, each town's entries and river, the ids gone, what waits, the pictures.
std::vector<unsigned char> ThingsBytes() {
    std::vector<unsigned char> bytes;
    const Table               &t = g_things;
    const std::uint32_t        head[] = {(t.begun ? 1u : 0u) | (t.parting ? 2u : 0u) | (t.by_mode ? 4u : 0u) | (t.settle ? 8u : 0u), t.group, t.seen, t.gone_count, static_cast<std::uint32_t>(t.waiting_count)};
    Put(bytes, head, std::size(head));
    Put(bytes, &t.chain, 1);
    Put(bytes, t.held, kPartKinds);
    Put(bytes, t.owed, kPartKinds);
    for (const TownTable &town : t.towns) {
        const std::int32_t counts[] = {town.count, town.saves, town.cells};
        Put(bytes, counts, std::size(counts));
        for (int i = 0; i < town.count; ++i) {
            const ThingEntry   &entry = town.entries[i];
            const std::uint64_t hashes[] = {entry.id, entry.whole, entry.key};
            Put(bytes, hashes, std::size(hashes));
            const std::uint16_t marks[] = {entry.rev, static_cast<std::uint16_t>(entry.part | (entry.apart ? 0x100 : 0) | (entry.paid ? 0x200 : 0) | (entry.lost ? 0x400 : 0))};
            Put(bytes, marks, std::size(marks));
        }
        Put(bytes, town.river, (static_cast<std::size_t>(town.cells) + 63) / 64);
        for (int block = 0; block < town.cells; block += 64) { // (the cells ever turned: which of these 64, then how often each)
            std::uint64_t turned = 0;
            for (int k = 0; k < 64; ++k) {
                turned |= town.turns[block + k] != 0 ? 1ull << k : 0;
            }
            Put(bytes, &turned, 1);
            for (int k = 0; k < 64; ++k) {
                if (town.turns[block + k] != 0) {
                    bytes.push_back(town.turns[block + k]);
                }
            }
        }
    }
    const std::size_t gone = std::min<std::size_t>(t.gone_count, kGoneKept);
    Put(bytes, t.gone, gone);
    Put(bytes, t.gone_did, gone);
    for (int i = 0; i < t.waiting_count; ++i) { // (field by field: the bytes between them are no part of the sum)
        const WorldThing &thing = t.waiting[i];
        bytes.insert(bytes.end(), {static_cast<unsigned char>(thing.say), thing.town});
        Put(bytes, &thing.rev, 1);
        Put(bytes, &thing.id, 1);
        Put(bytes, thing.bytes.data(), thing.bytes.size());
    }
    PicturesBytes(bytes);
    FishBytes(bytes);
    return bytes;
}

bool TakeThings(std::span<const unsigned char> bytes, bool put) {
    const auto    whole = std::make_unique<Table>(); // (whole before it is the table)
    Table        &taken = *whole;
    std::uint32_t head[5] = {};
    if (!Take(bytes, head, std::size(head)) || !Take(bytes, &taken.chain, 1) || !Take(bytes, taken.held, kPartKinds) || !Take(bytes, taken.owed, kPartKinds)) {
        return false;
    }
    taken.begun = (head[0] & 1) != 0;
    taken.parting = (head[0] & 2) != 0;
    taken.by_mode = (head[0] & 4) != 0;
    taken.settle = (head[0] & 8) != 0;
    taken.group = head[1];
    taken.seen = head[2];
    taken.gone_count = head[3];
    if (head[0] > 15 || taken.gone_count >= 2 * kGoneKept || head[4] > static_cast<std::uint32_t>(kWaitingMost)) {
        return false;
    }
    taken.waiting_count = static_cast<std::int32_t>(head[4]);
    for (TownTable &town : taken.towns) {
        std::int32_t counts[3] = {};
        if (!Take(bytes, counts, std::size(counts)) || counts[0] < 0 || counts[0] > static_cast<int>(kThingsMost) || counts[2] < 0 || counts[2] > kCellsMost) {
            return false;
        }
        town.count = counts[0];
        town.saves = counts[1];
        town.cells = counts[2];
        for (int i = 0; i < town.count; ++i) {
            std::uint64_t hashes[3] = {};
            std::uint16_t marks[2] = {};
            if (!Take(bytes, hashes, std::size(hashes)) || !Take(bytes, marks, std::size(marks))) {
                return false;
            }
            town.entries[i] = ThingEntry{hashes[0], hashes[1], hashes[2], marks[0], static_cast<std::uint8_t>(marks[1]), (marks[1] & 0x100) != 0, (marks[1] & 0x200) != 0, (marks[1] & 0x400) != 0};
        }
        if (!Take(bytes, town.river, (static_cast<std::size_t>(town.cells) + 63) / 64)) {
            return false;
        }
        for (int block = 0; block < town.cells; block += 64) {
            std::uint64_t turned = 0;
            if (!Take(bytes, &turned, 1)) {
                return false;
            }
            for (int k = 0; k < 64; ++k) {
                if ((turned >> k & 1) != 0 && !Take(bytes, &town.turns[block + k], 1)) {
                    return false;
                }
            }
        }
    }
    const std::size_t gone = std::min<std::size_t>(taken.gone_count, kGoneKept);
    if (!Take(bytes, taken.gone, gone) || !Take(bytes, taken.gone_did, gone)) {
        return false;
    }
    for (int i = 0; i < taken.waiting_count; ++i) {
        WorldThing   &thing = taken.waiting[i];
        unsigned char head_of[2] = {};
        if (!Take(bytes, head_of, 2) || !Take(bytes, &thing.rev, 1) || !Take(bytes, &thing.id, 1) || !Take(bytes, thing.bytes.data(), thing.bytes.size()) ||
            head_of[0] >= static_cast<unsigned char>(ThingSay::kApart) || head_of[1] >= kTownsKept) {
            return false;
        }
        thing.say = static_cast<ThingSay>(head_of[0]);
        thing.town = head_of[1];
    }
    if (!TakePictures(bytes, taken) || !TakeFish(bytes, taken) || !bytes.empty()) {
        return false;
    }
    if (put) {
        g_things.TakeFrom(taken);
    }
    return true;
}

} // namespace coop::sync
