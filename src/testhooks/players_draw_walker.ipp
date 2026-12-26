// players_draw_walker.ipp: what a copy draws while another player is far away (part of players_row.cpp, included in place: no unit of its own;
// debug\test\tests\test_draw_walker.py; s14-draw-own-walker). Jep, 2026-12-25.
// DC2_ROW_DRAW_WALKER=<tick>:<player>:<x>,<y>,<z>;...   from that tick on the player is held there, on every copy ("<tick>:<player>:free": no more).
// On a floor, <x> says where: 0 by the floor's one random circle, 1 far from it (the two chests farthest from each other; the circle is put by the
// first of them, 60 off, and the floor's others are taken away: "row: walker circle far=<how far the other place is from it>").
// With it, every 5th tick, of the frame drawn last: "row: drawn tick=<t> view=<the player this copy draws> scene=<the player whose scene
// everyone sees, 0 nobody's, - none runs> at=<x>,<z>/<x>,<z> (each player's, in order; - no body) parts=<the town's map pieces drawn>", on a floor "circle=<0|1>" in their
// place (the game's draw sets the circle's model where it draws one; the row takes it away again).
struct WalkerRow {
    struct Hold {
        long long tick = 0;
        int       player = 0;
        float     to[3]{};
        bool      free = false;
    };
    std::vector<Hold> holds;
    float             floor_at[2][4]{}; // by the circle, far from it
    bool              read = false, floor = false;
};
// LOCAL, lifetime: process. The row's own bookkeeping.
WalkerRow g_walker_row;

constexpr float kCircleAway = -99999.0f; // (no circle lies there: the model's height while none was drawn)

void WalkerFloor(WalkerRow &row) {
    row.floor = true;
    float far = -1.0f;
    for (int i = 0; i < TREASURE_BOX_MAX; ++i) {
        for (int j = i + 1; j < TREASURE_BOX_MAX; ++j) {
            if (TreasureBoxMan->box[i].state != TREASURE_BOX_STATE_UNOPENED || TreasureBoxMan->box[j].state != TREASURE_BOX_STATE_UNOPENED) {
                continue;
            }
            float a[4]{}, b[4]{};
            TreasureBoxMan->box[i].GetPosition(a);
            TreasureBoxMan->box[j].GetPosition(b);
            if (const float away = GroundDistance(a, b); away > far) {
                far = away;
                std::copy(std::begin(a), std::end(a), std::begin(row.floor_at[0]));
                std::copy(std::begin(b), std::end(b), std::begin(row.floor_at[1]));
            }
        }
    }
    RandomCircle.active[0] = far > 0.0f ? 1 : 0;
    RandomCircle.active[1] = RandomCircle.active[2] = 0;
    std::copy(std::begin(row.floor_at[0]), std::end(row.floor_at[0]), std::begin(RandomCircle.pos[0]));
    RandomCircle.pos[0][0] += 60.0f;
    char line[80];
    std::snprintf(line, sizeof line, "row: walker circle far=%.0f", GroundDistance(RandomCircle.pos[0], row.floor_at[1]));
    Say(line);
}

void DrawWalkerFrame(long long at, long long tick) {
    WalkerRow &row = g_walker_row;
    if (!std::exchange(row.read, true)) {
        const char        *text = std::getenv("DC2_ROW_DRAW_WALKER");
        std::istringstream all(text != nullptr ? text : "");
        for (std::string one; std::getline(all, one, ';');) {
            WalkerRow::Hold hold;
            if (std::sscanf(one.c_str(), "%lld:%d:%f,%f,%f", &hold.tick, &hold.player, &hold.to[0], &hold.to[1], &hold.to[2]) == 5 ||
                (hold.free = one.ends_with(":free")) != false) {
                row.holds.push_back(hold);
            }
        }
    }
    CScene *const scene = GetMainScene();
    if (row.holds.empty() || scene == nullptr || at < row.holds.front().tick) {
        return;
    }
    const bool dungeon = coop::CurrentPlace() == coop::Place::kDungeon;
    if (dungeon && !row.floor) {
        WalkerFloor(row);
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const float *to = nullptr;
        for (const WalkerRow::Hold &hold : row.holds) { // (the last one begun)
            if (hold.player == player.number() && at >= hold.tick) {
                to = hold.free ? nullptr : dungeon ? row.floor_at[hold.to[0] != 0.0f ? 1 : 0] : hold.to;
            }
        }
        if (CActionChara *const body = coop::BodyOf(player); to != nullptr && body != nullptr) {
            body->SetPosition(to[0], to[1], to[2]);
        }
    }
    int drawn = 0;
    if (dungeon) {
        float model[4]{};
        RandomCircle.model.GetPosition(model);
        drawn = model[1] != kCircleAway ? 1 : 0;
        RandomCircle.model.SetPosition(0.0f, kCircleAway, 0.0f);
    } else {
        CMap     *maps[8]{};
        const int count = scene->GetActiveMap(maps, 8);
        for (int no = 0; no < count; ++no) {
            drawn += maps[no]->draw_parts_num;
        }
    }
    if (at % 5 == 0) {
        const auto  view = coop::ViewPlayer();
        const auto  taker = coop::EventTakerNow();
        const auto  whose = !coop::SceneShown() ? std::string("-") : std::to_string(taker ? taker->number() : 0);
        std::string places;
        for (coop::PlayerNo player : coop::AllPlayers()) {
            float pos[4]{};
            if (CActionChara *const body = coop::BodyOf(player); body != nullptr) {
                body->GetPosition(pos);
                char place[48];
                std::snprintf(place, sizeof place, "%s%.0f,%.0f", places.empty() ? "" : "/", pos[0], pos[2]);
                places += place;
            } else {
                places += places.empty() ? "-" : "/-";
            }
        }
        Say("row: drawn tick=" + std::to_string(at) + " view=" + std::to_string(view ? view->number() : 0) + " scene=" + whose + " at=" + places + (dungeon ? " circle=" : " parts=") + std::to_string(drawn));
    }
}
