// players_ending.ipp: the hooks of the game's endings (test_ending.py): their captions, their save and their lines (part of players_row.cpp,
// included in place). Jep, 2026-12-27.
// DC2_ROW_ENDING=<n>[,<c>:<n>...] (test_ending.py; <c>: that copy's own n): each time one changes, "row: ending tick=<t> loop=<PortLoopNo> town=<the town loop's mode> movie=<0|1>
// menu=<the menu's open type while an event's menu is up in a town, else -1> linked=<0|1>"; an event movie runs n times as fast. An ending's
// closing picture in the game's textures: "row: ending still=<e73601 the first's|e82401 the last's>". The save menu closed: "row: ending saved
// file=<name> loop=<the mode it is loaded to> map=<name> tree=<0|1> dungeon=<n>" of the save written last, read back, and "row: image" of it.
// "row: ending hand item=<n>": the item this copy's own player's menu holds in its hand, as the step has it, each time it changes. A save loaded
// from the title after it: "row: ending loaded loop=<n> map=<name> dungeon=<n> item=<DC2_ROW_ITEM> count=<how many the bag has>", its place up.
// As an event movie shows its first frame: "row: ending captions on=<0|1>", whether the game draws captions over it.
// DC2_ROW_CAPTIONS=<code>[,<code>...]: as a player taken to the last ending sees its closing picture, that copy asks for the captions once more in each of
// those languages (their own log lines: players ending_captions.cpp), and "row: ending captions asked language=<code> on=<0|1>" after each.
void AskCaptions(const char *list) {
    const int own = LanguageCode;
    for (const char *at = list; *at != '\0';) {
        char *end = nullptr;
        LanguageCode = static_cast<int>(std::strtol(at, &end, 10));
        if (end == at) {
            break;
        }
        EdEventInfo.caption_enable = 0;
        coop::LastEndingCaptions();
        coop::LogSettle(); // (its lines are queued, the row's are not: written before the row's own says they are there)
        Say("row: ending captions asked language=" + std::to_string(LanguageCode) + " on=" + std::to_string(EdEventInfo.caption_enable));
        at = *end == ',' ? end + 1 : end;
    }
    EdEventInfo.caption_enable = 0;
    LanguageCode = own;
}

void EndingSaved() {
    const SaveSlot                 *last = nullptr;
    const SaveSlotList              list = SaveSlotScan(false);
    std::filesystem::file_time_type at{};
    std::error_code                 error;
    for (const SaveSlot &save : list.saves) {
        if (const auto when = std::filesystem::last_write_time(save.path, error); !error && (last == nullptr || when > at)) {
            last = &save;
            at = when;
        }
    }
    const auto document = std::make_unique<SaveDocument>();
    if (last == nullptr || SaveSlotRead(last->path, *document) != SaveSlotState::Ready) {
        Say("row: ending saved file=-");
        return;
    }
    const SAVEDATA_FORMAT &image = document->image;
    Say("row: ending saved file=" + last->path.filename().string() + " loop=" + std::to_string(static_cast<int>(image.program_loop_no)) + " map=" +
        (GetMapName(image.map_no, nullptr) != nullptr ? GetMapName(image.map_no, nullptr) : "none") + " tree=" + std::to_string(static_cast<int>(image.dng_tree_flag)) + " dungeon=" +
        std::to_string(static_cast<int>(image.dungeon_no)));
    SayImage(last->path);
}

