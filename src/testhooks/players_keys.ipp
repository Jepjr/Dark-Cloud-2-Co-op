// DC2_ROW_QUICK="<tick>:<item>*<n>,<item>*<n>,<item>*<n>": those piles in Monica's three active places. DC2_ROW_WORK="<tick>:<level>:<points>:
// <synthesis>:<life>": her weapon in hand at that level with those points, her life's most that. DC2_ROW_HAD="<tick>": the story at progress 8 with
// Monica in its party, by the game's own join, and ten ticks later out again (the hero the story had before). With either, as it changes: "row: monica tick=<t>
// party=<bits> lent=<bits> <item>=<player 1's>/<player 2's>/<on her> ... weapon=<item> level=<n> points=<n> synthesis=<n> life=<n>".
void MonicaRow(long long tick) {
    const char *quick = std::getenv("DC2_ROW_QUICK"), *work = std::getenv("DC2_ROW_WORK");
    CUserDataManager *user = GetUserDataMan();
    if ((quick == nullptr && work == nullptr) || user == nullptr) {
        return;
    }
    CHARA_DATA        &monica = user->chara_data[USER_CHARA_MONICA];
    WEAPON_USED       &weapon = monica.equip[CHARA_EQUIP_MELEE].data.weapon;
    int                items[3]{}, counts[3]{}, at = 0, level = 0, points = 0, synthesis = 0, life = 0;
    const bool         piles = quick != nullptr && std::sscanf(quick, "%d:%d*%d,%d*%d,%d*%d", &at, &items[0], &counts[0], &items[1], &counts[1], &items[2], &counts[2]) == 7;
    if (piles && !g_row.quick_put && tick >= at) {
        g_row.quick_put = true;
        for (int i = 0; i < 3; ++i) {
            user->CopyGameData(&monica.active_item[i], items[i]);
            monica.active_item[i].AddNum(counts[i] - monica.active_item[i].GetNum(), 1);
        }
    }
    if (work != nullptr && !g_row.work_put && std::sscanf(work, "%d:%d:%d:%d:%d", &at, &level, &points, &synthesis, &life) == 5 && tick >= at) {
        g_row.work_put = true;
        weapon.level = static_cast<s16>(level);
        weapon.abs.now = static_cast<float>(points);
        weapon.fusion_point = static_cast<s16>(synthesis);
        monica.hp.max = static_cast<float>(life);
    }
    if (const char *had = std::getenv("DC2_ROW_HAD"); had != nullptr && g_row.had_steps < 2 && tick >= std::atoi(had) + 10 * g_row.had_steps) {
        if (g_row.had_steps++ == 0) {
            GetSaveData()->game_progress = 8;
            user->JoinPartyMember(USER_CHARA_MONICA);
        } else {
            user->LeavePartyMember(USER_CHARA_MONICA);
        }
    }
    std::string now = "party=" + std::to_string(static_cast<int>(user->party_member)) + " lent=" + std::to_string(coop::loan::LentBits());
    for (int i = 0; piles && i < 3; ++i) {
        now += " " + std::to_string(items[i]) + "=";
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (const auto bag = coop::BagOf(player, items[i])) {
                now += std::to_string(bag->count) + "/";
            }
        }
        int on = 0;
        for (CGameDataUsed &place : monica.active_item) {
            on += place.item_no == items[i] ? place.GetNum() : 0;
        }
        now += std::to_string(on);
    }
    now += " weapon=" + std::to_string(static_cast<int>(monica.equip[CHARA_EQUIP_MELEE].item_no)) + " level=" + std::to_string(static_cast<int>(weapon.level)) +
           " points=" + std::to_string(static_cast<int>(weapon.abs.now)) + " synthesis=" + std::to_string(static_cast<int>(weapon.fusion_point)) +
           " life=" + std::to_string(static_cast<int>(monica.hp.max));
    if (now != g_row.monica_line) {
        g_row.monica_line = now;
        Say("row: monica tick=" + std::to_string(tick) + " " + now);
    }
}

