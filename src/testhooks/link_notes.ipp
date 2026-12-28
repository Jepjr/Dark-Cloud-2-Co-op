// link_notes.ipp: the fade, options and notice lines (part of link_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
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

// The copy's save's options, as the lines say them.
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

} // namespace
