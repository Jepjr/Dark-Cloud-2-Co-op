// players_ready.ipp: the ready question's lines (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-17.
// Each when what it says changed (test_ready_box.py). The question as this copy has it: "row: ready tick=<t> number=<n> starter=<p>
// rows=<player>:<status>[w],... start_now=<0|1>" (w: it waits unseen; starter=0: none is up). What this copy drew of it: "row: readybox
// tick=<t> view=<p> box=<0|1> question=<0|1> choice=<n> start_now=<0|1> at=<x>,<y>,<w>,<h> text=<words, / for a line's end>";
// a question's: "row: question letters=<how many letters its words were laid out as, spaces too>" after it;
// the rings of its rows' portraits: "row: readyrings tick=<t> <player>@<x>,<y>,<w>,<h>/..." (none: no box).
// LOCAL, lifetime: process. The lines last said: the test's own.
struct ReadySeen {
    std::string table;
    std::string box;
    std::string rings;
    int         gave_way = 0;
    std::string along;
    std::string wait;
    std::string list;
    long        wait_frames = 0;
    const void *places = nullptr; // (the world map's table last said)
    std::string down;
};
ReadySeen g_ready_said;

void ReadyLines(long long tick) {
    const coop::session::ReadyTable &table = coop::sync::StoryTable();
    std::string                      rows;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (table.Asked().Has(player)) {
            rows += (rows.empty() ? "" : ",") + std::to_string(player.number()) + ":" + coop::session::ReadyStatusName(table.StatusOf(player)) +
                    (table.Waits(player) ? "w" : "");
        }
    }
    const std::string now = " number=" + std::to_string(coop::sync::StoryNumber()) + " starter=" + std::to_string(table.starter() ? table.starter()->number() : 0) +
                            " rows=" + rows + " start_now=" + (table.IsOpen() && table.OffersStartNow() ? "1" : "0");
    if (now != g_ready_said.table) {
        g_ready_said.table = now;
        Say("row: ready tick=" + std::to_string(tick) + now);
    }
    const coop::ReadyShown &shown = coop::ReadyBoxShown();
    const auto              view = coop::ViewPlayer();
    std::string             text = shown.text;
    std::replace(text.begin(), text.end(), '\n', '/');
    char at[160];
    std::snprintf(at, sizeof at, " view=%d box=%d question=%d choice=%d start_now=%d at=%.0f,%.0f,%.0f,%.0f text=", view ? view->number() : 0, shown.box ? 1 : 0,
                  shown.question ? 1 : 0, shown.choice, shown.start_now ? 1 : 0, shown.x, shown.y, shown.w, shown.h);
    if (at + text != g_ready_said.box) {
        g_ready_said.box = at + text;
        Say("row: readybox tick=" + std::to_string(tick) + g_ready_said.box);
        if (shown.question) {
            Say("row: question letters=" + std::to_string(shown.letters));
        }
    }
    if (shown.gave_way != 0 && g_ready_said.gave_way == 0) { // (test_ready_box_door.py)
        g_ready_said.gave_way = shown.gave_way;
        Say("row: readybox window gave way tick=" + std::to_string(tick));
    }
    if (shown.rings != g_ready_said.rings) {
        g_ready_said.rings = shown.rings;
        Say("row: readyrings tick=" + std::to_string(tick) + " " + (shown.rings.empty() ? "none" : shown.rings));
    }
}

// What this copy drew over the floor list for a pick held or just refused (s10-limited-floor), when it changed: "row: floorwait tick=<t>
// at=<x>,<y>,<w>,<h> text=<words, / for a line's end>" (nothing drawn since the last line: text empty).
void FloorWaitLines(long long tick) {
    const coop::FloorWaitShown &shown = coop::FloorWaitDrawn();
    std::string                 text = shown.frames != std::exchange(g_ready_said.wait_frames, shown.frames) ? shown.text : "";
    std::replace(text.begin(), text.end(), '\n', '/');
    char at[96];
    std::snprintf(at, sizeof at, " at=%.0f,%.0f,%.0f,%.0f text=", shown.x, shown.y, shown.w, shown.h);
    if (text != g_ready_said.wait) {
        g_ready_said.wait = text;
        Say("row: floorwait tick=" + std::to_string(tick) + at + text);
    }
}

