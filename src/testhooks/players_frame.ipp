// players_frame.ipp: the local players' start and frame (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
int coop::testhooks::MonsterHeld(PlayerNo player) {
    return MonsterOf(player);
}

void coop::testhooks::PlacePlayersApart(long long row_tick) {
    if (coop::CurrentPlace() != coop::Place::kDungeon) { // (a town: each a step of 25 aside of where it stands)
        for (const coop::PlayerNo player : coop::AllPlayers()) {
            float at[4]{};
            if (CActionChara *body = coop::BodyOf(player); body != nullptr) {
                body->GetPosition(at);
                body->SetPosition(at[0] + 25.0f, at[1], at[2]);
            }
        }
        return;
    }
    const int was = g_row.monster;
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        g_row.monster = i != was && LiveMonster(i) != nullptr ? i : g_row.monster;
    }
    for (const coop::PlayerNo player : coop::AllPlayers()) {
        LocalRow::Setup beside{row_tick, player.number(), 14.0f, false};
        StandPlayer(beside, row_tick);
    }
    g_row.monster = was;
}

void coop::testhooks::LocalPlayersStart() {
    ModRowStart(); // (before any place or link: the door is open)
    ModSaveRowStart();
    LobbyRowStart(); // (a room the row seats names its profiles first, as the lobby's Start does)
    Configure();
    for (int i = 0; i < g_row.seated; ++i) {
        const auto player = coop::PlayerNo::FromNumber(g_row.order[i]);
        if (player && ComeIn(*player) != 0) {
            Say("row: player " + std::to_string(player->number()) + " could not be seated");
        }
    }
    RowLanguageAtStart(); // (before the moment's anchor or a join: the copy's language as its boot's select set it)
}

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

void coop::testhooks::ListLinesUnseated(long long row_tick) {
    if (g_row.seated == 0) {
        SayEventMenu(row_tick);
        FloorListLines(row_tick);
    }
}

namespace {
// DC2_ROW_PLACE_LOAD's stands and lines, each frame in a town (a join row's too, whose players are the link's to seat).
void PartLoads(bool moment, long long row_tick, long long frame) {
    if (g_row.steps_from < 0 && (moment ? row_tick >= 0 : true)) {
        g_row.steps_from = static_cast<long long>(coop::WorldSteps());
    }
    for (LocalRow::Setup &setup : g_row.loads) { // (by the world's steps: one world frame on every copy, its own menu's or not)
        if (!setup.done && g_row.steps_from >= 0 && static_cast<long long>(coop::WorldSteps()) - g_row.steps_from >= setup.tick) {
            PlaceAtLoad(setup, moment ? row_tick : frame);
        }
    }
    if (CScene *scene = GetMainScene(); !g_row.loads.empty() && scene != nullptr && g_row.steps_from >= 0 &&
                                        scene->bg_load_step != g_row.load_step) {
        g_row.load_step = scene->bg_load_step;
        Say("row: sub map load step=" + std::to_string(g_row.load_step) + " world=" +
            std::to_string(static_cast<long long>(coop::WorldSteps()) - g_row.steps_from) + " tick=" + std::to_string(moment ? row_tick : frame) +
            " file=" + (scene->bg_load_info.files[0].effect_directory || scene->bg_load_info.map_read_storage ? "1" : "0"));
    }
    if (CScene *scene = GetMainScene(); !g_row.loads.empty() && scene != nullptr && (moment ? row_tick >= 0 : true) &&
                                        (moment ? row_tick : frame) % 10 == 0) {
        Say("row: sub map tick=" + std::to_string(moment ? row_tick : frame) + " now=" + std::to_string(scene->now_sub_map_no));
    }
    for (coop::PlayerNo player : coop::AllPlayers()) { // (each tick, moved or not: a tick with no line is one nobody looked at)
        CActionChara *const body = !g_row.loads.empty() ? coop::BodyOf(player) : nullptr;
        if (body == nullptr) {
            continue;
        }
        float at[4]{};
        char  line[128];
        body->GetPosition(at);
        std::snprintf(line, sizeof line, "row: body %d tick=%lld at %.1f %.1f %.1f", player.number(), moment ? row_tick : frame, at[0], at[1], at[2]);
        Say(line);
    }
}
} // namespace

