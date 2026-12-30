// link_kept.ipp: what a row does around a cut: in the last step before it and on a floor (part of link_row.cpp, included in place: no
// unit of its own; s9-drop-kept). Jep, 2026-12-17. Each setup's line is in link_row.cpp's list.
namespace {

constexpr long long kLastStock = 130; // the frame DC2_ROW_LAST's weapon is given at

// LOCAL, lifetime: process. One row's setups and what it did.
struct CutRow {
    bool        read = false;
    int         last_copy = 0; // DC2_ROW_LAST
    long long   last_tick = -1;
    long long   last_ms = 0;
    int         last_map = 0, last_bit = 0, last_key = 0;
    long long   last_from = -1; // the frame its sends stopped at
    int         last_worn[2] = {}; // the weapon the player had on, and the one it puts on
    bool        last_done = false;
    int         floor_copy = 0; // DC2_ROW_FLOOR_KEPT
    long long   floor_from = 0;
    int         floor_box[2] = {-1, -1}, floor_item[2] = {};
    bool        floor_done = false;
    int         flag_copy = 0; // DC2_ROW_FLAG_BACK
    int         flags_set = 0, flags_said = 0;
    std::string last_said, floor_said;
};
CutRow g_cut_row;

void ReadCutRow() {
    CutRow &row = g_cut_row;
    if (std::exchange(row.read, true)) {
        return;
    }
    if (const char *last = std::getenv("DC2_ROW_LAST"); last != nullptr) {
        std::sscanf(last, "%d:%lld:%lld:%d:%d:%d", &row.last_copy, &row.last_tick, &row.last_ms, &row.last_map, &row.last_bit, &row.last_key);
    }
    if (const char *floor = std::getenv("DC2_ROW_FLOOR_KEPT"); floor != nullptr) {
        std::sscanf(floor, "%d:%lld", &row.floor_copy, &row.floor_from);
    }
    if (const char *flag = std::getenv("DC2_ROW_FLAG_BACK"); flag != nullptr) {
        row.flag_copy = std::atoi(flag);
    }
}

// The player's hero puts on the first of item_no of that player's bag, by the game's own equip: what it had on goes to the place the new one lay in.
void PutOn(coop::PlayerNo player, CGameDataUsed &worn, int item_no) {
    struct Asked {
        CGameDataUsed *worn;
        int            item_no;
    } asked{&worn, item_no};
    coop::WithBagInGame(player, [](void *what) {
        const Asked &on = *static_cast<Asked *>(what);
        for (CGameDataUsed &place : GetUserDataMan()->used_data) {
            if (place.item_no == on.item_no) {
                GameDataSwap(on.worn, &place, 0);
                return;
            }
        }
    }, &asked);
}

void GiveTo(coop::PlayerNo player, int item_no, int count) {
    std::pair<int, int> one{item_no, count};
    coop::WithBagInGame(player, [](void *what) {
        const auto &[item, many] = *static_cast<std::pair<int, int> *>(what);
        GetUserDataMan()->GetItem(item, many);
    }, &one);
}

// This copy's side of a cut of copy c's: 0 cut off, 1 the other, holding that copy's player; nothing yet.
std::optional<int> SideOfCut(const coop::link::Now &now, int cut_copy, long long from) {
    if (now.next <= from) {
        return std::nullopt;
    }
    return coop::testhooks::ThisCopy() == cut_copy ? (now.cut_off ? std::optional(0) : std::nullopt) : now.counts.silence_holds > 0 ? std::optional(1) : std::nullopt;
}

// The last step before a cut (DC2_ROW_LAST), made sure of: first copy c's sends alone are lost, so the group has no frame of its
// past the input delay while it still hears the group's; in the first step after those with no next frame of the group's here its player
// acts, and the cable is out both ways from then: the group lacks this frame, and the copy's next is the first it plays alone.
void LastFrame(const coop::link::Now &now, long long row_tick) {
    CutRow                             &row = g_cut_row;
    const std::optional<coop::PlayerNo> cut = coop::testhooks::LinkSeats().FirstOf(row.last_copy);
    const std::optional<coop::HeroId>   hero = cut ? coop::roster::PersonOf(*cut) : std::nullopt;
    CUserDataManager                   *user = GetUserDataMan();
    if (!cut || !hero || user == nullptr) {
        return;
    }
    const long long frame = now.next - 1;
    CGameDataUsed  &worn = user->chara_data[hero->chr_no()].equip[0];
    if (frame == kLastStock) { // (together, on every copy alike: another weapon of its hero's in its bag)
        row.last_worn[0] = worn.item_no;
        for (int item_no = 1; item_no < ITEM_NO_MAX && row.last_worn[1] == 0; ++item_no) {
            row.last_worn[1] = item_no != worn.item_no && GetItemDataType(item_no) == GetItemDataType(worn.item_no) ? item_no : 0;
        }
        GiveTo(*cut, row.last_worn[1], 1);
    }
    const bool here = coop::testhooks::ThisCopy() == row.last_copy;
    if (here && row.last_from < 0 && row_tick >= row.last_tick && now.all_with && frame > kLastStock) {
        row.last_from = frame;
        coop::link::CutForTest(60000, true);
        Say("row: last sends lost copy=" + std::to_string(row.last_copy) + " frame=" + std::to_string(frame));
    }
    if (here && row.last_from >= 0 && !row.last_done && !now.next_here && frame > row.last_from + now.delay) {
        row.last_done = true;
        coop::link::CutForTest(row.last_ms);
        coop::sync::SetMapBit(row.last_map, row.last_bit);
        GiveTo(*cut, row.last_key, 1);
        PutOn(*cut, worn, row.last_worn[1]);
        Say("row: last acts copy=" + std::to_string(row.last_copy) + " frame=" + std::to_string(frame));
    }
    const auto in_bag = [&](int item_no) {
        const std::optional<coop::PlayerBag> bag = coop::BagOf(*cut, item_no);
        return std::to_string(bag ? bag->count : -1);
    };
    if (frame > kLastStock) {
        const std::string said = std::string("chest=") + (coop::sync::MapBit(row.last_map, row.last_bit) ? "1" : "0") + " key=" + AllHold(row.last_key) +
                                 " new=" + (worn.item_no == row.last_worn[1] ? "on" : in_bag(row.last_worn[1])) + " old=" +
                                 (worn.item_no == row.last_worn[0] ? "on" : in_bag(row.last_worn[0]));
        if (said != row.last_said) {
            row.last_said = said;
            Say("row: last frame=" + std::to_string(frame) + " " + said);
        }
    }
}

// A floor's chests (DC2_ROW_FLOOR_KEPT): as each side first knows of the cut its player opens one, as the floor's script leaves it (the items in
// the opener's bag, the box opened, the other side's lid up), copy c's the first shut one with a bag's item, the other's the next with another; copy c's
// also opens the star gate, sees the small map's last cell and finds the floor's Map (no bag's item: it shows the rooms).
void FloorFrame(const coop::link::Now &now) {
    constexpr int kStarGate = 4; // (the floor scripts' flag: sync-world game_api.hpp)
    constexpr s8  kOpened = 2;
    CutRow       &row = g_cut_row;
    const std::optional<coop::PlayerNo> own = coop::testhooks::FirstHere();
    if (row.floor_copy == 0 || PortLoopNo != LOOP_DUNGEON || TreasureBoxMan == nullptr || !own || now.arriving) {
        return;
    }
    const std::span<CAutoMapParts> cells = AutoMapGen.GridCells();
    if (now.next - 1 == row.floor_from) { // (together, on every copy alike)
        for (int i = 0, side = 0; i < TREASURE_BOX_MAX && side < 2; ++i) {
            const CTreasureBox &box = TreasureBoxMan->box[i];
            const int           item_no = box.item[0];
            if (box.state == TREASURE_BOX_STATE_UNOPENED && (box.flags & TREASURE_BOX_FLAG_MIMIC) == 0 && item_no > 0 && item_no != ITEM_ID_MAP &&
                item_no != ITEM_ID_MAGIC_CRYSTAL && item_no != row.floor_item[0] && GetItemDataType(item_no) != ITEM_DATA_DUNGEON_KEY) {
                row.floor_box[side] = i;
                row.floor_item[side++] = item_no;
            }
        }
    }
    if (const std::optional<int> side = SideOfCut(now, row.floor_copy, row.floor_from); side && !row.floor_done && row.floor_box[*side] >= 0) {
        row.floor_done = true;
        CTreasureBox &box = TreasureBoxMan->box[row.floor_box[*side]];
        GiveTo(*own, row.floor_item[*side], 1);
        box.state = kOpened;
        box.lid_open = *side == 0 ? 0.0f : 1.0f; // (copy c's is being opened still as the link is back: its item is given already)
        if (*side == 0 && !cells.empty()) {
            SetLocalFlag(kStarGate, 1);
            cells.back().visible = 1;
            GiveTo(*own, ITEM_ID_MAP, 1);
        }
        Say("row: floor acts copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(now.next - 1));
    }
    if (row.floor_box[1] < 0 || now.next <= row.floor_from) {
        return;
    }
    std::string said = "open=";
    for (const int box : row.floor_box) {
        said += TreasureBoxMan->box[box].state == kOpened ? '1' : '0';
    }
    said += " has=" + AllHold(row.floor_item[0]) + "," + AllHold(row.floor_item[1]) + " gate=" + (GetLocalFlag(kStarGate) != 0 ? "1" : "0") + " seen=" +
            (!cells.empty() && cells.back().visible != 0 ? "1" : "0") + " map=" +
            ((GetMainScene()->battle_area.minimap_reveal & MINIMAP_REVEAL_ROOMS) != 0 ? "1" : "0");
    if (said != row.floor_said) {
        row.floor_said = said;
        Say("row: floor frame=" + std::to_string(now.next - 1) + " " + said);
    }
}

// DC2_ROW_FLAG_BACK: story flags no script has, one more set at every third frame of copy c's own world while it is on its way back: a new word each time.
void FlagFrame(const coop::link::Now &now) {
    constexpr int kFirst = 1900, kEnd = 2048; // (the scripts' end at 824)
    CutRow       &row = g_cut_row;
    if (row.flag_copy == 0) {
        return;
    }
    if (row.flag_copy == coop::testhooks::ThisCopy() && now.rejoining && now.next % 3 == 0 && kFirst + row.flags_set < kEnd) {
        GetSaveData()->SetBitFlag(kFirst + row.flags_set++, 1);
        Say("row: flags set=" + std::to_string(row.flags_set) + " frame=" + std::to_string(now.next));
    }
    int here = 0;
    for (int flag = kFirst; flag < kEnd; ++flag) {
        here += GetSaveData()->GetBitFlag(flag);
    }
    if (here != row.flags_said) {
        row.flags_said = here;
        Say("row: flags here=" + std::to_string(here) + " frame=" + std::to_string(now.next));
    }
}

void CutRowFrame(const coop::link::Now &now, long long row_tick) {
    ReadCutRow();
    LastFrame(now, row_tick);
    FloorFrame(now);
    FlagFrame(now);
}
} // namespace
