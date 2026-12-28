// players_chase.ipp: the buggy chase's row (part of players_row.cpp, included in place: no unit of its own; test_buggy_chase.py;
// s11-buggy-chase). Jep, 2026-12-26.
// DC2_ROW_CHASE="<tick>:<player>:<dist>;...": at that row tick the player stands <dist> before the chase's bomb, facing it ("row: chase
// placed player <n> tick=<t> dist=<d>", or "row: chase no bomb player <n>"). With it set, every 5th tick:
// "row: chase tick=<t> map=<no> on=<0|1> words=<0|1> bomb=<x>,<y>,<z> buggy=<x>,<z>" (on: the chase runs; words: its first words are
// still up) and for each player here "row: chase player <n> tick=<t> at=<x>,<y>,<z> motion=<hex> lift=<0|1> throw=<0|1> hand=<d>" (the motion's
// name as hex, the game's names are cp932; lift, throw: the body it plays the chase by has that motion; hand: from the right hand
// that is drawn to that body's, -1: no such frame).
constexpr int kChaseBuggy = 0x40, kChaseBomb = 0x43; // (pbuggy.cpp BuggySceneChara)
constexpr const char *kChaseLift = "\x8e\x9d\x82\xbf\x8f\xe3\x82\xb0", *kChaseThrow = "\x94\x9a\x92\x65\x93\x8a\x82\xb0"; // (pbuggy.cpp CharaControl)

bool HasMotion(CActionChara *body, const char *motion) {
    char name[sizeof(CHRINFO_KEY_SET::name)];
    std::snprintf(name, sizeof name, "%s", motion);
    int list = 0;
    return body->GetKeyListPtr(name, &list) != nullptr;
}

float HandsApart(CActionChara *drawn, CActionChara *mover) {
    float at[2][4][4];
    int   n = 0;
    for (CActionChara *const body : {drawn, mover}) {
        mgCFrame *const root = body->CObjectFrame::frame;
        mgCFrame *const hand = root != nullptr ? root->SearchFrame("R_hand") : nullptr;
        if (hand == nullptr) {
            return -1.0f;
        }
        hand->GetLWMatrix(at[n++]);
    }
    return std::hypot(at[0][3][0] - at[1][3][0], at[0][3][1] - at[1][3][1], at[0][3][2] - at[1][3][2]);
}

void ChaseLines(long long at) {
    CScene *const scene = GetMainScene();
    if (g_row.chasers.empty() || scene == nullptr) {
        return;
    }
    const bool         runs = SubGameRunning() != 0 && GetSubGameNo() == SUBGAME_BUGGY; // (asked outside every pass: the game's own answer)
    CCharacter2 *const bomb = runs ? scene->GetCharacter(kChaseBomb) : nullptr;
    CCharacter2 *const buggy = runs ? scene->GetCharacter(kChaseBuggy) : nullptr;
    float              bomb_at[4]{}, buggy_at[4]{};
    if (bomb != nullptr) {
        bomb->GetPosition(bomb_at);
    }
    if (buggy != nullptr) {
        buggy->GetPosition(buggy_at);
    }
    for (LocalRow::Setup &setup : g_row.chasers) {
        if (setup.done || at < setup.tick) {
            continue;
        }
        setup.done = true;
        const auto          player = coop::PlayerNo::FromNumber(setup.player);
        CActionChara *const body = player ? coop::BodyOf(*player) : nullptr;
        if (body == nullptr || bomb == nullptr) {
            Say("row: chase no bomb player " + std::to_string(setup.player) + " tick=" + std::to_string(at));
            continue;
        }
        body->SetPosition(bomb_at[0], 134.0f, bomb_at[2] - setup.value); // (the height the chase's own start stands its player at)
        body->SetRotation(0.0f, 0.0f, 0.0f);
        body->ResetDAPosition();
        Say("row: chase placed player " + std::to_string(setup.player) + " tick=" + std::to_string(at) + " dist=" + std::to_string(static_cast<int>(setup.value)));
    }
    if (at % 5 != 0) {
        return;
    }
    char line[260];
    std::snprintf(line, sizeof line, "row: chase tick=%lld map=%d on=%d words=%d bomb=%.1f,%.1f,%.1f buggy=%.1f,%.1f", at, GetMainMapNo(), runs ? 1 : 0,
                  runs && !PortBuggyPlaying() ? 1 : 0, bomb_at[0], bomb_at[1], bomb_at[2], buggy_at[0], buggy_at[2]);
    Say(line);
    for (coop::PlayerNo player : coop::AllPlayers()) {
        CActionChara *const body = coop::BodyOf(player);
        if (body == nullptr) {
            continue;
        }
        float at_[4]{};
        body->GetPosition(at_);
        char        hex[2 * sizeof(CHRINFO_KEY_SET::name) + 1]{};
        CActionChara *const mover = coop::ChaseMover(player); // (its stand-in, when it plays by one)
        const char *motion = mover->GetNowMotionName();
        for (std::size_t i = 0; motion != nullptr && motion[i] != 0 && 2 * i + 2 < sizeof hex; ++i) {
            std::snprintf(hex + 2 * i, 3, "%02x", static_cast<unsigned char>(motion[i]));
        }
        std::snprintf(line, sizeof line, "row: chase player %d tick=%lld at=%.1f,%.1f,%.1f motion=%s lift=%d throw=%d hand=%.2f", player.number(), at, at_[0], at_[1],
                      at_[2], *hex ? hex : "-", HasMotion(mover, kChaseLift) ? 1 : 0, HasMotion(mover, kChaseThrow) ? 1 : 0,
                      HandsApart(body, mover));
        Say(line);
    }
}
