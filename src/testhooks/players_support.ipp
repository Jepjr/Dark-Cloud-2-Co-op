// players_support.ipp: the support character rows (test_support.py; s10-support-own), part of players_row.cpp. Jep, 2026-12-20.
// DC2_ROW_SUPPORT="<tick>:<player>:<townsperson>" makes the townsperson the player's support character by the game's own calls (the
// debug menu's: JoinPartyChara if it never joined, SetPartyCharaStatus IN_PARTY), in the player's own pass, on every copy:
// "row: support pick player <n> npc=<p> tick=<t>". DC2_ROW_WEAR="<tick>:<player>:<points>" takes so many points of durability
// from every weapon in the player's bag ("row: support wear player <n> points=<p> tick=<t>"). DC2_ROW_NPC_HOURS="<tick>:1:<hours>"
// sets the townsfolk's refresh clock back so many hours ("row: support hours=<h> tick=<t>"). DC2_ROW_LEVEL="<tick>:<player>:0"
// levels up the melee weapon of the hero the player plays by the game's own LevelUp in its own pass: "row: support level player <n>
// item=<i> kind=<item type> fusion=<before>,<after> gain=<the weapon's own gain a level> attributes=<sum before>,<after> tick=<t>".
// DC2_ROW_GAUGE="<tick>:<player>:<points>" gives the player's support character that many ability points ("row: support gauge player <n> points=<p>
// tick=<t>"; s10-bruno).
// With any of them, as it changes: "row: support <n> tick=<t> pick=<the game's NowPartyCharaID for the player> wear=<the bag's
// weapons' durability, summed> gauge=<the pick's ability points, -1 none> map=<1: the floor's map shows its unexplored rooms, 0: not,
// -1: no floor here> life=<the player's hero's life, of the hero's most, in hundredths> folk=<how
// many townsfolk have joined, as the player's own values have it>".

void SupportPick(LocalRow::Setup &setup, long long at) {
    setup.done = true;
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    CUserDataManager *user = GetUserDataMan();
    if (!player || user == nullptr || !coop::roster::In(*player)) {
        return;
    }
    const int  npc = static_cast<int>(setup.value);
    const bool pass = coop::BeginOwnPass(*player);
    if (user->GetPartyCharaStatus(npc) == 0) {
        user->JoinPartyChara(npc, PARTY_CHARA_STATUS_JOIN, 1);
    }
    user->SetPartyCharaStatus(npc, PARTY_CHARA_STATUS_IN_PARTY);
    if (pass) {
        coop::EndOwnPass();
    }
    Say("row: support pick player " + std::to_string(setup.player) + " npc=" + std::to_string(npc) + " tick=" + std::to_string(at));
}

void SupportGauge(LocalRow::Setup &setup, long long at) {
    setup.done = true;
    const auto        player = coop::PlayerNo::FromNumber(setup.player);
    CUserDataManager *user = GetUserDataMan();
    const int         pick = player && user != nullptr && coop::roster::In(*player) ? coop::support::PickOf(*player) : -1;
    PARTY_CHARA_INFO *info = pick > 0 ? user->GetPartyCharaInfo(pick) : nullptr;
    if (info == nullptr) {
        return;
    }
    info->point = static_cast<decltype(info->point)>(setup.value);
    Say("row: support gauge player " + std::to_string(setup.player) + " points=" + std::to_string(static_cast<int>(info->point)) + " tick=" + std::to_string(at));
}

void SupportWear(LocalRow::Setup &setup, long long at) {
    setup.done = true;
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    if (!player) {
        return;
    }
    coop::WithBagInGame(*player, [](void *arg) {
        const float points = *static_cast<float *>(arg);
        for (CGameDataUsed &item : GetUserDataMan()->used_data) {
            if (item.used_type == USED_ITEM_TYPE_WEAPON) {
                item.data.weapon.whp.now = std::max(1.0f, item.data.weapon.whp.now - points);
            }
        }
    }, &setup.value);
    Say("row: support wear player " + std::to_string(setup.player) + " points=" + std::to_string(static_cast<int>(setup.value)) + " tick=" + std::to_string(at));
}

void SupportHours(LocalRow::Setup &setup, long long at) {
    setup.done = true;
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    user->npc_refresh_hour -= setup.value;
    while (user->npc_refresh_hour < 0.0f) {
        user->npc_refresh_hour += 24.0f;
        --user->npc_refresh_day;
    }
    Say("row: support hours=" + std::to_string(static_cast<int>(setup.value)) + " tick=" + std::to_string(at));
}

