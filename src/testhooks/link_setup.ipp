// link_setup.ipp: the link row's setup: its configuration, the open, the meet and the load lines (part of link_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
void Say(const std::string &line) {
    std::fprintf(g_link_row.log, "%s\n", line.c_str());
    std::fflush(g_link_row.log);
}

// The process ends: a slow teardown on its copy (an exit handler set before the link's: the Leave is said first).
void ExitSlow() {
    if (g_link_row.exit_slow_ms <= 0 || g_link_row.exit_slow_copy != coop::testhooks::ThisCopy()) {
        return;
    }
    Say("row: link exit slow copy=" + std::to_string(g_link_row.exit_slow_copy) + " ms=" + std::to_string(g_link_row.exit_slow_ms));
    std::this_thread::sleep_for(std::chrono::milliseconds(g_link_row.exit_slow_ms));
}

void Configure() {
    if (g_link_row.configured) {
        return;
    }
    g_link_row.configured = true;
    const char *row = std::getenv("DC2_LINK_ROW");
    g_link_row.copies = row != nullptr ? std::atoi(row) : 0;
    if (g_link_row.copies < 1 || g_link_row.copies > coop::kMaxPlayers) {
        g_link_row.copies = 0;
        const char *alone = std::getenv("DC2_ROW_ALONE");
        g_link_row.alone = row == nullptr && alone != nullptr && std::strcmp(alone, "1") == 0;
        if (!g_link_row.alone) {
            return;
        }
    }
    if (const char *join = std::getenv("DC2_LINK_JOIN"); join != nullptr) {
        g_link_row.join_copy = std::atoi(join);
    }
    if (const char *say = std::getenv("DC2_ROW_GAP_SAY"); say != nullptr) {
        g_link_row.gap_say = std::strtoll(say, nullptr, 10);
        g_link_row.gap_stands = true;
    }
    if (const char *paced = std::getenv("DC2_ROW_PACED"); paced != nullptr && std::strcmp(paced, "1") == 0) {
        g_link_row.paced = true;
    }
    if (const char *log = std::getenv("DC2_ROW_LOG"); log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_link_row.log = file;
        }
    }
    if (const char *quit = std::getenv("DC2_ROW_QUIT"); quit != nullptr) {
        std::sscanf(quit, "%d:%lld", &g_link_row.quit_copy, &g_link_row.quit_tick);
        if (int copy = 0; std::sscanf(quit, "%d:f%lld", &copy, &g_link_row.quit_tick) == 2) {
            g_link_row.quit_at_frame = true;
        }
        std::sscanf(quit, "%*d:said+%lld", &g_link_row.quit_said);
        g_link_row.quit_at_offer = std::strstr(quit, ":offer") != nullptr;
    }
    if (const char *die = std::getenv("DC2_ROW_DIE"); die != nullptr) {
        std::sscanf(die, "%d:%lld", &g_link_row.die_copy, &g_link_row.die_tick);
        std::sscanf(die, "%*d:said+%lld", &g_link_row.die_said);
    }
    if (const char *slow = std::getenv("DC2_ROW_EXIT_SLOW"); slow != nullptr) {
        std::sscanf(slow, "%d:%lld", &g_link_row.exit_slow_copy, &g_link_row.exit_slow_ms);
        std::atexit(ExitSlow); // (before the link opens: the link's own handler, set at its open, runs first)
    }
    if (const char *shape = std::getenv("DC2_ROW_LINK_SHAPE"); shape != nullptr) {
        std::sscanf(shape, "%d:%d:%d", &g_link_row.shape_loss, &g_link_row.shape_ms, &g_link_row.shape_jitter);
    }
    if (const char *line = std::getenv("DC2_ROW_LINE"); line != nullptr) {
        coop::link::TestLine one;
        if (std::sscanf(line, "%d:%d:%d:%d", &one.loss_mille, &one.ms, &one.jitter_ms, &one.kbit) == 4) {
            coop::link::LineForTest(one);
        }
    }
    if (const char *cable = std::getenv("DC2_ROW_CABLE"); cable != nullptr) {
        for (int i = 0; i < 4 && cable != nullptr && *cable != '\0'; ++i) {
            LinkRow::Cable &one = g_link_row.cables[i];
            char how = 0;
            const char *wait = std::strstr(cable, ":@"); // (in this entry's own tick's place)
            if (wait != nullptr && std::sscanf(cable, "%d", &one.copy) == 1 && wait == cable + std::strcspn(cable, ":")) {
                cable = wait + 1;
                if (one.copy == coop::testhooks::ThisCopy()) {
                    one.wait = coop::testhooks::RowWaitRead(cable, "DC2_ROW_CABLE", one.copy);
                } else { // (another copy's: only passed over)
                    cable = std::strchr(std::strchr(cable, '/') + 1, '/');
                    cable = std::strchr(cable, ':') + 1;
                }
                one.tick = LinkRow::kWaiting;
                std::sscanf(cable, "%lld%c", &one.ms, &how);
            } else {
                std::sscanf(cable, "%d:%lld:%lld%c", &one.copy, &one.tick, &one.ms, &how);
            }
            one.sends_only = how == 'o';
            one.coming_back = how == 'b';
            cable = std::strchr(cable, ',');
            cable = cable != nullptr ? cable + 1 : nullptr;
        }
    }
    coop::link::SetTold(Say); // the lockstep's verdicts on a leaving or silent member, as made (a copy in its wait too)
    const int copy = coop::testhooks::ThisCopy();
    if (copy >= 1 && copy <= g_link_row.copies) {
        coop::transport::Options options;
        options.ports = coop::transport::PortsOfCopy(copy);
        options.loopback_only = true;
        g_link_row.endpoint = coop::transport::Endpoint::Open(options, &g_link_row.endpoint_why);
        if (g_link_row.endpoint) {
            coop::testhooks::RowPortSay(g_link_row.endpoint->port());
        }
    }
}