// The places of the world map a player's own menu opened, each time it reads them: "row: world map place=<n> area=<a> map=<m> dungeon=<d, -1: a town's>
// floor=<f> flag=<the save flag that opens it> open=<0|1>".
void WorldMapLines() {
    const WMAP_POS_DATA *const  table = coop::MenuOwner() && WorldMapPtr != nullptr ? spi_wmappos_tbl : nullptr;
    if (table != std::exchange(g_ready_said.places, table) && table != nullptr) {
        for (int i = 0; i < spi_wmappos_tblnum; ++i) {
            const WMAP_POS_DATA &place = table[i];
            Say("row: world map place=" + std::to_string(i) + " area=" + std::to_string(place.area_no) + " map=" + std::to_string(place.map_no) + " dungeon=" +
                std::to_string(place.loop_no == LOOP_DUNGEON ? place.dng_no : -1) + " floor=" + std::to_string(place.floor) + " flag=" + std::to_string(place.flag_no) +
                " open=" + std::to_string(place.enable));
        }
    }
}

// The floor list as its player has it, when it changed: "row: floor list tick=<t> at=<column>,<row> asks=<0|1>" (its pointer's cell, and whether its
// question about the floor stands open).
void FloorListLines(long long tick) {
    std::string now;
    if ((coop::AtFloorList() || coop::MenuOwner()) && CMenuTreePt != nullptr && CMenuTreePt->select_glid != nullptr) {
        now = "at=" + std::to_string(CMenuTreePt->select_glid->x) + "," + std::to_string(CMenuTreePt->select_glid->y) + " asks=" + (CMenuTreePt->key_arg_no == DNG_TREE_MAP_SCREEN_FLOOR ? "1" : "0");
    }
    if (now != g_ready_said.list && !now.empty()) {
        Say("row: floor list tick=" + std::to_string(tick) + " " + now);
    }
    g_ready_said.list = now;
    WorldMapLines();
}

// What this copy drew of "Come along?" (s9-come-along), when it changed: "row: alongbox tick=<t> view=<p> question=<0|1> choice=<n>
// at=<x>,<y>,<w>,<h> text=<words, / for a line's end>".
void AlongLines(long long tick) {
    const coop::AlongShown &shown = coop::AlongBoxShown();
    const auto              view = coop::ViewPlayer();
    std::string             text = shown.text;
    std::replace(text.begin(), text.end(), '\n', '/');
    char at[128];
    std::snprintf(at, sizeof at, " view=%d question=%d choice=%d at=%.0f,%.0f,%.0f,%.0f text=", view ? view->number() : 0, shown.question ? 1 : 0,
                  shown.choice, shown.x, shown.y, shown.w, shown.h);
    if (at + text != g_ready_said.along) {
        g_ready_said.along = at + text;
        Say("row: alongbox tick=" + std::to_string(tick) + g_ready_said.along);
    }
}

// What this copy drew of a fallen player's box or the question beside one (s10-down-screens), when it changed: "row: downbox tick=<t>
// view=<p> box=<0|1> question=<0|1> choice=<n> escape_dim=<0|1> bruno=<0|1> at=<x>,<y>,<w>,<h> defeat=<x>,<y>,<w>,<h> prompt=<x>,<y>,<w>,<h> text=<words>".
void DownLines(long long tick) {
    const coop::DownShown &shown = coop::DownBoxShown();
    const auto             view = coop::ViewPlayer();
    std::string            text = shown.text;
    std::replace(text.begin(), text.end(), '\n', '/');
    char at[256];
    std::snprintf(at, sizeof at, " view=%d box=%d question=%d choice=%d escape_dim=%d bruno=%d at=%.0f,%.0f,%.0f,%.0f defeat=%.0f,%.0f,%.0f,%.0f prompt=%.0f,%.0f,%.0f,%.0f text=",
                  view ? view->number() : 0, shown.box ? 1 : 0, shown.question ? 1 : 0, shown.choice, shown.escape_dim ? 1 : 0, shown.bruno ? 1 : 0, shown.x, shown.y, shown.w,
                  shown.h, shown.dx, shown.dy, shown.dw, shown.dh, shown.px, shown.py, shown.pw, shown.ph);
    if (at + text != g_ready_said.down) {
        g_ready_said.down = at + text;
        Say("row: downbox tick=" + std::to_string(tick) + g_ready_said.down);
    }
}

