// players_lock_on.ipp: whose lock-on corners a copy's screen shows (part of players_row.cpp, included in place: no unit of its own;
// debug\test\tests\test_lock_on.py; s6-lock-on-corners). Jep, 2026-12-27.
// With DC2_ROW_LOCK_ON=1, every tick on a floor, for each player with a body: "row: lock <n> tick=<t> monster=<scene slot, -1 none>
// on=<0|1>" (its own lock-on, as the step has it), and for each player whose corners the last HUD drew: "row: corners <n> view=<the player
// this copy draws> tick=<t> monster=<scene slot> step=<s> colour=<r>,<g>,<b> strength=<0x80 whole> box=<left>,<top>,<right>,<bottom>"
// (the colour read from the texture they were drawn with, the box's outer edges in sixteenths of the HUD's places).
void LockOnFrame(long long tick) {
    static const bool on = std::getenv("DC2_ROW_LOCK_ON") != nullptr;
    if (!on) {
        return;
    }
    const coop::LockOnShown &shown = coop::LockOnsShown();
    char                     line[200];
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (const CActionChara *body = coop::BodyOf(player); body != nullptr) {
            std::snprintf(line, sizeof line, "row: lock %d tick=%lld monster=%d on=%d", player.number(), tick, body->target_no, body->lock_on != 0 ? 1 : 0);
            Say(line);
        }
        const coop::LockOnShown::Of &of = shown.of[player.row()];
        if (!shown.view || !of.corners.drawn) {
            continue;
        }
        const coop::ui::LockCorners &at = of.corners;
        std::snprintf(line, sizeof line, "row: corners %d view=%d tick=%lld monster=%d step=%d colour=%d,%d,%d strength=%d box=%d,%d,%d,%d", player.number(),
                      shown.view->number(), tick, of.monster, of.step, at.colour.r, at.colour.g, at.colour.b, at.strength, at.left, at.top, at.right, at.bottom);
        Say(line);
    }
}