void EndingLines(long long tick) {
    if (g_row.ending <= 0) {
        return;
    }
    const char *still = mgTexManager.GetTexture("e82401", -1) != nullptr ? "e82401" : mgTexManager.GetTexture("e73601", -1) != nullptr ? "e73601" : "";
    if (still != g_row.ending_still) {
        g_row.ending_still = still;
        Say(std::string("row: ending still=") + (still[0] != 0 ? still : "-"));
        if (const char *codes = std::getenv("DC2_ROW_CAPTIONS"); codes != nullptr && still[0] != 0 && coop::link::EndingSentTo() == coop::link::EndingScene::kLast) {
            AskCaptions(codes);
        }
    }
    if (coop::link::EndingStage() == 4) { // where the ending's scene stands on its own copy
        const std::string scene = "over=" + std::to_string(EventScript.end ? 1 : 0) + " command=" + std::to_string(static_cast<int>(EdEventInfo.command_mode)) +
                                  " held=" + std::to_string(coop::WorldHeld() ? 1 : 0) + " exit=" + std::to_string(GetMainScene()->exit_flag) + " paused=" + std::to_string(GetPauseFlag());
        if (scene != g_row.ending_scene) {
            g_row.ending_scene = scene;
            Say("row: ending scene " + scene + " tick=" + std::to_string(tick));
        }
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (coop::testhooks::LinkSeats().FirstOf(coop::testhooks::ThisCopy()) == player) {
            CGameDataUsed hand;
            std::memcpy(static_cast<void *>(&hand), coop::SessionRow(player).user.hand.data(), sizeof hand);
            if (hand.item_no != g_row.ending_hand) {
                g_row.ending_hand = hand.item_no;
                Say("row: ending hand item=" + std::to_string(hand.item_no) + " tick=" + std::to_string(tick));
            }
        }
    }
    const bool        menu = PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU;
    const std::string now = "loop=" + std::to_string(static_cast<int>(PortLoopNo)) + " town=" + std::to_string(static_cast<int>(PortTownLoopMode)) + " movie=" +
                            (audio::DefaultMixer().IsPlaying(kMoviePortAudioPort) ? "1" : "0") + " menu=" + std::to_string(menu ? static_cast<int>(MenuArg.open_type) : -1) +
                            " linked=" + (coop::link::Status().linked ? "1" : "0");
    if (now != g_row.ending_said) {
        if (now.find(" movie=1") != std::string::npos && g_row.ending_said.find(" movie=1") == std::string::npos) {
            Say("row: ending captions on=" + std::to_string(EdEventInfo.caption_enable));
        }
        if (g_row.item > 0 && g_row.ending_said.find("menu=7") != std::string::npos) { // the save menu closed: who has DC2_ROW_ITEM, as it saved
            std::string        text = "row: ending bags item=" + std::to_string(g_row.item);
            const CHARA_DATA  *monica = GetUserDataMan()->GetCharaDataPtr(USER_CHARA_MONICA);
            int                worn = 0;
            for (const CGameDataUsed &place : monica->active_item) {
                worn += place.item_no == g_row.item ? 1 : 0;
            }
            for (coop::PlayerNo player : coop::AllPlayers()) {
                int has = 0;
                coop::AddBagItems(player, [&](int item) { has += item == g_row.item ? 1 : 0; });
                text += " p" + std::to_string(player.number()) + "=" + std::to_string(has);
            }
            Say(text + " worn=" + std::to_string(worn));
            EndingSaved();
        }
        if (g_row.ending_said.starts_with("loop=3 ") && !now.starts_with("loop=3 ")) { // the title left: a save loaded
            int count = 0;
            for (const CGameDataUsed &place : GetUserDataMan()->used_data) {
                CGameDataUsed item;
                std::memcpy(static_cast<void *>(&item), static_cast<const void *>(&place), sizeof item);
                count += item.item_no == g_row.item ? item.GetNum() : 0;
            }
            const CSaveData &save = *GetSaveData();
            const char      *map = GetMapName(save.map_no, nullptr);
            Say("row: ending loaded loop=" + std::to_string(static_cast<int>(PortLoopNo)) + " map=" + (map != nullptr ? map : "none") + " dungeon=" +
                std::to_string(static_cast<int>(DngStatus.dungeon_no)) + " item=" + std::to_string(g_row.item) + " count=" + std::to_string(count));
        }
        const coop::link::Now link_now = coop::link::Status(); // (the link's frame: a copy with its own menu up runs two row ticks a frame)
        g_row.ending_said = now;
        Say("row: ending tick=" + std::to_string(link_now.linked && link_now.ran ? static_cast<long long>(link_now.next) : tick) + " " + now);
    }
}