// DC2_ROW_BAG="<tick>:<player>:<place>:<item>*<n>,<item>*<n>...": the player's bag emptied, then those piles in it from that place on, each a pile of its own.
void PutBag(long long tick) {
    const char *text = std::getenv("DC2_ROW_BAG");
    int         at = 0, number = 0, place = 0, read = 0;
    if (g_row.bag_put || text == nullptr || std::sscanf(text, "%d:%d:%d:%n", &at, &number, &place, &read) < 3 || tick < at) {
        return;
    }
    const auto player = coop::PlayerNo::FromNumber(number);
    if (!player || coop::BodyOf(*player) == nullptr) {
        return;
    }
    g_row.bag_put = true;
    struct Piles {
        const char *text;
        int         place;
    } piles{text + read, place};
    coop::WithBagInGame(*player, [](void *arg) {
        Piles            &all = *static_cast<Piles *>(arg);
        CUserDataManager *user = GetUserDataMan();
        for (CGameDataUsed &one : user->used_data) {
            one.Init();
        }
        int item = 0, count = 0;
        for (; all.text != nullptr && std::sscanf(all.text, "%d*%d", &item, &count) == 2 && all.place < user->GetItemBoardMaxNum(ITEM_BOARD_MAIN); ++all.place) {
            user->CopyGameData(&user->used_data[all.place], item);
            user->used_data[all.place].AddNum(count - user->used_data[all.place].GetNum(), 1);
            all.text = std::strchr(all.text, ',');
            all.text = all.text != nullptr ? all.text + 1 : nullptr;
        }
    }, &piles);
    Say("row: bag put player " + std::to_string(number) + " tick=" + std::to_string(tick));
}

// DC2_ROW_FIND: the player gets the item by the game's own GetItem, as a chest gives it; " fit=<n>": GetItem's answer, how many went into
// the board's own places (the rest into its overflow places, by the game's GetOverItem).
void FindItem(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    if (const auto player = coop::PlayerNo::FromNumber(setup.player); player && coop::BodyOf(*player) != nullptr) { // (one elsewhere finds it on its own copy)
        int found[2] = {static_cast<int>(setup.value), 0}; // (the item, and how many fit)
        coop::WithBagInGame(*player, [](void *arg) { static_cast<int *>(arg)[1] = GetUserDataMan()->GetItem(static_cast<int *>(arg)[0], 1); }, found);
        Say("row: found player " + std::to_string(setup.player) + " item=" + std::to_string(found[0]) + " tick=" + std::to_string(tick) + " fit=" +
            std::to_string(found[1]));
    }
}

} // namespace

// DC2_ROW_HAT_FLIES=1: as the first load out of a floor starts, whatever way out was taken, every player's hero has its hat on its way to its head, the
// place empty, as the item page's Equip has it for some 7 steps (test_downs.py). Once; linked, so before the same frame of the world on every copy.
void coop::testhooks::RowHatsFly() {
    CUserDataManager *const user = GetUserDataMan();
    if (std::getenv("DC2_ROW_HAT_FLIES") == nullptr || g_row.hats_flown || user == nullptr || !coop::link::Status().linked || coop::CurrentPlace() != coop::Place::kDungeon) {
        return;
    }
    g_row.hats_flown = true;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const std::optional<coop::HeroId> hero = coop::roster::In(player) ? coop::roster::PersonOf(player) : std::nullopt;
        if (!hero) {
            continue;
        }
        CGameDataUsed                &hat = user->chara_data[hero->chr_no()].equip[CHARA_EQUIP_HEAD];
        coop::PlayerUserData::Flight &flight = coop::SessionRow(player).user.flights.front();
        Say("row: hat flies player " + std::to_string(player.number()) + " item=" + std::to_string(hat.item_no));
        std::memcpy(flight.item.data(), static_cast<const void *>(&hat), flight.item.size());
        hat.Init();
        flight.active = 1;
        flight.mode = 0;
        flight.dest_kind = static_cast<std::uint8_t>(coop::ActPlaceKind::kEquip);
        flight.dest_no = CHARA_EQUIP_HEAD;
        flight.dest_hero = static_cast<std::uint8_t>(hero->chr_no());
    }
}

