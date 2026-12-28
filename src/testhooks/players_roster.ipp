// players_roster.ipp: the row's configuration, its players coming in and the roster, save and field lines (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
void Configure() {
    if (g_row.configured) {
        return;
    }
    g_row.configured = true;
    const char *seated = std::getenv("DC2_LOCAL_PLAYERS");
    g_row.seated = seated != nullptr ? std::atoi(seated) : 0;
    if (const char *link = std::getenv("DC2_LINK_ROW"); link != nullptr && coop::testhooks::LinkRow()) {
        // a link row: every copy's players in (row_seats.hpp), each seated on its own copy alone (ComeIn); a join row's (DC2_LINK_JOIN): none
        // here, the link takes each in (link.cpp TakeIntoRoster: the leader's own at its open, the arriver by its offer's In)
        g_row.seated = std::getenv("DC2_LINK_JOIN") != nullptr ? 0 : std::atoi(link) * coop::testhooks::LinkSeats().each();
    }
    const char *log = std::getenv("DC2_ROW_LOG");
    if (const char *copy = std::getenv("DC2_LOCAL_PLAYERS_COPY"); copy != nullptr) {
        int which = 0, count = 0;
        if (std::sscanf(copy, "%d:%d", &which, &count) == 2 && which == ThisCopy()) {
            g_row.seated = count;
        }
    }
    if (const char *options = std::getenv("DC2_ROW_COPY_OPTIONS"); options != nullptr) {
        int       which = 0, fast = 0, message = 0;
        long long tick = 0;
        g_row.save_sums = true;
        if (std::sscanf(options, "%d:%lld:%d:%d", &which, &tick, &fast, &message) == 4 && which == ThisCopy()) {
            g_row.copy_options.push_back(LocalRow::Setup{tick, fast, static_cast<float>(message)});
        }
    }
    g_row.fish_end = std::getenv("DC2_ROW_FISH_END") != nullptr ? std::atoll(std::getenv("DC2_ROW_FISH_END")) : 0; // (a copy that plays alone too)
    if (log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_row.log = file;
        }
    }
    g_row.spectrums = ReadSetups("DC2_ROW_SPECTRUM"); // (a copy that plays alone too)
    g_row.loads = ReadSetups("DC2_ROW_PLACE_LOAD");
    if (g_row.seated < 1) { // (a join row's copy says its lines too: ListLinesUnseated)
        g_row.seated = 0;
        return;
    }
    g_row.seated = g_row.seated > coop::kMaxPlayers ? coop::kMaxPlayers : g_row.seated;
    int         at = 0;
    const char *order = std::getenv("DC2_LOCAL_ORDER");
    for (const char *text = order; text != nullptr && *text && at < g_row.seated;) {
        const int number = std::atoi(text);
        bool      fits = number >= 1 && number <= g_row.seated;
        for (int i = 0; i < at; ++i) {
            fits = fits && g_row.order[i] != number;
        }
        if (fits) {
            g_row.order[at++] = number;
        }
        text = std::strchr(text, ',');
        text = text != nullptr ? text + 1 : nullptr;
    }
    for (int number = 1; number <= g_row.seated; ++number) { // whoever the order left out, by number
        bool listed = false;
        for (int i = 0; i < at; ++i) {
            listed = listed || g_row.order[i] == number;
        }
        if (!listed) {
            g_row.order[at++] = number;
        }
    }
    const char *fields = std::getenv("DC2_ROW_FIELDS");
    g_row.fields = fields != nullptr && std::string(fields) == "1";
    g_row.leaves = ReadSetups("DC2_ROW_LEAVE");
    g_row.returns = ReadSetups("DC2_ROW_RETURN");
    const char *check = std::getenv("DC2_SWAP_CHECK");
    g_row.swap_check = check != nullptr && std::string(check) == "1";
    const char *join = std::getenv("DC2_LOCAL_JOIN");
    g_row.join_at_place = join != nullptr && std::string(join) == "place";
    if (const char *view = std::getenv("DC2_VIEW_PLAYER"); view != nullptr) { // the player this copy draws (a one-view copy's test)
        coop::SetViewChoice(coop::PlayerNo::FromNumber(std::atoi(view)));
    }
    // DC2_VIEW_PLAYER_COPY=<copy>:<n>: that copy alone draws player n (a row whose two copies draw different players).
    if (const char *view = std::getenv("DC2_VIEW_PLAYER_COPY"); view != nullptr && log != nullptr) {
        int         which = 0, number = 0;
        std::string folder(log);
        folder = folder.substr(0, folder.find_last_of("/\\"));
        folder = folder.substr(folder.find_last_of("/\\") + 1);
        if (std::sscanf(view, "%d:%d", &which, &number) == 2 && folder == std::to_string(which)) {
            coop::SetViewChoice(coop::PlayerNo::FromNumber(number));
        }
    }
    for (const char *text = std::getenv("DC2_ROW_PARTY_PLACE"); text != nullptr && *text;) { // where a test says a player is
        int  number = 0, map_no = 0;
        char kind[16]{};
        if (std::sscanf(text, "%d:%15[a-z]:%d", &number, kind, &map_no) == 3) {
            if (const auto player = coop::PlayerNo::FromNumber(number)) {
                coop::SetPartyPlaceChoice(*player, coop::PlayerPlace{std::string(kind) == "town" ? coop::Place::kTown : coop::Place::kDungeon, map_no});
            }
        }
        text = std::strchr(text, ';');
        text = text != nullptr ? text + 1 : nullptr;
    }
    if (const char *text = std::getenv("DC2_ROW_READY_ROWS")) { // the ready box's rows for each asked player (its picture with more players)
        coop::SetReadyBoxRows(std::atoi(text));
    }
    g_row.places = ReadSetups("DC2_ROW_PLACE");
    g_row.drops = ReadSetups("DC2_ROW_DROP");
    g_row.lives = ReadSetups("DC2_ROW_HP");
    g_row.form_lives = ReadSetups("DC2_ROW_FORM_LIFE");
    g_row.way_lives = ReadSetups("DC2_ROW_HP_WAY");
    g_row.hits = ReadSetups("DC2_ROW_HIT");
    g_row.grown = ReadSetups("DC2_ROW_GROWN");
    g_row.form_effects = ReadSetups("DC2_ROW_FORM_EFFECT");
    g_row.faces = ReadSetups("DC2_ROW_FACE");
    g_row.chests = ReadSetups("DC2_ROW_PLACE_CHEST");
    g_row.talks = ReadSetups("DC2_ROW_PLACE_TALK");
    g_row.houses = ReadSetups("DC2_ROW_HOUSE");
    g_row.editors = ReadSetups("DC2_ROW_EDITOR");
    g_row.townsfolk = ReadSetups("DC2_ROW_TOWNSFOLK");
    g_row.fishers = ReadSetups("DC2_ROW_FISH");
    if (std::getenv("DC2_ROW_FISH_HELD") != nullptr) {
        coop::OnFishingHeldForTest(&AskWhileHeld);
    }
    g_row.exits = ReadSetups("DC2_ROW_PLACE_EXIT");
    g_row.doors = ReadSetups("DC2_ROW_DOOR");
    g_row.events = ReadSetups("DC2_ROW_EVENT"); // (DC2_ROW_SCRIPT: the script it is in, read as it is set off)
    g_row.event_aside = std::getenv("DC2_ROW_EVENT_ASIDE") != nullptr;
    g_row.find_aside = std::getenv("DC2_ROW_FIND_ASIDE") != nullptr;
    g_row.floor_maps = ReadSetups("DC2_ROW_FLOOR_MAP");
    g_row.floor_ids = ReadSetups("DC2_ROW_FLOOR_ID");
    g_row.seals = ReadSetups("DC2_ROW_SEAL");
    g_row.calls_anew = ReadSetups("DC2_ROW_CALLS_ANEW");
    g_row.keeper_gone = std::getenv("DC2_ROW_KEEPER_GONE") != nullptr;
    g_row.goer_gone = std::getenv("DC2_ROW_GOER_GONE") != nullptr;
    if (const char *gone = std::getenv("DC2_ROW_CALLER_GONE"); gone != nullptr) {
        g_row.caller_said = std::sscanf(gone, "said+%d", &g_row.caller_gone) == 1;
        if (!g_row.caller_said) {
            std::sscanf(gone, "asks+%d", &g_row.caller_gone);
        }
    }
    g_row.story = ReadSetups("DC2_ROW_STORY");
    g_row.clocks = ReadSetups("DC2_ROW_CLOCK");
    g_row.chasers = ReadSetups("DC2_ROW_CHASE");
    g_row.key_list = std::getenv("DC2_ROW_KEY_LIST") != nullptr;
    g_row.fills = ReadSetups("DC2_ROW_FILL");
    g_row.finds = ReadSetups("DC2_ROW_FIND");
    g_row.rods = ReadSetups("DC2_ROW_ROD");
    g_row.rod_points = ReadSetups("DC2_ROW_ROD_POINTS");
    g_row.supports = ReadSetups("DC2_ROW_SUPPORT");
    g_row.gauges = ReadSetups("DC2_ROW_GAUGE");
    g_row.wears = ReadSetups("DC2_ROW_WEAR");
    g_row.npc_hours = ReadSetups("DC2_ROW_NPC_HOURS");
    g_row.levels = ReadSetups("DC2_ROW_LEVEL");
    g_row.gears = ReadSetups("DC2_ROW_GEAR");
    g_row.flights = ReadSetups("DC2_ROW_FLIGHT");
    g_row.way_finds = ReadSetups("DC2_ROW_FIND_ON_WAY");
    g_row.act_finds = ReadSetups("DC2_ROW_FIND_ON_ACTS");
    coop::OnActsForTest(g_row.act_finds.empty() ? nullptr : &FindOnActs);
    g_row.leave_finds = ReadSetups("DC2_ROW_FIND_ON_LEAVE");
    coop::link::OnLeaveForTest(g_row.leave_finds.empty() ? nullptr : &FindOnLeave);
    g_row.circles = ReadSetups("DC2_ROW_PLACE_CIRCLE");
    g_row.fades = ReadSetups("DC2_ROW_FADE_TALK");
    if (const char *debug_off = std::getenv("DC2_ROW_DEBUG_OFF")) {
        g_row.debug_off = std::atoll(debug_off);
    }
    if (const char *ending = std::getenv("DC2_ROW_ENDING")) {
        g_row.ending = std::atoi(ending);
        const std::string own = "," + std::to_string(ThisCopy()) + ":"; // ("40,2:2": 40 times, copy 2's twice)
        if (const char *at = std::strstr(ending, own.c_str()); at != nullptr) {
            g_row.ending = std::atoi(at + own.size());
        }
        coop::state::MovieSpeedForTest(g_row.ending);
    }
    if (const char *drama = std::getenv("DC2_ROW_DRAMA")) {
        g_row.drama = std::atoll(drama);
    }
    g_row.shots = ReadSetups("DC2_ROW_SHOT");
    g_row.sphedas = ReadSetups("DC2_ROW_SPHEDA");
    g_row.rides = ReadSetups("DC2_ROW_RIDEPOD");
    g_row.badges = ReadSetups("DC2_ROW_BADGE");
    if (const char *badge_class = std::getenv("DC2_ROW_BADGE_CLASS")) {
        std::sscanf(badge_class, "%d:%d:%d", &g_row.badge_class, &g_row.badge_level, &g_row.badge_item);
    }
    g_row.loadouts = ReadSetups("DC2_ROW_LOADOUT");
    g_row.items = ReadSetups("DC2_ROW_DROP_ITEM");
    g_row.actives = ReadSetups("DC2_ROW_ACTIVE_ITEM");
    g_row.views = ReadSetups("DC2_ROW_VIEW");
    g_row.eyes = ReadSetups("DC2_ROW_EYE_REVERSE");
    const char *item = std::getenv("DC2_ROW_ITEM");
    g_row.item = item != nullptr ? std::atoi(item) : 0;
    const char *save = std::getenv("DC2_ROW_SAVE");
    const char *load = std::getenv("DC2_ROW_LOAD");
    const char *bag_order = std::getenv("DC2_ROW_BAG_ORDER");
    if (const char *room = std::getenv("DC2_ROW_ACT_ROOM")) {
        coop::ActRoomForTest(std::atoi(room));
    }
    g_row.bag_order = bag_order != nullptr ? std::atoi(bag_order) : 0;
    g_row.save_tick = save != nullptr ? std::atoll(save) : -1;
    g_row.load_tick = load != nullptr ? std::atoll(load) : -1;
    g_row.saves = ReadSetups("DC2_ROW_SAVES");
    g_row.load_menu = std::getenv("DC2_ROW_LOAD_MENU") != nullptr;
    g_row.loan = std::getenv("DC2_ROW_LOAN") != nullptr;
    g_row.menu_work = std::getenv("DC2_ROW_MENU_WORK") != nullptr;
    coop::WatchOwnMenuWork(g_row.menu_work);
    if (const char *profiles = std::getenv("DC2_ROW_PROFILES"); profiles != nullptr && std::strchr(profiles, ':') != nullptr) {
        g_row.profiles_tick = std::atoll(profiles);
        g_row.profiles = std::strchr(profiles, ':') + 1;
    }
}


