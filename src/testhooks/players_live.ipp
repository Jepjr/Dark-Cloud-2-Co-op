// players_live.ipp: a live set, a scene steered while its copies run (part of players_row.cpp, included in place: no unit of its own; clip-set,
// the public page's clips; debug\test\live.py writes the lines). Jep, 2026-12-28. Test hook only: with DC2_ROW_LIVE unset nothing here runs.
// DC2_ROW_LIVE=1: the lines written to live.txt in the run's folder (beside the copies' own) are read as they come. Copy 1 gives each its tick,
// of the clock a row's setups act on (linked: the link's next frame, the same frame of the world on every copy), and tells the others in its
// live-told.txt; every copy acts at that tick. "[+<n>] <command>": n ticks after the line before it (none: with it), never sooner than kLiveAhead
// from now, so lines written in one go keep their distances. Said: "live: tick=<t> <line>", " late=<n>" when it came after its tick.
//   place <n> <x> <y|-> <z> [deg]   player n stands there (-: at the height it has), facing deg (0 is +z, 90 is +x)
//   turn <n> <deg>                  faces that way             look <n> <m>   faces player m
//   at_eye <n> <m>                  player n stands where player m's own camera is, its middle at that height
//   row <LIST> <n> <value>          one entry of a row's setup list, now: HP, FACE, PLACE, FIND, DROP_ITEM, ACTIVE_ITEM, PLACE_EXIT, PLACE_CHEST, DOOR,
//                                   STORY, EDITOR, SPHEDA, FISH, ROD, EVENT, HOUSE, DROP, GEAR (each as DC2_ROW_<LIST>'s "<tick>:<n>:<value>")
//   tool <n> hammer|shovel|brush [paint [x z]]  player n, whose editor is open, works with that tool, as its parts menu's answer gives it: the shovel with
//                                   three pieces of a river, the brush with that paint (0 to 7) and enough of it; its cursor at x, z
//   keep <n> <rate|0>               player n's life put back to that rate every 10 ticks; 0: no more
//   ball <n> <x> <z>                player n's own Spheda ball lies there, at the height it has
//   monster <n> <dist> <life>       the live monster nearest player n stands dist before it with that life (it is the row's monster: FACE, PLACE)
//   par <n> <strokes> <rounds>      player n's strokes left and Balance Valley's rounds used up
//   pin <n>                         the hole right before player n's ball in its colour, so a plain swing toward it goes in
//   near <n> <dist> [side]          player n stands dist from the live monster nearest it, facing it, side degrees round it (0: where it faces)
//   wound <n> <life>                the live monster nearest player n has that life left, where it is
//   event <script> <number>         that script's event, a place's own, as DC2_ROW_EVENT's with DC2_ROW_SCRIPT (d05_0 25020: a fight's debug start, both linked)
//   beat <n>                        the live monster nearest player n is beaten by the game's own ask (its death program next)
//   var <i> <value>                 the monsters' shared script variable i (MONSTER_VAR_MAX on), as their scripts write it
//   open <dungeon> <floor>          that floor can be chosen in the dungeon's floor list, as having cleared the one before it leaves it (a jump opens none)
//   away                            every live monster far off, where it is out of the way
//   pad <n> [buttons] [lx ly rx ry] what player n's pad (in the lobby, with no link yet: copy n's) holds until told otherwise (the port's own words; nothing: let go)
//   tap <n> <buttons>               pressed for 4 ticks, then what the pad held
//   mark | back                     where every player and monster stands is kept | put back
//   still <name>                    this tick's picture: still-<name>.png in each copy's folder
//   film <name> <every> | cut       every n-th tick filmed into <name>\ in each copy's folder | no more (series_row.cpp)
//   go <n> <map|name> [floor]       player n's own world map closes on that map (with a floor: on that floor of the dungeon of that number, from 0), on the
//                                   copies it stands on (as DC2_ROW_WORLD_MAP; meet-sweep)
//   hour [h]                        the hour is h on every copy; said with the day
//   outfits                         each hero has the next outfit of its kind on
//   townsfolk <map|-1>              the townsfolk that map has now (-1: the map with the most) are loaded into this town, by the game's own load
//   say                             where everybody stands, a town's townsfolk with them, and the maps loaded
constexpr long long kLiveAhead = 12; // (past the most ticks one copy is ahead of the other: script_reads.cpp kLeastAfter)
constexpr long long kLiveTap = 4;

