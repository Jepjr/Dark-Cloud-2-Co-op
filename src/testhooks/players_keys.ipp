// players_keys.ipp: the key items' rows: a full board, an item found, the list everyone shares (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-17.
// DC2_ROW_FILL: the free places of the player's board, all but so many, take a boiled fish each (the Use Item window lists none of them);
// below 0: so many of those places are free again. With DC2_ROW_FILL_ALL=1 the places beyond the bag's own (a find's overflow) too.
void FillBag(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    int        left = static_cast<int>(setup.value);
    if (!player) {
        return;
    }
    coop::WithBagInGame(*player, [](void *arg) {
        int              &keep = *static_cast<int *>(arg);
        CUserDataManager *user = GetUserDataMan();
        const auto        board = std::getenv("DC2_ROW_FILL_ALL") != nullptr ? ITEM_BOARD_ALL : ITEM_BOARD_MAIN;
        for (int i = user->GetItemBoardMaxNum(board) - 1; i >= 0; --i) {
            CGameDataUsed &place = user->used_data[i];
            if (keep < 0) {
                if (place.item_no == ITEM_ID_BOILED_FISH) {
                    place.Init();
                    if (++keep == 0) {
                        return;
                    }
                }
                continue;
            }
            if (place.item_no > 0 || (keep > 0 && keep-- > 0)) {
                continue;
            }
            place.item_type = ITEM_DATA_BOILED;
            place.used_type = USED_ITEM_TYPE_BOILED;
            place.item_no = ITEM_ID_BOILED_FISH;
        }
    }, &left);
    Say("row: filled player " + std::to_string(setup.player) + " tick=" + std::to_string(tick));
}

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

// DC2_ROW_FIND_ON_WAY: the same, for setup.player, while an item player setup.tick's own menu set on its way flies to its board.
void FindOnWay(LocalRow::Setup &setup, long long tick) {
    const auto flier = coop::PlayerNo::FromNumber(static_cast<int>(setup.tick));
    if (!flier) {
        return;
    }
    for (const coop::PlayerUserData::Flight &flight : coop::SessionRow(*flier).user.flights) {
        if (!setup.done && flight.active != 0 && flight.dest_kind == static_cast<std::uint8_t>(coop::ActPlaceKind::kBoard)) {
            Say("row: on its way to place " + std::to_string(static_cast<int>(flight.dest_no)) + " of player " + std::to_string(flier->number()));
            FindItem(setup, tick);
        }
    }
}

// DC2_ROW_FIND_ON_ACTS: the same, in the step that runs the first of player setup.tick's own menu's acts that name a place its menu saw free, before they run.
void FindOnActs(coop::PlayerNo flier, const coop::PlayerActs &acts) {
    const auto free = [](const coop::ActPlace &place) { return place.kind == coop::ActPlaceKind::kBoard && place.hero == coop::ActPlace::kSeenFree; };
    for (LocalRow::Setup &setup : g_row.act_finds) {
        for (int i = 0; i < acts.count && !setup.done && flier.number() == setup.tick; ++i) {
            const coop::PlayerAct &act = acts.list[static_cast<std::size_t>(i)];
            if (act.kind < coop::ActKind::kFishPut && (free(act.a) || free(act.b) || free(act.c))) {
                Say("row: a place seen free by player " + std::to_string(flier.number()) + " in act " + std::to_string(static_cast<int>(act.kind)));
                FindItem(setup, static_cast<long long>(coop::link::Status().next));
            }
        }
    }
}

// DC2_ROW_FLIGHT: an item (value) of the player's own menu on its way to the first free place of its bag, as a menu ended from outside leaves it
// (spec s10-menu-ended-hand); value 0: what is on its way lands, as an ending lands it.
void LeaveFlight(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    if (!player) {
        return;
    }
    if (setup.value <= 0.0f) {
        coop::MenuItemsHome(*player);
        Say("row: flights landed player " + std::to_string(setup.player) + " tick=" + std::to_string(tick));
        return;
    }
    struct Lift {
        int                           item_no;
        coop::PlayerUserData::Flight &flight;
    } lift{static_cast<int>(setup.value), coop::SessionRow(*player).user.flights.back()};
    coop::WithBagInGame(*player, [](void *arg) {
        Lift                &to = *static_cast<Lift *>(arg);
        CUserDataManager    *user = GetUserDataMan();
        CGameDataUsed *const place = user->SearchSpaceUsedDataPtr();
        if (place == nullptr || user->GetItem(to.item_no, 1) != 1 || place->item_no != to.item_no) {
            return;
        }
        std::memcpy(to.flight.item.data(), static_cast<const void *>(place), to.flight.item.size());
        place->Init();
        to.flight.active = 1;
        to.flight.mode = 0;
        to.flight.dest_kind = static_cast<std::uint8_t>(coop::ActPlaceKind::kBoard);
        to.flight.dest_no = static_cast<std::uint8_t>(place - user->used_data);
    }, &lift);
    Say("row: flight left player " + std::to_string(setup.player) + " item=" + std::to_string(lift.item_no) + " active=" + std::to_string(static_cast<int>(lift.flight.active)) +
        " place=" + std::to_string(static_cast<int>(lift.flight.dest_no)) + " tick=" + std::to_string(tick));
}