void coop::testhooks::LocalPlayersFrame(long long frame, long long row_tick) {
    LinkRowFrameEnds(); // (the frame's end's first row work: the moment's hook calls this before any line)
    RowLanguageDataFrame(row_tick);
    HeapCountFrame(frame);
    ModRowAlone(row_tick);
    FormRowAlone(row_tick);
    ScriptStateFrame(frame, row_tick);
    Configure();
    if (g_row.seated == 0) {
        EndFishing(); // (a host who fishes alone before a friend comes: DC2_ROW_FISH_END)
        WorksRows(row_tick, row_tick); // (a copy that plays alone)
        SayTownParts(row_tick); // (a join row's players are the link's to seat: its town says its parts all the same)
        if (coop::CurrentPlace() == coop::Place::kTown) {
            PartLoads(std::getenv("DC2_MOMENT_LOAD") != nullptr, row_tick, frame);
        }
        return;
    }
    ModSaveRowFrame(row_tick, Say);
    EndingLines(row_tick); // (the title too, where nobody has a place)
    const coop::Place place = coop::CurrentPlace();
    if (place != g_row.place) {
        g_row.place = place;
        g_row.place_frame = frame;
        for (bool &joined : g_row.joined) {
            joined = false;
        }
    }
    if (place == coop::Place::kNone) {
        return;
    }
    const bool moment = std::getenv("DC2_MOMENT_LOAD") != nullptr;
    // The clock the row's setups act on (each writes the world: a place, a leave, a chest, a circle, an item): linked, the
    // link's next frame, which every copy's frame end says alike, so the setup lands before the same frame of the world on
    // every copy; else the row's tick. A loop of an own menu alone steps no world, so on the menu's copy the row's ticks run
    // two a frame: a setup keyed on them wrote the world at another frame on each copy, and the copies parted at it, as if
    // the game had (s7-own-menu-outside: player 2's circle beside player 1's own menu, at frame 95 on one copy and 149 on the
    // other). The twin row-setups-ticks keys them on the row's ticks, as before.
    const coop::link::Now link_now = coop::link::Status();
    const long long at = link_now.linked && link_now.ran && !coop::SwitchOn(coop::TestSwitch::kRowSetupsTicks)
                             ? static_cast<long long>(link_now.next)
                             : (moment ? row_tick : frame);
    const long long tick = moment ? row_tick : frame; // (the lines' own clock: what they say, as before)
    TookLines(tick);
    if (!moment || row_tick > 0) { // the setups that wait for a line: due now is their tick
        for (std::vector<LocalRow::Setup> *list : {&g_row.places, &g_row.chests, &g_row.talks, &g_row.exits, &g_row.circles, &g_row.hits, &g_row.loads, &g_row.doors}) {
            const bool      steps = list == &g_row.loads; // (the world's steps: its own clock)
            const long long now_at = steps ? static_cast<long long>(coop::WorldSteps()) - g_row.steps_from : at;
            for (LocalRow::Setup &setup : *list) {
                if (setup.wait >= 0 && setup.tick == LocalRow::kWaiting && (!steps || g_row.steps_from >= 0) && RowWaitDue(setup.wait, now_at)) {
                    setup.tick = now_at;
                }
            }
        }
        if (const char *ticks = std::getenv("DC2_ROW_TICKS"); ticks != nullptr && at >= std::atoll(ticks) - 2) {
            RowWaitsNever();
        }
    }
    const bool now = g_row.join_at_place || (moment ? row_tick >= 1 : frame - g_row.place_frame >= kJoinAfterFrames);
    for (LocalRow::Setup &setup : g_row.leaves) {
        const auto player = coop::PlayerNo::FromNumber(setup.player);
        if (!setup.done && player && setup.player <= g_row.seated && at >= setup.tick) {
            setup.done = true;
            const auto refusal = coop::roster::Apply(coop::roster::Leave{*player, setup.value != 0.0f});
            g_row.joined[player->row()] = false;
            Say("row: left " + std::to_string(setup.player) + " tick=" + std::to_string(at) + " refusal=" +
                std::to_string(static_cast<int>(refusal)));
        }
    }
    for (LocalRow::Setup &setup : g_row.returns) {
        const auto player = coop::PlayerNo::FromNumber(setup.player);
        if (!setup.done && player && setup.player <= g_row.seated && at >= setup.tick) {
            setup.done = true;
            g_row.back[player->row()] = true;
            Say("row: returned " + std::to_string(setup.player) + " tick=" + std::to_string(at) + " refusal=" +
                std::to_string(ComeIn(*player)));
        }
    }
    if (g_row.profiles_tick >= 0 && at >= g_row.profiles_tick) { // (it writes the world's bags: the setups' clock)
        g_row.profiles_tick = -1;
        std::array<coop::ProfileChoice, coop::kMaxPlayers> named{};
        std::size_t                                        from = 0;
        for (coop::ProfileChoice &choice : named) {
            const std::size_t comma = std::min(g_row.profiles.find(',', from), g_row.profiles.size());
            if (from < g_row.profiles.size()) {
                choice.name = g_row.profiles.substr(from, comma - from);
            }
            from = comma + 1;
        }
        coop::NameProfiles(named);
        Say("row: profiles named tick=" + std::to_string(at) + " " + g_row.profiles);
    }
    for (int round = 0; round < coop::kMaxPlayers; ++round) { // (the game body's player first, whatever its number)
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (coop::link::EndingStage() == 4) {
                continue; // (a player sent to the ending stands in no place there, as in play: only the row would bring one in)
            }
            if (now && !link_now.linked && !g_row.joined[player.row()] && coop::roster::In(player)) {
                coop::LoadJoinersBody(player); // (one back in a running place, as link FrameDrawn does for a linked copy)
            }
            if (!now || g_row.joined[player.row()] || !coop::roster::In(player) || coop::SessionRow(player).away.away ||
                (!coop::JoinPlace(player) && !(g_row.back[player.row()] && coop::BodyOf(player) != nullptr))) {
                // (one in another place comes back as the link takes it in, never by the row; nor one back by DC2_ROW_RETURN, with its body
                // here since this place's start: said all the same, so its lines go on)
                continue;
            }
            g_row.joined[player.row()] = true;
            const auto character = coop::roster::CharacterOf(player);
            Say("row: player " + std::to_string(player.number()) + " joined hero=" + std::to_string(character ? character->number() : -1));
        }
    }
    MeasureFrame(tick);
    EventRoomFrame(tick);
    for (LocalRow::Setup &setup : g_row.story) {
        if (!setup.done && at >= setup.tick) {
            setup.done = true;
            const int was = GetSaveData()->GetBitFlag(setup.player);
            GetSaveData()->SetBitFlag(setup.player, static_cast<int>(setup.value));
            Say("row: story flag=" + std::to_string(setup.player) + " value=" + std::to_string(static_cast<int>(setup.value)) + " was=" + std::to_string(was) +
                " tick=" + std::to_string(at));
        }
    }
    if (!g_row.seals.empty() && at >= g_row.seals.front().tick) { // (never in the moment's replay: its own floor's load is recorded)
        coop::link::OnFloorLoadForTest(&SealFloor);
        if (at == g_row.seals.front().tick) { // (once: one who goes by a door later is not taken until it is back)
            coop::link::TakenForTest(); // (the floors to come take their players in before their openings, as in play)
        }
        coop::seal::OnPickForTest(&SealTheFloor); // (and the floor the list's pick names, before the list asks its seal: test_limited_floor.py)
        GiveScroll();
    }
    SupportRows(at);
    if (const auto held = coop::seal::HeldNow(); g_row.keeper_gone && held && held->swaps && !held->asked) {
        g_row.keeper_gone = false;
        const auto refusal = coop::roster::Apply(coop::roster::Leave{held->keeper, true});
        Say("row: keeper gone player=" + std::to_string(held->keeper.number()) + " tick=" + std::to_string(at) + " refusal=" + std::to_string(static_cast<int>(refusal)));
    }
    if (const auto held = coop::seal::HeldNow(); g_row.goer_gone && held) {
        g_row.goer_gone = false;
        g_row.goer_back = held->goer;
        g_row.goer_back_at = at + 10;
        g_row.goer_word = coop::story_call::WordOf(held->goer, 0);
        coop::roster::Apply(coop::roster::Leave{held->goer, true});
        Say("row: goer gone player=" + std::to_string(held->goer.number()) + " tick=" + std::to_string(at));
    }
    if (g_row.goer_back && at >= g_row.goer_back_at) {
        const coop::PlayerNo goer = *std::exchange(g_row.goer_back, std::nullopt);
        coop::story_call::PutWord(goer, 0, g_row.goer_word);
        const coop::story_call::Call call = coop::story_call::CallOf(goer);
        Say("row: goer back player=" + std::to_string(goer.number()) + " tick=" + std::to_string(at) + " call=" + std::to_string(call.number) +
            " asks=" + (call.state == coop::story_call::CallState::kAsks ? "1" : "0"));
    }
    CallerGone(tick);
    for (LocalRow::Setup &setup : g_row.calls_anew) {
        const auto player = coop::PlayerNo::FromNumber(setup.player);
        if (!setup.done && at >= setup.tick && player) {
            setup.done = true;
            coop::story_call::ResetPlayer(*player);
            Say("row: calls anew player=" + std::to_string(setup.player) + " tick=" + std::to_string(at));
        }
    }
    ChaseLines(at);
    for (LocalRow::Setup &setup : g_row.clocks) {
        if (!setup.done && at >= setup.tick) {
            setup.done = true;
            GetSaveData()->now_time = setup.value; // (the main loop gives it to the scene before the next step)
            Say("row: clock set=" + std::to_string(setup.value) + " tick=" + std::to_string(at));
        }
    }
    for (LocalRow::Setup &setup : g_row.floor_ids) {
        if (!setup.done && at >= setup.tick) {
            setup.done = true;
            GetSaveData()->save_dungeon.floor_id[setup.player] = static_cast<int>(setup.value);
            Say("row: floor of dungeon " + std::to_string(setup.player) + " is " + std::to_string(static_cast<int>(setup.value)) + " tick=" + std::to_string(at));
        }
    }
    if (std::getenv("DC2_ROW_FLOORS_ASKED") != nullptr && at == 30) {
        AskEveryFloor();
    }
    for (LocalRow::Setup &setup : g_row.floor_maps) {
        const auto player = coop::PlayerNo::FromNumber(setup.player);
        if (!setup.done && at >= setup.tick && player) {
            setup.done = true;
            coop::LeaveByMenu(*player, 0, 0, static_cast<int>(setup.value));
            Say("row: floor map player " + std::to_string(setup.player) + " floor=" + std::to_string(static_cast<int>(setup.value)) +
                " tick=" + std::to_string(at));
        }
    }
    if (place == coop::Place::kTown || place == coop::Place::kDungeon) { // (who fishes: in a town, on a floor)
        if (!g_row.fishers.empty()) {
            FishRow(g_row.fishers.front(), at, tick);
        }
        // (the others only ask, once; value 1: the fishing that runs ends, the game's own way out; 2: as its player's menu closes without the rod;
        // 3: asked with the weapon kept in the bag)
        for (std::size_t i = 1; i < g_row.fishers.size(); ++i) {
            LocalRow::Setup &setup = g_row.fishers[i];
            if (const auto player = coop::PlayerNo::FromNumber(setup.player); player && !setup.done && at >= setup.tick) {
                setup.done = true;
                if (setup.value == 1.0f) {
                    coop::AsSubGameTaker([] { return sgBreakSubGame(); });
                    Say("row: fish ended player " + std::to_string(player->number()) + " tick=" + std::to_string(tick));
                } else if (setup.value == 2.0f) {
                    CloseWithoutRod(*player, tick);
                } else if (setup.value == 3.0f) {
                    AskWithRod(*player, tick);
                } else {
                    AskFishing(*player, tick);
                }
            }
        }
    }
    if (place == coop::Place::kTown) { // (the event taker rows: the town's talk)
        for (LocalRow::Setup &setup : g_row.talks) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtVillager(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.exits) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtTownExit(setup, at);
            }
        }
        ScriptVarsFrame(at, [](const char *line) { Say(line); });
        OwnEventFrame(at, tick);
        for (LocalRow::Setup &setup : g_row.houses) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtHouse(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.townsfolk) {
            if (!setup.done && at >= setup.tick) {
                setup.done = true;
                SayTownsfolk(at);
            }
        }
        for (LocalRow::Setup &setup : g_row.editors) {
            if (!setup.done && at >= setup.tick) {
                setup.value == 0.5f ? NearRequest(setup, at) : EditorCase(setup, at);
                break;
            }
        }
        SayEditor(at);
        SayRequests(at);
        SayHands(at);
        SayTownParts(at);
        SayPoses(tick);
        for (LocalRow::Setup &setup : g_row.doors) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtDoor(setup, at);
                if (std::getenv("DC2_ROW_DOOR_TAKEN") != nullptr) {
                    coop::link::TakenForTest(); // (a town loaded after the door seats its players, as in play)
                }
            }
        }
        if (const char *ahead = std::getenv("DC2_ROW_AHEAD"); ahead != nullptr && at == 30) {
            AskAhead(ahead);
        }
        PartLoads(moment, row_tick, frame);
        if (!moment || row_tick >= 0) {
            PartWalksFrame();
        }
        for (LocalRow::Setup &setup : g_row.fades) {
            if (!setup.done && at >= setup.tick) {
                FadeVillager(setup, at);
            }
        }
    }
    if (place == coop::Place::kDungeon || place == coop::Place::kTown) {
        for (LocalRow::Setup &setup : g_row.events) {
            const auto player = coop::PlayerNo::FromNumber(setup.player);
            const bool nobodys = setup.player == 0; // (a place's own: where the first player is)
            const auto here = nobodys ? coop::PlayerNo::FromNumber(1) : player;
            if (at >= setup.tick && here && coop::SessionRow(*here).away.away) {
                setup.done = true; // (its player is in another place: not this copy's step, nor later, when that player is back)
            }
            // (on a floor one asked while another runs is lost: it waits for the field, a value of the step, the same on every copy)
            const bool field = (place != coop::Place::kDungeon || DngStatus.mode == DNG_STATUS_FIELD) && (!g_row.event_aside || AnyAside());
            if (!setup.done && at >= setup.tick && here && coop::BodyOf(*here) != nullptr && field) {
                setup.done = true;
                const char *const from = std::getenv("DC2_ROW_SCRIPT_FROM");
                if (const char *script = std::getenv("DC2_ROW_SCRIPT"); script != nullptr && (from == nullptr || setup.tick >= std::atoi(from))) {
                    if (place == coop::Place::kDungeon) { // (a floor's events are read from the floor's own buffer; a town names its own as it starts)
                        SetScriptBuffer(&BuffScriptData);
                    }
                    LoadScript(dc2::world::MapPath(script) + ".stb");
                }
                const bool pass = !nobodys && coop::BeginOwnPass(*player);
                GetMainScene()->RunEvent(static_cast<int>(setup.value), nullptr);
                if (pass) {
                    coop::EndOwnPass();
                }
                Say("row: event asked=" + std::to_string(static_cast<int>(setup.value)) + " player " + std::to_string(setup.player) + " tick=" + std::to_string(at));
            }
        }
        if (!(g_row.story.empty() && g_row.doors.empty() && g_row.events.empty()) && at % 10 == 0) {
            SayStory(at);
        }
        for (LocalRow::Setup &setup : g_row.actives) {
            if (!setup.done && at >= setup.tick) {
                ActiveItem(setup, at);
            }
        }
        SayKeyList(tick);
        SayKeys(tick);
        EndFishing();
        SayRods(tick);
        for (LocalRow::Setup &setup : g_row.rod_points) {
            if (!setup.done && at >= setup.tick) {
                GiveRodPoints(setup);
            }
        }
        SayRodPoints(tick);
        WorksRows(at, tick);
        for (LocalRow::Setup &setup : g_row.rods) {
            if (!setup.done && at >= setup.tick) {
                FindBesideRod(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.fills) {
            if (!setup.done && at >= setup.tick) {
                FillBag(setup, at);
            }
        }
        PutBag(at);
        for (LocalRow::Setup &setup : g_row.flights) {
            if (!setup.done && at >= setup.tick) {
                LeaveFlight(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.way_finds) {
            FindOnWay(setup, at);
        }
        for (LocalRow::Setup &setup : g_row.finds) {
            if (!setup.done && at >= setup.tick && (!g_row.find_aside || AnyAside())) {
                FindItem(setup, at);
            }
        }
        PhotoLines(tick);
        if (g_row.debug_off >= 0 && at >= g_row.debug_off) { // (both copies at one tick: DebugFlag is summed, world_parts.cpp "debug")
            g_row.debug_off = -1;
            DebugFlag = 0;
            Say("row: debug off tick=" + std::to_string(at));
        }
        RoboVoiceLines(tick);
        if (g_row.drama >= 0 && at >= g_row.drama && coop::EventTakerNow()) {
            g_row.drama = -1;
            InitDramaScene(); // the game's own, as a drama's script begins (enable_drama_skip): its pause offers the skip
            Say("row: drama tick=" + std::to_string(at));
        }
        SayEvent(tick);
    }
    if (!g_row.lives.empty() && PortLoopNo != g_row.loop_said) { // (DC2_ROW_HP's rows: where a defeat's way out goes)
        g_row.loop_said = PortLoopNo;
        Say("row: loop tick=" + std::to_string(tick) + " loop=" + std::to_string(static_cast<int>(PortLoopNo)));
    }
    if (EdEventInfo.skip_state != g_row.skip_state) { // (the pause's skip row: 2, the skip's fade out, then 3 and 0 as it ends)
        g_row.skip_state = EdEventInfo.skip_state;
        Say("row: event skip tick=" + std::to_string(tick) + " state=" + std::to_string(g_row.skip_state));
    }
    for (LocalRow::Setup &setup : g_row.rides) {
        if (!setup.done && at >= setup.tick && (place == coop::Place::kDungeon || setup.value == 1.0f)) { // (1: in the town too, before they part)
            GiveRidepod(setup, at);
        }
    }
    for (LocalRow::Setup &setup : g_row.badges) {
        if (!setup.done && at >= setup.tick && (place == coop::Place::kDungeon || std::getenv("DC2_ROW_BADGE_CHOSEN") != nullptr)) { // (chosen: in the town too, before they part)
            GiveBadge(setup, at);
        }
    }
    if (const bool town = PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU; town != g_row.town_menu) {
        g_row.town_menu = town;
        Say("row: town menu tick=" + std::to_string(tick) + " open=" + (town ? "1" : "0"));
    }
    DrawWalkerFrame(at, tick);
    BodiesDrawnFrame(tick);
    if (place == coop::Place::kDungeon) {
        for (LocalRow::Setup &setup : g_row.places) {
            if (!setup.done && at >= setup.tick) {
                StandPlayer(setup, at);
            }
        }
        SayEventMenu(tick);
        for (LocalRow::Setup &setup : g_row.exits) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtExit(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.chests) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtChest(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.circles) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtCircle(setup, at);
            }
        }
        NearFrame(at, tick);
        LockOnFrame(tick);
        EffectsFrame(at, tick);
        for (LocalRow::Setup &setup : g_row.faces) {
            if (!setup.done && at >= setup.tick) {
                FacePlayer(setup, at);
            }
        }
        SphedaFrame(at, tick);
        OwnEventFrame(at, tick);
        RideOnTheFloor(at);
        ShotLines(tick);
        GuardLines(at);
        for (LocalRow::Setup &setup : g_row.shots) {
            if (!setup.done && at >= setup.tick) {
                Shoot(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.loadouts) {
            if (!setup.done && at >= setup.tick) {
                AskLoadout(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.drops) {
            if (!setup.done && at >= setup.tick) {
                DropCoin(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.grown) {
            if (!setup.done && at >= setup.tick) {
                GrowWeapon(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.lives) {
            if (!setup.done && at >= setup.tick) {
                SetLife(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.hits) {
            if (!setup.done && at >= setup.tick) {
                HitPlayer(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.form_effects) {
            if (!setup.done && at >= setup.tick) {
                FormEffect(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.form_lives) {
            if (!setup.done && at >= setup.tick) {
                SetLife(setup, at, true);
            }
        }
        for (LocalRow::Setup &setup : g_row.items) {
            if (!setup.done && at >= setup.tick) {
                DropCoin(setup, at, PULL_ITEM_ITEM);
            }
        }
    }
    for (LocalRow::Setup &setup : g_row.eyes) {
        const auto player = coop::PlayerNo::FromNumber(setup.player);
        if (!setup.done && player && coop::roster::In(*player) && tick >= setup.tick) {
            setup.done = true;
            coop::OwnRow(*player).options.eye_reverse = static_cast<signed char>(setup.value);
            Say("row: own eye_reverse " + std::to_string(setup.player) + " tick=" + std::to_string(tick) +
                " value=" + std::to_string(static_cast<int>(setup.value)));
        }
    }
    for (LocalRow::Setup &setup : g_row.copy_options) { // what a copy's own save says (a joiner's), no menu of the leader's
        CSaveData *save = GetSaveData();
        if (!setup.done && save != nullptr && tick >= setup.tick) {
            setup.done = true;
            save->GetConfig()->fast_time = setup.player;
            save->GetConfig()->message_speed = static_cast<int>(setup.value);
            Say("row: copy options tick=" + std::to_string(tick) + " fast=" + std::to_string(setup.player) +
                " message=" + std::to_string(static_cast<int>(setup.value)));
        }
    }
    if (g_row.save_sums) {
        SaveLine(tick);
    }
    for (LocalRow::Setup &setup : g_row.views) {
        if (!setup.done && tick >= setup.tick) {
            setup.done = true;
            coop::SetViewChoice(coop::PlayerNo::FromNumber(setup.player));
            Say("row: view " + std::to_string(setup.player) + " tick=" + std::to_string(tick));
        }
    }
    if (g_row.save_tick >= 0 && tick >= g_row.save_tick) {
        g_row.save_tick = -1;
        SaveGame(tick);
    }
    for (LocalRow::Setup &setup : g_row.saves) {
        const int kind = setup.player;
        if (!setup.done && (kind >= 22 ? at : tick) >= setup.tick) {
            if ((kind == 22 || kind == 23) && coop::between::OnTheirWay().empty()) {
                continue;
            }
            setup.done = true;
            if (kind == 5 && setup.value > 0 && static_cast<int>(setup.value) != ThisCopy()) {
                continue; // (a save one copy alone has: s10-ending)
            }
            SaveGame(tick, kind, static_cast<int>(setup.value));
        }
    }
    if (g_row.load_tick >= 0 && tick >= g_row.load_tick) {
        g_row.load_tick = -1;
        LoadGame(tick);
    }
    if (std::getenv("DC2_ROW_AQUARIUMS") != nullptr && tick % 10 == 0) { // (the aquarium rows: test_aquarium_own.py)
        Say("row: aquariums tick=" + std::to_string(tick) + AquariumsText());
    }
    TradeLines(tick);
    SealLine(tick);
    ReadyLines(tick);
    AlongLines(tick);
    FloorWaitLines(tick);
    FloorListLines(tick);
    DownLines(tick);
    SettingsLines(tick);
    if (g_row.menu_work) {
        MusicLine(tick);
    }
    for (coop::PlayerNo player : coop::AllPlayers()) { // the tick a player's own menu shuts: a row waits on it, not on a tick
        const bool open = coop::OwnRow(player).menu.open;
        if (g_row.menu_open[player.row()] && !open) {
            Say("row: menu " + std::to_string(player.number()) + " shut tick=" + std::to_string(tick) +
                " reload=" + (coop::OwnRow(player).fishing.reload ? "1" : "0"));
        }
        if (g_row.menu_work && open && coop::MenuOwner() == player) {
            MenuWorkLines(player, !g_row.menu_open[player.row()], tick);
        }
        g_row.menu_open[player.row()] = open;
        if (open && coop::MenuOwner() == player) { // each tick of it here: the world's fade and the player's own (s7-own-fade)
            const coop::FadesSeen fades = coop::SeeFades(player);
            Say("row: own fade " + std::to_string(player.number()) + " tick=" + std::to_string(moment ? row_tick : frame) +
                " world=" + std::to_string(fades.world_mode) + "/" + std::to_string(fades.world_end) +
                " own=" + (fades.own ? std::to_string(fades.own_mode) : std::string("none")) + " moved=" + std::to_string(fades.moved));
        }
        if (const coop::FadesSeen fades = coop::SeeFades(player); fades.left) { // (a camera's cross-fade: s7-own-camera-fade)
            char line[160];
            std::snprintf(line, sizeof line, "row: own fade left %d tick=%lld world=%d/%d own=%d alpha=%.1f drawn=%d", player.number(),
                          moment ? row_tick : frame, fades.world_mode, fades.world_end, fades.own_mode, fades.own_alpha, fades.drawn);
            Say(line);
        }
        if (open) { // each tick of it: whether the menu's arguments hold the storage of its player's body (-1: none to compare)
            const std::optional<coop::MenuStorage> own = coop::BodyMenuStorage(player);
            const int same = !own ? -1 : MenuArg.chara_stack == own->buffer && MenuArg.base_chara_stack == own->stacks &&
                                                 MenuArg.chara_tex_block == own->texb ? 1 : 0;
            Say("row: menu storage " + std::to_string(player.number()) + " tick=" + std::to_string(tick) +
                " own=" + std::to_string(same) + " chr=" + std::to_string(MenuArg.active_chara_no));
        }
    }
    EyeLines(tick);
    PanelLines(tick);
    MenuHoldsLines(tick);
    BagOrderLine(tick);
    if (g_row.item > 0) { // each tick it changes: in every bag together, and on its way between two (s10-items-away)
        int bags = 0, way = 0;
        for (coop::PlayerNo player : coop::AllPlayers()) {
            const auto bag = coop::BagOf(player, g_row.item);
            bags += bag ? bag->count : 0;
        }
        for (const coop::between::OnItsWay &one : coop::between::OnTheirWay()) {
            CGameDataUsed item;
            std::memcpy(static_cast<void *>(&item), one.item, sizeof item);
            way += item.item_no == g_row.item ? item.GetNum() : 0;
        }
        if (std::exchange(g_row.item_all, std::pair(bags, way)) != std::pair(bags, way)) {
            Say("row: item all tick=" + std::to_string(tick) + " bags=" + std::to_string(bags) + " way=" + std::to_string(way));
        }
    }
    if (tick % kEvery == 0) { // on a moment, every 10th row tick (the rows read those ticks)
        WeaponLines(tick);
        if (g_row.loan) {
            Say("row: loan tick=" + std::to_string(tick) + " lent=" + std::to_string(coop::loan::LentBits()) +
                PartyText());
        }
        for (coop::PlayerNo player : coop::AllPlayers()) {
            CActionChara *body = g_row.joined[player.row()] ? coop::BodyOf(player) : nullptr;
            if (body == nullptr) {
                // (over a link, one back in this place by the link's own way is not the row's to join: its bag is said all the same)
                const bool here = g_row.item != 0 && link_now.linked && coop::roster::In(player) && !coop::SessionRow(player).away.away && coop::BodyOf(player) != nullptr;
                const auto bag = g_row.back[player.row()] || here ? coop::BagOf(player, g_row.item) : std::nullopt;
                if (bag) {
                    char line[160];
                    std::snprintf(line, sizeof line, "row: bag %d tick=%lld gilda=%d places=%d count=%d profile=%s", player.number(),
                                  moment ? row_tick : frame, bag->gilda, bag->places, bag->count, bag->profile.c_str());
                    Say(line);
                }
                continue;
            }
            float pos[4]{};
            body->GetPosition(pos);
            unsigned motion = 2166136261u;
            for (const char *c = body->GetNowMotionName(); c != nullptr && *c; ++c) {
                motion = (motion ^ static_cast<unsigned char>(*c)) * 16777619u;
            }
            const auto vitals = coop::VitalsOf(player);
            char       line[220];
            std::snprintf(line, sizeof line, "row: player %d tick=%lld at %.1f %.1f %.1f status=%d prog=%d motion=%08x hp=%d money=%d",
                          player.number(), tick, pos[0], pos[1], pos[2], static_cast<int>(body->now_status),
                          static_cast<int>(body->prog_no), motion, vitals ? vitals->hp : -1, vitals ? vitals->money : -1);
            Say(line);
            if (const auto bag = coop::BagOf(player, g_row.item)) {
                std::snprintf(line, sizeof line, "row: bag %d tick=%lld gilda=%d places=%d count=%d profile=%s", player.number(),
                              tick, bag->gilda, bag->places, bag->count, bag->profile.c_str());
                Say(line);
            }
            Say("row: form " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " chr=" + std::to_string(FormOf(player)) +
                " monster=" + std::to_string(MonsterOf(player)));
            if (CUserDataManager *user = GetUserDataMan(); user != nullptr && g_row.badge_class >= 0 && !g_row.badges.empty()) {
                const MOS_CHANGE_PARAM *record = user->monster_box.GetMonsterBajjiData(static_cast<int>(g_row.badges.front().value));
                const auto              drops = coop::BagOf(player, ITEM_ID_MONSTER_DROP);
                const auto              items = coop::BagOf(player, g_row.badge_item);
                std::snprintf(line, sizeof line, "row: badge %d tick=%lld class=%d monster=%d level=%d drops=%d item=%d", player.number(),
                              tick, record != nullptr ? static_cast<int>(record->class_level) : -1,
                              record != nullptr ? static_cast<int>(record->monster_id) : -1, record != nullptr ? static_cast<int>(record->level) : -1,
                              drops ? drops->count : -1, items ? items->count : -1);
                Say(line);
            }
            if (CUserDataManager *user = GetUserDataMan(); user != nullptr && g_row.item != 0) {
                const int         chr = coop::BodyChrOf(player); // (with DC2_ROW_ITEM: what the hero's first active-item place holds)
                CHARA_DATA       *data = chr == USER_CHARA_MAX || chr == USER_CHARA_MONICA ? user->GetCharaDataPtr(chr) : nullptr;
                std::snprintf(line, sizeof line, "row: active %d tick=%lld chr=%d item=%d num=%d", player.number(), tick,
                              chr, data != nullptr ? static_cast<int>(data->active_item[0].item_no) : -1,
                              data != nullptr ? static_cast<int>(data->active_item[0].GetNum()) : -1);
                Say(line);
            }
            if (const auto pitch = coop::EyePitch(player)) { // (only while it is: the rows before the eye view keep their lines)
                std::snprintf(line, sizeof line, "row: eye %d tick=%lld pitch=%.4f", player.number(), tick,
                              static_cast<double>(*pitch));
                Say(line);
            }
            const coop::PlayerMenu &menu = coop::OwnRow(player).menu; // (only while it is so, as the eye line)
            if (menu.open) {
                Say("row: menu " + std::to_string(player.number()) + " tick=" + std::to_string(tick));
                if (coop::MenuOwner() == player && MenuCommonInfo != nullptr && MenuCommonInfo->now_mode == MENU_MODE_ITEM) { // (which page: its drawing copy alone knows)
                    Say("row: item page " + std::to_string(player.number()) + " tick=" + std::to_string(tick));
                }
            }
            if (menu.paused) {
                Say("row: pause " + std::to_string(player.number()) + " tick=" + std::to_string(tick));
            }
            const coop::PlayerCamera &own = coop::OwnFloorRow(player).camera;
            const auto                drawn = coop::DrawnCameraYaw();
            if (own.of != nullptr && drawn) { // the player's own camera angle, and the angle of the camera the copy draws from
                std::snprintf(line, sizeof line, "row: camera %d tick=%lld yaw=%.4f drawn=%.4f", player.number(),
                              tick, own.yaw, *drawn);
                Say(line);
            }
        }
        if (place == coop::Place::kDungeon) {
            MonsterLines(tick);
            ChestLine(tick);
            if (CSaveData *save = GetSaveData(); save != nullptr && save->GetConfig() != nullptr) { // the map's size the copy shows
                Say("row: map tick=" + std::to_string(tick) + " size=" + std::to_string(static_cast<int>(save->GetConfig()->map)));
            }
        } else if (CScene *scene = GetMainScene(); scene != nullptr) { // the town's clock
            char line[80];
            std::snprintf(line, sizeof line, "row: clock tick=%lld time=%.4f day=%d", tick, static_cast<double>(scene->time), static_cast<int>(scene->day));
            Say(line);
        }
        if (CSaveData *save = GetSaveData(); save != nullptr) { // the options the copy's save holds between passes
            char line[120];
            std::snprintf(line, sizeof line, "row: options tick=%lld fast=%d message=%d eye=%d", tick,
                          static_cast<int>(save->GetConfig()->fast_time), static_cast<int>(save->GetConfig()->message_speed),
                          static_cast<int>(save->GetConfig()->eye_reverse));
            Say(line);
        }
        HudLines(tick, place == coop::Place::kDungeon);
        const coop::ViewGuardStats guard = coop::GetViewGuardStats();
        char                       guard_line[200];
        std::snprintf(guard_line, sizeof guard_line, "row: view guard runs=%ld faults=%ld first=%s", guard.runs, guard.faults,
                      *guard.first ? guard.first : "-");
        Say(guard_line);
        RosterLines(tick);
        PartyLines(tick, place == coop::Place::kDungeon);
        if (const auto holder = coop::swap::Holder()) { // the game's first pad port, as the readers outside a pass see it next
            char pad_line[140];
            std::snprintf(pad_line, sizeof pad_line, "row: pad outside tick=%lld holder=%d port=%x own=%x seat=%x as=%d", tick,
                          holder->player().number(), static_cast<unsigned>(GamePad__2.pad[0].button) & 0xffffu,
                          static_cast<unsigned>(coop::TickRow(holder->player()).pad.buttons) & 0xffffu,
                          static_cast<unsigned>(coop::OwnRow(holder->player()).menu.pad.buttons) & 0xffffu, coop::OutsidePlayer().value_or(holder->player()).number());
            Say(pad_line);
        }
    }
    if (g_row.swap_check && frame % kSwapEvery == 0) {
        const coop::SwapStats stats = coop::GetSwapStats();
        char                  line[200];
        std::snprintf(line, sizeof line, "row: swap checks=%ld faults=%ld pure=%ld pure_faults=%ld roles=%ld fields=%d first=%s unlisted=%d",
                      stats.checks, stats.faults, stats.pure, stats.pure_faults, stats.roles_faults, stats.fields,
                      *stats.first_fault ? stats.first_fault : "-", stats.unlisted);
        Say(line);
    }
}

// rand's first line (runtime.cpp): M8's call-site probe listened here; nothing does now (its recipe line goes when the chain
// on runtime.cpp is next remade).
void CoopSeamRandCall() {}