struct LiveStand {
    float at[4]{}, turn[4]{};
    bool  known = false;
};

// LOCAL, lifetime: process. The live set's own bookkeeping; what it writes into the world every copy writes at one tick.
struct LiveRow {
    bool                                          configured = false, on = false;
    std::filesystem::path                         commands, told;
    std::streamoff                                commands_at = 0, told_at = 0;
    std::vector<std::pair<long long, std::string>> waiting;
    long long                                     last_due = 0, ran = -1;
    float                                         keep[coop::kMaxPlayers]{};
    std::string                                   held[coop::kMaxPlayers];
    long long                                     let_go[coop::kMaxPlayers]{}; // the tick a tap ends (0: none)
    LiveStand                                     players[coop::kMaxPlayers], monsters[MONSTER_ACTIVE_MAX];
};
LiveRow g_live;

// The whole lines a file has since the last read.
std::vector<std::string> LiveLines(const std::filesystem::path &path, std::streamoff &at) {
    std::vector<std::string> lines;
    std::ifstream            file(path, std::ios::binary);
    file.seekg(at);
    for (std::string line; std::getline(file, line) && !file.eof();) {
        at += static_cast<std::streamoff>(line.size()) + 1;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty()) {
            lines.push_back(line);
        }
    }
    return lines;
}

// (geo-tools-seen: the game's own StartEditModeFromMenu in the builder's pass, as EditorCase)
void LiveTool(coop::PlayerNo player, const std::string &tool, int paint, std::optional<std::array<float, 2>> at) {
    CEditMap *const map = coop::EditMapOf(GetMainScene());
    if (map == nullptr || !coop::Builds(player) || !coop::BeginOwnPass(player)) {
        Say("live: tool: player " + std::to_string(player.number()) + " does not build");
        return;
    }
    int answer[4]{-1, 0, 0, 0}, mode = EDIT_MODE_REMOVE;
    if (tool == "shovel") {
        mode = EDIT_MODE_PLACE;
        for (int part = 0; part < 0x100 && answer[0] < 0; ++part) {
            const CEditPartsInfo *const info = map->GetePartsInfoAtID(part);
            if (info != nullptr && (info->attr & 0x80) != 0 && info->edit_name != nullptr) { // (the game's literal: a river's piece, PlaceEditParts)
                coop::sync::RowHold(part, 3);
                answer[0] = part;
                answer[1] = coop::sync::RowLeft(part);
            }
        }
    } else if (tool == "brush") {
        mode = EDIT_MODE_PAINT;
        float colour[4]{};
        GetPenkiColor(paint, colour);
        for (int i = 0; i < 3; ++i) {
            answer[i] = static_cast<int>(colour[i]);
        }
        answer[3] = GetPenkiItemNo(paint);
        GetUserDataMan()->GetItemNotOver(answer[3], 20);
    }
    {
        const coop::BuilderPass in(player);
        if (auto *const cursor = reinterpret_cast<float *>(coop::swap::LiveNamed(player, "eCurPos")); at && cursor != nullptr) {
            cursor[0] = (*at)[0];
            cursor[2] = (*at)[1];
        }
        StartEditModeFromMenu(GetMainScene(), mode, answer);
    }
    coop::EndOwnPass();
    Say("live: tool " + tool + " player " + std::to_string(player.number()) + " answer " + std::to_string(answer[0]) + " " + std::to_string(answer[1]) + " " +
        std::to_string(answer[2]) + " " + std::to_string(answer[3]));
}

void LivePad(coop::PlayerNo player, const std::string &what) {
    if (!coop::testhooks::PlaysHere(player)) {
        return;
    }
    // (a copy of no link row, the lobby's, plays from its first port, whoever its player is)
    const int port = coop::testhooks::LinkRow() ? player.number() : 1;
    InputScript script;
    std::string why;
    if (!InputScriptParse("0 pad" + std::to_string(port) + " " + what + "\n", script, why)) {
        Say("live: pad refused: " + why);
        return;
    }
    coop::testhooks::ScriptReadsKeep(script);
    InputScriptInstall(std::move(script));
    InputScriptApply(mgPortFrameCount());
}