// DC2_ROW_FIND_ON_LEAVE: the same, in the very step a way out is asked: called by the link between that step and the parting (a frame's end,
// where the other setups act, comes after it).
void FindOnLeave() {
    for (LocalRow::Setup &setup : g_row.leave_finds) {
        if (!setup.done) {
            FindItem(setup, static_cast<long long>(coop::link::Status().next));
        }
    }
}

// DC2_ROW_KEY_LIST: once, every item everyone shares, by its name, and how many the world has; then, as it changes, how many of each the
// world and each player's board have.
void SayKeyList(long long tick) {
    if (!g_row.key_list || GetUserDataMan() == nullptr || coop::InPass()) {
        return;
    }
    for (int item_no = 1; item_no < ITEM_NO_MAX && !g_row.key_list_said; ++item_no) {
        if (coop::keys::Shared(item_no)) {
            const CDataCommon *common = GetCommonItemData(item_no);
            const char        *name = GetItemMessage(item_no);
            Say("row: key item " + std::to_string(item_no) + " kind=" + std::to_string(GetItemDataType(item_no)) + " most=" +
                std::to_string(common->max_num) + " stack=" + std::to_string(common->stack_num) + " discard=" +
                ((common->attribute & ITEM_ATTRIBUTE_TRUSH) != 0 ? "1" : "0") + " has=" + std::to_string(coop::keys::CountOf(item_no)) +
                " name=" + (name != nullptr ? name : "-"));
        }
    }
    g_row.key_list_said = true;
    const auto counted = [](auto &&count) {
        std::string each;
        for (int item_no = 1; item_no < ITEM_NO_MAX; ++item_no) {
            if (const int n = coop::keys::Shared(item_no) ? count(item_no) : 0; n > 0) {
                each += (each.empty() ? "" : ",") + std::to_string(item_no) + ":" + std::to_string(n);
            }
        }
        return each.empty() ? std::string("-") : each;
    };
    std::string now = "list=" + counted([](int item_no) { return coop::keys::CountOf(item_no); });
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (const auto bag = coop::LiveBagOf(player)) {
            int has[ITEM_NO_MAX]{};
            for (int i = 0; i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
                CGameDataUsed place;
                std::memcpy(static_cast<void *>(&place), bag->board + static_cast<std::size_t>(i) * sizeof place, sizeof place);
                has[place.item_no > 0 && place.item_no < ITEM_NO_MAX ? place.item_no : 0] += place.GetNum();
            }
            now += " " + std::to_string(player.number()) + "=" + counted([&](int item_no) { return has[item_no]; });
        }
    }
    if (now != g_row.key_world_said) {
        g_row.key_world_said = now;
        Say("row: key world tick=" + std::to_string(tick) + " " + now);
    }
}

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

// DC2_ROW_SEAL: the floor the save names, as its load begins (CoopSeamLoadFloor), before the game reads its seal (IsSealFloor).
// The list's pick names its floor: the save names the one its players stand on until the pick is taken.
void SealTheFloor(int floor) {
    DNG_BATTLE_AREA *const area = menu_GetBattleAreaScene(); // (the list's table, in a town too)
    if (area == nullptr || g_row.seals.empty()) {
        return;
    }
    LocalRow::Setup  &setup = g_row.seals.front();
    DNGMAP_ROOM_INFO *info = area->floor_manager.GetDngMapFloorInfo(floor);
    if (info == nullptr) {
        Say("row: seal nowhere (floor " + std::to_string(floor) + " is in no table)");
        return;
    }
    info->seal = static_cast<signed char>(setup.value);
    GetUserDataMan()->JoinPartyMember(USER_CHARA_MONICA);
    GetUserDataMan()->EnableCharaChange(USER_CHARA_MONICA);
    g_row.seal_scroll = !setup.done;
    setup.done = true;
    Say("row: seal set floor=" + std::to_string(floor) + " seal=" + std::to_string(static_cast<int>(setup.value)) + " player=" + std::to_string(setup.player));
}
void SealFloor() {
    const CSaveDataDungeon &save = GetSaveData()->save_dungeon;
    SealTheFloor(save.floor_id[save.stage_id]);
}

