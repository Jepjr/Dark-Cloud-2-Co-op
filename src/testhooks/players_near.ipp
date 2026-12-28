// players_near.ipp: how near each monster is to the player who asks (part of players_row.cpp, included in place: no unit of its own;
// debug\test\tests\test_monster_near.py; s10-monster-near). Jep, 2026-12-23.
// DC2_ROW_NEAR=<tick>:<player>:<dist>;...   the row's monster (DC2_ROW_PLACE's) is put that far from the player, on the side it stands on;
// dist 0: the player lifts the monster that close to it (the game's own CheckThrowTarget: under 30), and carries it on.
// With it, every tick on a floor, for each player with a body: "row: near <n> tick=<t> nearest=<monster>:<dist> lock=<monster, -1 none> on=<0|1>
// stance=<0|1>" (the nearest live monster, measured here; the one its lock-on has; the battle stance), and "row: hud <n> tick=<t>
// of=<dist>" (how near the row's monster is in a view pass of the player this copy draws, as its HUD's draw reads it: the mark, the gauges, the map). Once: "row: near swap us=<u>" (one player's numbers put in and out).
struct NearRowSay {
    bool                         read = false, timed = false;
    std::vector<LocalRow::Setup> moves;
};
// LOCAL, lifetime: process. The row's own bookkeeping.
NearRowSay g_near_row;

