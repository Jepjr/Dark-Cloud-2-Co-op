// link_frame.ipp: the link row's frame (part of link_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
namespace {
// How many of the item each player in has, in their order.
std::string AllHold(int item_no) {
    std::string each;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const std::optional<coop::PlayerBag> bag = coop::BagOf(player, item_no);
        each += bag ? (each.empty() ? "" : "/") + std::to_string(bag->count) : "";
    }
    return each.empty() ? "-" : each;
}

} // namespace

// A player's world map closed on a map of the town's (DC2_ROW_WORLD_MAP): once each time the group's frame comes, which a replay does again.
void coop::testhooks::WorldMapFrame(const coop::link::Now &now, void (*say)(const std::string &)) {
    const bool came = std::exchange(g_link_row.world_map_next, static_cast<long long>(now.next)) != static_cast<long long>(now.next);
    const char        *maps = std::getenv("DC2_ROW_WORLD_MAP");
    std::istringstream setups(maps != nullptr ? maps : "");
    for (std::string setup; came && setups >> setup;) {
        long long frame = 0;
        char      name[32]{}; // (a map's number, or its name as the scripts have it: f01, i03h03)
        int       number = 0, floor = 0, alone = 0; // (alone: on that copy only, as a player's way is while it is cut off: the others hear nothing of it)
        if (std::sscanf(setup.c_str(), "%lld:%d:%31[^:]:%d:%d", &frame, &number, name, &floor, &alone) < 3 || static_cast<long long>(now.next) != frame ||
            (alone != 0 && alone != coop::testhooks::ThisCopy())) {
            continue;
        }
        if (alone != 0 && !g_link_row.world_map_taken.insert(setup).second) {
            continue; // (that copy's own way, gone already: a replay of the giver's frames holds no second one)
        }
        char      *end = nullptr;
        const long given = std::strtol(name, &end, 10);
        const bool named = *end != '\0';
        const int  map = named ? SearchMapNo(name) : static_cast<int>(given);
        if (map < 0) {
            say("row: link world map nowhere: no map is named " + std::string(name));
            continue;
        }
        if (const auto player = coop::PlayerNo::FromNumber(number); player && coop::BodyOf(*player) != nullptr) {
            if (floor > 0 || named) { // (a town by its name: everyone here has joined, as in play, so whoever goes there later stands there too)
                coop::link::TakenForTest(); // (the dungeon's first event runs on the tick its mode starts: they stand there by then, as in play)
            }
            coop::LeaveByMenu(*player, floor > 0 ? LOOP_DUNGEON : LOOP_EDIT, map, floor);
            say("row: link world map player=" + std::to_string(number) + " map=" + std::to_string(map) + " frame=" + std::to_string(frame) + (named ? " name=" + std::string(name) : std::string()));
        }
    }
}

namespace {

// The album with everyone together (DC2_ROW_ALBUM=<player>:<frame>:<place>; s9-photos-together): emptied at frame 60, given pictures 0 to 2 at
// 100; from that frame the player's own menu, open on its copy, throws the picture in the place away. A frame is taken once.
void AlbumFrame(const coop::link::Now &now) {
    const char *album = std::getenv("DC2_ROW_ALBUM");
    const bool  came = std::exchange(g_link_row.album_next, static_cast<long long>(now.next)) != static_cast<long long>(now.next);
    int         player = 0, place = 0;
    long long   out = 0;
    if (album == nullptr || !came || std::sscanf(album, "%d:%lld:%d", &player, &out, &place) != 3) {
        return;
    }
    const long long frame = now.next - 1;
    if (frame == 60) {
        coop::sync::RowPicturesGone(-1, 257);
    } else if (frame == 100) {
        coop::sync::RowPictures(0, 3);
    } else if (const auto of = coop::PlayerNo::FromNumber(player); frame == out && of && coop::testhooks::PlaysHere(*of)) {
        coop::PictureOutForTest(player, place);
        Say("row: album out asked player=" + std::to_string(player) + " frame=" + std::to_string(frame));
    }
    if (const std::string said = coop::sync::RowPicturesSaid(); said != g_link_row.things_said) {
        g_link_row.things_said = said;
        Say("row: album frame=" + std::to_string(frame) + said);
    }
}

} // namespace

#include "coop/testhooks/link_kept.ipp"
#include "coop/testhooks/link_ship.ipp"

#include "coop/testhooks/link_invent.ipp"

// The platform runs a frame's ticks after its end (mgEndFrame, PresentWaitFrame), and an open link takes them from it (state step_time.hpp). So the
// frame the row's link opened in runs its own here, once it is compared: else the save's play time, where it counts (a boss with a stopwatch),
// is short of the recording's on the moment's tick.
void coop::testhooks::LinkRowFrameOver() {
    if (std::exchange(g_link_row.ticks_owed, false)) {
        coop::state::StepTimeFrame(coop::WorldFrameRate(), coop::SoundOutPush);
    }
}

