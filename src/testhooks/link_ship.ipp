// link_ship.ipp: the ship battle fought on both decks (part of link_row.cpp, included in place: no unit of its own;
// debug\test\tests\test_ship_battle.py). Jep, 2026-12-26.
// DC2_ROW_SHIP=<rest>[:<what>:<n>:<m>]: counted from the first frame of the group's with Gaspard (monster 510) in the field ("row: ship begins frame=<f>").
//   Alone: from <rest>, once a hit counts on him, Gaspard's life is set to 65 %, so his script asks for the change of deck.
//   down:<p>:<m>: at <rest> player p's life is 0, and <m> frames later it is full again.
//   quit:<c>:<m>: at <rest> copy c ends as a crash does (a drop), and <m> frames later Gaspard's life is set to 65 %.
// Nobody plays: so each 300 frames every flame (513) is beaten by the game's own ask, before one reaches Lin (420 frames at the least: evil_flame.luau), and whoever has
// life has all of it, each frame. All of it is by the frame alone: the same in a replay of that frame, and on every copy.
// Every 10th frame, and as field or stage changes (an event of a few frames is seen): "row: ship now frame=<f> phase=<Gaspard's variable 0> stage=<shared 9> field=<0|1> in=<players here> awake=<0|1: Gaspard acts>
// lock=<0|1: he can be locked on to, or he is in a leap no hit counts in, where the plain game ends it too> life=<his, %> flames=<how many> near=<of them awake> change=<the heroes the game's own check lets one change to, bits>".
namespace {

struct ShipRow {
    bool        read = false;
    int         rest = 0; // 0: no such row
    std::string what;
    int         who = 0;   // down: the player
    int         quits = 0; // quit: the copy (a copy's number is no player's)
    long long   later = 0;
    long long   begin = -1;
    int         field_said = -1, stage_said = -1;
};
// LOCAL, lifetime: process. The row's own bookkeeping.
ShipRow g_ship_row;

void ReadShipRow(ShipRow &row) {
    if (std::exchange(row.read, true)) {
        return;
    }
    if (const char *text = std::getenv("DC2_ROW_SHIP"); text != nullptr) {
        char what[8]{};
        std::sscanf(text, "%d:%7[a-z]:%d:%lld", &row.rest, what, &row.who, &row.later);
        row.what = what;
        row.quits = row.what == "quit" ? std::exchange(row.who, 0) : 0;
    }
}

void ShipLife(coop::PlayerNo player, float rate, long long frame) {
    auto *const view = coop::BodyOf(player) != nullptr ? reinterpret_cast<CBattleCharaInfo *>(coop::swap::PlaceOf(player, &BattleParamater)) : nullptr;
    if (view == nullptr) {
        return;
    }
    view->SetHpRate(rate);
    Say("row: ship fall player=" + std::to_string(player.number()) + " frame=" + std::to_string(frame) + " hp=" + std::to_string(view->GetNowHp_i()));
}

void ShipFrame(const coop::link::Now &now) {
    ShipRow &row = g_ship_row;
    ReadShipRow(row);
    if (row.rest == 0 || PortLoopNo != LOOP_DUNGEON || ActiveMonster == nullptr) {
        return;
    }
    CActiveMonster *gaspard = nullptr;
    int             flames = 0, awake_flames = 0;
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *const monster = ActiveMonster->GetActiveMonster(i);
        if (monster == nullptr || monster->state != ACTIVE_MONSTER_LIVE) {
            continue;
        }
        gaspard = monster->monster_id == 510 ? monster : gaspard;
        flames += monster->monster_id == 513 ? 1 : 0;
        awake_flames += monster->monster_id == 513 && monster->view_state == MONSTER_VIEW_IN ? 1 : 0;
    }
    CUserDataManager *const user = GetUserDataMan();
    if (gaspard == nullptr || user == nullptr) {
        return;
    }
    const long long frame = static_cast<long long>(now.next) - 1;
    const bool      field = DngStatus.mode == DNG_STATUS_FIELD;
    if (row.begin < 0 || frame < row.begin) {
        if (!field) {
            return;
        }
        row.begin = frame;
        Say("row: ship begins frame=" + std::to_string(frame));
    }
    const long long since = frame - row.begin;
    int             in = 0;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        in += coop::BodyOf(player) != nullptr ? 1 : 0;
        auto *const view = coop::BodyOf(player) != nullptr ? reinterpret_cast<CBattleCharaInfo *>(coop::swap::PlaceOf(player, &BattleParamater)) : nullptr;
        if (view != nullptr && view->GetNowHp_i() > 0) {
            view->SetHpRate(1.0f);
        }
    }
    const auto who = coop::PlayerNo::FromNumber(row.who);
    if (row.what == "down" && who && (since == row.rest || since == row.rest + row.later)) {
        ShipLife(*who, since == row.rest ? 0.0f : 1.0f, frame);
    }
    if (row.what == "quit" && since == row.rest && row.quits == coop::testhooks::ThisCopy()) {
        Say("row: ship quit copy=" + std::to_string(row.quits) + " frame=" + std::to_string(frame));
        std::_Exit(0); // (as DC2_ROW_DIE: a drop, no quit: their hero is kept for them)
    }
    // (once, at the first frame a hit counts on him: one forced into a leap would leave him as the leap has him)
    const bool due = (row.what.empty() && since >= row.rest) || (row.what == "quit" && since >= row.rest + row.later);
    if (due && gaspard->life * 100LL > gaspard->max_life * 65LL && (gaspard->attrib & MONSTER_ATTRIB_NO_DAMAGE) == 0) {
        gaspard->life = gaspard->max_life * 65 / 100;
        gaspard->req_prog = MONSTER_PROG_DAMAGE; // (as a hit's, monster.cpp:2438: his script looks at his life after it)
        Say("row: ship life frame=" + std::to_string(frame));
    }
    for (int i = 0; since > 0 && since % 300 == 0 && i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *const monster = ActiveMonster->GetActiveMonster(i);
        if (monster != nullptr && monster->state == ACTIVE_MONSTER_LIVE && monster->monster_id == 513) {
            monster->damage_req = ACTION_DAMAGE_REQ_DEAD; // (monster.cpp:2780: its death program next; one asleep keeps the ask and dies as it wakes)
        }
    }
    const int stage = ActiveMonster->shared_script_vars[9 - MONSTER_VAR_MAX].i;
    if (frame % 10 == 0 || row.field_said != (field ? 1 : 0) || row.stage_said != stage) {
        row.field_said = field ? 1 : 0;
        row.stage_said = stage;
        const auto  number = [](const char *name, long long value) { return std::string(" ") + name + "=" + std::to_string(value); };
        const bool  awake = gaspard->view_state == MONSTER_VIEW_IN || gaspard->view_state == MONSTER_VIEW_FADE_IN;
        Say("row: ship now" + number("frame", frame) + number("phase", gaspard->script_vars[0].i) + number("stage", stage) + number("field", field) + number("in", in) +
            number("awake", awake) + number("lock", (gaspard->attrib & (MONSTER_ATTRIB_NO_LOCK_ON | MONSTER_ATTRIB_NO_DAMAGE)) != MONSTER_ATTRIB_NO_LOCK_ON) +
            number("life", gaspard->max_life > 0 ? static_cast<long long>(100.0 * gaspard->life / gaspard->max_life) : -1) + number("flames", flames) +
            number("near", awake_flames) + number("change", user->GetEnableCharaChangeFlag()));
    }
}

} // namespace