// ... and, on the first frame after that load, its player's scroll, in its bag's first place. Not in the load itself: that is inside the
// way's taker's pass, whose end puts the taker's live bag over its record, where WithBagInGame had put the scroll.
void GiveScroll() {
    const auto player = g_row.seal_scroll ? coop::PlayerNo::FromNumber(g_row.seals.front().player) : std::nullopt;
    if (!player || coop::InPass()) {
        return;
    }
    g_row.seal_scroll = false;
    coop::WithBagInGame(*player, [](void *) {
        CUserDataManager *const user = GetUserDataMan();
        user->GetItem(ITEM_ID_SEAL_BREAKING_SCROLL, 1);
        for (CGameDataUsed &place : user->used_data) {
            if (place.item_no == ITEM_ID_SEAL_BREAKING_SCROLL && &place != &user->used_data[0]) {
                std::swap_ranges(reinterpret_cast<unsigned char *>(&place), reinterpret_cast<unsigned char *>(&place + 1),
                                 reinterpret_cast<unsigned char *>(&user->used_data[0]));
                break;
            }
        }
    }, nullptr);
}

void SealLine(long long tick) {
    if (g_row.seals.empty() || BattleAreaScene == nullptr || coop::CurrentPlace() != coop::Place::kDungeon) {
        return;
    }
    const std::string said = " status=" + std::to_string(static_cast<int>(BattleAreaScene->floor_status)) + " field=" + (coop::WorldInField() ? "1" : "0");
    if (said != g_row.seal_said) {
        g_row.seal_said = said;
        Say("row: seal tick=" + std::to_string(tick) + said);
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

// DC2_ROW_ROD_POINTS: the points a catch gives, to the player's Fishing Rod wherever it is, by the game's own AddFusionPoint.
void GiveRodPoints(LocalRow::Setup &setup) {
    setup.done = true;
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    if (!player) {
        return;
    }
    int points = static_cast<int>(setup.value);
    coop::WithBagInGame(*player, [](void *arg) {
        CUserDataManager *user = GetUserDataMan();
        for (CGameDataUsed &place : user->used_data) {
            if (place.IsFishingRod()) {
                place.AddFusionPoint(*static_cast<int *>(arg));
                return;
            }
        }
        for (CHARA_DATA &hero : user->chara_data) {
            if (hero.equip[CHARA_EQUIP_MELEE].IsFishingRod()) {
                hero.equip[CHARA_EQUIP_MELEE].AddFusionPoint(*static_cast<int *>(arg));
                return;
            }
        }
    }, &points);
}

// ... and every rod in the player's bag and on a hero, its points and its five parameters, as they change.
void SayRodPoints(long long tick) {
    if (g_row.rod_points.empty() || GetUserDataMan() == nullptr || coop::InPass()) {
        return;
    }
    const auto of = [](const std::string &where, CGameDataUsed &rod) {
        std::string said = where + ":" + std::to_string(rod.data.weapon.fusion_point) + "/";
        for (int i = 0; i < 5; ++i) {
            said += (i > 0 ? "," : "") + std::to_string(rod.data.weapon.attribute[i]);
        }
        return said + ";";
    };
    std::string worn;
    for (int hero = 0; hero < 2; ++hero) { // (the user data's two heroes with places)
        CGameDataUsed &melee = GetUserDataMan()->chara_data[hero].equip[CHARA_EQUIP_MELEE];
        worn += melee.IsFishingRod() ? of("m" + std::to_string(hero), melee) : "";
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto bag = coop::LiveBagOf(player);
        if (!bag) {
            continue;
        }
        std::string now = worn;
        for (int i = 0; i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
            CGameDataUsed place;
            std::memcpy(static_cast<void *>(&place), bag->board + static_cast<std::size_t>(i) * sizeof place, sizeof place);
            now += place.IsFishingRod() ? of("b" + std::to_string(i), place) : "";
        }
        if (now != g_row.rod_points_said[player.row()]) {
            g_row.rod_points_said[player.row()] = now;
            Say("row: rodpoints " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " rods=" + (now.empty() ? "-" : now));
        }
    }
}

// DC2_ROW_FISH_END: a fishing that has run so many of the world's steps ends by the game's own way out, in the fisher's pass, after one
// step of the world on every copy. One that ended before, or none: nothing.
void EndFishing() {
    const std::optional<coop::PlayerNo> fisher = coop::SubGameTakerNow();
    if (g_row.fish_end <= 0 || !fisher || SubGameRunning() == 0 || GetSubGameNo() != SUBGAME_FISHING) {
        g_row.fish_from = -1;
        return;
    }
    const long long now = static_cast<long long>(coop::WorldSteps());
    if (g_row.fish_from < 0) {
        g_row.fish_from = now;
    }
    if (now - g_row.fish_from >= g_row.fish_end) {
        coop::AsSubGameTaker([] { return sgBreakSubGame(); });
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
