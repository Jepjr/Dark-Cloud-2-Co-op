// players_moments.ipp: the row's own setups: stands, places, shots, villagers, gifts and loadout asks (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
void Say(const std::string &line) {
    std::fprintf(g_row.log, "%s\n", line.c_str());
    std::fflush(g_row.log);
}

// A setup list of the row's: "<tick>:<player>:<value>;...", or a wait in the tick's place (script_reads.cpp; it refuses a list that cannot wait).
std::vector<LocalRow::Setup> ReadSetups(const char *name) {
    std::vector<LocalRow::Setup> out;
    const char                  *text = std::getenv(name);
    while (text != nullptr && *text) {
        LocalRow::Setup one;
        if (*text == '@') {
            one.wait = coop::testhooks::RowWaitRead(text, name, 0);
            one.tick = LocalRow::kWaiting;
            if (std::sscanf(text, "%d:%f", &one.player, &one.value) == 2) {
                out.push_back(one);
            }
        } else if (std::sscanf(text, "%lld:%d:%f", &one.tick, &one.player, &one.value) == 3) {
            out.push_back(one);
        }
        text = std::strchr(text, ';');
        text = text != nullptr ? text + 1 : nullptr;
    }
    return out;
}

CActiveMonster *LiveMonster(int index) {
    CActiveMonster *monster = ActiveMonster != nullptr && index >= 0 ? ActiveMonster->GetActiveMonster(index) : nullptr;
    return monster != nullptr && monster->state == ACTIVE_MONSTER_LIVE ? monster : nullptr;
}

float GroundDistance(const float *a, const float *b) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2]));
}

// DC2_ROW_PLACE: the player stands dist from the row's monster, toward where it stood. A negative dist is that much nearer
// than the player the monster goes after is now.
void StandPlayer(LocalRow::Setup &setup, long long tick) {
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    if (body == nullptr) {
        setup.done = player && coop::SessionRow(*player).away.away; // (it plays elsewhere: on its own copy alone)
        return;
    }
    float at[4]{};
    body->GetPosition(at);
    if (LiveMonster(g_row.monster) == nullptr) {
        float best = 0.0f;
        g_row.monster = -1;
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            float pos[4]{};
            if (CActiveMonster *monster = LiveMonster(i)) {
                monster->GetPosition(pos);
                if (g_row.monster < 0 || GroundDistance(pos, at) < best) {
                    g_row.monster = i;
                    best = GroundDistance(pos, at);
                }
            }
        }
    }
    CActiveMonster *monster = LiveMonster(g_row.monster);
    setup.done = true;
    if (monster == nullptr) {
        Say("row: placed nobody (no live monster)");
        return;
    }
    float pos[4]{};
    monster->GetPosition(pos);
    float dist = setup.value;
    if (dist < 0.0f) {
        const auto    target = coop::PlayerAtSlot(monster->target_no);
        CActionChara *held = target ? coop::BodyOf(*target) : nullptr;
        float         held_at[4]{};
        if (held != nullptr) {
            held->GetPosition(held_at);
        }
        dist = (held != nullptr ? GroundDistance(held_at, pos) : 60.0f) + dist;
        dist = dist < 4.0f ? 4.0f : dist;
    }
    float       dx = at[0] - pos[0], dz = at[2] - pos[2];
    const float length = std::sqrt(dx * dx + dz * dz);
    dx = length > 0.01f ? dx / length : 1.0f;
    dz = length > 0.01f ? dz / length : 0.0f;
    body->SetPosition(pos[0] + dx * dist, pos[1], pos[2] + dz * dist);
    char line[160];
    std::snprintf(line, sizeof line, "row: placed player %d tick=%lld dist=%.1f monster=%d", setup.player, tick, dist, g_row.monster);
    Say(line);
}

// The ground distance from pos to the nearest live monster (a large number with none).
float NearestMonster(const float *pos) {
    float best = 1.0e9f;
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        if (CActiveMonster *monster = LiveMonster(i)) {
            float at[4]{};
            monster->GetPosition(at);
            best = std::min(best, GroundDistance(at, pos));
        }
    }
    return best;
}