int AttributeSum(const CGameDataUsed &weapon) {
    int sum = 0;
    for (const s16 one : weapon.data.weapon.attribute) {
        sum += one;
    }
    return sum;
}

void SupportLevel(LocalRow::Setup &setup, long long at) {
    setup.done = true;
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    CUserDataManager *user = GetUserDataMan();
    if (!player || user == nullptr || !coop::roster::In(*player)) {
        return;
    }
    const bool     pass = coop::BeginOwnPass(*player);
    const int      hero = user->active_chr_no == USER_CHARA_MONICA ? USER_CHARA_MONICA : USER_CHARA_MAX;
    CGameDataUsed &weapon = user->chara_data[hero].equip[CHARA_EQUIP_MELEE];
    const int      fusion = weapon.data.weapon.fusion_point, attributes = AttributeSum(weapon);
    CDataWeapon   *info = GetWeaponInfoData(weapon.item_no);
    weapon.LevelUp(); // the game's own
    Say("row: support level player " + std::to_string(setup.player) + " item=" + std::to_string(weapon.item_no) + " kind=" +
        std::to_string(static_cast<int>(weapon.item_type)) + " fusion=" + std::to_string(fusion) + "," + std::to_string(weapon.data.weapon.fusion_point) +
        " gain=" + std::to_string(info != nullptr ? static_cast<int>(info->fusion_point) : -1) + " attributes=" + std::to_string(attributes) + "," +
        std::to_string(AttributeSum(weapon)) + " tick=" + std::to_string(at));
    if (pass) {
        coop::EndOwnPass();
    }
}

void SaySupport(long long at) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || coop::InPass() || at < 0) { // (before the row's first tick no check reads a line)
        return;
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (!coop::roster::In(player)) {
            continue;
        }
        const int pick = coop::support::PickOf(player);
        int       wear = 0;
        coop::WithBagInGame(player, [](void *arg) {
            for (const CGameDataUsed &item : GetUserDataMan()->used_data) {
                if (item.used_type == USED_ITEM_TYPE_WEAPON) {
                    *static_cast<int *>(arg) += static_cast<int>(item.data.weapon.whp.now);
                }
            }
        }, &wear);
        const PARTY_CHARA_INFO *info = pick > 0 ? user->GetPartyCharaInfo(pick) : nullptr;
        const std::optional<coop::HeroId> hero = coop::roster::PersonOf(player);
        const float life = hero ? user->chara_data[hero->chr_no()].hp.GetRate() : 0.0f;
        const int   map = coop::CurrentPlace() != coop::Place::kDungeon || GetMainScene() == nullptr ? -1 :
                          (GetMainScene()->battle_area.minimap_reveal & MINIMAP_REVEAL_ROOMS) != 0 ? 1 : 0;
        const unsigned live = coop::swap::LivePartyBits();
        coop::swap::PutLivePartyBits(coop::swap::PartyBitsOf(player));
        const auto folk = std::count_if(std::begin(user->party_chara), std::end(user->party_chara), [](const PARTY_CHARA_INFO &one) { return one.status != 0; });
        coop::swap::PutLivePartyBits(live);
        const std::string now = "pick=" + std::to_string(pick) + " wear=" + std::to_string(wear) + " gauge=" + std::to_string(info != nullptr ? info->point : -1) +
                                " map=" + std::to_string(map) + " life=" + std::to_string(static_cast<int>(life * 100.0f)) + " folk=" + std::to_string(folk);
        if (now != g_row.support_said[player.row()]) {
            g_row.support_said[player.row()] = now;
            Say("row: support " + std::to_string(player.number()) + " tick=" + std::to_string(at) + " " + now);
        }
    }
}

void SupportRows(long long at) {
    for (LocalRow::Setup &setup : g_row.supports) {
        if (!setup.done && at >= setup.tick) {
            SupportPick(setup, at);
        }
    }
    for (LocalRow::Setup &setup : g_row.gauges) {
        if (!setup.done && at >= setup.tick) {
            SupportGauge(setup, at);
        }
    }
    for (LocalRow::Setup &setup : g_row.wears) {
        if (!setup.done && at >= setup.tick) {
            SupportWear(setup, at);
        }
    }
    for (LocalRow::Setup &setup : g_row.npc_hours) {
        if (!setup.done && at >= setup.tick) {
            SupportHours(setup, at);
        }
    }
    for (LocalRow::Setup &setup : g_row.levels) {
        if (!setup.done && at >= setup.tick) {
            SupportLevel(setup, at);
        }
    }
    if (!g_row.supports.empty()) {
        SaySupport(at);
    }
}