// DC2_ROW_HEROES: that player's pick (link_row.cpp), else the game's own hero.
coop::Character PickOf(coop::PlayerNo player) {
    const char        *heroes = std::getenv("DC2_ROW_HEROES");
    std::istringstream picks(heroes != nullptr ? heroes : "");
    int                hero = -1;
    for (int row = 0; row <= player.row() && picks >> hero; ++row) {
    }
    const std::optional<coop::Character> pick = picks ? coop::Character::FromNumber(hero) : std::nullopt;
    return pick.value_or(coop::Character::Hero(coop::GameHeroNow()));
}

static_assert(coop::testhooks::kCopyPads == static_cast<int>(sizeof(CGamePad::pad) / sizeof(CGamePad::pad[0])), "the pad ports the game reads on a copy");

// The player comes in (the Roster's one way in) from this PC's pad of its own number (a link row's: from its copy's, row_seats.hpp), as the hero it kept, else its pick, the game's
// without one, if it is free, else the first free one. The refusal's number, or -1 when it could not be seated.
int ComeIn(coop::PlayerNo player) {
    const bool link = coop::testhooks::LinkRow();
    const auto seat = link ? coop::testhooks::LinkSeats().PadOf(player) : coop::Seat::FromPadIndex(player.row());
    const auto character = coop::roster::FreeCharacter(player, PickOf(player));
    // A link row's copy seats its own players alone: every other plays from its own copy (link_row.cpp).
    const bool here = !link || coop::testhooks::PlaysHere(player);
    bool       taken = !seat || !character || coop::OwnRow(player).seat.has_value();
    for (coop::PlayerNo each : coop::AllPlayers()) {
        taken = taken || (here && coop::OwnRow(each).seat == seat);
    }
    if (taken) {
        return -1;
    }
    const coop::roster::Refusal refusal = coop::roster::Apply(coop::roster::TakeIn{player, *character});
    if (refusal == coop::roster::Refusal::kNone && here) {
        coop::OwnRow(player).seat = seat; // this copy's own: the pad the player plays from
    }
    return static_cast<int>(refusal);
}

