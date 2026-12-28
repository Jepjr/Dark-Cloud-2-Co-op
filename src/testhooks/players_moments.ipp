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
// Twin chest-first: the first unopened chest whatever stands by it, as before.
void PlaceAtChest(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    const bool    first = coop::SwitchOn(coop::TestSwitch::kChestFirst);
    int           chosen = -1;
    float         clear = first ? -1.0f : kChestNear;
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
        if (away > clear && !(first && chosen >= 0)) {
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

// DC2_ROW_PLACE_CIRCLE: the player stands on the floor's first random circle (the game's own touch of one is 20 from it); a
// floor with none gets one where the player stands, by the game's own CRandomCircle::SetCircle (as the floor's setup puts them).
void PlaceAtCircle(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    if (body == nullptr) {
        Say("row: placed nobody (no circle)");
        return;
    }
    int circle = 0;
    while (circle < 3 && RandomCircle.active[circle] == 0) {
        ++circle;
    }
    const int made = circle == 3 ? 1 : 0;
    if (made != 0) {
        float pos[4]{};
        body->GetPosition(pos);
        circle = RandomCircle.SetCircle(pos);
    }
    if (circle < 0 || circle >= 3) {
        Say("row: placed nobody (no circle)");
        return;
    }
    body->SetPosition(RandomCircle.pos[circle][0], RandomCircle.pos[circle][1], RandomCircle.pos[circle][2]);
    char line[128];
    std::snprintf(line, sizeof line, "row: placed player %d at circle %d tick=%lld made=%d", setup.player, circle, tick, made);
    Say(line);
}

// Whether the floor has the effect script's base loaded (CreateEffSpt makes nothing without it).
int EffectBase(const char *name) {
    char text[32]{};
    std::snprintf(text, sizeof text, "%s", name);
    const int number = FxScriptMan != nullptr ? FxScriptMan->SearchBaseNo(text) : -1;
    for (int i = 0; number >= 0 && i < EFF_SPT_BASE_MAX; ++i) {
        if (FxScriptMan->base[i] != nullptr && FxScriptMan->base[i]->base_no == number) {
            return 1;
        }
    }
    return 0;
}

// DC2_ROW_SHOT: a camera-placed effect at the player's body, by the game's own routines (above, at the row's lines).
void Shoot(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CScene       *scene = GetMainScene();
    if (body == nullptr || scene == nullptr) {
        Say("row: shot nobody");
        return;
    }
    float at[4]{};
    body->GetPosition(at);
    at[1] += 40.0f;
    float      down[4] = {0.0f, -1.0f, 0.0f, 0.0f};
    float      target[4] = {at[0], at[1] - 500.0f, at[2], 1.0f};
    const int  kind = static_cast<int>(setup.value);
    const char *name = "";
    if (CActiveMonster *weak = kind == 5 ? LiveMonster(g_row.monster) : nullptr) {
        weak->life = 1;
    }
    if (kind == 1) {
        name = "\x82\x78\x83\x4F\x83\x8C\x82\x67"; // the grenade's burst (y_grenade_hit)
        if (CRocketLauncher *rocket = RocketLauncher.Get()) {
            rocket->SetPos(at, target, down);
            rocket->target_chara = -1;
            rocket->speed = 20.0f;
            rocket->homing_delay = 4;
            rocket->homing_time = 0;
            rocket->col_prim_id = -1;
        }
    } else if (kind == 2) {
        name = "\x82\x78\x83\x72\x81\x5B\x83\x80\x82\x67"; // the laser's flash (y_beam_hit)
        if (CLaserGun *laser = LaserGun.Get()) {
            laser->SetPos(at, target, down);
            laser->target_chara = -1;
            laser->homing_delay = 99999;
            laser->homing_time = 0;
            laser->SetVisualCode(0);
            laser->col_prim_id = -1;
        }
    } else if (kind == 3) {
        name = "\x83\x4B\x81\x5B\x83\x68\x83\x47\x83\x74\x83\x46\x83\x4E\x83\x67\x82\x60"; // the guard's flash (guard_flash)
        at[1] -= 30.0f;
        GuardEffectSet(scene, at, 1);
    } else if (kind == 4) {
        at[1] -= 30.0f;
        HitEffectSet(scene, at, 0);
    }
    g_row.shot_from = tick + 1;
    g_row.shot_lines = tick + 40;
    float      eye[4]{};
    mgCCamera *camera = scene->GetCamera(scene->active_camera);
    if (camera != nullptr) {
        camera->GetPos(eye);
    }
    char where[96];
    std::snprintf(where, sizeof where, " camera=%.1f,%.1f,%.1f", eye[0], eye[1], eye[2]);
    Say("row: shot kind=" + std::to_string(kind) + " player=" + std::to_string(setup.player) + " tick=" + std::to_string(tick) +
        " base=" + std::to_string(*name ? EffectBase(name) : 1) + where);
}

void ShotLines(long long tick) {
    if (tick < g_row.shot_from || tick > g_row.shot_lines || FxScriptMan == nullptr) {
        return;
    }
    int count = 0;
    for (const _EFF_SCRIPT *effect = FxScriptMan->head; effect != nullptr && count < 4096; effect = effect->next) {
        ++count;
    }
    Say("row: shot effects tick=" + std::to_string(tick) + " n=" + std::to_string(count));
}

// The first villager of the town whose talk area is its own spot (the villager manager's talk rect of kind 0), its slot: -1 none.
int TalkVillager(CScene *scene, float (&rect)[4], int from = SCENE_VILLAGER_SLOT_TOP) {
    for (int slot = from; scene != nullptr && slot < SCENE_TALK_SLOT_END; ++slot) {
        CCharacter2 *villager = scene->IsActive(1, slot) != 0 ? scene->GetCharacter(slot) : nullptr;
        if (villager != nullptr && scene->villager_mngr.GetTalkRect(slot, rect) == 0) {
            return slot;
        }
    }
    return -1;
}

// DC2_ROW_FADE_TALK: the game's own set_character_visible(slot, 0, 1, speed) on that villager, as a script calls it.
void FadeVillager(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    float     rect[4]{};
    const int slot = TalkVillager(GetMainScene(), rect);
    int       ok = 0;
    if (slot >= 0 && EventScript.ext_func_table != nullptr && EventScript.ext_func_num > EVENT_EXT_SET_CHARA_SHOW) {
        RS_STACKDATA args[4]{};
        args[0].type = RS_INT;
        args[0].val.i = slot;
        args[1].type = RS_INT;
        args[1].val.i = 0;
        args[2].type = RS_INT;
        args[2].val.i = 1;
        args[3].type = RS_FLOAT;
        args[3].val.f = setup.value;
        ok = dc2::script::InvokeRunFunction(EventScript.ext_func_table[EVENT_EXT_SET_CHARA_SHOW],
                                            dc2::script::RunArguments(std::span<RS_STACKDATA>(args)), 4) != 0 ? 1 : 0;
    }
    Say("row: faded villager slot=" + std::to_string(slot) + " tick=" + std::to_string(tick) + " ok=" + std::to_string(ok));
}

// The first villager of the town who poses for a photo (the game's own question, editloop.cpp EditDrawCore: it has the camera's
// motion), its slot: -1 none.
int PhotoVillager(CScene *scene) {
    char motion[] = "\x83\x4A\x83\x81\x83\x89";
    for (int slot = SCENE_VILLAGER_SLOT_TOP; scene != nullptr && slot < SCENE_TALK_SLOT_END; ++slot) {
        CCharacter2 *villager = scene->IsActive(1, slot) != 0 ? scene->GetCharacter(slot) : nullptr;
        if (villager != nullptr && scene->villager_mngr.SearchDataIDatCharaID(slot) >= 0 && villager->GetKeyListPtr(motion, nullptr) != nullptr) {
            return slot;
        }
    }
    return -1;
}

// DC2_ROW_PLACE_TALK with a distance (its value over 0): the player stands that far from the first villager who poses for a photo
// and faces it, so its camera item's view has the villager in the middle.
void PlaceForPhoto(LocalRow::Setup &setup, long long tick, CActionChara &body, CScene *scene) {
    const int slot = PhotoVillager(scene);
    if (slot < 0) {
        Say("row: placed nobody (no villager who poses)");
        return;
    }
    float pos[4]{};
    scene->GetCharacter(slot)->GetPosition(pos);
    body.SetPosition(pos[0] + setup.value, pos[1], pos[2]);
    body.SetRotation(0.0f, std::atan2(-setup.value, 0.0f), 0.0f);
    char line[128];
    std::snprintf(line, sizeof line, "row: placed player %d at villager slot=%d tick=%lld facing=%.0f", setup.player, slot, tick, setup.value);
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

// DC2_ROW_PLACE_TALK: the player stands 12 from the first villager of the town whose talk area is its own spot (the villager
// manager's talk rect of kind 0; the game's reach is the rect's range, 30 when it names none), where its press asks the talk.
void PlaceAtVillager(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CScene       *scene = GetMainScene();
    float         rect[4]{};
    if (body != nullptr && setup.value > 0.0f) {
        PlaceForPhoto(setup, tick, *body, scene);
        return;
    }
    if (const int slot = body != nullptr ? TalkVillager(scene, rect, setup.value < 0.0f ? SCENE_SUB_VILLAGER_SLOT_TOP : SCENE_VILLAGER_SLOT_TOP) : -1; slot >= 0) {
        CCharacter2 *villager = scene->GetCharacter(slot);
        float        pos[4]{};
        villager->GetPosition(pos);
        body->SetPosition(pos[0] + 12.0f, pos[1], pos[2]);
        char line[128];
        std::snprintf(line, sizeof line, "row: placed player %d at villager slot=%d tick=%lld range=%.0f", setup.player, slot, tick,
                      rect[3] > 0.0f ? rect[3] : 30.0f);
        Say(line);
        return;
    }
    Say("row: placed nobody (no villager to talk to)");
}

// DC2_ROW_PLACE_LOAD: the player stands on Palm Brinks' load point of a sub map the town has not loaded (editloop.cpp EditLoop's
// walk: within 150 of it the town streams that sub map's files and preloads its villagers through the background-read queue,
// by the scene player's place): m04's (sub map 13) unless it is loaded, else m05's (14).
void PlaceAtLoad(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    if (setup.value == 1.0f && player && !coop::testhooks::PlaysHere(*player)) { // (that player's own copy alone: the other is not with it)
        return;
    }
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CScene       *scene = GetMainScene();
    if (body == nullptr || scene == nullptr) {
        Say("row: placed nobody (no body)");
        return;
    }
    char      m04[] = "m04";
    const int sub = setup.value == 2.0f ? 0 : scene->GetMapID(m04) != 1 ? 13 : 14;
    if (sub == 0) {
        body->SetPosition(-3340.0f, 350.0f, 2167.0f); // (the woods by the station: ground of m05 alone)
    } else if (sub == 13) {
        body->SetPosition(-2259.0f, 185.0f, 851.0f);
    } else {
        body->SetPosition(-2700.0f, 256.0f, 1207.0f);
    }
    char line[128];
    std::snprintf(line, sizeof line, "row: placed player %d at load sub=%d tick=%lld now=%d", setup.player, sub, tick, scene->now_sub_map_no);
    Say(line);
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
        float         at[4]{static_cast<float>(spot % 9 - 4) * 100.0f, 0.0f, static_cast<float>(spot / 9 - 4) * 100.0f, 0.0f};
        float         turn[4]{};
        EP_PLACE_INFO rests{};
        const int     slot = map->CheckEditParts(info, at, 0.0f, &rests) != 0 ? map->BuildEditParts(info->id) : -1;
        CEditParts   *house = slot >= 0 ? map->PlaceEditParts(slot, &rests, at, turn, nullptr) : nullptr;
        CFuncPoint   *door = house != nullptr ? DoorPoint(*house) : nullptr;
        if (door == nullptr) {
            continue;
        }
        if (house->house != nullptr && setup.value > 0.0f) {
            house->house->npc_no[0] = static_cast<s32>(setup.value);
        }
        EditDataSave();
        sceVu0FMATRIX to_world;
        float         stand[4]{door->position[0], door->position[1], door->position[2], 1.0f};
        house->GetLWMatrix(to_world);
        sceVu0ApplyMatrix(stand, to_world, stand);
        body->SetPosition(stand[0], stand[1], stand[2]);
        char line[200];
        std::snprintf(line, sizeof line, "row: house id=%d part=%d at %.0f %.0f door=%.1f %.1f %.1f target=%s player %d tick=%lld", info->id, slot, at[0], at[2],
                      stand[0], stand[1], stand[2], door->event.target, setup.player, tick);
        Say(line);
        return;
    }
    Say("row: house nowhere (no spot takes it)");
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

// Every event of those maps' scripts ("m01 m02 ..."), asked ahead as a town event is when it is set off (story_place.hpp).
void AskAhead(const char *maps) {
    std::istringstream names(maps);
    for (std::string name; names >> name;) {
        const std::size_t at = name.find('/'); // ("i01h01/i01h01b": a map's further script)
        const std::string path = dc2::world::MapPath(name.substr(0, at));
        LoadScript((at == std::string::npos ? path : path.substr(0, path.find_last_of('/')) + name.substr(at)) + ".stb");
        int       events = 0;
        long long most = 0;
        for (int event = 1; event < 20000; ++event) {
            if (EventScript.check_program(event) == 0) {
                continue;
            }
            const auto      from = std::chrono::steady_clock::now();
            const unsigned  persons = coop::StorySceneFor(event).persons;
            const long long us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - from).count();
            ++events;
            most = std::max(most, us);
            if (persons != 0 || us >= 5000) {
                Say("row: ahead script=" + name + " event=" + std::to_string(event) + " persons=" + std::to_string(persons) + " us=" + std::to_string(us));
            }
        }
        Say("row: ahead over script=" + name + " events=" + std::to_string(events) + " most_us=" + std::to_string(most));
    }
}

// DC2_ROW_FLOORS_ASKED: what a "yes" at a way out costs in each dungeon with every floor open (story_place.hpp).
void AskEveryFloor() {
    constexpr int kDungeons = 7, kFloors = 40;
    constexpr int kKeptUs = 500; // (a kept answer is a lookup; the shortest ask runs a script)
    CSaveData    &save = *GetSaveData();
    const auto    was = std::to_array(save.bit_flag);
    for (int set = 0; set < 2; ++set) {
        if (set == 1) {
            std::ranges::fill(save.bit_flag, static_cast<std::ranges::range_value_t<decltype(save.bit_flag)>>(-1));
        }
        for (int stage = 0; stage < kDungeons; ++stage) {
            coop::ForgetFloorsTold();
            long long all[2] = {}, most = 0;
            int       floors = 0, kept = 0;
            for (int again = 0; again < 2; ++again) {
                for (int floor = 0; floor < kFloors; ++floor) {
                    if (save.save_dungeon.GetFloorInfoPtr(stage, floor) == nullptr) {
                        continue;
                    }
                    const auto from = std::chrono::steady_clock::now();
                    (void)coop::StorySceneToCome({.kind = coop::PlaceAhead::Kind::kFloor, .stage = stage, .floor = floor});
                    const long long us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - from).count();
                    all[again] += us;
                    most = std::max(most, us);
                    floors += again == 0 ? 1 : 0;
                    kept += again == 1 && us < kKeptUs ? 1 : 0;
                }
            }
            char line[200];
            std::snprintf(line, sizeof line, "row: floors asked dungeon=%d set=%d floors=%d first_us=%lld most_us=%lld again_us=%lld kept=%d", stage, set,
                          floors, all[0], most, all[1], kept);
            Say(line);
        }
    }
    std::ranges::copy(was, save.bit_flag);
    coop::ForgetFloorsTold();
}

// DC2_ROW_DOOR: the player stands at the place's own door to that map.
void PlaceAtDoor(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CScene       *scene = GetMainScene();
    CMap         *maps[8]{};
    const int     count = scene != nullptr ? scene->GetActiveMap(maps, 8) : 0; // (a town's sub maps too, as its own door check looks)
    const char   *target = GetMapName(static_cast<int>(setup.value), nullptr);
    if (body == nullptr || count <= 0 || target == nullptr) {
        Say("row: door nowhere (no body, no place or no such map)");
        return;
    }
    const auto at_door = [&](CFuncPoint &point, CMapParts *part) {
        float stand[4]{point.position[0], point.position[1], point.position[2], 1.0f};
        if (part != nullptr) {
            sceVu0FMATRIX to_world;
            part->GetLWMatrix(to_world);
            sceVu0ApplyMatrix(stand, to_world, stand);
        }
        const bool it = std::strcmp(point.event.target, target) == 0;
        char       line[200];
        std::snprintf(line, sizeof line, "row: door %s=%s map=%d at %.1f %.1f %.1f event=%d flags=%x player %d tick=%lld", it ? "target" : "seen", point.event.target,
                      SearchMapNo(point.event.target), stand[0], stand[1], stand[2], point.event.point_no, static_cast<unsigned>(point.event.flag), setup.player, tick);
        Say(line);
        if (it) {
            body->SetPosition(stand[0], stand[1], stand[2]);
        }
        return it;
    };
    const auto among = [&](CFuncPointMngr &points, CMapParts *part) {
        points.GetStart(FUNC_POINT_EVENT);
        while (CFuncPoint *point = points.Get()) {
            if ((point->event.flag & FUNC_EVENT_DOOR) != 0 && at_door(*point, part)) {
                return true;
            }
        }
        return false;
    };
    for (int no = 0; no < count; ++no) {
        CMap *const map = maps[no];
        if (among(map->func_point, nullptr)) {
            return;
        }
        for (int i = 0; i < map->place_parts_max; ++i) {
            if (map->place_parts[i].name[0] != 0 && among(map->place_parts[i].func_point_mngr, &map->place_parts[i])) {
                return;
            }
        }
    }
    Say(std::string("row: door nowhere (none here leads to ") + target + ")");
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
    if (const char *voice = std::getenv("DC2_ROW_RIDEPOD_VOICE")) { // (the shop's part, and how much energy is left)
        user->SetVoiceUnit(1);
        user->robo_data.hp.now = user->robo_data.hp.max * static_cast<float>(std::atoi(voice)) / 100.0f;
        g_row.robo_voice = true;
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
    if (record != nullptr && std::getenv("DC2_ROW_BADGE_CHOSEN") != nullptr) {
        user->monster_id = record->monster_id;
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

// DC2_ROW_LOADOUT: the item in the player's own bag by the game's pickup, then its seat's ask of the panel's top slot holding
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