// DC2_ROW_PLACE_CHEST (its value: the item the chest holds, 0 the deal's): the player stands 15 from the unopened chest farthest from every live monster (the game's own reach for a
// chest is 30), each chest said with "clear=<the nearest monster's distance>". A load's random numbers deal the floor (where
// its players start, its chests and monsters), so a landing that moves a draw deals it anew (drop-hold's warm-up, 12-14: three
// monsters by the first chest, which then opened nothing); the row picks its case from the deal it has, as DC1's chest rows put
// their monster (DC_COOP_DUNTEST_MONSTER). With none past kChestNear it places nobody and says so: no chest there would open.
void PlaceAtChest(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    int           chosen = -1;
    float         clear = kChestNear;
    float         at[4]{};
    for (int i = 0; body != nullptr && TreasureBoxMan != nullptr && i < TREASURE_BOX_MAX; ++i) {
        CTreasureBox &box = TreasureBoxMan->box[i];
        if (box.state != TREASURE_BOX_STATE_UNOPENED || (g_row.chest_of[i] != 0 && g_row.chest_of[i] != setup.player)) {
            continue; // (open; or one another player was stood by: two asked at once stand at two)
        }
        float pos[4]{};
        box.GetPosition(pos);
        const float away = std::min(NearestMonster(pos), 99999.0f);
        char        seen[128];
        std::snprintf(seen, sizeof seen, "row: chest %d at %.1f %.1f clear=%.0f", i, pos[0], pos[2], away);
        Say(seen);
        if (away > clear) {
            chosen = i;
            clear = away;
            std::copy(std::begin(pos), std::end(pos), std::begin(at));
        }
    }
    if (chosen < 0) {
        Say("row: placed nobody (no chest clear of monsters)");
        return;
    }
    g_row.chest = chosen;
    g_row.chest_of[chosen] = setup.player;
    body->SetPosition(at[0] + 15.0f, at[1], at[2]);
    if (setup.value > 0) { // (its value: the one item the chest holds, as the floor's deal puts one there)
        CTreasureBox &box = TreasureBoxMan->box[chosen];
        box.item[0] = static_cast<s16>(setup.value);
        box.num[0] = 1;
        box.item[1] = -1;
        box.num[1] = 0;
    }
    char line[128];
    std::snprintf(line, sizeof line, "row: placed player %d at chest %d tick=%lld clear=%.0f item=%d", setup.player, chosen, tick, clear, static_cast<int>(setup.value));
    Say(line);
}

// Each villager who poses for a photo, as the step has it: the pose's step and where it faces.
void SayPoses(long long tick) {
    CScene *scene = GetMainScene();
    for (int i = 0; scene != nullptr && i < scene->villager_mngr.data_num; ++i) {
        const CVillagerData *villager = scene->villager_mngr.GetData(i);
        if (villager == nullptr || villager->vlgr_id < 0 || villager->ex_mode == 0) {
            continue;
        }
        char line[128];
        std::snprintf(line, sizeof line, "row: pose tick=%lld slot=%d step=%d faces=%.4f", tick, villager->chara_id,
                      static_cast<int>(villager->ex_step), static_cast<double>(villager->rot[1]));
        Say(line);
    }
}

// A part's point for a villagers' house's door.
CFuncPoint *DoorPoint(CMapParts &part) {
    part.func_point_mngr.GetStart(FUNC_POINT_EVENT);
    while (CFuncPoint *point = part.func_point_mngr.Get()) {
        if ((point->event.flag & FUNC_EVENT_ED_DOOR) != 0) {
            return point;
        }
    }
    return nullptr;
}

// The first definition whose map part has a house's door (the villagers' houses: FUNC_EVENT_ED_DOOR).
CEditPartsInfo *HouseInfo(CEditMap *map) {
    for (int i = 0; i < map->info_mngr.parts_info_num; ++i) {
        CEditPartsInfo *info = map->info_mngr.GetePartsInfo(i);
        CMapParts      *model = info != nullptr && info->parts_name != nullptr && info->id != EDIT_GEO_NPC_PARTS_ID ? map->GetParts(info->parts_name) : nullptr;
        if (model != nullptr && DoorPoint(*model) != nullptr) {
            return info;
        }
    }
    return nullptr;
}