namespace {

// ... and, with either, where each player's board holds DC2_ROW_ITEM, said as it changes: how many, and how many past its own places.
void SayKeys(long long tick) {
    if (coop::InPass()) { // (a frame drawn inside a player's pass, as the event menu's picture: the game's record is that player's then)
        return;
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto bag = coop::LiveBagOf(player);
        if (!bag || (g_row.fills.empty() && g_row.finds.empty() && g_row.way_finds.empty() && g_row.act_finds.empty())) {
            continue;
        }
        int holds = 0, over = 0;
        for (int i = 0; i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
            CGameDataUsed place;
            std::memcpy(static_cast<void *>(&place), bag->board + static_cast<std::size_t>(i) * sizeof place, sizeof place);
            holds += place.item_no == g_row.item ? place.GetNum() : 0;
            over += place.item_no == g_row.item && i >= GetNowBagMax(ITEM_BOARD_MAIN) ? place.GetNum() : 0;
        }
        const std::string now = "holds=" + std::to_string(holds) + " over=" + std::to_string(over);
        if (now != g_row.keys_said[player.row()]) {
            g_row.keys_said[player.row()] = now;
            Say("row: keys " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " " + now);
        }
    }
}

// DC2_ROW_ROD: the player gets the item as FindItem gives it, then it changes places with what stands beside the player's Fishing Rod (the
// second setup's: after the first's), so a row's keys find them side by side.
void FindBesideRod(LocalRow::Setup &setup, long long tick) {
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    FindItem(setup, tick);
    if (!player || coop::BodyOf(*player) == nullptr) {
        return;
    }
    int item[2] = {static_cast<int>(setup.value), 1 + static_cast<int>(&setup - g_row.rods.data())};
    coop::WithBagInGame(*player, [](void *arg) {
        CUserDataManager *user = GetUserDataMan();
        const int         wanted = static_cast<int *>(arg)[0], beside = static_cast<int *>(arg)[1], places = GetNowBagMax(ITEM_BOARD_MAIN);
        int               rod = -1, item = -1;
        for (int i = places - 1; i >= 0; --i) {
            rod = user->used_data[i].item_no == ITEM_ID_FISHING_ROD ? i : rod;
            item = user->used_data[i].item_no == wanted ? i : item;
        }
        if (rod >= 0 && item >= 0 && rod + beside < places && item != rod + beside) {
            CGameDataUsed spare;
            spare.CopyGameData(&user->used_data[rod + beside]);
            user->used_data[rod + beside].CopyGameData(&user->used_data[item]);
            user->used_data[item].CopyGameData(&spare);
        }
    }, item);
}

// DC2_ROW_FISH_END: a fishing that has run so many of the world's steps ends by the game's own way out, in the fisher's pass, after one
// step of the world on every copy. One that ended before, or none: nothing.
void EndFishing() {
    const std::optional<coop::PlayerNo> fisher = coop::FirstFisher();
    if (g_row.fish_end <= 0 || !fisher) {
        g_row.fish_from = -1;
        return;
    }
    const long long now = static_cast<long long>(coop::WorldSteps());
    if (g_row.fish_from < 0) {
        g_row.fish_from = now;
    }
    if (now - g_row.fish_from >= g_row.fish_end) {
        coop::rod::StopFishing(*fisher);
        Say("row: fishing of player " + std::to_string(fisher->number()) + " ended after " + std::to_string(now - g_row.fish_from) + " steps");
        g_row.fish_from = -1;
    }
}

// ... and with it, as they change: the melee weapon in each hero's record, the Fishing Rod's bait, and every place of the player's board.
void SayRods(long long tick) {
    if (g_row.rods.empty() || GetUserDataMan() == nullptr || coop::InPass()) {
        return;
    }
    CUserDataManager *user = GetUserDataMan();
    const std::string worn = "melee=" + std::to_string(user->chara_data[USER_CHARA_MAX].equip[CHARA_EQUIP_MELEE].item_no) + "," +
                             std::to_string(user->chara_data[USER_CHARA_MONICA].equip[CHARA_EQUIP_MELEE].item_no) + " bait=" +
                             std::to_string(user->esa[0].item_no) + "x" + std::to_string(user->esa[0].GetNum());
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto bag = coop::LiveBagOf(player);
        if (!bag) {
            continue;
        }
        std::string board;
        for (int i = 0; i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
            CGameDataUsed place;
            std::memcpy(static_cast<void *>(&place), bag->board + static_cast<std::size_t>(i) * sizeof place, sizeof place);
            if (place.item_no > 0) {
                board += (board.empty() ? "" : ",") + std::to_string(i) + ":" + std::to_string(place.item_no) + "x" + std::to_string(place.GetNum());
            }
        }
        const std::string now = worn + " bag=" + (board.empty() ? "-" : board);
        if (now != g_row.rods_said[player.row()]) {
            g_row.rods_said[player.row()] = now;
            Say("row: rod " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " " + now);
        }
    }
}

// DC2_ROW_SEAL_PICK=<seal>: the floor a floor list's pick names gets that seal in the list's own table (1: only Monica may enter, 2: only Max), before
// the list asks the floor's seal: "row: seal pick floor=<f> seal=<s>".
void SealThePick(int floor) {
    DNG_BATTLE_AREA *const  area = menu_GetBattleAreaScene();
    DNGMAP_ROOM_INFO *const info = area != nullptr ? area->floor_manager.GetDngMapFloorInfo(floor) : nullptr;
    const int               seal = std::atoi(std::getenv("DC2_ROW_SEAL_PICK"));
    if (info != nullptr) {
        info->seal = static_cast<signed char>(seal);
        Say("row: seal pick floor=" + std::to_string(floor) + " seal=" + std::to_string(seal));
    }
}