std::vector<LocalRow::Setup> *LiveList(const std::string &name) {
    const std::pair<const char *, std::vector<LocalRow::Setup> *> lists[] = {
        {"HP", &g_row.lives},       {"FACE", &g_row.faces},           {"PLACE", &g_row.places},      {"FIND", &g_row.finds},
        {"DROP_ITEM", &g_row.items}, {"ACTIVE_ITEM", &g_row.actives}, {"PLACE_EXIT", &g_row.exits},  {"PLACE_CHEST", &g_row.chests},
        {"DOOR", &g_row.doors},     {"STORY", &g_row.story},          {"EDITOR", &g_row.editors},    {"SPHEDA", &g_row.sphedas},
        {"FISH", &g_row.fishers},   {"ROD", &g_row.rods},             {"EVENT", &g_row.events},      {"HOUSE", &g_row.houses},
        {"DROP", &g_row.drops},     {"GEAR", &g_row.gears}};
    for (const auto &[known, list] : lists) {
        if (name == known) {
            return list;
        }
    }
    return nullptr;
}

constexpr float kLiveDegree = 3.14159265f / 180.0f;

// That player's body; the plain game alone (DC2_ROW_ALONE) has none of ours: its one player's.
CActionChara *LiveBody(coop::PlayerNo player) {
    CScene *const scene = GetMainScene();
    if (std::getenv("DC2_ROW_ALONE") == nullptr || scene == nullptr) {
        return coop::BodyOf(player);
    }
    return player == *coop::PlayerNo::FromNumber(1) ? static_cast<CActionChara *>(scene->GetCharacter(scene->player_chara)) : nullptr;
}

void LiveSay(long long at) {
    char line[260];
    if (CActionChara *const alone = std::getenv("DC2_ROW_ALONE") != nullptr ? LiveBody(*coop::PlayerNo::FromNumber(1)) : nullptr; alone != nullptr) {
        float pos[4]{};
        alone->GetPosition(pos);
        std::snprintf(line, sizeof line, "live: stands 1 at %.1f %.1f %.1f alone tick=%lld", pos[0], pos[1], pos[2], at);
        Say(line);
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        CActionChara *body = coop::BodyOf(player);
        if (!coop::roster::In(player) || body == nullptr) {
            continue;
        }
        std::snprintf(line, sizeof line, "live: seen %d mark=%d dist=%.1f near=%.0f alpha=%.2f tick=%lld", player.number(), (coop::TownMarksDrawn() >> player.row()) & 1u ? 1 : 0,
                      body->GetCameraDist(), body->near_dist, body->fade_alpha, at);
        Say(line);
        float pos[4]{}, turn[4]{};
        body->GetPosition(pos);
        body->GetRotation(turn);
        const auto vitals = coop::VitalsOf(player);
        const coop::PlayerCamera &own = coop::OwnFloorRow(player).camera;
        std::snprintf(line, sizeof line, "live: stands %d at %.1f %.1f %.1f deg=%.0f hp=%d away=%d menu=%d camera=%.0f tick=%lld", player.number(), pos[0], pos[1], pos[2],
                      turn[1] / kLiveDegree, vitals ? vitals->hp : -1, coop::SessionRow(player).away.away ? 1 : 0, coop::OwnRow(player).menu.open ? 1 : 0,
                      own.of != nullptr ? own.yaw / kLiveDegree : -999.0f, at);
        Say(line);
    }
    CScene *const town = coop::CurrentPlace() == coop::Place::kTown ? GetMainScene() : nullptr;
    for (int i = 0; town != nullptr && i < town->villager_mngr.data_num; ++i) {
        const CVillagerData *const one = town->villager_mngr.GetData(i);
        CCharacter2 *const         stood = one != nullptr && one->vlgr_id >= 0 ? town->GetCharacter(one->chara_id) : nullptr;
        if (float pos[4]{}; stood != nullptr) {
            stood->GetPosition(pos);
            std::snprintf(line, sizeof line, "live: townsperson %d at %.1f %.1f %.1f tick=%lld", static_cast<int>(one->vlgr_id), pos[0], pos[1], pos[2], at);
            Say(line);
        }
    }
    if (const CScene *const scene = GetMainScene(); scene != nullptr) { // (the maps that stand loaded: a town's, its parts')
        std::string maps;
        for (const CSceneMap &held : scene->map) {
            maps += held.status != 0 && held.map != nullptr ? " " + std::string(held.name, strnlen(held.name, sizeof held.name)) : std::string();
        }
        Say("live: maps" + maps + " tick=" + std::to_string(at));
    }
    for (int i = 0; coop::CurrentPlace() == coop::Place::kDungeon && i < MONSTER_ACTIVE_MAX; ++i) {
        if (CActiveMonster *monster = LiveMonster(i)) {
            float pos[4]{};
            monster->GetPosition(pos);
            std::snprintf(line, sizeof line, "live: monster %d at %.1f %.1f %.1f life=%d/%d id=%d hit=%d", i, pos[0], pos[1], pos[2], static_cast<int>(monster->life),
                          static_cast<int>(monster->max_life), static_cast<int>(monster->monster_id), (monster->attrib & MONSTER_ATTRIB_NO_DAMAGE) == 0 ? 1 : 0);
            Say(line);
        }
    }
    SayStory(at);
}