// One house on one spot, by the game's own check and calls: said, the player at its door.
bool HouseStands(CEditMap &map, CEditPartsInfo &info, float (&at)[4], float angle, const LocalRow::Setup &setup, CActionChara &body, long long tick) {
    float         turn[4]{0.0f, angle, 0.0f, 0.0f};
    EP_PLACE_INFO rests{};
    const int     slot = map.CheckEditParts(&info, at, angle, &rests) != 0 ? map.BuildEditParts(info.id) : -1;
    CEditParts   *house = slot >= 0 ? map.PlaceEditParts(slot, &rests, at, turn, nullptr) : nullptr;
    CFuncPoint   *door = house != nullptr ? DoorPoint(*house) : nullptr;
    if (door == nullptr) {
        return false;
    }
    if (house->house != nullptr && setup.value > 0.0f) {
        house->house->npc_no[0] = static_cast<s32>(setup.value);
    }
    EditDataSave();
    sceVu0FMATRIX to_world;
    float         stand[4]{door->position[0], door->position[1], door->position[2], 1.0f};
    house->GetLWMatrix(to_world);
    sceVu0ApplyMatrix(stand, to_world, stand);
    body.SetPosition(stand[0], stand[1], stand[2]);
    char line[200];
    std::snprintf(line, sizeof line, "row: house id=%d part=%d at %.0f %.0f door=%.1f %.1f %.1f target=%s player %d tick=%lld", info.id, slot, at[0], at[2],
                  stand[0], stand[1], stand[2], door->event.target, setup.player, tick);
    Say(line);
    return true;
}

// ... and on the grounds a town's parts make (g02's lie turned and at heights of their own, where no spot of the plain search fits): each part
// that has a floor, round its middle, at the floor's own height and by its own turn.
bool HouseOnGround(CEditMap &map, const LocalRow::Setup &setup, CActionChara &body, long long tick) {
    constexpr float kEighth = 0.78539816f;
    for (int i = 0; i < map.edit_parts_max; ++i) {
        CEditParts &ground = map.edit_parts[i];
        if (ground.name[0] == 0 || ground.info == nullptr || ground.info->col_floor.poly_count == 0) {
            continue;
        }
        float at[4]{}, turned[4]{};
        ground.GetPosition(at);
        ground.GetRotation(turned);
        const mgVu0FBOX &floor = ground.info->col_floor.bbox;
        char             line[200];
        std::snprintf(line, sizeof line, "row: house ground=%s at %.1f %.1f %.1f turn=%.2f floor=%.1f,%.1f,%.1f to %.1f,%.1f,%.1f", ground.name, at[0], at[1], at[2],
                      turned[1], floor.min[0], floor.min[1], floor.min[2], floor.max[0], floor.max[1], floor.max[2]);
        Say(line);
        for (int one = 0; one < map.info_mngr.parts_info_num; ++one) {
            CEditPartsInfo *info = map.info_mngr.GetePartsInfo(one);
            CMapParts      *model = info != nullptr && info->parts_name != nullptr && info->id != EDIT_GEO_NPC_PARTS_ID ? map.GetParts(info->parts_name) : nullptr;
            if (model == nullptr || DoorPoint(*model) == nullptr) {
                continue;
            }
            for (int spot = 0; spot < 8 * 81; ++spot) {
                float spot_at[4]{at[0] + static_cast<float>(spot % 9 - 4) * 20.0f, at[1] + floor.max[1], at[2] + static_cast<float>(spot / 9 % 9 - 4) * 20.0f, 1.0f};
                if (HouseStands(map, *info, spot_at, turned[1] + kEighth * static_cast<float>(spot / 81), setup, body, tick)) {
                    return true;
                }
            }
        }
    }
    return false;
}

// DC2_ROW_HOUSE: a villagers' house stands in the Georama town, built and placed by the game's own calls (as CEditMap::
// InitialPlaceParts places a town's first parts) on the first spot near its middle that takes one, and the player at its door.
void PlaceAtHouse(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto      player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara   *body = player ? coop::BodyOf(*player) : nullptr;
    CScene         *scene = GetMainScene();
    CMap           *town = scene != nullptr ? scene->GetMap(scene->active_map) : nullptr;
    CEditMap       *map = town != nullptr && std::strcmp(town->Iam(), "CEditMap") == 0 ? static_cast<CEditMap *>(town) : nullptr;
    CEditPartsInfo *info = map != nullptr ? HouseInfo(map) : nullptr;
    if (body == nullptr || info == nullptr) {
        Say("row: house nowhere (no body, or no part with a house's door)");
        return;
    }
    for (int spot = 0; spot < 81; ++spot) {
        float at[4]{static_cast<float>(spot % 9 - 4) * 100.0f, 0.0f, static_cast<float>(spot / 9 - 4) * 100.0f, 0.0f};
        if (HouseStands(*map, *info, at, 0.0f, setup, *body, tick)) {
            return;
        }
    }
    if (!HouseOnGround(*map, setup, *body, tick)) {
        Say("row: house nowhere (no spot takes it)");
    }
}

