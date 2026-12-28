// link_notes.ipp: the fade, camera, options and notice lines (part of link_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
namespace {

// Each frame a script fades a character of the event scene out (show 0, fade on) while the draw's alpha of it is above zero, or
// the step keeps a fade of it: "row: fade tick=<t> slot=<s> draw=<the draw's alpha> step=<the step's alpha|none>" (hex floats).
void FadeLines(long long row_tick) {
    for (int slot = 0; slot < SCENE_CHARA_SLOT_NUM; ++slot) {
        const CCharacter2 *chara = GetCharacter(slot);
        float              step = 0.0f;
        const bool         kept = coop::ScriptFadeAlpha(slot, &step);
        if (chara == nullptr || !(kept || (chara->fade != 0 && chara->show == 0 && chara->fade_alpha > 0.0f))) {
            continue;
        }
        char kept_alpha[40] = "none";
        if (kept) {
            std::snprintf(kept_alpha, sizeof kept_alpha, "%a", static_cast<double>(step));
        }
        char line[160];
        std::snprintf(line, sizeof line, "row: fade tick=%lld slot=%d draw=%a step=%s", row_tick, slot, static_cast<double>(chara->fade_alpha),
                      kept_alpha);
        Say(line);
    }
}

// DC2_ROW_CAMERA_TURN: the dungeon's camera turned round (its look-at point mirrored through its eye), again whenever the game
// moved it: this copy's camera points elsewhere than any other copy's (a camera is each copy's own: local-first).
void TurnCamera(int copy, long long row_tick) {
    mgCCamera *camera = DngMainScene != nullptr ? DngMainScene->GetCamera(0) : nullptr;
    if (camera == nullptr) {
        return;
    }
    float pos[4] = {};
    float ref[4] = {};
    camera->GetPos(pos);
    camera->GetRef(ref);
    if (g_link_row.turned_said && ref[0] == g_link_row.turned_ref[0] && ref[1] == g_link_row.turned_ref[1] && ref[2] == g_link_row.turned_ref[2]) {
        return;
    }
    for (int i = 0; i < 3; ++i) {
        g_link_row.turned_ref[i] = 2.0f * pos[i] - ref[i];
    }
    camera->SetRef(g_link_row.turned_ref[0], g_link_row.turned_ref[1], g_link_row.turned_ref[2]);
    if (!g_link_row.turned_said) {
        g_link_row.turned_said = true;
        Say("row: camera turned copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
    }
}

// Whether a player of this copy has answered a floor's call that stands (DC2_ROW_DIE, DC2_ROW_QUIT: said+<n>).
bool FloorCallAnswered() {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        for (coop::PlayerNo goer : coop::AllPlayers()) {
            const coop::story_call::Call call = coop::story_call::CallOf(goer);
            if (coop::LocalPlayerOf(player) && call.floor_hero && coop::story_call::AnswerCodeOf(player, goer, call.number)) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

namespace {

// The copy's save's options, as the lines say them (DC2_ROW_OWN_OPTIONS).
std::string OptionsWords() {
    const CSaveData *save = GetSaveData();
    if (save == nullptr) {
        return "none";
    }
    const SV_CONFIG_OPTION &o = save->config;
    char words[120];
    std::snprintf(words, sizeof words, "vib=%d message=%d damage=%d caption=%d cam=%d eye=%d fast=%d more=%d", static_cast<int>(o.vibration),
                  static_cast<int>(o.message_speed), static_cast<int>(o.damage_off), static_cast<int>(o.caption_off),
                  static_cast<int>(o.rot_normal), static_cast<int>(o.eye_reverse), static_cast<int>(o.fast_time),
                  ConfigGet().more_monsters ? 1 : 0);
    return words;
}

} // namespace

namespace {

// The word on screen and the session's end, linked or not (s7-leave-release): said as they change.
void NoticeLines(long long row_tick) {
    const int                 copy = coop::testhooks::ThisCopy();
    const coop::NoticeShown  &shown = coop::NoticesShown();
    // (a frame the HUD drew no word in, or did not draw at all, as at the title: none on screen)
    std::string               text = shown.frames != g_link_row.notice_frames ? shown.text : "";
    g_link_row.notice_frames = shown.frames;
    if (!text.empty()) { // (the last of a word as drawn: said as it goes)
        g_link_row.notice_ms = shown.shown_ms;
        g_link_row.notice_fade = shown.fade;
    }
    if (text != g_link_row.notice_said) {
        char words[220];
        if (text.empty()) {
            std::snprintf(words, sizeof words, " drawn=0 shown_ms=%.0f fade=%.2f was=%s", g_link_row.notice_ms, g_link_row.notice_fade, g_link_row.notice_said.c_str());
        } else {
            const coop::PartyRowShown row = shown.player ? coop::PartyRowsShown().rows[static_cast<std::size_t>(shown.player->row())] : coop::PartyRowShown{};
            std::snprintf(words, sizeof words, " drawn=1 waiting=%d player=%d face=%d life=%.1f box=%.1f,%.1f,%.1f,%.1f text=%s",
                          shown.waiting ? 1 : 0, shown.player ? shown.player->number() : 0, shown.player ? row.face_chr : -1, row.life.w,
                          shown.x, shown.y, shown.w, shown.h, text.c_str());
        }
        g_link_row.notice_said = text;
        Say("row: link notice copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + words);
    }
    if (const int stage = coop::link::EndingStage(); stage != g_link_row.ending_said) {
        g_link_row.ending_said = stage;
        Say("row: link ending copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " stage=" + std::to_string(stage));
    }
    if (g_link_row.ending_said == 3 && !g_link_row.title_said && PortLoopNo == LOOP_TITLE) {
        g_link_row.title_said = true;
        Say("row: link title copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
    }
}

// With DC2_ROW_POSES=1, every 10th frame of the group's, for each player's body and each live monster: "row: link pose
// p<n>|m<i> frame=<f> level=<drawn>/<levels> far=<d>:<its motion plays>,... plays=<the body's own word> motion=<frame> bone=<x>,<y>,<z>" (the first bone a hit is looked for at:
// CColPrim::IsHit's; no sum holds a bone, so two copies' lines at one frame are compared).
void PoseLine(long long frame, const std::string &who, CCharacter2 *body) {
    float bone[4]{};
    body->GetEntryObjectPos(CHARA_ENTRY_GROUP_HIT, 0, bone);
    std::string levels;
    for (int i = 0; i < body->lod_num && body->lod != nullptr; ++i) {
        levels += std::to_string(static_cast<int>(body->lod[i].distance)) + ":" + (body->lod[i].motion ? "1," : "0,");
    }
    char text[160];
    std::snprintf(text, sizeof text, " plays=%d motion=%.3f bone=%.4f,%.4f,%.4f", static_cast<int>(body->motion_enable), body->frame,
                  bone[0], bone[1], bone[2]);
    Say("row: link pose " + who + " frame=" + std::to_string(frame) + " level=" + std::to_string(body->lod_no) + "/" + std::to_string(body->lod_num) +
        " far=" + (levels.empty() ? "-" : levels) + text);
}

void PoseLines(long long frame) {
    static const char *const asked = std::getenv("DC2_ROW_POSES");
    if (asked == nullptr || std::string(asked) != "1") {
        return;
    }
    if (frame % 100 == 0) { // (the bodies' models and motion sets, as after a put: players.hpp BodyTreesSay)
        coop::BodyTreesSay(("frame " + std::to_string(frame)).c_str(), true);
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (CActionChara *body = coop::BodyOf(player); body != nullptr) {
            PoseLine(frame, "p" + std::to_string(player.number()), body);
        }
    }
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        if (CActiveMonster *monster = ActiveMonster != nullptr ? ActiveMonster->GetActiveMonster(i) : nullptr; monster != nullptr && monster->state == ACTIVE_MONSTER_LIVE) {
            PoseLine(frame, "m" + std::to_string(i), monster);
        }
    }
}

// DC2_ROW_FIGHT=1 (s11-boss-return; test_boss_return.py): what a boss's fight holds, each frame of the group's on a floor: "row: fight frame=<f>
// countdown=<left, -1 none runs> music=<pack>/<song> monsters=<slot>:<kind>:<life>:<program>:<sum of its script's variables>,... script=<sum>/<how many> (all
// the event script reaches, every 30th frame, else -)". No sum of a frame holds the music or a script's values, so two copies' lines at one frame are compared.
void FightLine(long long frame) {
    static const char *const asked = std::getenv("DC2_ROW_FIGHT");
    CScene *const            scene = GetMainScene();
    if (asked == nullptr || std::string(asked) != "1" || PortLoopNo != LOOP_DUNGEON || scene == nullptr || ActiveMonster == nullptr) {
        return;
    }
    std::string monsters;
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        const CActiveMonster *const monster = ActiveMonster->GetActiveMonster(i);
        if (monster == nullptr || monster->state != ACTIVE_MONSTER_LIVE) {
            continue;
        }
        std::uint32_t vars = 2166136261u;
        for (const auto &list : {std::span<const ScriptVariable>(monster->script_vars), std::span<const ScriptVariable>(monster->secondary_script_vars)}) {
            for (const std::byte one : std::as_bytes(list)) {
                vars = (vars ^ static_cast<std::uint32_t>(one)) * 16777619u;
            }
        }
        char text[96];
        std::snprintf(text, sizeof text, "%d:%d:%d:%d:%08x,", i, static_cast<int>(monster->monster_id), static_cast<int>(monster->life),
                      static_cast<int>(monster->prog_no), vars);
        monsters += text;
    }
    std::string script = "-";
    if (frame % 30 == 0) {
        int                 values = 0;
        const std::uint64_t sum = coop::testhooks::ScriptVarsSum(values);
        char                text[48];
        std::snprintf(text, sizeof text, "%016llx/%d", static_cast<unsigned long long>(sum), values);
        script = text;
    }
    const CScene::BGM_INFO *const bgm = scene->GetActiveBgmInfo();
    Say("row: fight frame=" + std::to_string(frame) + " countdown=" + std::to_string(EdEventInfo.stopwatch_start != 0 ? static_cast<long long>(EdEventInfo.stopwatch_limit) : -1LL) +
        " music=" + std::to_string(bgm->load_no) + "/" + std::to_string(bgm->play_no) + " monsters=" + (monsters.empty() ? "-" : monsters) + " script=" + script);
}

} // namespace