// The live monster nearest the player is the row's monster; nullptr: none, or no body here.
CActiveMonster *LiveNearest(coop::PlayerNo player) {
    CActionChara *body = coop::BodyOf(player);
    float         at[4]{}, best = 1.0e9f;
    g_row.monster = -1;
    if (body == nullptr || coop::CurrentPlace() != coop::Place::kDungeon) {
        return nullptr;
    }
    body->GetPosition(at);
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        float pos[4]{};
        if (CActiveMonster *monster = LiveMonster(i)) {
            monster->GetPosition(pos);
            if (GroundDistance(pos, at) < best) {
                best = GroundDistance(pos, at);
                g_row.monster = i;
            }
        }
    }
    Say("live: monster by player " + std::to_string(player.number()) + " is " + std::to_string(g_row.monster));
    return LiveMonster(g_row.monster);
}

void LiveMonsterBy(coop::PlayerNo player, float dist, int life) {
    if (CActiveMonster *monster = LiveNearest(player)) {
        float at[4]{}, turn[4]{};
        coop::BodyOf(player)->GetPosition(at);
        coop::BodyOf(player)->GetRotation(turn);
        monster->SetPosition(at[0] + std::sin(turn[1]) * dist, at[1], at[2] + std::cos(turn[1]) * dist);
        monster->life = static_cast<decltype(monster->life)>(life);
    }
}

// The player beside that monster, the monster left where it is: a boss's own script may hold it to its spot.
void LiveNear(coop::PlayerNo player, float dist, float side) {
    if (CActiveMonster *monster = LiveNearest(player)) {
        CActionChara *body = coop::BodyOf(player);
        float         at[4]{}, pos[4]{}, turn[4]{};
        body->GetPosition(at);
        monster->GetPosition(pos);
        monster->GetRotation(turn);
        const float way = turn[1] + side * kLiveDegree;
        body->SetPosition(pos[0] + std::sin(way) * dist, at[1], pos[2] + std::cos(way) * dist);
        body->ResetDAPosition();
        body->SetRotation(0.0f, way + 180.0f * kLiveDegree, 0.0f);
    }
}