// DC2_ROW_EDITOR (s9-georama-own): first the player stands where the town has room for a house's part; then, its editor open by its own pad, the
// parts menu's answer for that part comes in its pass, as TownMenuClose gives it, with as many left as the player really has.
void EditorCase(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    if (body == nullptr) {
        Say("row: editor nobody");
        return;
    }
    const std::string who = " player " + std::to_string(setup.player) + " tick=" + std::to_string(tick);
    if (setup.value == 0) {
        g_row.editor_part = g_row.editor_part == 0 ? coop::sync::RowHouse() : g_row.editor_part;
        float      at[4]{};
        char       text[80];
        body->GetPosition(at);
        const bool room = coop::sync::RowRoom(g_row.editor_part, at);
        if (room) {
            body->SetPosition(at);
        }
        std::snprintf(text, sizeof text, "row: editor room=%d part=%d at=%.1f,%.1f", room ? 1 : 0, g_row.editor_part, at[0], at[2]);
        Say(text + who);
        return;
    }
    if (setup.value < 0) { // (that part alone held: the parts menu itself is the row's, test_georama_parts_menu)
        for (int part = 0; part < 0x100; ++part) {
            coop::sync::RowHold(part, part == g_row.editor_part ? -static_cast<int>(setup.value) : 0);
        }
        Say("row: editor holds part=" + std::to_string(g_row.editor_part) + " left=" + std::to_string(coop::sync::RowLeft(g_row.editor_part)) + who);
        return;
    }
    coop::sync::RowHold(g_row.editor_part, static_cast<int>(setup.value));
    if (!coop::BeginOwnPass(*player)) {
        Say("row: editor no pass" + who);
        return;
    }
    int answer[4]{g_row.editor_part, coop::sync::RowLeft(g_row.editor_part), 0, 0};
    {
        const coop::BuilderPass in(*player);
        StartEditModeFromMenu(GetMainScene(), EDIT_MODE_PLACE, answer);
    }
    coop::EndOwnPass();
    Say("row: editor answer part=" + std::to_string(answer[0]) + " left=" + std::to_string(answer[1]) + who);
}

// ... and who builds, with the part's places and how many are held, each time it changes.
void SayEditor(long long tick) {
    if (g_row.editor_part == 0) {
        return;
    }
    std::string said = "builds=";
    for (coop::PlayerNo player : coop::AllPlayers()) {
        said += coop::Builds(player) ? "1" : "0";
    }
    said += " town=" + std::to_string(PortTownLoopMode) + coop::sync::RowStand(g_row.editor_part);
    if (said != g_row.editor_said) {
        g_row.editor_said = said;
        Say("row: editor " + said + " tick=" + std::to_string(tick));
    }
}

// A floor part's point for the map event of that number (the scripts' examine_exit_door is 300), or the map's own.
CFuncPoint *EventPoint(CFuncPointMngr &points, int number) {
    points.GetStart(FUNC_POINT_EVENT);
    while (CFuncPoint *point = points.Get()) {
        if (point->event.point_no == number || point->event.event_no == number) {
            return point;
        }
    }
    return nullptr;
}