// What a gone player's records still hold on this copy ("-": nothing).
std::string StillHeld(coop::PlayerNo player) {
    std::string               left;
    const coop::PlayerOwnRow &own = coop::OwnRow(player);
    const auto                add = [&](bool held, const char *what) {
        if (held) {
            left += (left.empty() ? "" : ",") + std::string(what);
        }
    };
    add(coop::BodyOf(player) != nullptr || coop::FloorRow(player).body.has_value(), "body");
    add(coop::TickRow(player).pad.read || coop::TickRow(player).pad_image, "pad");
    add(own.seat.has_value(), "seat");
    add(own.menu.open || own.menu.paused || own.menu.pad.read, "menu");
    add(own.hud.draws != 0, "hud");
    add(coop::OwnFloorRow(player).camera.of != nullptr, "camera");
    add(coop::OwnFloorRow(player).view_statics.held, "view statics");
    add(coop::PassingPlayer() == player, "pass");
    add(!coop::swap::OwnsNothing(player), "swap copies");
    return left.empty() ? "-" : left;
}

// "row: save tick=<t> so=<h>" (DC2_ROW_COPY_OPTIONS): the save's bytes but its options (SV_CONFIG_OPTION: each player's own,
// Message Speed among them, differ between copies by design: DCO2-NEW-coop-s7-host-settings) and the photos' image pointers.
void SaveLine(long long tick) {
    const CSaveData *save = GetSaveData();
    if (save == nullptr) {
        return;
    }
    struct Skip { // (a plain array: no container template of the game's own, which steplint would then read in this object)
        std::size_t at;
        std::size_t size;
    };
    const auto *base = reinterpret_cast<const unsigned char *>(save);
    const auto  skip = [base](const auto &field) {
        return Skip{static_cast<std::size_t>(reinterpret_cast<const unsigned char *>(&field) - base), sizeof(field)};
    };
    const auto &photos = save->user_data.invent_data.photo;
    Skip        skips[std::extent_v<std::remove_reference_t<decltype(photos)>> + 1];
    std::size_t count = 0;
    for (const USER_PICTURE_INFO &photo : photos) {
        skips[count++] = skip(photo.image);
    }
    skips[count++] = skip(save->config);
    std::sort(skips, skips + count, [](const Skip &x, const Skip &y) { return x.at < y.at; });
    coop::state::Sum sum;
    std::size_t      from = 0;
    for (const Skip &one : skips) {
        sum.Bytes(base + from, one.at - from);
        from = one.at + one.size;
    }
    sum.Bytes(base + from, sizeof(CSaveData) - from);
    char line[80];
    std::snprintf(line, sizeof line, "row: save tick=%lld so=%016llx", tick, static_cast<unsigned long long>(sum.value()));
    Say(line);
}

