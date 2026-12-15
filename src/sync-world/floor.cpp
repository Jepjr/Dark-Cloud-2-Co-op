// floor.cpp: a floor's chests, gates and seen map as words (floor.hpp). Jep, 2026-12-17.
#include "coop/sync-world/floor.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <optional>
#include <span>

#include "coop/core/switches.hpp"
#include "coop/players/chest_event.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/sync-world/game_api.hpp"

namespace coop::sync {
namespace {

// A chest's word: told as its event gives its item, or as an event that gives none ends (players chest_event.hpp; better than DC1, whose
// floor word is the chest's state, set as the opening starts: coop_interact_doors.ipp KeepWords). Twins: chest-told-early (at its state, as DC1),
// chest-told-at-end (shut while its event runs: the item given before the scene ends is then in a bag with the chest still shut).
// A chest put open by a word, as its scene leaves it (the floor scripts' state for opened, its lid up). A mimic's is empty.
constexpr s8    kOpened = 2;
constexpr float kLidUp = 1.0f;
constexpr int   kCellsAPart = 16;

static_assert(kFloorChests == TREASURE_BOX_MAX);
constexpr std::uint32_t kShownBits = MINIMAP_REVEAL_ROOMS | MINIMAP_REVEAL_SYMBOLS;
static_assert(kShownBits == (1u << kFloorShows) - 1u);

std::uint32_t Mixed(std::uint32_t mix, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        mix = (mix ^ (value >> shift & 0xFFu)) * 16777619u;
    }
    return mix;
}

// Which floor, and which build of it: its place in the save's record, the plan it was rolled and the random state it was built from (a
// member here's PlayerAway::build, players OnFloor), the same on every copy that stands on it. The build: a fixed floor and one with a ready
// layout have one plan in every build (automap.cpp:2084-2133), so two groups apart on two builds of it would say each other's gates and Map.
std::uint32_t KeyNow(std::span<const CAutoMapParts> cells) {
    CSaveData *save = GetSaveData();
    if (PortLoopNo != LOOP_DUNGEON || save == nullptr || TreasureBoxMan == nullptr) {
        return 0;
    }
    CSaveDataDungeon     &dungeon = save->save_dungeon;
    const DNG_FLOOR_SAVE *floor = dungeon.GetFloorInfoPtr(dungeon.stage_id, dungeon.floor_id[dungeon.stage_id]);
    const std::ptrdiff_t  at = floor != nullptr ? floor - dungeon.floor_info : -1;
    if (at < 0 || at >= SAVE_DUNGEON_FLOOR_NUM) {
        return 0;
    }
    std::uint32_t mix = Mixed(2166136261u, static_cast<std::uint32_t>(at + 1));
    for (PlayerNo player : AllPlayers()) {
        if (const PlayerAway &away = SessionRow(player).away; BodyOf(player) != nullptr && away.floor == static_cast<std::uint32_t>(at + 1)) {
            mix = Mixed(mix, away.build); // (every member here stands on the one build: the first says it)
            break;
        }
    }
    for (const CAutoMapParts &cell : cells) {
        mix = (mix ^ static_cast<std::uint16_t>(cell.parts_no)) * 16777619u;
    }
    return std::max(mix, 1u);
}

// A chest by where it stands and what it holds, never by its slot: a chest put down later takes the first free one. The floor's own key is
// never said (tell.cpp KeyChanges), so neither is the chest that held it: a group that has the chest shut can get the key out of it.
std::uint32_t ChestOf(std::uint32_t key, CTreasureBox &box) {
    const auto floors_key = [](int item_no) { return item_no > 0 && GetItemDataType(item_no) == ITEM_DATA_DUNGEON_KEY; };
    if (box.state == TREASURE_BOX_STATE_NONE || (!(box.flags & TREASURE_BOX_FLAG_MIMIC) && (floors_key(box.item[0]) || floors_key(box.item[1])))) {
        return 0;
    }
    float at[4] = {};
    box.GetPosition(at);
    std::uint32_t mix = Mixed(key, static_cast<std::uint16_t>(box.item[0]) | static_cast<std::uint32_t>(static_cast<std::uint16_t>(box.item[1])) << 16);
    for (int i = 0; i < 3; ++i) {
        mix = Mixed(mix, std::bit_cast<std::uint32_t>(at[i]));
    }
    return std::max(mix, 1u);
}
// Still shut, or opened by the event that runs, which has given nothing yet: its item is in nobody's bag. A trap's or a mimic's is empty at once.
bool Shut(const CTreasureBox &box, int slot, const ChestEvent &event) {
    if (box.state == TREASURE_BOX_STATE_UNOPENED) {
        return true;
    }
    const bool this_events = event.runs && (!event.gave || SwitchOn(TestSwitch::kChestToldAtEnd)) && (event.opened_before >> slot & 1u) == 0;
    if ((event.own >> slot & 1u) != 0 && box.state != TREASURE_BOX_STATE_NONE) {
        return true; // (a player's own event's: the same rule)
    }
    return box.state != TREASURE_BOX_STATE_NONE && this_events && !SwitchOn(TestSwitch::kChestToldEarly);
}

std::uint32_t SeenValue(std::uint32_t key, std::uint16_t cells) {
    return (key >> 16 ^ (key & 0xFFFFu)) << 16 | cells;
}

} // namespace