// DC2_ROW_PLACE_EXIT in a town: the player stands on the map's point of that event, or so far nearer the map's middle (a point may lie
// past the ground's edge, reached by walking toward it): 530.06 is 60 nearer.
void PlaceAtTownExit(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CScene       *scene = GetMainScene();
    CMap         *map = scene != nullptr ? scene->GetMap(scene->active_map) : nullptr;
    CFuncPoint   *point = map != nullptr ? EventPoint(map->func_point, static_cast<int>(setup.value)) : nullptr;
    if (body == nullptr || point == nullptr) {
        Say("row: placed nobody (no exit point)");
        return;
    }
    const float nearer = (setup.value - std::floor(setup.value)) * 1000.0f;
    const float away = std::max(std::hypot(point->position[0], point->position[2]), 1.0f);
    const float x = point->position[0] * (1.0f - nearer / away), z = point->position[2] * (1.0f - nearer / away);
    body->SetPosition(x, point->position[1], z);
    char line[160];
    std::snprintf(line, sizeof line, "row: placed player %d at exit event=%d at %.1f %.1f %.1f flag=%x tick=%lld", setup.player,
                  static_cast<int>(setup.value), x, point->position[1], z,
                  static_cast<unsigned>(point->event.flag), tick);
    Say(line);
}

// DC2_ROW_PLACE_EXIT: the player stands at the floor's exit door (map event 300), where its square asks which key to use (value 1:
// its key is in already, the floor's own local flag 0: the square asks whether to go on; 2: not in).
void PlaceAtExit(LocalRow::Setup &setup, long long tick) {
    constexpr int kExitDoor = 300;
    if (setup.value > 2.0f) { // (a special floor's way out has an event of its own, as a town's: Balance Valley's 520)
        PlaceAtTownExit(setup, tick);
        return;
    }
    setup.done = true;
    if (setup.value != 0.0f) {
        SetLocalFlag(0, setup.value == 1.0f ? 1 : 0);
    }
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CMap         *map = DngMainScene != nullptr ? DngMainScene->GetMap(DngMainScene->active_map) : nullptr;
    for (int i = 0; body != nullptr && map != nullptr && i < map->place_parts_max; ++i) {
        CMapParts  &part = map->place_parts[i];
        CFuncPoint *door = part.name[0] != 0 ? EventPoint(part.func_point_mngr, kExitDoor) : nullptr;
        if (door == nullptr) {
            continue;
        }
        sceVu0FMATRIX to_world;
        float         stand[4]{door->position[0], door->position[1], door->position[2], 1.0f};
        part.GetLWMatrix(to_world);
        sceVu0ApplyMatrix(stand, to_world, stand);
        body->SetPosition(stand[0], stand[1], stand[2]);
        char line[160];
        std::snprintf(line, sizeof line, "row: placed player %d at exit part=%d at %.1f %.1f %.1f flag=%x tick=%lld", setup.player, i, stand[0],
                      stand[1], stand[2], static_cast<unsigned>(door->event.flag), tick);
        Say(line);
        return;
    }
    Say("row: placed nobody (no exit door)");
}

// The floor's menu of an event (DNG_STATUS_EVENT_MENU), as it opens and as it is over.
void SayEventMenu(long long tick) {
    const bool open = DngStatus.mode == DNG_STATUS_EVENT_MENU;
    if (open != g_row.event_menu) {
        g_row.event_menu = open;
        Say("row: event menu tick=" + std::to_string(tick) + " open=" + (open ? "1" : "0"));
    }
    if (const int words = open && MenuDCMsg[2] != nullptr ? MenuDCMsg[2]->mes_no : -1; words != std::exchange(g_row.event_menu_words, words) && words > 0) {
        Say("row: event menu words=" + std::to_string(words) + " tick=" + std::to_string(tick));
    }
}

// Where the copy is in the story: its place, whether an event runs, the row's flags.
void SayStory(long long tick) {
    CScene     *scene = GetMainScene();
    const char *name = scene != nullptr ? scene->GetMapName(scene->active_map) : nullptr;
    std::string line = "row: story tick=" + std::to_string(tick) + " map=" + (name != nullptr ? name : "none") + " event=" + std::to_string(scene != nullptr ? scene->event_run : -1);
    for (const LocalRow::Setup &setup : g_row.story) {
        line += " " + std::to_string(setup.player) + "=" + std::to_string(GetSaveData()->GetBitFlag(setup.player));
    }
    if (scene != nullptr) { // (what a jump's script may leave behind for who stays: test_jump_apart.py)
        int hidden = 0;
        for (int slot = 1; slot < static_cast<int>(std::size(scene->chara)); ++slot) {
            CCharacter2 *const character = scene->GetCharacter(slot);
            hidden += character != nullptr && character->GetShow() == 0 ? 1 : 0;
        }
        char picture[96];
        std::snprintf(picture, sizeof picture, " fade=%.0f music=%.2f hidden=%d", scene->fade.alpha, scene->GetActiveBgmInfo()->fade_volf, hidden);
        line += picture;
    }
    Say(line);
}

