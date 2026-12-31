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
    g_row.fish_end = std::getenv("DC2_ROW_FISH_END") != nullptr ? std::atoll(std::getenv("DC2_ROW_FISH_END")) : 0; // (a copy that plays alone too)
    if (log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_row.log = file;
        }
    }
    if (g_row.seated < 1) { // (a join row's copy says its lines too: ListLinesUnseated)
        g_row.seated = 0;
        if (std::getenv("DC2_ROW_ALONE") != nullptr) { // (AloneSetups)
            g_row.story = ReadSetups("DC2_ROW_STORY");
            g_row.exits = ReadSetups("DC2_ROW_PLACE_EXIT");
        }
        return;
    }
    g_row.seated = g_row.seated > coop::kMaxPlayers ? coop::kMaxPlayers : g_row.seated;
    for (int number = 1; number <= g_row.seated; ++number) {
        g_row.order[number - 1] = number;
    }
    g_row.places = ReadSetups("DC2_ROW_PLACE");
    if (std::getenv("DC2_ROW_SEAL_PICK") != nullptr) {
        coop::seal::OnPickForTest(&SealThePick);
    }
    g_row.drops = ReadSetups("DC2_ROW_DROP");
    g_row.lives = ReadSetups("DC2_ROW_HP");
    g_row.form_lives = ReadSetups("DC2_ROW_FORM_LIFE");
    g_row.faces = ReadSetups("DC2_ROW_FACE");
    g_row.chests = ReadSetups("DC2_ROW_PLACE_CHEST");
    g_row.houses = ReadSetups("DC2_ROW_HOUSE");
    g_row.editors = ReadSetups("DC2_ROW_EDITOR");
    g_row.exits = ReadSetups("DC2_ROW_PLACE_EXIT");
    g_row.events = ReadSetups("DC2_ROW_EVENT"); // (DC2_ROW_SCRIPT: the script it is in, read as it is set off)
    g_row.story = ReadSetups("DC2_ROW_STORY");
    g_row.doors = ReadSetups("DC2_ROW_DOOR");
    g_row.finds = ReadSetups("DC2_ROW_FIND");
    g_row.rods = ReadSetups("DC2_ROW_ROD");
    g_row.fishers = ReadSetups("DC2_ROW_FISH");
    g_row.gears = ReadSetups("DC2_ROW_GEAR");
    g_row.loadouts = ReadSetups("DC2_ROW_LOADOUT");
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
    g_row.sphedas = ReadSetups("DC2_ROW_SPHEDA");
    g_row.rides = ReadSetups("DC2_ROW_RIDEPOD");
    g_row.badges = ReadSetups("DC2_ROW_BADGE");
    g_row.items = ReadSetups("DC2_ROW_DROP_ITEM");
    g_row.actives = ReadSetups("DC2_ROW_ACTIVE_ITEM");
    const char *item = std::getenv("DC2_ROW_ITEM");
    g_row.item = item != nullptr ? std::atoi(item) : 0;
    const char *save = std::getenv("DC2_ROW_SAVE");
    const char *load = std::getenv("DC2_ROW_LOAD");
    g_row.save_tick = save != nullptr ? std::atoll(save) : -1;
    g_row.load_tick = load != nullptr ? std::atoll(load) : -1;
    g_row.saves = ReadSetups("DC2_ROW_SAVES");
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
    }
}