// Copy far's port on this PC, as it said it (RowPortOf); its copy says it at its start, before any copy links, so the wait is
// short (said once it passes a second). Nothing past 30 s.
std::optional<int> PeerPort(int far) {
    for (int waited = 0; waited <= 30000; waited += 10) {
        if (const std::optional<int> port = coop::testhooks::RowPortOf(far)) {
            return port;
        }
        if (waited == 1000) {
            Say("row: link waits for copy " + std::to_string(far) + "'s port");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return std::nullopt;
}

void Open() {
    const int copy = coop::testhooks::ThisCopy();
    if (copy < 1 || copy > g_link_row.copies) {
        Say("row: link failed: copy " + std::to_string(copy) + " is not one of the row's " + std::to_string(g_link_row.copies));
        return;
    }
    const coop::testhooks::RowSeats seats = coop::testhooks::LinkSeats();
    if (!seats.Fits(g_link_row.copies)) {
        Say("row: link failed: " + std::to_string(g_link_row.copies) + " copies of " + std::to_string(seats.each()) + " players each are more than " +
            std::to_string(coop::kMaxPlayers));
        return;
    }
    coop::link::Start start;
    start.own = seats.PlayersOf(copy);
    start.session = seats.PlayersIn(g_link_row.copies);
    if (!g_link_row.endpoint) {
        Say("row: link failed " + g_link_row.endpoint_why);
        return;
    }
    for (int far = 1; far <= g_link_row.copies; ++far) { // each copy elsewhere, with the players it plays
        if (far != copy) {
            const std::optional<int> port = PeerPort(far);
            if (!port) {
                Say("row: link failed copy " + std::to_string(far) + " said no port");
                return;
            }
            start.peers.push_back(coop::link::Peer{coop::transport::Address{0x7F000001u, static_cast<std::uint16_t>(*port)}, seats.PlayersOf(far)});
            start.copies.push_back(seats.PlayersOf(far)); // (a row links every copy to every other)
        }
    }
    if (const char *heroes = std::getenv("DC2_ROW_HEROES"); heroes != nullptr) { // (each player's pick, as the lobby gives them)
        std::istringstream picks(heroes);
        for (int player = 0, hero = -1; player < coop::kMaxPlayers && picks >> hero; ++player) {
            start.heroes[player] = coop::Character::FromNumber(hero);
        }
    }
    coop::link::DoorsForAllForTest(std::getenv("DC2_ROW_DOORS_FOR_ALL") != nullptr);
    start.ports = coop::transport::PortRange{coop::transport::PortsOfCopy(copy).first, 1};
    start.loopback_only = true;
    start.delay = coop::session::kDefaultDelay;
    start.test_lag_ms = g_link_row.shape_ms;
    start.test_loss_pct = g_link_row.shape_loss;
    start.test_jitter_ms = g_link_row.shape_jitter;
    // (the link rows' start: every player in at frame 0, seated and joined by the test hooks; a join row's: the one way in, copy 1
    // leading)
    start.all_in = g_link_row.join_copy == 0;
    start.returns = start.all_in && std::getenv("DC2_LINK_RETURNS") != nullptr;
    const int   port = g_link_row.endpoint->port();
    std::string why;
    if (!coop::link::Open(start, std::move(g_link_row.endpoint), &why)) {
        Say("row: link failed " + why);
        return;
    }
    // (debug: the retail debug flag; port2: the game's lock on its second pad port, lifted at the title by the debug mode)
    Say("row: link open copy=" + std::to_string(copy) + (seats.each() > 1 ? " seats=" + std::to_string(seats.each()) : "") + " port=" + std::to_string(port) + " delay=" +
        std::to_string(coop::link::Status().delay) + " on=loopback debug=" +
        std::to_string(DebugFlag) + " port2=" + (GamePad__2.key_lock2 ? "locked" : "open"));
    // The link's start: frame `delay` (tick delay + 1), the first that needs every copy's input, and the next `delay` frames take
    // the inputs of the others' first frames after their open (made at their own start's pace: copy 2's second frame after a late
    // open took 43-45 ms). After it: from tick 2 x delay + 1, by the session's setting, never by a longer first delay the trips
    // gave the link (s7-link-start): no tick more is left out.
    g_link_row.gap_after_from = 2 * coop::session::kDefaultDelay + 1;
}

long long WallMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Before this copy's first open: its moment is made; not on a join row, it waits for every other copy's (the meet,
// above), so the copies' silence times start together however unevenly the PC ran them to here.
void Meet() {
    const int copy = coop::testhooks::ThisCopy();
    if (g_link_row.join_copy != 0) {
        return;
    }
    coop::testhooks::RowMetSay();
    const long long from = WallMs();
    coop::stands::Held(true); // (held on purpose: no line of a copy that stands still)
    for (int far = 1; far <= g_link_row.copies; ++far) {
        while (far != copy && !coop::testhooks::RowMetBy(far)) {
            if (WallMs() - from >= kMeetMs) {
                Say("row: link met never copy=" + std::to_string(far) + " waited_ms=" + std::to_string(WallMs() - from) + " by=" + std::to_string(copy));
                std::exit(kNeverMet);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    coop::stands::Held(false);
    Say("row: link met copy=" + std::to_string(copy) + " waited_ms=" + std::to_string(WallMs() - from));
}

// Loads and the frame gaps (s7-loads): the gap between two frame ends, this copy's own load's milliseconds in it left out.
void LoadLines(long long row_tick, const coop::link::Now &now) {
    if (now.loads != g_link_row.loads_said || now.load_ms != g_link_row.load_ms_said) {
        g_link_row.loads_said = now.loads;
        g_link_row.load_ms_said = now.load_ms;
        Say("row: link load tick=" + std::to_string(row_tick) + " loads=" + std::to_string(now.loads) + " load_ms=" +
            std::to_string(now.load_ms) + " words=" + std::to_string(now.rest_words) + (now.loading ? " loading" : ""));
    }
    if (now.behind != g_link_row.behind_said) {
        g_link_row.behind_said = now.behind;
        Say(std::string(now.behind ? "row: link behind tick=" : "row: link with tick=") + std::to_string(row_tick));
    }
    const long long wall = WallMs();
    if (row_tick >= 1 && row_tick <= kFirstTicks) { // the link's first ticks, each with what its gap is made of (s7-link-start)
        const long long gap = g_link_row.gap_from_ms >= 0 ? wall - g_link_row.gap_from_ms - (now.load_ms - g_link_row.gap_load_ms) : -1;
        Say("row: link first tick=" + std::to_string(row_tick) + " gap_ms=" + std::to_string(gap) + " wait_ms=" +
            std::to_string(now.counts.wait_ms - g_link_row.wait_ms_seen) + " lines_ms=" + std::to_string(wall - g_link_row.frame_end_ms));
    }
    // A load's length as M7's bar has it (from the last press as control is lost to the first one counted after), a copy's
    // replay in it: the field's control (town or dungeon, as M7's probe and the moment's line read it) and its word's rest.
    const int control = (PortLoopNo == LOOP_DUNGEON ? PortDungeonFieldControl() : PortLoopNo == LOOP_EDIT && PortTownFieldControl()) ? 1 : 0;
    if (control != g_link_row.control_said) {
        g_link_row.control_said = control;
        Say("row: link control=" + std::to_string(control) + " tick=" + std::to_string(row_tick) + " ms=" + std::to_string(wall));
    }
    if (now.resting != g_link_row.resting_said) {
        g_link_row.resting_said = now.resting;
        Say(std::string(now.resting ? "row: link rest tick=" : "row: link own tick=") + std::to_string(row_tick) + " ms=" + std::to_string(wall));
    }
    if (now.loading || row_tick < 1) {
        g_link_row.gap_from_ms = -1;
        return;
    }
    if (std::exchange(g_link_row.gap_stands, false)) { // (from the row's first such frame, on the game's own thread)
        coop::testhooks::StoodStart();
    }
    const coop::testhooks::WorkDone work = coop::testhooks::WorkNow();
    const coop::testhooks::Stood    stood = coop::testhooks::StoodNow();
    coop::testhooks::StoodFrame();
    if (g_link_row.gap_from_ms >= 0) {
        const long long gap = wall - g_link_row.gap_from_ms - (now.load_ms - g_link_row.gap_load_ms);
        if (gap > g_link_row.gap_worst) {
            g_link_row.gap_worst = gap;
            g_link_row.gap_worst_tick = row_tick;
        }
        if (row_tick >= g_link_row.gap_after_from && gap > g_link_row.gap_after) {
            g_link_row.gap_after = gap;
            g_link_row.gap_after_tick = row_tick;
        }
        if (gap > g_link_row.gap_say) {
            const coop::testhooks::WorkDone &was = g_link_row.gap_work;
            const double    share = work.clock > was.clock ? static_cast<double>(work.cycles - was.cycles) / static_cast<double>(work.clock - was.clock) : 0;
            Say("row: link gap ms=" + std::to_string(gap) + " tick=" + std::to_string(row_tick) +
                " work_ms=" + std::to_string(std::lround(share * static_cast<double>(wall - g_link_row.gap_from_ms))) + " kernel_ms=" +
                std::to_string(work.kernel_ms - was.kernel_ms) + " all_ms=" + std::to_string(work.process_ms - was.process_ms) + " faults=" +
                std::to_string(work.faults - was.faults) + " lines_ms=" + std::to_string(wall - g_link_row.frame_end_ms) + " wall=" + std::to_string(wall) +
                coop::testhooks::StoodLine(g_link_row.gap_stood, stood, gap, now.counts.wait_ms - g_link_row.wait_ms_seen));
            for (const std::string &look : coop::testhooks::StacksTaken()) {
                Say("row: stack" + look);
            }
        }
    }
    g_link_row.gap_from_ms = wall;
    g_link_row.gap_load_ms = now.load_ms;
    g_link_row.gap_work = work;
    g_link_row.gap_stood = stood;
}

void CountsLine(long long row_tick, const coop::link::Now &now) {
    char line[200];
    std::snprintf(line, sizeof line, "row: link counts tick=%lld checked=%lld differ=%lld waits=%lld resent=%lld refused=%lld wait_ms_max=%lld",
                  row_tick, now.counts.checked, now.counts.differ, now.counts.waits, now.counts.resent, now.counts.refused,
                  now.counts.wait_ms_max);
    Say(line);
}
