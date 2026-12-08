// town_layouts.cpp: each town's Georama layout as values beside the state set (own_words.hpp). Jep, 2026-12-15. The save's record
// of a town is in the set; what the port keeps of its parts, houses, resting parts and river grids is not: save_json.cpp:1155 has
// them on the process's heap, by the record's address, which is one address on every copy. The bags' form: count, then the rows.
#include <type_traits>
#include <vector>

#include "coop/state/game_api.hpp"
#include "coop/state/own_words.hpp"

using coop::state::SideReader;
using coop::state::SideWriter;

namespace {

template <typename T>
void PutRows(SideWriter &out, const std::vector<T> &rows) {
    static_assert(std::is_trivially_copyable_v<T>);
    out.Word(rows.size());
    out.Bytes(rows.data(), rows.size() * sizeof(T));
}

template <typename T>
std::vector<T> GetRows(SideReader &in) {
    std::vector<T>       rows;
    const std::size_t    count = in.Count(sizeof(T));
    const unsigned char *from = in.Bytes(count * sizeof(T));
    if (from != nullptr && count != 0) {
        rows.resize(count);
        std::memcpy(static_cast<void *>(rows.data()), from, count * sizeof(T));
    }
    return rows;
}

} // namespace

void coop::state::TownLayoutsTake(SideWriter &out) {
    const CSaveData *save = GetSaveData();
    for (int i = 0; i < SAVE_EDIT_DATA_MAX; ++i) {
        const TownLayout *town = save != nullptr ? PortFindTownLayout(save->edit_data[i]) : nullptr;
        out.Word(town != nullptr ? 1 : 0);
        if (town == nullptr) {
            continue;
        }
        PutRows(out, town->parts);
        PutRows(out, town->houses);
        PutRows(out, town->place_log);
        out.Word(town->grids.size());
        for (const TownGrid &grid : town->grids) {
            out.Word(static_cast<std::uint32_t>(grid.num_x));
            out.Word(static_cast<std::uint32_t>(grid.num_z));
            out.Bytes(grid.pos.data(), sizeof grid.pos);
            PutRows(out, grid.cells);
        }
    }
}

void coop::state::TownLayoutsPut(SideReader &in, bool commit) {
    CSaveData *save = GetSaveData();
    for (int i = 0; i < SAVE_EDIT_DATA_MAX && in.ok; ++i) {
        if (in.Word() == 0) {
            if (commit && in.ok && save != nullptr) {
                PortClearTownLayout(save->edit_data[i]);
            }
            continue;
        }
        TownLayout town;
        town.parts = GetRows<TownPart>(in);
        town.houses = GetRows<TownHouse>(in);
        town.place_log = GetRows<EditPlaceLog>(in);
        for (std::size_t left = in.Count(30); left > 0 && in.ok; --left) {
            TownGrid grid;
            grid.num_x = static_cast<s32>(in.Word());
            grid.num_z = static_cast<s32>(in.Word());
            if (const unsigned char *pos = in.Bytes(sizeof grid.pos); pos != nullptr) {
                std::memcpy(grid.pos.data(), pos, sizeof grid.pos);
            }
            grid.cells = GetRows<u8>(in);
            // (the game walks the cells by the two sizes)
            in.ok = in.ok && grid.num_x >= 0 && grid.num_z >= 0 && static_cast<std::uint64_t>(grid.num_x) * static_cast<std::uint64_t>(grid.num_z) == grid.cells.size();
            town.grids.push_back(std::move(grid));
        }
        if (commit && in.ok && save != nullptr) {
            PortTownLayout(save->edit_data[i]) = std::move(town);
        }
    }
}