void coop::testhooks::LinkRowFrame(long long row_tick) {
    COOP_SAY("frame " + std::to_string(row_tick) + " " +
             std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count())); // (one clock for every copy)
    Configure();
    if (g_link_row.alone && row_tick >= 0) {
        if (!std::exchange(g_link_row.started, true) && g_link_row.paced) {
            ClockSetUnbounded(false);
        }
        LoadLines(row_tick, coop::link::Status());
        return;
    }
    if (!coop::testhooks::LinkRow()) {
        return;
    }
    if (!g_link_row.opened && row_tick >= -1) {
        g_link_row.opened = true;
        Meet();
        Open();
        g_link_row.ticks_owed = true;
        return;
    }
    const coop::link::Now now = coop::link::Status();
    NoticeLines(row_tick);
    // (an arriver's catch-up runs at no clock's pace, view PaceBehind: the real-time clock once it is with its group)
    if (!g_link_row.started && row_tick >= 0 && !now.behind) {
        g_link_row.started = true;
        if (g_link_row.paced) {
            ClockSetUnbounded(false);
            Say("row: link paced tick=" + std::to_string(row_tick));
        }
    }
    if (!now.linked) {
        return;
    }
    if (now.rejoining && coop::testhooks::LinkSeats().each() > 1) {
        Say("row: link two apart: this copy plays " + std::to_string(coop::testhooks::LinkSeats().each()) +
            " players, as a test's alone does (DC2_LINK_SEATS), and cannot part and meet: a copy that comes in brings one. No fault of the game's, where each player has a copy");
        std::exit(kTwoApart);
    }
    coop::testhooks::ListLinesUnseated(row_tick); // (before the loads' lines: a load of the frame the list closes in stands after its close)
    LoadLines(row_tick, now);
    // (a join row's copies count their ticks from different areas' starts: each turns it on as it has taken the group's frame 1,
    // the arriver in its replay, so it is one frame of the world's on every copy)
    // (a copy that comes back takes the anchor again, its count as the anchor's: on again at its frame 1, as the arriver's)
    if (now.arriving && now.rejoins != g_link_row.clock_rejoins) {
        g_link_row.clock_rejoins = now.rejoins;
        g_link_row.clock_on = false;
    }
    if (const bool due = g_link_row.join_copy > 1 || now.rejoins > 0 ? now.next - 1 >= 1 : row_tick >= 1; !g_link_row.clock_on && due) {
        // The game counts play time from a save's load on (the title's load: PlayTimeCount(1)); a saved moment resumes with the
        // count as its recording left it, off. Each copy turns it on at the row's first tick, after the moment's own check.
        g_link_row.clock_on = true;
        PlayTimeCount(1);
    }
    coop::testhooks::LinkLines(row_tick, Say);
    FadeLines(row_tick);
    CutRowFrame(now, row_tick);
    ShipFrame(now);
    coop::testhooks::WorldMapFrame(now, Say);
    AlbumFrame(now);
    InventFrame(now);
    if (row_tick % 100 == 0) {
        CountsLine(row_tick, now);
    }
    if (now.moves != g_link_row.moves_said) {
        g_link_row.moves_said = now.moves;
        Say("row: link moved tick=" + std::to_string(row_tick) + " moves=" + std::to_string(now.moves));
    }
    for (coop::PlayerNo player : coop::AllPlayers()) { // a player's out as the member table took it, and again should it be named left after
        const coop::session::Departure &gone = now.departed[player.row()];
        if (const int says = gone.left ? 2 : 1; gone.taken >= 0 && g_link_row.gone_said[player.row()] < says) {
            g_link_row.gone_said[player.row()] = says;
            std::string out = gone.why < coop::session::OutWhy::kCount ? coop::session::OutWhyName(gone.why) : "-";
            std::replace(out.begin(), out.end(), ' ', '_');
            Say("row: link gone player=" + std::to_string(player.number()) + " why=" + (gone.left ? "left" : "dropped") + " frame=" +
                std::to_string(gone.taken) + " tick=" + std::to_string(row_tick) + " out=" + out);
        }
    }
    if (CUserDataManager *user = GetUserDataMan(); user != nullptr && user->last_refresh_time != g_link_row.refreshed) {
        g_link_row.refreshed = user->last_refresh_time; // the save's clock at the world's last refresh (UserDataRefresh)
        Say("row: link refreshed frame=" + std::to_string(now.next - 1) + " at=" + std::to_string(static_cast<long long>(user->last_refresh_time)));
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (const std::uint32_t run = coop::SessionRow(player).user.acts_run; run != g_link_row.acts_said[player.row()]) {
            g_link_row.acts_said[player.row()] = run;
            Say("row: link acts frame=" + std::to_string(now.next - 1) + " player=" + std::to_string(player.number()) + " run=" + std::to_string(run));
        }
        if (const int won = coop::ActsWorldWon(player); won != g_link_row.world_won_said[player.row()]) {
            g_link_row.world_won_said[player.row()] = won;
            Say("row: link acts world frame=" + std::to_string(now.next - 1) + " player=" + std::to_string(player.number()) + " won=" + std::to_string(won));
        }
    }
    for (coop::PlayerNo player : coop::AllPlayers()) { // each player's body as it comes into the place, then every 10th frame of the group's
        CActionChara *body = coop::BodyOf(player);
        const bool    came = body != nullptr && !g_link_row.body_said[player.row()];
        g_link_row.body_said[player.row()] = body != nullptr;
        if (body != nullptr && (came || (now.next - 1) % 10 == 0)) {
            float                  pos[4]{}, turn[4]{};
            char                   line[192];
            const coop::PlayerHud &hud = coop::OwnRow(player).hud;
            const bool             shown = coop::IsView(player); // (its HUD as this copy drew it last)
            body->GetPosition(pos);
            body->GetRotation(turn);
            std::snprintf(line, sizeof line, "row: link body player=%d frame=%lld came=%d hero=%d at=%.1f,%.1f,%.1f hud=%d:%d/%d monster=%d faces=%.3f,%.3f", player.number(),
                          static_cast<long long>(now.next - 1), came ? 1 : 0, coop::BodyChrOf(player), pos[0], pos[1], pos[2],
                          shown ? hud.hero : -1, shown ? hud.hp : -1, shown ? hud.hp_max : -1, coop::testhooks::MonsterHeld(player), std::sin(turn[1]), std::cos(turn[1]));
            Say(line);
        }
    }
    if (const int clock = GetPlayTimeCountFlag() != 0 ? 1 : 0; clock != g_link_row.clock) {
        g_link_row.clock = clock; // the world's play-time count, on or off (an own pause never stops it)
        Say("row: link clock frame=" + std::to_string(now.next - 1) + " on=" + std::to_string(clock));
    }
    if (const std::string options = OptionsWords(); options != g_link_row.options_said) {
        g_link_row.options_said = options; // the save's options between steps (a player's own, the session's Time Speed)
        Say("row: link options frame=" + std::to_string(now.next - 1) + " " + options);
    }
    if (const int hold = coop::WorldHeld() ? 1 : 0; hold != g_link_row.hold) {
        g_link_row.hold = hold; // the world's hold at the frame the step runs next (players.hpp HoldFrame), as this copy took it
        Say("row: link hold frame=" + std::to_string(now.next - 1) + " on=" + std::to_string(hold));
    }
    // DC2_ROW_OFFER_WAITS=<tick>: no state is offered to who comes until that tick of this copy's, as while its player is busy: when a state goes in is the wall clock's.
    static const char *const offer_waits = std::getenv("DC2_ROW_OFFER_WAITS");
    if (offer_waits != nullptr) {
        coop::link::OfferWaitsForTest(row_tick < std::atoi(offer_waits));
    }
    const int  copy = coop::testhooks::ThisCopy();
    const bool with = !now.arriving && !now.behind && !now.rejoining;
    // A silent member (s7-drop-hold): its cable out (nothing in or out).
    if (g_link_row.cables_done < 4) {
        LinkRow::Cable &cable = g_link_row.cables[g_link_row.cables_done];
        if (cable.copy == copy && cable.wait >= 0 && cable.tick == LinkRow::kWaiting && row_tick > 0 && coop::testhooks::RowWaitDue(cable.wait, row_tick)) {
            cable.tick = row_tick;
        }
        if (cable.copy != copy || cable.tick < 0) {
            g_link_row.cables_done = 4; // (no more for this copy: the list is in its order)
        } else if (row_tick >= cable.tick && (cable.coming_back ? now.arriving : with) && now.rejoins >= g_link_row.cables_done) { // (each after the copy came back)
            ++g_link_row.cables_done;
            Say("row: link cable out copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " ms=" + std::to_string(cable.ms) +
                " frame=" + std::to_string(now.next - 1));
            coop::link::CutForTest(cable.ms, cable.sends_only);
        }
    }
    if (g_link_row.die_said >= 0 || g_link_row.quit_said >= 0) { // (from the answer on they are plain ticks)
        if (FloorCallAnswered()) {
            g_link_row.die_tick = g_link_row.die_said >= 0 ? row_tick + g_link_row.die_said : g_link_row.die_tick;
            g_link_row.quit_tick = g_link_row.quit_said >= 0 ? row_tick + g_link_row.quit_said : g_link_row.quit_tick;
            g_link_row.die_said = g_link_row.quit_said = -1;
        }
    }
    if (g_link_row.die_copy == copy && g_link_row.die_tick >= 0 && row_tick >= g_link_row.die_tick) {
        Say("row: link die copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
        std::_Exit(0); // (no exit handler: no Leave, nothing flushed but the row's own lines, said and flushed above)
    }
    if (g_link_row.quit_copy == copy && (g_link_row.quit_at_offer ? now.offers > 0 : g_link_row.quit_tick >= 0 && (g_link_row.quit_at_frame ? now.next - 1 : row_tick) >= g_link_row.quit_tick)) {
        Say("row: link quit copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
        link::Close("a row's player leaves", true); // (said as left, whoever plays here: the host's own way out would end the row's session)
        std::exit(0); // as a closed window ends the game (PumpHost)
    }
}
