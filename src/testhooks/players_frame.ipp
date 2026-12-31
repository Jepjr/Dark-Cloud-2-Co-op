// players_frame.ipp: the local players' start and frame (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
int coop::testhooks::MonsterHeld(PlayerNo player) {
    return MonsterOf(player);
}

void coop::testhooks::LocalPlayersStart() {
    LobbyRowStart(); // (a room the row seats names its profiles first, as the lobby's Start does)
    Configure();
    for (int i = 0; i < g_row.seated; ++i) {
        const auto player = coop::PlayerNo::FromNumber(g_row.order[i]);
        if (player && ComeIn(*player) != 0) {
            Say("row: player " + std::to_string(player->number()) + " could not be seated");
        }
    }
}

void coop::testhooks::ListLinesUnseated(long long row_tick) {
    if (g_row.seated == 0) {
        SayEventMenu(row_tick);
        FloorListLines(row_tick);
    }
}

void coop::testhooks::LocalPlayersFrame(long long frame, long long row_tick) {
    LinkRowFrameEnds(); // (the frame's end's first row work: the moment's hook calls this before any line)
    Configure();
    AutosaveOn(row_tick);
    if (g_row.seated == 0) {
        LiveFrame(frame); // (no link yet, the lobby's: each copy by its own frames)
        EndFishing(); // (a host who fishes alone before a friend comes: DC2_ROW_FISH_END)
        CatchAlone(row_tick);
        AloneSetups(row_tick);
        return;
    }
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
    // other).
    const coop::link::Now link_now = coop::link::Status();
    const long long at = link_now.linked && link_now.ran ? static_cast<long long>(link_now.next)
                             : (moment ? row_tick : frame);
    const long long tick = moment ? row_tick : frame; // (the lines' own clock: what they say, as before)
    TookLines(tick);
    LiveFrame(at);
    if (!moment || row_tick > 0) { // the setups that wait for a line: due now is their tick
        for (std::vector<LocalRow::Setup> *list : {&g_row.places, &g_row.chests, &g_row.exits, &g_row.doors}) {
            for (LocalRow::Setup &setup : *list) {
                if (setup.wait >= 0 && setup.tick == LocalRow::kWaiting && RowWaitDue(setup.wait, at)) {
                    setup.tick = at;
                }
            }
        }
        if (const char *ticks = std::getenv("DC2_ROW_TICKS"); ticks != nullptr && at >= std::atoll(ticks) - 2) {
            RowWaitsNever();
        }
    }
    const bool now = moment ? row_tick >= 1 : frame - g_row.place_frame >= kJoinAfterFrames;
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
    for (LocalRow::Setup &setup : g_row.story) {
        if (!setup.done && at >= setup.tick) {
            setup.done = true;
            const int was = GetSaveData()->GetBitFlag(setup.player);
            GetSaveData()->SetBitFlag(setup.player, static_cast<int>(setup.value));
            Say("row: story flag=" + std::to_string(setup.player) + " value=" + std::to_string(static_cast<int>(setup.value)) + " was=" + std::to_string(was) +
                " tick=" + std::to_string(at));
        }
    }
    GearRows(at);
    for (LocalRow::Setup &setup : g_row.loadouts) {
        if (!setup.done && at >= setup.tick) {
            AskLoadout(setup, at);
        }
    }
    if (place == coop::Place::kTown) { // (the event taker rows: the town's talk)
        for (LocalRow::Setup &setup : g_row.exits) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtTownExit(setup, at);
            }
        }
        OwnEventFrame(at, tick);
        for (LocalRow::Setup &setup : g_row.houses) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtHouse(setup, at);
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
        SayPoses(tick);
        if (!moment || row_tick >= 0) {
            PartWalksFrame();
        }
    }
    if (place == coop::Place::kDungeon || place == coop::Place::kTown) {
        for (LocalRow::Setup &setup : g_row.doors) {
            if (!setup.done && at >= setup.tick) {
                PlaceAtDoor(setup, at);
                if (std::getenv("DC2_ROW_DOOR_TAKEN") != nullptr) {
                    coop::link::TakenForTest(); // (a town loaded after the door seats its players, as in play)
                }
            }
        }
        for (LocalRow::Setup &setup : g_row.events) {
            const auto player = coop::PlayerNo::FromNumber(setup.player);
            const bool nobodys = setup.player == 0; // (a place's own: where the first player is)
            const auto here = nobodys ? coop::PlayerNo::FromNumber(1) : player;
            if (at >= setup.tick && here && coop::SessionRow(*here).away.away) {
                setup.done = true; // (its player is in another place: not this copy's step, nor later, when that player is back)
            }
            // (on a floor one asked while another runs is lost: it waits for the field, a value of the step, the same on every copy)
            const bool field = place != coop::Place::kDungeon || DngStatus.mode == DNG_STATUS_FIELD;
            if (!setup.done && at >= setup.tick && here && coop::BodyOf(*here) != nullptr && field) {
                setup.done = true;
                if (const char *script = std::getenv("DC2_ROW_SCRIPT"); script != nullptr) {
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
        if (!(g_row.story.empty() && g_row.events.empty()) && at % 10 == 0) {
            SayStory(at);
        }
        for (LocalRow::Setup &setup : g_row.actives) {
            if (!setup.done && at >= setup.tick) {
                ActiveItem(setup, at);
            }
        }
        SayKeys(tick);
        EndFishing();
        for (const LocalRow::Setup &setup : g_row.fishers) {
            FishRow(setup, at, tick);
        }
        SayRods(tick);
        for (LocalRow::Setup &setup : g_row.rods) {
            if (!setup.done && at >= setup.tick) {
                FindBesideRod(setup, at);
            }
        }
        PutBag(at);
        MonicaRow(at);
        for (LocalRow::Setup &setup : g_row.finds) {
            if (!setup.done && at >= setup.tick) {
                FindItem(setup, at);
            }
        }
        PhotoLines(tick);
        if (g_row.debug_off >= 0 && at >= g_row.debug_off) { // (both copies at one tick: DebugFlag is summed, world_parts.cpp "debug")
            g_row.debug_off = -1;
            DebugFlag = 0;
            Say("row: debug off tick=" + std::to_string(at));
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
        if (!setup.done && at >= setup.tick && place == coop::Place::kDungeon) {
            GiveBadge(setup, at);
        }
    }
    if (const bool town = PortLoopNo == LOOP_EDIT && PortTownLoopMode == EDIT_LOOP_WALK_MENU; town != g_row.town_menu) {
        g_row.town_menu = town;
        Say("row: town menu tick=" + std::to_string(tick) + " open=" + (town ? "1" : "0"));
    }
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
        for (LocalRow::Setup &setup : g_row.faces) {
            if (!setup.done && at >= setup.tick) {
                FacePlayer(setup, at);
            }
        }
        SphedaFrame(at, tick);
        HandsFrame(at);
        OwnEventFrame(at, tick);
        RideOnTheFloor(at);
        for (LocalRow::Setup &setup : g_row.drops) {
            if (!setup.done && at >= setup.tick) {
                DropCoin(setup, at);
            }
        }
        for (LocalRow::Setup &setup : g_row.lives) {
            if (!setup.done && at >= setup.tick) {
                SetLife(setup, at);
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
    TradeLines(tick);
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
    PanelLines(tick);
    MenuHoldsLines(tick);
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
}

// rand's first line (runtime.cpp): M8's call-site probe listened here; nothing does now (its recipe line goes when the chain
// on runtime.cpp is next remade).
void CoopSeamRandCall() {}
