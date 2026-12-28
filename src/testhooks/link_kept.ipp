// link_kept.ipp: what a row does around a cut, past DC2_ROW_KEPT's acts (link_frame.ipp): in the last step before it, on a floor, and with the
// Georama mode open (part of link_row.cpp, included in place: no unit of its own; s9-drop-kept). Jep, 2026-12-17. Each setup's line is
// in link_row.cpp's list.
namespace {

constexpr long long kLastStock = 130; // the frame DC2_ROW_LAST's weapon is given at
constexpr long long kModeActs = 60;   // so many frames after DC2_ROW_MODE's first acts each side of the cut does its own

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
    int         way_copy = 0; // DC2_ROW_ITEMS_WAY
    long long   way_ms = 0;
    int         floor_copy = 0; // DC2_ROW_FLOOR_KEPT
    long long   floor_from = 0;
    int         floor_box[2] = {-1, -1}, floor_item[2] = {};
    bool        floor_done = false;
    int         mode_copy = 0; // DC2_ROW_MODE
    long long   mode_from = 0;
    long long   mode_last = -1;
    int         mode_part = 0;
    int         sides_copy = 0, sides_map = 0; // DC2_ROW_SIDES_KEPT
    long long   sides_from = 0, sides_later = 0;
    long long   looks_from = -1; // DC2_ROW_LOOKS
    int         looks = 0;
    bool        chest_say = false; // DC2_ROW_CHEST_SAY
    int         chest_copy = 0;    // DC2_ROW_CHEST
    long long   chest_from = 0;
    bool        chest_cut = false;   // no cut before it: its cable goes out as the chest is marked opened
    int         chest_out_ms = 5000; // ... for so long (DC2_ROW_CHEST_OUT)
    bool        chest_given = false; // its cable back as the item is given, else as the chest is marked opened
    int         chest_box = -1, chest_had = 0;
    bool        chest_back = false;
    std::string chest_said[TREASURE_BOX_MAX];
    long long   bags_from = -1; // DC2_ROW_OWN_BAGS
    long long   bags_next = -1; // ... the group's next frame at the last look
    int         bags_item[coop::kMaxPlayers] = {};
    int         bags_worn = 0; // DC2_ROW_OWN_WORN
    int         bags_was = 0;  // ... what their hero had on before
    std::string ground;           // DC2_ROW_GROUND
    long long   ground_next = -1; // ... the group's next frame at the last look
    std::string lists;           // DC2_ROW_FLOOR_LIST
    long long   lists_next = -1; // ... the group's next frame at the last look
    bool        views = false;       // DC2_ROW_VIEWS
    long long   views_next = -1;
    long long   poison_at = -1, poison_from = -1; // DC2_ROW_POISON
    int         poison_player = 0, poison_count = 0;
    std::string views_said[coop::kMaxPlayers];
    std::string last_said, floor_said, mode_said, bags_said, builders_said, sides_said;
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
    if (const char *way = std::getenv("DC2_ROW_ITEMS_WAY"); way != nullptr) {
        std::sscanf(way, "%d:%lld", &row.way_copy, &row.way_ms);
    }
    row.chest_say = std::getenv("DC2_ROW_CHEST_SAY") != nullptr;
    if (const char *chest = std::getenv("DC2_ROW_CHEST"); chest != nullptr) {
        char when[16]{};
        std::sscanf(chest, "%d:%lld:%15[a-z]", &row.chest_copy, &row.chest_from, when);
        row.chest_given = std::string(when) == "given";
        row.chest_cut = std::string(when) == "cut";
        const char *const out = std::getenv("DC2_ROW_CHEST_OUT");
        row.chest_out_ms = out != nullptr ? std::atoi(out) : row.chest_out_ms;
        row.chest_say = true;
    }
    if (const char *mode = std::getenv("DC2_ROW_MODE"); mode != nullptr) {
        std::sscanf(mode, "%d:%lld:%lld", &row.mode_copy, &row.mode_from, &row.mode_last);
    }
    if (const char *sides = std::getenv("DC2_ROW_SIDES_KEPT"); sides != nullptr) {
        std::sscanf(sides, "%d:%d:%lld:%lld", &row.sides_copy, &row.sides_map, &row.sides_from, &row.sides_later);
    }
    if (const char *looks = std::getenv("DC2_ROW_LOOKS"); looks != nullptr) {
        std::sscanf(looks, "%lld:%d", &row.looks_from, &row.looks);
    }
    if (const char *ground = std::getenv("DC2_ROW_GROUND"); ground != nullptr) {
        row.ground = ground;
    }
    if (const char *lists = std::getenv("DC2_ROW_FLOOR_LIST"); lists != nullptr) {
        row.lists = lists;
    }
    row.views = std::getenv("DC2_ROW_VIEWS") != nullptr;
    if (const char *poison = std::getenv("DC2_ROW_POISON"); poison != nullptr) {
        std::sscanf(poison, "%lld:%d:%d:%lld", &row.poison_at, &row.poison_player, &row.poison_count, &row.poison_from);
    }
    if (const char *bags = std::getenv("DC2_ROW_OWN_BAGS"); bags != nullptr) {
        std::istringstream each(bags);
        each >> row.bags_from;
        for (int &item : row.bags_item) {
            each >> item;
        }
    }
    if (const char *worn = std::getenv("DC2_ROW_OWN_WORN"); worn != nullptr) {
        row.bags_worn = std::atoi(worn);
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

// A player put on the building ground (DC2_ROW_GROUND="<frame>:<player> ..."): who comes to a Georama town stands on its road in, where the game opens
// no Georama mode (CheckWalkToEdit). At that frame of the group's, on every copy the player stands on; a copy that takes the frame again does it
// again (DC2_ROW_EDITOR's place is a copy's own tick, once). From the first such frame on every copy says who builds, as it changes.
void GroundFrame(const coop::link::Now &now) {
    CutRow &row = g_cut_row;
    if (row.ground.empty()) {
        return;
    }
    const long long    frame = now.next - 1;
    const bool         came = std::exchange(row.ground_next, static_cast<long long>(now.next)) != static_cast<long long>(now.next);
    long long          first = -1;
    std::istringstream setups(row.ground);
    for (std::string setup; setups >> setup;) {
        long long at_frame = 0;
        int       number = 0;
        if (std::sscanf(setup.c_str(), "%lld:%d", &at_frame, &number) != 2) {
            continue;
        }
        first = first < 0 ? at_frame : std::min(first, at_frame);
        const auto    player = coop::PlayerNo::FromNumber(number);
        CActionChara *body = came && frame == at_frame && player ? coop::BodyOf(*player) : nullptr;
        if (body == nullptr) {
            continue;
        }
        float at[4]{};
        body->GetPosition(at);
        const bool room = coop::sync::RowRoom(coop::sync::RowHouse(), at);
        if (room) {
            body->SetPosition(at);
        }
        char where[64];
        std::snprintf(where, sizeof where, " at=%.1f,%.1f", at[0], at[2]);
        Say("row: ground player=" + std::to_string(number) + " frame=" + std::to_string(frame) + " map=" +
            std::to_string(GetMainScene()->GetMainMapNo()) + " room=" + (room ? "1" : "0") + where);
    }
    if (first < 0 || frame < first) {
        return;
    }
    std::string said = std::string("open=") + (coop::AnyoneBuilds() ? "1" : "0") + " builds=";
    for (coop::PlayerNo player : coop::AllPlayers()) {
        said += coop::Builds(player) ? "1" : "0";
    }
    if (said != row.builders_said) {
        row.builders_said = said;
        Say("row: builders frame=" + std::to_string(frame) + " " + said);
    }
}

// A player's floor list opened where they stand on a floor (DC2_ROW_FLOOR_LIST="<frame>:<player> ..."), asked as the floor's own checks ask an event. By
// the group's frame, so a copy that takes the frame again does it again (DC2_ROW_EVENT's is a copy's own tick, once, and never while its player is
// away). No way out is taken (DC2_ROW_WORLD_MAP's floor list is: who leaves stands in no place till it is over, and meets nobody).
void FloorListFrame(const coop::link::Now &now) {
    CutRow             &row = g_cut_row;
    const long long    frame = now.next - 1;
    const bool         came = std::exchange(row.lists_next, static_cast<long long>(now.next)) != static_cast<long long>(now.next);
    std::istringstream setups(row.lists);
    for (std::string setup; came && setups >> setup;) {
        long long at_frame = 0;
        int       number = 0;
        if (std::sscanf(setup.c_str(), "%lld:%d", &at_frame, &number) != 2 || frame != at_frame) {
            continue;
        }
        const auto player = coop::PlayerNo::FromNumber(number);
        if (!player || coop::BodyOf(*player) == nullptr || coop::SessionRow(*player).away.away) {
            continue; // (not where this copy is)
        }
        const bool field = PortLoopNo == LOOP_DUNGEON && DngStatus.mode == DNG_STATUS_FIELD;
        if (field) {
            coop::AskFloorEvent(*player, DNG_EVENT_FLOOR_START);
        }
        Say("row: floor list player=" + std::to_string(number) + " frame=" + std::to_string(frame) + " asked=" + (field ? "1" : "0"));
    }
}

// What the player's hero has in the first slot; nullptr: they play no hero.
CGameDataUsed *WeaponOf(coop::PlayerNo player) {
    const std::optional<coop::HeroId> hero = coop::roster::PersonOf(player);
    return hero ? &GetUserDataMan()->chara_data[hero->chr_no()].equip[0] : nullptr;
}

// Each player with things of their own (DC2_ROW_OWN_BAGS="<frame> <player 1's item> <player 2's item> ..."): at that frame, everyone together, on
// every copy, one of its item into each player's bag and 1000 Gilda a player's number. From then on every copy says what each player in has, here
// or in another place, as it changes: its profile, its Gilda, and how many of each of those items. DC2_ROW_OWN_WORN=<player>: that player's hero puts
// its item on at that frame, and the line ends with what the hero has on, what it had on before, and how many of that each player in has.
void OwnBagsFrame(const coop::link::Now &now) {
    CutRow         &row = g_cut_row;
    const long long frame = now.next - 1;
    const bool      came = std::exchange(row.bags_next, static_cast<long long>(now.next)) != static_cast<long long>(now.next); // (each frame gives once: a replay does it again)
    if (row.bags_from < 0 || frame < row.bags_from) {
        return;
    }
    std::string said;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto live = coop::roster::In(player) ? coop::LiveBagOf(player) : std::nullopt;
        if (!live) {
            continue;
        }
        if (came && frame == row.bags_from) {
            coop::WithBagInGame(player, [](void *item) { GetUserDataMan()->GetItem(*static_cast<int *>(item), 1); }, &row.bags_item[player.row()]);
            *live->gilda = 1000 * player.number();
            if (CGameDataUsed *worn = player.number() == row.bags_worn ? WeaponOf(player) : nullptr) {
                row.bags_was = worn->item_no;
                PutOn(player, *worn, row.bags_item[player.row()]);
            }
        }
        const auto bag = coop::BagOf(player, 0);
        said += " p" + std::to_string(player.number()) + "=" + (bag ? bag->profile : "-") + ":" + std::to_string(*live->gilda);
        for (const int item : row.bags_item) {
            const auto of = item > 0 ? coop::BagOf(player, item) : std::nullopt;
            said += of ? ":" + std::to_string(of->count) : "";
        }
    }
    if (row.bags_was != 0) {
        const auto           worn = coop::PlayerNo::FromNumber(row.bags_worn);
        const CGameDataUsed *on = worn ? WeaponOf(*worn) : nullptr;
        said += " wears=" + (on != nullptr ? std::to_string(on->item_no) : "-") + " was=" + std::to_string(row.bags_was) + ":" + AllHold(row.bags_was) +
                " most=" + (on != nullptr ? std::to_string(static_cast<int>(on->data.weapon.whp.max)) : "-");
    }
    if (said != row.bags_said) {
        row.bags_said = said;
        Say("row: own bags frame=" + std::to_string(frame) + said);
    }
}

// A player poisoned on a floor before this place, cured as this floor starts, and poisoned here anew (DC2_ROW_POISON="<frame>:<player>:<count>:<from>"):
// at <frame> its count is under way, at <from> it is poisoned, each on every copy the player stands on, in a replay of that frame again. The game cures the
// poison of both heroes at every floor's start and leaves the count (userdata.cpp CheckItemDngKey, StatusParamStep), so the new poison goes on from it.
void PoisonFrame(const coop::link::Now &now) {
    CutRow    &row = g_cut_row;
    const long long frame = now.next - 1;
    const auto      player = frame == row.poison_at || frame == row.poison_from ? coop::PlayerNo::FromNumber(row.poison_player) : std::nullopt;
    if (!player || !coop::roster::In(*player) || coop::BodyOf(*player) == nullptr) {
        return;
    }
    auto *view = reinterpret_cast<CBattleCharaInfo *>(coop::swap::PlaceOf(*player, &BattleParamater));
    if (view != nullptr && view->chara_type == BATTLE_CHARA_HUMAN) {
        if (frame == row.poison_from) {
            view->chara_data.human->status_attr |= CHARA_STATUS_POISON;
        } else {
            view->poison_count = static_cast<s16>(row.poison_count);
        }
        Say("row: poison frame=" + std::to_string(frame) + " player=" + std::to_string(player->number()) + " count=" + std::to_string(view->poison_count));
    }
}

// Each player's battle view and its time as that player has them now, by name (DC2_ROW_VIEWS=1), as they change and at the first frame after a break in
// the frames (an arrival): what the sum has of a view is its hit points alone, so two copies' lines name what differs before those do.
void ViewsFrame(const coop::link::Now &now) {
    CutRow         &row = g_cut_row;
    const long long frame = now.next - 1;
    if (!row.views) {
        return;
    }
    if (const long long next = std::exchange(row.views_next, frame + 1); next != frame && next != frame + 1) { // (the same frame again: a loop that waits)
        for (std::string &said : row.views_said) {
            said.clear();
        }
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const unsigned char *at = coop::roster::In(player) ? coop::swap::ValueAt(player, &BattleParamater) : nullptr;
        if (at == nullptr) {
            continue;
        }
        CBattleCharaInfo view;
        std::memcpy(static_cast<void *>(&view), at, sizeof view);
        unsigned weapon = 0;
        for (std::size_t i = 0; i < sizeof view.weapon_param; ++i) {
            weapon = weapon * 31 + reinterpret_cast<const unsigned char *>(&view.weapon_param)[i];
        }
        std::string pow;
        for (const s16 each : view.magic_sword_pow) {
            pow += (pow.empty() ? "" : ",") + std::to_string(each);
        }
        unsigned time[2] = {}; // (the bits of a float and an int; ffffffff: no routine has bound it)
        for (int i = 0; i < 2; ++i) {
            const unsigned char *value = coop::swap::NamedValue(player, i == 0 ? "BattleParamater_Time" : "BattleParamater_TimeBand");
            time[i] = ~0u;
            if (value != nullptr) {
                std::memcpy(&time[i], value, sizeof time[i]);
            }
        }
        const CUserDataManager *user = GetUserDataMan();
        const auto              place = [&](const void *to) { // (an address as where it is in this copy's record)
            return to == nullptr ? -1LL : static_cast<long long>(reinterpret_cast<const char *>(to) - reinterpret_cast<const char *>(user));
        };
        char said[640];
        std::snprintf(said, sizeof said,
                      " chr=%d hp=%.9g/%.9g mons=%d npc=%d type=%d drain=%.9g,%.9g regen=%d poison=%d elem=%d charges=%d pow=%s weapon=%08x defence=%d hpat=%lld equipat=%lld itemat=%lld change=%.9g,%.9g "
                      "gauge=%.9g/%.9g prev=%.9g/%.9g time=%08x band=%08x",
                      view.chr_no, static_cast<double>(view.hp != nullptr ? view.hp->now : -1.0f), static_cast<double>(view.hp != nullptr ? view.hp->max : -1.0f), view.user_mons_id, view.now_npc, view.chara_type, static_cast<double>(view.robo_hp_drain), static_cast<double>(view.monster_hp_drain), view.regen_count,
                      view.poison_count, view.magic_sword_elem, view.magic_sword_num, pow.c_str(), weapon, view.defence, place(view.hp), place(view.equip), place(view.active_item),
                      static_cast<double>(view.hp_change_frames), static_cast<double>(view.hp_change_step), static_cast<double>(view.disp_hp), static_cast<double>(view.disp_hp_max),
                      static_cast<double>(view.prev_hp), static_cast<double>(view.prev_hp_max), time[0], time[1]);
        if (row.views_said[player.row()] != said) {
            row.views_said[player.row()] = said;
            Say("row: view frame=" + std::to_string(frame) + " player=" + std::to_string(player.number()) + said);
        }
    }
}

// An item on its way as the link goes, or as its receiver quits (DC2_ROW_ITEMS_WAY): once, as the step that gives it is taken and not run yet. After that
// step the receiver's own copy asks for the landing with its next input, and that one is lost here, as in a cut.
void ItemsWayFrame(const coop::link::Now &now) {
    CutRow &row = g_cut_row;
    bool    gives = false;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        gives = gives || coop::ActsWait(player, coop::ActKind::kItemGive) || coop::ActsWait(player, coop::ActKind::kItemAnswer);
    }
    if (row.way_copy != coop::testhooks::ThisCopy() || !gives) {
        return;
    }
    row.way_copy = 0;
    Say("row: items way copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(now.next - 1) + " ms=" + std::to_string(row.way_ms));
    if (row.way_ms == 0) {
        std::exit(0); // (as DC2_ROW_QUIT)
    }
    coop::link::CutForTest(row.way_ms);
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

// Parts made and put while the Georama mode is open (DC2_ROW_MODE; the row's pads open and end it): together three made and one put; then, the
// mode open still, each side of the cut makes one more and puts one, copy c's on the town's last spot, the other's on the middle one. By the
// group's frame alone: a copy that comes back takes the other's frames again, and does as it did.
void ModeFrame(const coop::link::Now &now) {
    CutRow &row = g_cut_row;
    if (row.mode_copy == 0) {
        return;
    }
    const long long frame = now.next - 1;
    if (frame == row.mode_from) {
        row.mode_part = coop::sync::RowHouse();
        Say("row: mode makes frame=" + std::to_string(frame) + " part=" + std::to_string(row.mode_part) + " put=" +
            std::to_string(coop::sync::RowMakes(row.mode_part, 3, coop::sync::RowSpot::kFirst) ? 1 : 0));
    }
    if (row.mode_last >= 0 && frame == row.mode_last - 1) {
        coop::sync::RowHold(row.mode_part, coop::sync::RowHeld(row.mode_part) + 1);
    }
    if (row.mode_last >= 0 && (frame == row.mode_last || (frame == row.mode_from + kModeActs && !now.cut_off))) {
        Say("row: mode paints frame=" + std::to_string(frame) + " done=" + std::to_string(coop::sync::RowPaints(row.mode_part, frame != row.mode_last) ? 1 : 0));
    }
    if (frame == row.mode_from + kModeActs) {
        Say("row: mode acts copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(frame) + " put=" +
            std::to_string(coop::sync::RowMakes(row.mode_part, 1, now.cut_off ? coop::sync::RowSpot::kLast : coop::sync::RowSpot::kSame) ? 1 : 0));
    }
    const std::string said = std::string("open=") + (coop::sync::ThingsLooked() ? "0" : "1") + coop::sync::RowThings(row.mode_part);
    if (said != row.mode_said) {
        row.mode_said = said;
        Say("row: mode frame=" + std::to_string(frame) + " " + said);
    }
}

// A map's chests marked opened on each side of a cut (DC2_ROW_SIDES_KEPT), the place whatever it is: at frame <from> the first by the side cut off (or gone by a door), the
// second by the other, which marks the third at <later>. By the group's frame alone, as ModeFrame: a copy that comes back by an anchor takes the
// group's frames again and does as the group did.
void SidesFrame(const coop::link::Now &now) {
    CutRow &row = g_cut_row;
    if (row.sides_copy == 0) {
        return;
    }
    const long long frame = now.next - 1;
    const bool      apart = now.cut_off || now.parted;
    if (frame == row.sides_from) {
        coop::sync::SetMapBit(row.sides_map, apart ? 0 : 1);
        Say("row: sides acts copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(frame) + " cut=" + (apart ? "1" : "0"));
    }
    if (frame == row.sides_later && !apart) {
        coop::sync::SetMapBit(row.sides_map, 2);
        Say("row: sides later copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(frame));
    }
    std::string said = "chests=";
    for (int bit = 0; bit < 3; ++bit) {
        said += coop::sync::MapBit(row.sides_map, bit) ? '1' : '0';
    }
    if (said != row.sides_said) {
        row.sides_said = said;
        Say("row: sides frame=" + std::to_string(frame) + " " + said);
    }
}

// Each floor chest (DC2_ROW_CHEST_SAY), as it changes: its state, its lid, and its item in each player's bag. An opening
// by the game's own scene: its chest marked opened, then its item given, then the end of its event.
void ChestFrame(const coop::link::Now &now) {
    CutRow &row = g_cut_row;
    if (!row.chest_say || PortLoopNo != LOOP_DUNGEON || TreasureBoxMan == nullptr || now.arriving) {
        return;
    }
    for (int i = 0; i < TREASURE_BOX_MAX; ++i) {
        const CTreasureBox &box = TreasureBoxMan->box[i];
        if (box.state == TREASURE_BOX_STATE_NONE && row.chest_said[i].empty()) {
            continue; // (no chest in that slot)
        }
        const std::string said = "state=" + std::to_string(box.state) + " lid=" + std::to_string(box.lid_open >= 1.0f ? 1 : 0) + " item=" +
                                 std::to_string(box.item[0]) + " has=" + AllHold(box.item[0]) + " event=" + (DngStatus.mode == DNG_STATUS_EVENT ? "1" : "0");
        if (said != row.chest_said[i]) {
            row.chest_said[i] = said;
            Say("row: chest frame=" + std::to_string(now.next - 1) + " box=" + std::to_string(i) + " cut=" + (now.cut_off ? "1" : "0") + " " + said);
        }
    }
}

// A chest opened by the game's own scene on a cut copy (DC2_ROW_CHEST=<c>:<from>:<shown|given|cut>): copy c's, cut off past frame <from>, stands its
// player 15 from the nearest shut chest with a bag's item ("row: chest placed", the row's presses open it: DC2_ROW_PRESSES<c>), and its cable is
// back (CutForTest 0) as the scene marks the chest opened (shown) or as its item comes into the player's bag (given), the scene still on. cut: copy c is not cut
// off before it, and its cable goes out for DC2_ROW_CHEST_OUT ms (5000) as the scene marks the chest opened ("row: chest cable out").
void ChestCase(const coop::link::Now &now) {
    CutRow                             &row = g_cut_row;
    const std::optional<coop::PlayerNo> own = coop::testhooks::LinkSeats().FirstOf(row.chest_copy);
    const bool here = coop::testhooks::ThisCopy() == row.chest_copy;
    if ((!here && !row.chest_cut) || !own || PortLoopNo != LOOP_DUNGEON || TreasureBoxMan == nullptr || row.chest_back) {
        return;
    }
    const auto held = [&](int item_no) {
        const std::optional<coop::PlayerBag> bag = coop::BagOf(*own, item_no);
        return bag ? bag->count : 0;
    };
    if (row.chest_box < 0) {
        CActionChara *body = coop::BodyOf(*own);
        if ((!now.cut_off && !row.chest_cut) || now.next <= row.chest_from || body == nullptr) {
            return;
        }
        float here[4]{}, at[4]{};
        body->GetPosition(here);
        float nearest = 1e30f;
        for (int i = 0; i < TREASURE_BOX_MAX; ++i) {
            CTreasureBox &box = TreasureBoxMan->box[i];
            const int     item_no = box.item[0];
            float         pos[4]{};
            box.GetPosition(pos);
            const float away = (pos[0] - here[0]) * (pos[0] - here[0]) + (pos[2] - here[2]) * (pos[2] - here[2]);
            if (box.state == TREASURE_BOX_STATE_UNOPENED && (box.flags & TREASURE_BOX_FLAG_MIMIC) == 0 && item_no > 0 && item_no != ITEM_ID_MAP &&
                item_no != ITEM_ID_MAGIC_CRYSTAL && GetItemDataType(item_no) != ITEM_DATA_DUNGEON_KEY && away < nearest) {
                nearest = away;
                row.chest_box = i;
                std::copy(std::begin(pos), std::end(pos), std::begin(at));
            }
        }
        if (row.chest_box < 0) {
            row.chest_back = true;
            Say("row: chest none");
            return;
        }
        body->SetPosition(at[0] + 15.0f, at[1], at[2]);
        coop::testhooks::RowStoodAtChest(row.chest_box);
        row.chest_had = held(TreasureBoxMan->box[row.chest_box].item[0]);
        Say("row: chest placed copy=" + std::to_string(row.chest_copy) + " box=" + std::to_string(row.chest_box) + " frame=" + std::to_string(now.next - 1) +
            " item=" + std::to_string(TreasureBoxMan->box[row.chest_box].item[0]) + " num=" + std::to_string(TreasureBoxMan->box[row.chest_box].num[0]) +
            " has=" + AllHold(TreasureBoxMan->box[row.chest_box].item[0])); // (num: how many the scene gives, dng_event.cpp TreasureBoxMan's num[0])
        return;
    }
    if (!here) {
        return; // (cut: every copy placed the player on one frame, as they still play together)
    }
    const CTreasureBox &box = TreasureBoxMan->box[row.chest_box];
    const bool          given = held(box.item[0]) > row.chest_had;
    if (row.chest_given ? given : box.state != TREASURE_BOX_STATE_UNOPENED && !given) {
        row.chest_back = true;
        coop::link::CutForTest(row.chest_cut ? row.chest_out_ms : 0);
        Say(std::string(row.chest_cut ? "row: chest cable out" : "row: chest cable back") + " frame=" + std::to_string(now.next - 1) + " state=" + std::to_string(box.state) + " given=" + (given ? "1" : "0"));
    }
}

void CutRowFrame(const coop::link::Now &now, long long row_tick) {
    ReadCutRow();
    ItemsWayFrame(now);
    LastFrame(now, row_tick);
    FloorFrame(now);
    ModeFrame(now);
    SidesFrame(now);
    if (g_cut_row.looks > 0 && !now.cut_off && now.next - 1 >= g_cut_row.looks_from) { // (once: a long absence's looks, on the copy that stayed)
        coop::link::LooksForTest(std::exchange(g_cut_row.looks, 0));
        Say("row: looks added frame=" + std::to_string(now.next - 1));
    }
    OwnBagsFrame(now);
    PoisonFrame(now);
    ViewsFrame(now);
    GroundFrame(now);
    FloorListFrame(now);
    ChestCase(now);
    ChestFrame(now);
}
} // namespace
