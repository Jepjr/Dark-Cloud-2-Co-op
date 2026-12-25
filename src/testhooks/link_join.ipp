// link_join.ipp: the join row's hooks, the row's end and the load's work (part of link_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
void coop::testhooks::LinkJoinLeadAtArea() {
    Configure();
    if (g_link_row.copies == 0 || g_link_row.join_copy <= 1 || g_link_row.join_copy == coop::testhooks::ThisCopy() || g_link_row.opened ||
        g_link_row.join_late) {
        return;
    }
    g_link_row.opened = true; // (a join row's other copies: linked from their moment's area start, its anchor's)
    Open();
    if (std::getenv("DC2_ROW_FLOOR_FIRST") != nullptr) {
        coop::FloorBeforeSessionForTest();
    }
}

bool coop::testhooks::LinkJoinRow() {
    Configure();
    return g_link_row.copies > 0 && g_link_row.join_copy > 1;
}

bool coop::testhooks::LinkJoinsHere() {
    Configure();
    return g_link_row.copies > 0 && g_link_row.join_copy > 1 && g_link_row.join_copy == coop::testhooks::ThisCopy();
}

bool coop::testhooks::LinkJoinAtBoot(int *loop_no, INIT_LOOP_ARG *arg) {
    if (!LinkJoinsHere()) {
        return false;
    }
    const int copy = coop::testhooks::ThisCopy();
    Say("row: link join waiting copy=" + std::to_string(copy));
    for (long long waited = 0;; waited += 50) { // (the row writes go.txt once the leader's copy is where the join goes)
        if (std::FILE *go = std::fopen("go.txt", "r"); go != nullptr) {
            std::fclose(go);
            break;
        }
        if (waited % 5000 == 0) {
            Say("row: link join waiting copy=" + std::to_string(copy) + " ms=" + std::to_string(waited));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (CSaveData *save = GetSaveData(); save != nullptr && g_link_row.own_options == copy) { // its player's own, before it asks
        SV_CONFIG_OPTION &o = save->config;
        o.vibration = o.vibration != 0 ? 0 : 1;
        o.message_speed = 2;
        o.damage_off = o.damage_off != 0 ? 0 : 1;
        o.caption_off = static_cast<s8>(o.caption_off != 0 ? 0 : 1);
        o.rot_normal = static_cast<s8>(o.rot_normal != 0 ? 0 : 1);
        o.eye_reverse = static_cast<s8>(o.eye_reverse != 0 ? 0 : 1);
        o.fast_time = o.fast_time != 0 ? 0 : 1;
        Config config = ConfigGet();
        config.more_monsters = !config.more_monsters;
        ConfigChange(config);
        Say("row: link own options set copy=" + std::to_string(copy) + " " + OptionsWords());
    }
    g_link_row.opened = true;
    Open();
    if (!coop::link::TakeOffer(loop_no, arg)) {
        if (const std::optional<coop::link::GiveUp> gave_up = coop::link::LastGiveUp()) {
            Say("row: link join given up copy=" + std::to_string(copy) + " ms=" + std::to_string(gave_up->ms) + " why=" + gave_up->why);
        }
        Say("row: link join failed copy=" + std::to_string(copy));
        return true;
    }
    const coop::link::Now now = coop::link::Status();
    Say("row: link join took copy=" + std::to_string(copy) + " mode=" + std::to_string(*loop_no) + " ms=" + std::to_string(now.join_ms) +
        " asks=" + std::to_string(now.join_asks) + " again=" + std::to_string(now.join_again));
    return true;
}

bool coop::testhooks::LinkRowEnds(long long frames) {
    const coop::link::Now now = coop::link::Status();
    // (a copy arriving mid-row, its lockstep from its anchor's area on, plays on meanwhile: DC2_ROW_LEAVE_BACK)
    return (!now.linked && !now.arriving) || now.next > frames;
}

void coop::testhooks::LinkRowEnd(long long row_tick) {
    if (!coop::link::Linked()) {
        return;
    }
    Say("row: link gap worst=" + std::to_string(g_link_row.gap_worst) + " tick=" + std::to_string(g_link_row.gap_worst_tick));
    Say("row: link gap after start worst=" + std::to_string(g_link_row.gap_after) + " tick=" + std::to_string(g_link_row.gap_after_tick) +
        " from=" + std::to_string(g_link_row.gap_after_from));
    const coop::link::Closed closed = coop::link::Close("the row's end", false, coop::session::LeaveWhy::kLeft, coop::link::kTestEndAnswersMs);
    const coop::link::Now   &now = closed.last;
    char                     line[240];
    std::snprintf(line, sizeof line, "row: link closed tick=%lld ran=%lld checked=%lld differ=%lld waits=%lld resent=%lld refused=%lld wait_ms_max=%lld held=%d",
                  row_tick, now.ran ? static_cast<long long>(*now.ran) : -1LL, now.counts.checked, now.counts.differ, now.counts.waits,
                  now.counts.resent, now.counts.refused, now.counts.wait_ms_max, closed.held ? 1 : 0);
    Say(line);
}

// The badge saves (moments.py save-badges*, dcq\\saves.py; the owner, 12-22). DC2_PLAYTEST_BADGES=<id>,...: each badge takes the path of
// forms ending in that monster, at its last class (all four forms) and level, by the game's gcMONSTER lines (config_loaders.cpp
// AddMonsters); Max and Monica get life. DC2_PLAYTEST_BADGES_SAY: what each badge holds. From chapter two's setup on (progress 4).
static void PlaytestBadges() {
    const char       *ids = std::getenv("DC2_PLAYTEST_BADGES");
    const bool        say = std::getenv("DC2_PLAYTEST_BADGES_SAY") != nullptr;
    CUserDataManager *user = (ids != nullptr && *ids != 0) || say ? GetUserDataMan() : nullptr;
    if (user == nullptr || GetSaveData()->game_progress < 4) {
        return;
    }
    if (ids != nullptr && *ids != 0) {
        user->JoinPartyMember(USER_CHARA_MONSTER);
        user->GetItemNotOver(ITEM_ID_BADGE_BOX, 1); // (first: the game's pickup of a box empties it, userdata.cpp:4074)
        std::istringstream list(ids);
        for (std::string word; std::getline(list, word, ',');) {
            const int id = std::atoi(word.c_str());
            for (int row = 0; row < MONSTER_PROGRESS_NUM; ++row) {
                if (monster_progress_tbl[row][MONSTER_PROGRESS_LEVEL_NUM] != id) {
                    continue;
                }
                const int badge = monster_progress_tbl[row][0] + 1;
                user->monster_box.EnableChange(badge);
                MOS_CHANGE_PARAM *record = user->monster_box.GetMonsterBajjiData(badge);
                record->class_level = MONSTER_PROGRESS_LEVEL_NUM - 1;
                record->progress = row;
                record->monster_id = id;
                while (record->level < 98) { // (the menu shows 99)
                    record->abs.SetFillRate(1.0f);
                    if (!record->LevelUp()) {
                        break;
                    }
                }
                user->monster_id = id;
            }
        }
        user->monster_box.AllCure();
        user->EnableCharaChange(USER_CHARA_MONSTER);
        for (const int hero : {USER_CHARA_MAX, USER_CHARA_MONICA}) {
            if (CHARA_DATA *chara = user->GetCharaDataPtr(hero)) {
                chara->hp.max = 999;
                chara->hp.now = 999;
            }
        }
    }
    const char *rows = say ? std::getenv("DC2_ROW_LOG") : nullptr; // (a row's copy that is no link row: Say goes to stderr)
    if (std::FILE *file = rows != nullptr ? std::fopen(rows, "a") : nullptr; file != nullptr) {
        std::string line = "row: playtest badges";
        for (int badge = 1; badge <= MOS_SELECT_BADGE_KIND_NUM; ++badge) {
            if (const MOS_CHANGE_PARAM *record = user->monster_box.IsChange(badge) != 0 ? user->monster_box.GetMonsterBajjiData(badge) : nullptr) {
                line += " " + std::to_string(badge) + ":" + std::to_string(record->class_level) + ":" +
                        std::to_string(monster_progress_tbl[record->progress][MONSTER_PROGRESS_LEVEL_NUM]) + ":" + std::to_string(record->level);
            }
        }
        std::fprintf(file, "%s\n", line.c_str());
        std::fclose(file);
    }
}

// A load's work begins (s7-loads): a row's slow disk on its copy, once, from the row's tick 0.
void CoopSeamLoadWork() {
    // A playtest save maker (debug\test\dcq\saves.py): a headless, scripted copy has the autosave off (main.cpp), so with this
    // set the game's own autosave writes the save as a player's game would. A mode's first load is before its first area.
    if (std::getenv("DC2_PLAYTEST_SAVE") != nullptr) {
        PortAutosave = true;
    }
    PlaytestBadges();
    if (!g_link_row.started || g_link_row.slowed || g_link_row.slow_ms <= 0 || g_link_row.slow_copy != coop::testhooks::ThisCopy()) {
        return;
    }
    g_link_row.slowed = true;
    Say("row: load slowed copy=" + std::to_string(g_link_row.slow_copy) + " ms=" + std::to_string(g_link_row.slow_ms));
    std::this_thread::sleep_for(std::chrono::milliseconds(g_link_row.slow_ms));
}
