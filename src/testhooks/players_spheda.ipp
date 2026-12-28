// players_spheda.ipp: a Spheda course on a floor and the shot's lines (part of players_row.cpp, included in place: no unit of its own).
// Jep, 2026-12-20. DC2_ROW_SPHEDA=<tick>:<player>:<club>;<tick>:<player>:<club>...: at the first tick, on every copy alike, the floor's
// monsters are gone, the floor has a course and story flag 317 (Spheda is known: d01_1.luau clear_floor) is set, so the game finds its floor
// cleared and its own clear event sets the course up. From each later one's tick, that event over: the player stands at its ball with the club
// equipped and three shots of par or more: "row: spheda ready tick=<t> player=<n> ball=<x>,<y>,<z> par=<n>". Then, each tick of the place's step:
// "row: spheda tick=<t> taker=<n> shooters=<n,n|0> mode=<m> par=<the last one's> view=<shown|left|none> bar=<rate> holed=<n,n|0> best=<hits> boxes=<n> medals=<n>
// balls=<n>:<x>:<z>:<colour>:<par>:<gauge>;..." (view: what this copy's last draw did with a shot; boxes: the chests on the floor).
// A copy that stands on no floor at the first tick clears nothing and readies nobody: it comes to the course later, by the world it takes. Between two
// places this does not run at all, so a copy that comes to it later than kSphedaLate is such a one too (it cleared its own floor as it came, and was in
// that floor's clear event as the state arrived: job 00639338478452474434-34920).
// DC2_ROW_SPHEDA_PAR=<n>: that many shots of par in place of three or more (1: the shot ends the course). On every copy on a floor, whenever it
// changes: "row: spheda course tick=<t> on=<0|1> par=<n> models=<n> hole=<0|1> picture=<n> pin=<x>,<y>,<z>" (models: how many of the scene's characters
// 8 to 11 are loaded; hole: its collision model is; picture: the panel's block), "row: spheda course tick=<t> none" once it is gone altogether. As the
// player is readied: "row: spheda memory arena=0x<address>", the scene's memory 4, as a refused state's lines name an arena.
// DC2_ROW_SPHEDA_ANY=1: that club serves a hero who has no swing of its own yet, by Max's; no play sets it (shot.cpp).
// DC2_ROW_SPHEDA_PIN=1: the hole is 28 from the balls and wants the other colour, so a swing that hits the ball puts it in.
// No monster can be beside a course: the clear event gives their memory to it (d01_1.luau clear_floor, _DEL_MONSTER).

// The floor's monsters are gone, as killed ones are once they have faded; how many. A mimic counts as a monster of the floor: its box is a plain one.
int MonstersGone() {
    int gone = 0;
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        if (CActiveMonster *monster = ActiveMonster->GetActiveMonster(i); monster != nullptr && monster->state != ACTIVE_MONSTER_NONE) {
            monster->state = ACTIVE_MONSTER_NONE; // (monster.cpp)
            monster->chara_kind = ACTION_KIND_NONE;
            ++gone;
        }
    }
    for (CTreasureBox &box : TreasureBoxMan->box) {
        box.flags &= ~TREASURE_BOX_FLAG_MIMIC;
    }
    return gone;
}

constexpr long long kSphedaLate = 30;

void ClearFloorForSpheda(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    if (tick > setup.tick + kSphedaLate) {
        Say("row: spheda nowhere (in no place at tick " + std::to_string(setup.tick) + ")");
        return;
    }
    DNGMAP_ROOM_INFO *floor = BattleAreaScene->floor_manager.GetActiveFloorInfo();
    if (floor == nullptr || PortLoopNo != LOOP_DUNGEON) { // (a town's copy has the save's floor number, and no monsters)
        Say("row: spheda nowhere (no floor)");
        return;
    }
    g_row.spheda_cleared = true;
    floor->spheda = 1;
    GetSaveData()->SetBitFlag(317, 1);
    const int gone = MonstersGone();
    Say("row: spheda floor cleared tick=" + std::to_string(tick) + " monsters=" + std::to_string(gone));
}

// What this copy's floor has of the course, said as it changes.
void SphedaCourseLine(long long tick) {
    CSphida *const sphida = GetSphidaPtr();
    if (PortLoopNo != LOOP_DUNGEON || DngMainScene == nullptr) {
        return;
    }
    if (sphida == nullptr) { // (the script makes it with the course: a floor without one has none)
        if (!g_row.spheda_course.empty() && std::exchange(g_row.spheda_course, "none") != "none") {
            Say("row: spheda course tick=" + std::to_string(tick) + " none");
        }
        return;
    }
    int models = 0;
    for (int i = 8; i <= 11; ++i) { // (minigame.luau set_up_sphida_course_with_draw_distance)
        const CSceneCharacter &model = DngMainScene->chara[i]; // (not GetSceneCharacter: that one ends a dead model as it looks)
        models += model.Resource().HasValue() && model.ResourcesLive() ? 1 : 0;
    }
    char line[160];
    std::snprintf(line, sizeof line, "on=%d par=%d models=%d hole=%d picture=%d pin=%.1f,%.1f,%.1f", sphida->play_flag != 0 ? 1 : 0, sphida->par_count, models,
                  sphida->col_model != nullptr ? 1 : 0, sphida->tex_bank, sphida->pin_pos[0], sphida->pin_pos[1], sphida->pin_pos[2]);
    if (g_row.spheda_course != line) {
        g_row.spheda_course = line;
        Say("row: spheda course tick=" + std::to_string(tick) + " " + line);
    }
}

