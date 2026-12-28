// players_fish.ipp: the fisher's row (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-19.
// DC2_ROW_FISH="<tick>:<player>:0" (test_fishing_body.py; s9-fishing-monica-body): the player fishes from the stand to the catch, the same on
// every copy. The rod's equip and the menu's close are another row's (test_fishing_rod_any_hero): here the rod is put in the hero's own record in
// its pass and the fishing asked as that close asks it (KeepAsks; asks.cpp RunFishing): everything after is the game's. The row finds the place's own
// fishing water, stands the player by it and plays its pad by what the fishing says, in the tick's input every copy has: walk, run, cast, the
// strike as the fish bites, the rod left, up and the reel; then the battle is won by the game's own InitSuccess (a fight's length is chance),
// the fishing ended and a second one begun.
// "row: fish <n> tick=<t> frame=<f> phase=<p> motion=<hex> full= rod= hold= reach= fingers= lead= fish= ankles= slip= tail= tailend=" each frame
// its body is posed (fish_body.hpp FishBodySays). With DC2_ROW_FISH_SHOTS=1 each copy writes <its folder>\fish-<what>.png ("row: fish shot").
enum class FishPhase : int { kWater, kRod, kShore, kWait, kBattle, kCatch, kAgain, kOver };

// LOCAL, lifetime: process. The row's own place in its script.
struct RowFisher {
    FishPhase phase = FishPhase::kWater;
    int       frames = 0; // in the phase
    float     spot[4]{};
    float     yaw = 0.0f;
    long long posed = -1; // the frame the feet were last read on
    float     wanted[2][2]{}, stands[2][2]{};
    bool      asked_held = false; // DC2_ROW_FISH_HELD: its one ask is made
    long long ran = -1;           // the world's frame it last counted, and the pad it left for the next step
    coop::PlayerInput left;
};
RowFisher g_row_fisher;

