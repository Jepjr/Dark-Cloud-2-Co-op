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