void SphedaFrame(long long at, long long tick) {
    if (g_row.sphedas.empty()) {
        return;
    }
    SphedaCourseLine(tick);
    LocalRow::Setup &clear = g_row.sphedas.front();
    CSphida *const   sphida = GetSphidaPtr();
    if (!clear.done && at >= clear.tick) {
        ClearFloorForSpheda(clear, at);
        if (std::getenv("DC2_ROW_SPHEDA_ANY") != nullptr) {
            coop::SphedaAnyHeroForTest(static_cast<int>(clear.value));
        }
    }
    const auto taker = coop::EventTakerNow();
    bool       ready = false;
    for (std::size_t i = 1; i < g_row.sphedas.size(); ++i) {
        LocalRow::Setup    &shot = g_row.sphedas[i];
        const auto          player = coop::PlayerNo::FromNumber(shot.player);
        CActionChara *const body = player ? coop::BodyOf(*player) : nullptr;
        if (g_row.spheda_cleared && !shot.done && at >= shot.tick && body != nullptr && sphida != nullptr && sphida->play_flag != 0 && DngStatus.mode == DNG_STATUS_FIELD && !taker) {
            shot.done = true;
            if (i == 1 && std::getenv("DC2_ROW_SPHEDA_PIN") != nullptr) {
                std::copy_n(sphida->ball_pos, 4, sphida->pin_pos);
                sphida->pin_pos[1] += 26.0f; // (a pin's height over its ground, about: the prize stands 30 below it)
                sphida->pin_pos[2] += 10.0f;
                sphida->pin_col = sphida->ball_col == 0 ? 1 : 0;
            }
            const char *const par = std::getenv("DC2_ROW_SPHEDA_PAR");
            const auto stand = [&] {
                body->SetPosition(sphida->ball_pos[0] + (player->row() % 2 == 0 ? 12.0f : -12.0f), sphida->ball_pos[1], sphida->ball_pos[2]);
                sphida->par_count = par != nullptr ? std::atoi(par) : std::max(sphida->par_count, 3); // (a course's last shot ends on a message of its own)
                char line[160];
                std::snprintf(line, sizeof line, "row: spheda memory arena=0x%llx", static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(DngMainScene->stack[4])));
                Say(line);
                std::snprintf(line, sizeof line, "row: spheda ready tick=%lld player=%d ball=%.1f,%.1f,%.1f par=%d", tick, shot.player, sphida->ball_pos[0],
                              sphida->ball_pos[1], sphida->ball_pos[2], sphida->par_count);
                Say(line);
            };
            if (!coop::AsBallOf(*player, stand)) {
                stand();
            }
            LocalRow::Setup club = shot;
            club.done = false;
            AskLoadout(club, at);
        }
        ready = ready || shot.done;
    }
    if (ready) {
        const coop::ShotShown shown = coop::ShotShownHere();
        std::string           shooters, balls, holed;
        int                   par = sphida != nullptr ? sphida->par_count : -1, boxes = 0;
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (coop::Shoots(player)) {
                shooters += (shooters.empty() ? "" : ",") + std::to_string(player.number());
            }
            if (coop::Holed(player)) {
                holed += (holed.empty() ? "" : ",") + std::to_string(player.number());
            }
            if (const auto ball = coop::BallSeenOf(player)) {
                char one[96];
                std::snprintf(one, sizeof one, "%s%d:%.2f:%.2f:%d:%d:%.0f", balls.empty() ? "" : ";", player.number(), ball->at[0], ball->at[2], ball->color,
                              ball->par, static_cast<double>(ball->gauge));
                balls += one;
                par = player.number() == g_row.sphedas.back().player ? ball->par : par;
            }
        }
        for (const CTreasureBox &box : TreasureBoxMan->box) {
            boxes += box.state != TREASURE_BOX_STATE_NONE ? 1 : 0;
        }
        char line[160];
        std::snprintf(line, sizeof line, " mode=%d par=%d view=%s bar=%.2f holed=%s best=%d boxes=%d medals=%d balls=", DngStatus.mode, par,
                      shown == coop::ShotShown::kShown ? "shown" : shown == coop::ShotShown::kLeftOut ? "left" : "none",
                      static_cast<double>(BattleAreaScene->statusbar_rate), holed.empty() ? "0" : holed.c_str(), coop::FewestHits(), boxes,
                      static_cast<int>(GetUserDataMan()->yarikomi_medal));
        Say("row: spheda tick=" + std::to_string(tick) + " taker=" + std::to_string(taker ? taker->number() : 0) + " shooters=" +
            (shooters.empty() ? "0" : shooters) + line + (balls.empty() ? "none" : balls));
    }
}
