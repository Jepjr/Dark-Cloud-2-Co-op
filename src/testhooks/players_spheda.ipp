// players_spheda.ipp: a Spheda course on a floor and the shot's lines (part of players_row.cpp, included in place: no unit of its own).
// Jep, 2026-12-20. DC2_ROW_SPHEDA=<tick>:<player>:<club>;<tick>:<player>:<club>: at the first tick, on every copy alike, the floor's monsters
// are gone, the floor has a course and story flag 317 (Spheda is known: d01_1.luau clear_floor) is set, so the game finds its floor cleared and
// its own clear event sets the course up. From the second tick, that event over: the player stands at the ball with the club equipped and three
// shots of par or more: "row: spheda ready tick=<t> player=<n> ball=<x>,<y>,<z> par=<n>". Then, each tick of the place's step:
// "row: spheda tick=<t> taker=<n> shooter=<n> mode=<m> par=<n> view=<shown|left|none> bar=<rate>" (view: what this copy's last draw did with it).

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

void ClearFloorForSpheda(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    DNGMAP_ROOM_INFO *floor = BattleAreaScene->floor_manager.GetActiveFloorInfo();
    if (floor == nullptr) {
        Say("row: spheda nowhere (no floor)");
        return;
    }
    floor->spheda = 1;
    GetSaveData()->SetBitFlag(317, 1);
    const int gone = MonstersGone();
    Say("row: spheda floor cleared tick=" + std::to_string(tick) + " monsters=" + std::to_string(gone));
}

void SphedaFrame(long long at, long long tick) {
    if (g_row.sphedas.empty()) {
        return;
    }
    LocalRow::Setup &clear = g_row.sphedas.front(), &shot = g_row.sphedas.back();
    CSphida *const   sphida = GetSphidaPtr();
    if (!clear.done && at >= clear.tick) {
        ClearFloorForSpheda(clear, at);
    }
    const auto taker = coop::EventTakerNow();
    const auto player = coop::PlayerNo::FromNumber(shot.player);
    CActionChara *const body = player ? coop::BodyOf(*player) : nullptr;
    if (!g_row.spheda_ready && at >= shot.tick && body != nullptr && sphida != nullptr && sphida->play_flag != 0 &&
        DngStatus.mode == DNG_STATUS_FIELD && !taker) {
        g_row.spheda_ready = true;
        body->SetPosition(sphida->ball_pos[0] + 12.0f, sphida->ball_pos[1], sphida->ball_pos[2]);
        sphida->par_count = std::max(sphida->par_count, 3); // (a course's last shot ends on a message of its own)
        AskLoadout(shot, at);
        char line[160];
        std::snprintf(line, sizeof line, "row: spheda ready tick=%lld player=%d ball=%.1f,%.1f,%.1f par=%d", tick, shot.player, sphida->ball_pos[0],
                      sphida->ball_pos[1], sphida->ball_pos[2], sphida->par_count);
        Say(line);
    }
    if (g_row.spheda_ready) {
        const auto             shooter = coop::ShooterNow();
        const coop::ShotShown  shown = coop::ShotShownHere();
        char                   line[160];
        std::snprintf(line, sizeof line, "row: spheda tick=%lld taker=%d shooter=%d mode=%d par=%d view=%s bar=%.2f", tick, taker ? taker->number() : 0,
                      shooter ? shooter->number() : 0, DngStatus.mode, sphida != nullptr ? sphida->par_count : -1,
                      shown == coop::ShotShown::kShown ? "shown" : shown == coop::ShotShown::kLeftOut ? "left" : "none",
                      static_cast<double>(BattleAreaScene->statusbar_rate));
        Say(line);
    }
}