FloorSeen FloorNow() {
    FloorSeen                            now;
    const std::span<const CAutoMapParts> cells = PortLoopNo == LOOP_DUNGEON ? AutoMapGen.GridCells() : std::span<CAutoMapParts>();
    now.key = KeyNow(cells);
    if (now.key == 0) {
        return now;
    }
    const ChestEvent event = ChestEventNow();
    for (int i = 0; i < kFloorChests; ++i) {
        CTreasureBox &box = TreasureBoxMan->box[i];
        now.chests[static_cast<std::size_t>(i)] = Shut(box, i, event) ? ChestOf(now.key, box) : 0;
    }
    for (int i = 0; i < kFloorGates; ++i) {
        now.gates |= GetLocalFlag(i) != 0 ? 1u << i : 0u;
    }
    if (CScene *scene = GetMainScene(); scene != nullptr) {
        now.shown = scene->battle_area.minimap_reveal & kShownBits;
    }
    const std::size_t most = std::min(cells.size(), now.cells.size() * kCellsAPart);
    for (std::size_t i = 0; i < most; ++i) {
        if (cells[i].visible != 0) {
            now.cells[i / kCellsAPart] = static_cast<std::uint16_t>(now.cells[i / kCellsAPart] | 1u << (i % kCellsAPart));
        }
    }
    return now;
}

void FloorChanges(FloorSeen &was, std::vector<WorldWord> &into) {
    const FloorSeen now = FloorNow();
    if (now == was) {
        return;
    }
    if (now.key != 0 && now.key == was.key) {
        for (std::size_t i = 0; i < now.chests.size(); ++i) {
            if (was.chests[i] != 0 && now.chests[i] != was.chests[i]) {
                into.push_back(WorldWord{WorldWhat::kFloorChest, static_cast<std::uint16_t>(i), was.chests[i]});
            }
        }
        for (int i = 0; i < kFloorGates; ++i) {
            if ((now.gates & ~was.gates) >> i & 1u) {
                into.push_back(WorldWord{WorldWhat::kFloorGate, static_cast<std::uint16_t>(i), now.key});
            }
        }
        for (int i = 0; i < kFloorShows; ++i) {
            if ((now.shown & ~was.shown) >> i & 1u) {
                into.push_back(WorldWord{WorldWhat::kFloorShown, static_cast<std::uint16_t>(i), now.key});
            }
        }
        for (std::size_t i = 0; i < now.cells.size(); ++i) {
            if (const auto fresh = static_cast<std::uint16_t>(now.cells[i] & ~was.cells[i]); fresh != 0) {
                into.push_back(WorldWord{WorldWhat::kFloorSeen, static_cast<std::uint16_t>(i), SeenValue(now.key, fresh)});
            }
        }
    }
    was = now;
}

bool FloorWordFits(const WorldWord &word) {
    return word.value != 0;
}

void PutFloor(const WorldWord &word) {
    const std::span<CAutoMapParts> cells = PortLoopNo == LOOP_DUNGEON ? AutoMapGen.GridCells() : std::span<CAutoMapParts>();
    const std::uint32_t            key = KeyNow(cells);
    if (key == 0) {
        return;
    }
    switch (word.what) {
        case WorldWhat::kFloorChest:
            for (CTreasureBox &box : TreasureBoxMan->box) {
                if (box.state == TREASURE_BOX_STATE_UNOPENED && ChestOf(key, box) == word.value) {
                    box.state = box.flags & TREASURE_BOX_FLAG_MIMIC ? static_cast<s8>(TREASURE_BOX_STATE_NONE) : kOpened;
                    box.lid_open = kLidUp;
                }
            }
            break;
        case WorldWhat::kFloorGate:
            if (word.value == key) {
                SetLocalFlag(word.index, 1);
            }
            break;
        case WorldWhat::kFloorShown:
            if (CScene *scene = GetMainScene(); word.value == key && scene != nullptr) {
                scene->battle_area.minimap_reveal |= 1u << word.index;
            }
            break;
        case WorldWhat::kFloorSeen:
            for (std::size_t i = 0; (word.value ^ SeenValue(key, 0)) >> 16 == 0 && i < kCellsAPart; ++i) {
                const std::size_t at = static_cast<std::size_t>(word.index) * kCellsAPart + i;
                if ((word.value >> i & 1u) != 0 && at < cells.size()) {
                    cells[at].visible = 1;
                }
            }
            break;
        default: break;
    }
}

} // namespace coop::sync
