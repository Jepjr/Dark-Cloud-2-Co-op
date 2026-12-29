// players_gear.ipp: gear moved by hand (test_trade_gear.py; s9-trade-gear), part of players_row.cpp. Jep, 2026-12-26.
// DC2_ROW_GEAR="<tick>:<player>:<what>;..." does what the player's own menu does between its bag and Max, by the game's own swap, on the copies
// of the player's own group alone: 1 the first place of the bag with his melee weapon, 2 his gun off into the bag's first free place, 3 the bag's
// second place with his first active item, 4 every free place of the bag
// filled, those past its own too, 5 four of those piles out again, 6 the first place of the bag with his hat (a town's body shows no weapon): "row: gear moved <what> player <n> tick=<t>".
// With it, as it changes: "row: gear tick=<t> max=<his weapon>,<his gun>,<his first active item> bag=<every item of that player's bag, by number>".

void GearMove(LocalRow::Setup &setup, long long at) {
    setup.done = true;
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    if (!player || !coop::roster::In(*player) || coop::SessionRow(*player).away.away) {
        return;
    }
    int what = static_cast<int>(setup.value);
    coop::WithBagInGame(*player, [](void *arg) {
        CUserDataManager &user = *GetUserDataMan();
        CHARA_DATA       &max = user.chara_data[USER_CHARA_MAX];
        CGameDataUsed    *worn = &max.equip[0], *place = &user.used_data[0];
        if (*static_cast<int *>(arg) == 2) {
            worn = &max.equip[1];
            place = user.SearchSpaceUsedDataPtr();
        } else if (*static_cast<int *>(arg) == 6) {
            worn = &max.equip[CHARA_EQUIP_HEAD];
        } else if (*static_cast<int *>(arg) >= 4) {
            const bool fill = *static_cast<int *>(arg) == 4;
            int        out = 0;
            for (CGameDataUsed &one : user.used_data) {
                if (fill && one.item_no <= 0) {
                    one.item_type = ITEM_DATA_BOILED; // (as DC2_ROW_FILL: the game's CopyGameData makes no boiled fish)
                    one.used_type = USED_ITEM_TYPE_BOILED;
                    one.item_no = ITEM_ID_BOILED_FISH;
                } else if (!fill && one.item_no == ITEM_ID_BOILED_FISH && out++ < 4) {
                    one.Init();
                }
            }
            return;
        } else if (*static_cast<int *>(arg) == 3) {
            worn = &max.active_item[0];
            place = &user.used_data[1];
        }
        if (place != nullptr) {
            GameDataSwap(place, worn, 0);
        }
    }, &what);
    Say("row: gear moved " + std::to_string(what) + " player " + std::to_string(setup.player) + " tick=" + std::to_string(at));
}

void GearRows(long long at) {
    if (g_row.gears.empty() || GetUserDataMan() == nullptr || at < 0) {
        return;
    }
    for (LocalRow::Setup &setup : g_row.gears) {
        if (!setup.done && at >= setup.tick) {
            GearMove(setup, at);
        }
    }
    const auto player = coop::PlayerNo::FromNumber(g_row.gears.front().player);
    if (!player || !coop::roster::In(*player) || coop::InPass()) {
        return;
    }
    std::vector<int> bag;
    coop::AddBagItems(*player, [&bag](int item) {
        if (item > 0) {
            bag.push_back(item);
        }
    });
    std::ranges::sort(bag);
    const CHARA_DATA &max = GetUserDataMan()->chara_data[USER_CHARA_MAX];
    std::string       now = " max=" + std::to_string(max.equip[0].item_no) + "," + std::to_string(max.equip[1].item_no) + "," + std::to_string(max.active_item[0].item_no) + " bag=";
    for (std::size_t i = 0; i < bag.size(); ++i) {
        now += (i != 0 ? "," : "") + std::to_string(bag[i]);
    }
    if (now != g_row.gear_said) {
        g_row.gear_said = now;
        Say("row: gear tick=" + std::to_string(at) + now);
    }
}