// DC2_ROW_FACE: the player turns to the row's monster (the angle the game's own turn takes: atan2f(dx, dz)).
void FacePlayer(LocalRow::Setup &setup, long long tick) {
    const auto      player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara   *body = player ? coop::BodyOf(*player) : nullptr;
    CActiveMonster *monster = LiveMonster(g_row.monster);
    setup.done = true;
    if (body == nullptr || monster == nullptr) {
        Say("row: faced nobody (no body, or no live row monster)");
        return;
    }
    float at[4]{}, pos[4]{};
    body->GetPosition(at);
    monster->GetPosition(pos);
    body->SetRotation(0.0f, std::atan2(pos[0] - at[0], pos[2] - at[2]), 0.0f);
    Say("row: faced player " + std::to_string(setup.player) + " tick=" + std::to_string(tick) + " monster=" + std::to_string(g_row.monster));
}

// DC2_ROW_RIDEPOD: the player gets the Ridepod by the game's own routine: its four first parts, then the Ridepod's core, whose
// pickup (CUserDataManager::GetItemNotOver) fits the parts and joins the Ridepod to the party; its energy is filled if it has
// none; and the copy is out of the retail debug mode. Nothing of the change: that is the game's, on the player's R3.
void GiveRidepod(LocalRow::Setup &setup, long long tick) {
    const auto        player = coop::PlayerNo::FromNumber(setup.player);
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || !player || coop::BodyOf(*player) == nullptr) {
        return;
    }
    setup.done = true;
    const bool held = coop::swap::Live(*player); // the items go through the player's own bag
    if (!held) {
        coop::swap::Enter(*player, false);
    }
    for (const int part : {ITEM_ID_DRUM_CAN_BODY, ITEM_ID_CANNONBALL_ARM, ITEM_ID_IRON_LEG, ITEM_ID_ENERGY_PACK}) {
        user->GetItemNotOver(part, 1);
    }
    user->GetItemNotOver(ITEM_ID_CORE, 1);
    if (!held) {
        coop::swap::Leave(*player, false);
    }
    if (user->robo_data.hp.now < 1.0f) {
        user->robo_data.hp.max = user->robo_data.hp.max < 1.0f ? 100.0f : user->robo_data.hp.max;
        user->robo_data.hp.now = user->robo_data.hp.max;
    }
    DebugFlag = 0;
    char line[200];
    std::snprintf(line, sizeof line, "row: ridepod given tick=%lld party=%x energy=%d parts=%d,%d,%d,%d", tick,
                  static_cast<unsigned>(user->GetNowPartyMember()), static_cast<int>(user->robo_data.hp.now),
                  static_cast<int>(user->robo_data.parts[0].item_no), static_cast<int>(user->robo_data.parts[1].item_no),
                  static_cast<int>(user->robo_data.parts[2].item_no), static_cast<int>(user->robo_data.parts[3].item_no));
    Say(line);
}

// DC2_ROW_RIDEPOD with the value 1: once its player plays on a floor it asks for the Ridepod, as its R3 does (no tick to guess: the first
// frame after the floor's opening, as a meeting there begins).
void RideOnTheFloor(long long tick) {
    for (LocalRow::Setup &setup : g_row.rides) {
        const auto player = coop::PlayerNo::FromNumber(setup.player);
        if (!setup.done || setup.value != 1.0f || !player || coop::BodyOf(*player) == nullptr || coop::CurrentPlace() != coop::Place::kDungeon || !coop::WorldInField()) {
            continue;
        }
        setup.value = 0.0f;
        if (coop::testhooks::PlaysHere(*player)) { // (its own copy asks for it)
            coop::OwnRow(*player).trade.said = coop::PlayerTradeInput{coop::TradeSay::kAsk, USER_CHARA_ROBO};
        }
        Say("row: ridepod asked player=" + std::to_string(setup.player) + " tick=" + std::to_string(tick));
    }
}