void LiveCommand(const std::string &line, long long at) {
    std::istringstream words(line);
    std::string        op, text;
    int                number = 0;
    words >> op;
    if (op == "#") { // (the hand's own mark: said, nothing done)
        return;
    }
    if (op == "still" || op == "film") {
        int every = 1;
        words >> text >> every;
        op == "still" ? coop::testhooks::SeriesStill(text) : coop::testhooks::SeriesFilm(text, every);
        return;
    }
    if (op == "cut") {
        coop::testhooks::SeriesFilm("", 1);
        return;
    }
    if (op == "say") {
        LiveSay(at);
        return;
    }
    if (op == "hour") {
        CSaveData *const save = GetSaveData();
        if (float hour = 0.0f; words >> hour) {
            save->now_time = hour;
        }
        Say("live: hour " + std::to_string(save->now_time) + " day " + std::to_string(static_cast<int>(save->day)));
        return;
    }
    if (op == "outfits") {
        OutfitsOn(at);
        return;
    }
    if (op == "townsfolk") {
        CScene *const town = coop::CurrentPlace() == coop::Place::kTown ? GetMainScene() : nullptr;
        if (!(words >> number) || town == nullptr) {
            Say("live: refused: " + line);
            return;
        }
        int ids[64]{};
        CVillagerPlaceInfo *places[64]{};
        const auto          many = [&](int map) { return town->villager_mngr.GetAppearVlgr(GetSaveData()->game_progress, town->GetNowVillagerTime(), map, ids, places); };
        if (number < 0) {
            int most = -1;
            for (int map = 0; map < 200; ++map) {
                if (const int here = many(map); here > most && here <= 32) { // (as many as the game's own load has room for)
                    most = here;
                    number = map;
                }
            }
        }
        Say("live: townsfolk of map " + std::to_string(number) + ": " + std::to_string(town->LoadVillager(number, 0x4E))); // (the game's literal: EditLoop)
        return;
    }
    if (op == "var") {
        int index = 0, value = 0;
        words >> index >> value;
        if (!words || index < MONSTER_VAR_MAX || index - MONSTER_VAR_MAX >= static_cast<int>(std::size(ActiveMonster->shared_script_vars))) {
            Say("live: refused: " + line);
        } else if (coop::CurrentPlace() == coop::Place::kDungeon) {
            ActiveMonster->shared_script_vars[index - MONSTER_VAR_MAX].i = value;
        }
        return;
    }
    if (op == "open") {
        int dungeon = -1, floor = -1;
        words >> dungeon >> floor;
        DNG_FLOOR_SAVE *const record = words ? GetSaveData()->save_dungeon.GetFloorInfoPtr(dungeon, floor) : nullptr;
        if (record == nullptr) {
            Say("live: refused: " + line);
        } else {
            record->flag |= DNG_FLOOR_FLAG_OPEN;
        }
        return;
    }
    if (op == "row") {
        LocalRow::Setup setup;
        words >> text >> setup.player >> setup.value;
        std::vector<LocalRow::Setup> *const list = LiveList(text);
        if (list == nullptr || !words) {
            Say("live: refused: " + line);
            return;
        }
        setup.tick = at;
        list->push_back(setup);
        return;
    }
    if (op == "event") {
        LocalRow::Setup setup;
        words >> text >> setup.value;
        if (!words) {
            Say("live: refused: " + line);
            return;
        }
        _putenv_s("DC2_ROW_SCRIPT", text.c_str());
        setup.tick = at;
        g_row.events.push_back(setup);
        return;
    }
    if (op == "mark" || op == "back" || op == "away") {
        const auto stand = [&](LiveStand &kept, CCharacter2 *body) {
            if (body == nullptr) {
                return;
            }
            if (op == "mark") {
                body->GetPosition(kept.at);
                body->GetRotation(kept.turn);
                kept.known = true;
            } else if (kept.known) {
                body->SetPosition(kept.at[0], kept.at[1], kept.at[2]);
                body->SetRotation(kept.turn[0], kept.turn[1], kept.turn[2]);
            }
        };
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (op != "away") {
                stand(g_live.players[player.row()], coop::BodyOf(player));
            }
        }
        for (int i = 0; coop::CurrentPlace() == coop::Place::kDungeon && i < MONSTER_ACTIVE_MAX; ++i) {
            CActiveMonster *monster = LiveMonster(i);
            if (op != "away") {
                stand(g_live.monsters[i], monster);
            } else if (monster != nullptr) {
                monster->SetPosition(9000.0f + 200.0f * static_cast<float>(i), 0.0f, 9000.0f);
            }
        }
        return;
    }
    words >> number;
    const auto player = coop::PlayerNo::FromNumber(number);
    if (!words || !player) {
        Say("live: refused: " + line);
        return;
    }
    if (op == "pad" || op == "tap") {
        std::getline(words, text);
        LivePad(*player, text);
        g_live.let_go[player->row()] = op == "tap" ? at + kLiveTap : 0;
        if (op == "pad") {
            g_live.held[player->row()] = text;
        }
        return;
    }
    if (op == "tool") {
        int paint = 0;
        words >> text >> paint;
        std::array<float, 2> at{};
        const bool           there = static_cast<bool>(words >> at[0] >> at[1]);
        LiveTool(*player, text, std::clamp(paint, 0, 7), there ? std::optional(at) : std::nullopt);
        return;
    }
    if (op == "go") {
        int floor = 0;
        words >> text;
        words >> floor;
        char      *end = nullptr;
        const long given = std::strtol(text.c_str(), &end, 10);
        const int  map = text.empty() ? -1 : *end != '\0' ? SearchMapNo(text.data()) : static_cast<int>(given);
        if (map < 0 || coop::BodyOf(*player) == nullptr) { // (it plays elsewhere: its own copy does it)
            Say("live: refused, no such map or no body here: " + line);
            return;
        }
        coop::link::TakenForTest(); // (as WorldMapFrame: everyone here has joined, as in play)
        Say("live: go " + std::to_string(player->number()) + " map=" + std::to_string(map) + " floor=" + std::to_string(floor) + " asked=" +
            std::to_string(coop::LeaveByMenu(*player, floor > 0 ? LOOP_DUNGEON : LOOP_EDIT, map, floor) ? 1 : 0));
        return;
    }
    if (op == "keep") {
        words >> g_live.keep[player->row()];
        return;
    }
    if (op == "par" || op == "pin") {
        int par = 0, rounds = 0;
        words >> par >> rounds;
        CSphida *const sphida = GetSphidaPtr();
        if (sphida == nullptr || !coop::AsBallOf(*player, [&] {
                if (op == "par") {
                    sphida->par_count = par;
                    SetLocalCnt(0, rounds);
                } else {
                    PinBehindBall(sphida);
                }
            })) {
            Say("live: refused, no ball: " + line);
        }
        return;
    }
    if (op == "ball") {
        float          x = 0.0f, z = 0.0f;
        CSphida *const  sphida = GetSphidaPtr();
        const auto     lay = [&] {
            sphida->ball_pos[0] = x;
            sphida->ball_pos[2] = z;
        };
        if (!(words >> x >> z) || sphida == nullptr || !coop::AsBallOf(*player, lay)) {
            Say("live: refused: " + line);
        }
        return;
    }
    if (op == "monster") {
        float dist = 20.0f;
        int   life = 1;
        words >> dist >> life;
        LiveMonsterBy(*player, dist, life);
        return;
    }
    if (op == "near") {
        float dist = 20.0f, side = 0.0f;
        words >> dist >> side;
        LiveNear(*player, dist, side);
        return;
    }
    if (op == "beat") {
        if (CActiveMonster *monster = LiveNearest(*player)) {
            monster->damage_req = ACTION_DAMAGE_REQ_DEAD; // (link_ship.ipp's flames)
        }
        return;
    }
    if (op == "wound") {
        int life = 1;
        words >> life;
        if (CActiveMonster *monster = LiveNearest(*player)) {
            monster->life = static_cast<decltype(monster->life)>(life);
        }
        return;
    }
    CActionChara *body = LiveBody(*player);
    if (body == nullptr) { // (it plays elsewhere: its own copy does it)
        Say("live: no body here: " + line);
        return;
    }
    float pos[4]{}, deg = 0.0f;
    body->GetPosition(pos);
    if (op == "place") {
        float x = 0.0f, z = 0.0f;
        words >> x >> text >> z;
        if (!words) {
            Say("live: refused: " + line);
            return;
        }
        body->SetPosition(x, text == "-" ? pos[1] : std::strtof(text.c_str(), nullptr), z);
        body->ResetDAPosition();
        if (words >> deg) {
            body->SetRotation(0.0f, deg * kLiveDegree, 0.0f);
        }
    } else if (op == "turn" && words >> deg) {
        body->SetRotation(0.0f, deg * kLiveDegree, 0.0f);
    } else if (op == "look" && words >> number) {
        const auto    whom = coop::PlayerNo::FromNumber(number);
        CActionChara *seen = whom ? coop::BodyOf(*whom) : nullptr;
        if (float there[4]{}; seen != nullptr) {
            seen->GetPosition(there);
            body->SetRotation(0.0f, std::atan2(there[0] - pos[0], there[2] - pos[2]), 0.0f);
        }
    } else if (op == "at_eye" && words >> number) {
        const auto    whom = coop::PlayerNo::FromNumber(number);
        CActionChara *seen = whom ? coop::BodyOf(*whom) : nullptr;
        if (seen != nullptr) {
            const coop::PlayerEye &eye = coop::TickRow(*whom).pad.eye; // (as every copy has it)
            seen->GetPosition(pos);
            body->SetPosition(eye.pos[0], std::max(pos[1], eye.pos[1] - 20.0f), eye.pos[2]); // (its middle at the camera; it falls from there)
            body->ResetDAPosition();
        }
    } else {
        Say("live: refused: " + line);
    }
}

