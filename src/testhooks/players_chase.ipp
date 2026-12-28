// players_chase.ipp: the buggy chase's row (part of players_row.cpp, included in place: no unit of its own; test_buggy_chase.py;
// s11-buggy-chase). Jep, 2026-12-26.
// DC2_ROW_CHASE="<tick>:<player>:<dist>;...": at that row tick the player stands <dist> before the chase's bomb, facing it ("row: chase
// placed player <n> tick=<t> dist=<d>", or "row: chase no bomb player <n>"). With it set, every 5th tick:
// "row: chase tick=<t> map=<no> on=<0|1> words=<0|1> bomb=<x>,<y>,<z> buggy=<x>,<z>" (on: the chase runs; words: its first words are
// still up) and for each player here "row: chase player <n> tick=<t> at=<x>,<y>,<z> motion=<hex> lift=<0|1> throw=<0|1> hand=<d>" (the motion's
// name as hex, the game's names are cp932; lift, throw: the body it plays the chase by has that motion; hand: from the right hand
// that is drawn to that body's, -1: no such frame).
constexpr int kChaseBuggy = 0x40, kChaseBomb = 0x43; // (pbuggy.cpp BuggySceneChara)
constexpr const char *kChaseLift = "\x8e\x9d\x82\xbf\x8f\xe3\x82\xb0", *kChaseThrow = "\x94\x9a\x92\x65\x93\x8a\x82\xb0"; // (pbuggy.cpp CharaControl)