// DC2_ROW_BADGE: the transformation with one badge, as the game's gcMONSTER tag gives it (AddMonsters), its form's change allowed
// and the badges' life full, through the player's own bag. Nothing of the transform: that is the player's own menu's.
void GiveBadge(LocalRow::Setup &setup, long long tick) {
    const auto        player = coop::PlayerNo::FromNumber(setup.player);
    CUserDataManager *user = GetUserDataMan();
    const int         badge = static_cast<int>(setup.value);
    if (user == nullptr || !player || coop::BodyOf(*player) == nullptr) {
        return;
    }
    setup.done = true;
    const bool held = coop::swap::Live(*player);
    if (!held) {
        coop::swap::Enter(*player, false);
    }
    user->JoinPartyMember(USER_CHARA_MONSTER);
    bool any = false; // (a badge is held: so is its box, whatever the count says yet, and a second pickup would empty it)
    for (int no = 1; no <= MOS_SELECT_BADGE_KIND_NUM; ++no) {
        any = any || user->monster_box.IsChange(no) != 0;
    }
    if (!any && coop::keys::CountOf(ITEM_ID_BADGE_BOX) == 0 && user->SearchItemOnItemBrd(ITEM_ID_BADGE_BOX, ITEM_BOARD_ALL) == nullptr) {
        user->GetItemNotOver(ITEM_ID_BADGE_BOX, 1); // (once, as AddMonsters: the game's pickup of a box empties it, userdata.cpp:4074)
    }
    user->monster_box.EnableChange(badge);
    user->monster_box.AllCure();
    user->EnableCharaChange(USER_CHARA_MONSTER);
    MOS_CHANGE_PARAM *record = user->monster_box.GetMonsterBajjiData(badge);
    if (record != nullptr && g_row.badge_class >= 0 && g_row.badge_class < MONSTER_PROGRESS_LEVEL_NUM && record->progress >= 0) {
        const int class_level = g_row.badge_class; // (gcMONSTER's lines for the form of the badge's row at that class)
        const int monster_id = monster_progress_tbl[record->progress][1 + class_level];
        record->class_level = class_level;
        record->monster_id = monster_id;
        record->progress = GetMonsterProgressTableNo(class_level, monster_id);
        while (record->level < g_row.badge_level) { // (the page's debug key: the gauge filled, a level up)
            record->abs.SetFillRate(1.0f);
            if (!record->LevelUp()) {
                break;
            }
        }
    }
    char line[200];
    std::snprintf(line, sizeof line, "row: badge given tick=%lld badge=%d monster=%d party=%x class=%d level=%d", tick, badge,
                  record != nullptr ? static_cast<int>(record->monster_id) : -1, static_cast<unsigned>(user->GetNowPartyMember()),
                  record != nullptr ? static_cast<int>(record->class_level) : -1, record != nullptr ? static_cast<int>(record->level) : -1);
    if (!held) {
        coop::swap::Leave(*player, false);
    }
    Say(line);
}

// A Spheda shot's club (players_spheda.ipp): the item in the player's own bag by the game's pickup, then its seat's ask of the panel's top slot holding
// it (the port's slot entry: the item's number, no name: its Equip takes the first of that number in the bag).
void AskLoadout(LocalRow::Setup &setup, long long tick) {
    const auto        player = coop::PlayerNo::FromNumber(setup.player);
    CUserDataManager *user = GetUserDataMan();
    if (player && coop::SessionRow(*player).away.away) { // (it plays elsewhere: its own copy asks)
        setup.done = true;
        return;
    }
    if (user == nullptr || !player || coop::BodyOf(*player) == nullptr) {
        return;
    }
    setup.done = true;
    const int  item = static_cast<int>(setup.value);
    const bool held = coop::swap::Live(*player);
    if (!held) {
        coop::swap::Enter(*player, false);
    }
    user->GetItemNotOver(item, 1);
    if (!held) {
        coop::swap::Leave(*player, false);
    }
    if (!coop::OwnRow(*player).seat) { // (a player another copy plays: its own copy's panel asks; over a link its input carries it)
        return;
    }
    coop::PlayerLoadout &asked = coop::OwnRow(*player).loadout;
    asked = coop::PlayerLoadout{};
    asked.slot = 0;
    std::memcpy(asked.entry.data(), &item, sizeof item);
    char line[120];
    std::snprintf(line, sizeof line, "row: loadout asked %d tick=%lld item=%d", player->number(), tick, item);
    Say(line);
}