void RosterLines(long long tick) {
    const auto sums = coop::state::PlayerPartSums();
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const coop::roster::Entry entry = coop::roster::Of(player);
        if (entry.state == coop::roster::Member::kOut) {
            continue;
        }
        const bool  in = entry.state == coop::roster::Member::kIn;
        const auto  character = coop::roster::CharacterOf(player);
        std::string line = "row: roster " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " state=" + (in ? "in" : "gone") +
                           " quit=" + (entry.said_quit ? "1" : "0") + " hero=" + std::to_string(character ? character->number() : -1) +
                           " member=" + (coop::BodyOf(player) != nullptr ? "1" : "0");
        Say(line);
        if (!in) {
            Say("row: held " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " left=" + StillHeld(player));
            continue;
        }
        line = "row: sum " + std::to_string(player.number()) + " tick=" + std::to_string(tick);
        for (const coop::state::PartSum &part : sums) {
            if (part.player == player) {
                char text[80];
                std::snprintf(text, sizeof text, " %s=%016llx", part.part, static_cast<unsigned long long>(part.sum));
                line += text;
            }
        }
        Say(line);
        if (g_row.fields && tick % 100 == 0) { // DC2_ROW_FIELDS=1: the part "swap" field by field (which field two copies differ in)
            line = "row: fields " + std::to_string(player.number()) + " tick=" + std::to_string(tick);
            for (const coop::state::FieldSum &field : coop::state::PlayerFieldSums("swap", player)) {
                char text[96];
                std::snprintf(text, sizeof text, " [%s]=%08x", field.field, static_cast<unsigned>(field.sum & 0xFFFFFFFFu));
                line += text;
            }
            Say(line);
        }
    }
}
