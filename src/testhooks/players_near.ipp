// players_near.ipp: how near each monster is to the player who asks (part of players_row.cpp, included in place: no unit of its own;
// debug\test\tests\test_monster_near.py; s10-monster-near). Jep, 2026-12-23.
// DC2_ROW_NEAR=<tick>:<player>:<dist>;...   the row's monster (DC2_ROW_PLACE's) is put that far from the player, on the side it stands on;
// dist 0: the player lifts the monster that close to it (the game's own CheckThrowTarget: under 30), and carries it on.
// With it, every tick on a floor, for each player with a body: "row: near <n> tick=<t> nearest=<monster>:<dist> lock=<monster, -1 none> on=<0|1>
// stance=<0|1>" (the nearest live monster, measured here; the one its lock-on has; the battle stance), and "row: hud <n> tick=<t>
// of=<dist>" (how near the row's monster is in a view pass of the player this copy draws, as its HUD's draw reads it: the mark, the gauges, the map). Once: "row: near swap us=<u>" (one player's numbers put in and out).
struct NearRowSay {
    bool                         read = false, timed = false;
    std::vector<LocalRow::Setup> moves;
};
// LOCAL, lifetime: process. The row's own bookkeeping.
NearRowSay g_near_row;

void MoveMonster(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto      player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara   *body = player ? coop::BodyOf(*player) : nullptr;
    CActiveMonster *monster = LiveMonster(g_row.monster);
    if (body == nullptr || monster == nullptr) {
        Say("row: moved nobody");
        return;
    }
    if (setup.value == 0.0f) {
        const CActiveMonster *const held = ActiveMonster->CheckThrowTarget(body->GetFrame());
        Say("row: lifted by player " + std::to_string(setup.player) + " tick=" + std::to_string(tick) + " monster=" + (held == monster ? std::to_string(g_row.monster) : "-1"));
        return;
    }
    float at[4]{}, pos[4]{};
    body->GetPosition(at);
    monster->GetPosition(pos);
    const float length = std::max(GroundDistance(at, pos), 0.01f);
    monster->SetPosition(at[0] + (pos[0] - at[0]) / length * setup.value, at[1], at[2] + (pos[2] - at[2]) / length * setup.value);
    Say("row: moved monster " + std::to_string(g_row.monster) + " to player " + std::to_string(setup.player) + " tick=" + std::to_string(tick));
}

void NearFrame(long long at, long long tick) {
    NearRowSay &row = g_near_row;
    if (!row.read) {
        row.read = true;
        row.moves = ReadSetups("DC2_ROW_NEAR");
    }
    if (row.moves.empty()) {
        return;
    }
    for (LocalRow::Setup &setup : row.moves) {
        if (!setup.done && at >= setup.tick) {
            MoveMonster(setup, at);
        }
    }
    char line[160];
    for (coop::PlayerNo player : coop::AllPlayers()) {
        CActionChara *body = coop::BodyOf(player);
        if (body == nullptr) {
            continue;
        }
        if (!row.timed && at >= 60) {
            row.timed = true;
            const auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < 1000; ++i) {
                coop::NearEnter(player);
                coop::NearLeave();
            }
            const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start; // (ms of 1000: us of one)
            std::snprintf(line, sizeof line, "row: near swap us=%.2f", took.count());
            Say(line);
        }
        float own[4]{}, pos[4]{}, best = -1.0f;
        int   nearest = -1;
        body->GetPosition(own);
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            if (CActiveMonster *monster = LiveMonster(i)) {
                monster->GetPosition(pos);
                if (const float away = std::hypot(own[0] - pos[0], own[1] - pos[1], own[2] - pos[2]); nearest < 0 || away < best) {
                    nearest = i;
                    best = away;
                }
            }
        }
        std::snprintf(line, sizeof line, "row: near %d tick=%lld nearest=%d:%.1f lock=%d on=%d stance=%d", player.number(), tick, nearest, best,
                      body->target_no >= DNG_CHARA_SLOT_MONSTER ? body->target_no - DNG_CHARA_SLOT_MONSTER : -1, body->lock_on != 0 ? 1 : 0,
                      body->battle_stance != 0 ? 1 : 0);
        Say(line);
    }
    CActiveMonster *const monster = LiveMonster(g_row.monster);
    if (const auto view = coop::ViewPlayer(); view && monster != nullptr && coop::MemberViewEnter(*view)) {
        std::snprintf(line, sizeof line, "row: hud %d tick=%lld of=%.1f", view->number(), tick, monster->target_dist);
        coop::MemberViewLeave(*view);
        Say(line);
    }
}
