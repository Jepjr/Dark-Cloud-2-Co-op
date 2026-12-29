// players_spheda.ipp: a Spheda course on a floor and the shot's lines (part of players_row.cpp, included in place: no unit of its own).
// Jep, 2026-12-20. DC2_ROW_SPHEDA=<tick>:<player>:<club>;<tick>:<player>:<club>...: at the first tick, on every copy alike, the floor's
// monsters are gone, the floor has a course and story flag 317 (Spheda is known: d01_1.luau clear_floor) is set, so the game finds its floor
// cleared and its own clear event sets the course up. From each later one's tick, that event over: the player stands at its ball with the club
// equipped and three shots of par or more: "row: spheda ready tick=<t> player=<n> ball=<x>,<y>,<z> par=<n>". Then, each tick of the place's step:
// "row: spheda tick=<t> taker=<n> shooters=<n,n|0> mode=<m> par=<the last one's> view=<shown|left|none> bar=<rate> holed=<n,n|0> best=<hits> boxes=<n> medals=<n>
// balls=<n>:<x>:<z>:<colour>:<par>:<gauge>;... hands=<n>:<weapon drawn><second one drawn>;..." (view: what this copy's last draw did with a shot; boxes: the chests on the floor).
// A copy that stands on no floor at the first tick clears nothing and readies nobody: it comes to the course later, by the world it takes. Between two
// places this does not run at all, so a copy that comes to it later than kSphedaLate is such a one too (it cleared its own floor as it came, and was in
// that floor's clear event as the state arrived: job 00639338478452474434-34920).
// DC2_ROW_SPHEDA_PIN=1: the hole stands right behind the start's ball, in the colour that takes it, so a plain swing holes it.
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

// The hole right behind the ball that is in, in the colour that takes it.
void PinBehindBall(CSphida *sphida) {
    std::copy_n(sphida->ball_pos, 4, sphida->pin_pos);
    sphida->pin_pos[1] += 26.0f; // (a pin's height over its ground, about: the prize stands 30 below it)
    sphida->pin_pos[2] += 10.0f;
    sphida->pin_col = sphida->ball_col == 0 ? 1 : 0;
}