// Each frame's end, before the row's own setups: at, the clock they act on.
void LiveFrame(long long at) {
    if (!g_live.configured) {
        g_live.configured = true;
        const char *const on = std::getenv("DC2_ROW_LIVE");
        const char *const log = std::getenv("DC2_ROW_LOG");
        if (g_live.on = on != nullptr && *on == '1' && log != nullptr; g_live.on) {
            const std::filesystem::path run = std::filesystem::path(log).parent_path().parent_path();
            g_live.commands = run / "live.txt";
            g_live.told = run / "1" / "live-told.txt";
        }
    }
    // (none before the scene's own first ticks: the moment's replay is held to its recording; an own menu's copy ends two frames to one of the world)
    if (!g_live.on || at < 5 || at == g_live.ran) {
        return;
    }
    g_live.ran = at;
    if (ThisCopy() == 1 && at % 6 == 0) {
        std::string told;
        for (std::string line : LiveLines(g_live.commands, g_live.commands_at)) {
            long long after = 0;
            if (line[0] == '+') {
                const std::size_t space = line.find(' ');
                after = std::atoll(line.c_str() + 1);
                line = space == std::string::npos ? "" : line.substr(space + 1);
            }
            g_live.last_due = std::max(g_live.last_due + after, at + kLiveAhead);
            told += std::to_string(g_live.last_due) + " " + line + "\n";
        }
        if (!told.empty()) {
            std::ofstream(g_live.told, std::ios::app | std::ios::binary) << told << std::flush;
        }
    }
    for (const std::string &line : LiveLines(g_live.told, g_live.told_at)) {
        g_live.waiting.emplace_back(std::atoll(line.c_str()), line.substr(line.find(' ') + 1));
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const int row = player.row();
        if (g_live.let_go[row] > 0 && at >= g_live.let_go[row]) {
            g_live.let_go[row] = 0;
            LivePad(player, g_live.held[row]);
        }
        if (g_live.keep[row] > 0.0f && at % 10 == 0 && coop::CurrentPlace() == coop::Place::kDungeon && coop::BodyOf(player) != nullptr) {
            LocalRow::Setup setup;
            setup.player = player.number();
            setup.value = g_live.keep[row];
            SetLife(setup, at);
        }
    }
    while (!g_live.waiting.empty() && g_live.waiting.front().first <= at) {
        const auto [due, line] = g_live.waiting.front();
        g_live.waiting.erase(g_live.waiting.begin());
        for (auto &later : g_live.waiting) { // (a copy in another place is ahead by its loads: its lines keep their distances; together none is late)
            later.first += at - due;
        }
        Say("live: tick=" + std::to_string(at) + " " + line + (due < at ? " late=" + std::to_string(at - due) : ""));
        LiveCommand(line, at);
    }
}