void ClearFloorForSpheda(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    if (tick > setup.tick + kSphedaLate) {
        Say("row: spheda nowhere (in no place at tick " + std::to_string(setup.tick) + ")");
        return;
    }
    if (coop::ValleyHere()) { // (Balance Valley's course is the story's: it is laid as its first scene begins)
        g_row.spheda_cleared = true;
        GetSaveData()->SetBitFlag(314, 1); // (Monica's lesson, taught)
        Say("row: spheda floor cleared tick=" + std::to_string(tick) + " valley");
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

// DC2_ROW_SPHEDA_SHOTS=1: every copy's own screen of a player who shoots by the unseen lead: "spheda-stance", once it has stood in its stance a while, then
// "spheda-<stroke>-<step>", the part around the balls, every third step of a stroke and every twelfth of what comes after it, to the shot's end.
void SwingPictures(const coop::SwingSays &swing, long long tick) {
    if (std::getenv("DC2_ROW_SPHEDA_SHOTS") == nullptr || std::getenv("DC2_ROW_LOG") == nullptr) {
        return;
    }
    int &stood = g_row.spheda_stood, &strokes = g_row.spheda_strokes, &step = g_row.spheda_step;
    if (swing.shot && step < 0) {
        ++strokes;
        step = 0;
    } else if (step >= 0) {
        step = swing.share > 0.0f ? step + 1 : -1;
    }
    stood += swing.shot || swing.share < 1.0f ? 0 : 1;
    std::string name;
    if (step >= 0 && step % (step < 54 ? 3 : 12) == 0) {
        name = "spheda-" + std::to_string(strokes) + "-" + std::to_string(1000 + step).substr(1);
    } else if (step < 0 && stood == 60) {
        name = "spheda-stance";
    }
    if (!name.empty()) {
        const bool ok = WritePicture(name, name == "spheda-stance" ? PicturePart{} : PicturePart{.x = 200, .y = 220, .width = 860, .height = 640});
        Say("row: spheda picture tick=" + std::to_string(tick) + " " + name + " ok=" + (ok ? "1" : "0"));
    }
}

// Each player's weapon and second one, drawn or not: "<n>:<0|1><0|1>;...".
std::string HandsSeen() {
    std::string hands;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (coop::BodyOf(player) != nullptr) {
            hands += (hands.empty() ? "" : ";") + std::to_string(player.number()) + ":" + (coop::WeaponShown(player, 0) ? "1" : "0") + (coop::WeaponShown(player, 1) ? "1" : "0");
        }
    }
    return hands;
}

// DC2_ROW_HANDS=1, on a floor, as it changes: "row: hands tick=<t> away=<the floor has weapons put away> hands=<as above>".
void HandsFrame(long long at) {
    if (std::getenv("DC2_ROW_HANDS") == nullptr || PortLoopNo != LOOP_DUNGEON || BattleAreaScene == nullptr) {
        return;
    }
    const std::string now = std::string(" away=") + ((BattleAreaScene->pause_flag & DNG_PAUSE_WEAPON_DRAW) != 0 ? "1" : "0") + " hands=" + HandsSeen();
    if (now != g_row.drawn_said) {
        g_row.drawn_said = now;
        Say("row: hands tick=" + std::to_string(at) + now);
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
    }
    const bool valley = g_row.spheda_cleared && coop::ValleyHere();
    if (valley && at <= std::max(g_row.sphedas.back().tick, g_row.spheda_handed) + 2 * kSphedaLate) { // (the valley hides the bar, and the panel that hands out the clubs with it)
        BattleAreaScene->SetStatusBarNow(at < std::max(g_row.sphedas.back().tick, g_row.spheda_handed) + 2 * kSphedaLate ? 1 : 0);
        if (sphida != nullptr && DngStatus.mode == DNG_STATUS_FIELD && g_row.spheda_handed < 0) {
            sphida->play_flag = 1; // (the lesson's end sets it: s17_1.luau)
        }
    }
    const auto taker = coop::EventTakerNow();
    bool       ready = false;
    for (std::size_t i = 1; i < g_row.sphedas.size(); ++i) {
        LocalRow::Setup    &shot = g_row.sphedas[i];
        const auto          player = coop::PlayerNo::FromNumber(shot.player);
        CActionChara *const body = player ? coop::BodyOf(*player) : nullptr;
        if (g_row.spheda_cleared && !shot.done && at >= shot.tick && body != nullptr && sphida != nullptr && sphida->play_flag != 0 && DngStatus.mode == DNG_STATUS_FIELD && !taker &&
            !(valley && at < g_row.spheda_handed + kSphedaLate)) {
            shot.done = true;
            g_row.spheda_handed = at;
            if (i == 1 && std::getenv("DC2_ROW_SPHEDA_PIN") != nullptr) {
                PinBehindBall(sphida);
            }
            const auto stand = [&] {
                body->SetPosition(sphida->ball_pos[0] + (player->row() % 2 == 0 ? 12.0f : -12.0f), sphida->ball_pos[1], sphida->ball_pos[2]);
                sphida->par_count = std::max(sphida->par_count, 3); // (a course's last shot ends on a message of its own)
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
            if (valley) { // (the story bars a change to Monica there, which the panel asks of its own hero too)
                const bool held = coop::swap::Live(*player);
                if (!held) {
                    coop::swap::Enter(*player, false);
                }
                GetUserDataMan()->chara_change |= 1 << USER_CHARA_MONICA;
                GetUserDataMan()->chara_change_mask |= 1 << USER_CHARA_MONICA;
                if (!held) {
                    coop::swap::Leave(*player, false);
                }
            }
            LocalRow::Setup club = shot;
            club.done = false;
            if (shot.value != 0) { // (0: it stands there with no club)
                AskLoadout(club, at);
            }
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
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (const auto swing = coop::SwingNow(player)) {
                char one[200];
                std::snprintf(one, sizeof one, "row: swing tick=%lld player=%d shot=%d share=%.2f hold=%.2f left=%.3f club=%.3f ankles=%.3f hips=%.2f panels=%d", tick,
                              player.number(), swing->shot ? 1 : 0, static_cast<double>(swing->share), static_cast<double>(swing->hold),
                              static_cast<double>(swing->left), static_cast<double>(swing->club), static_cast<double>(swing->ankles), static_cast<double>(swing->hips),
                              mgTexManager.GetTexture("sphida_bar", -1) != nullptr ? 1 : 0); // (what the gauge and the panels draw from)
                Say(one);
                SwingPictures(*swing, tick);
            }
        }
        Say("row: spheda tick=" + std::to_string(tick) + " taker=" + std::to_string(taker ? taker->number() : 0) + " shooters=" +
            (shooters.empty() ? "0" : shooters) + line + (balls.empty() ? "none" : balls) + " hands=" + HandsSeen());
    }
}
