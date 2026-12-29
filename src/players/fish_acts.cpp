// fish_acts.cpp: what a player's own menu does to the aquarium's fish, run by every copy's step (players.hpp RunFishAct; acts.cpp RunAct;
// s9-aquarium-acts; decision 55: the aquarium is shared, everyone uses it and sees the others' changes at once). Jep, 2026-12-19.
// DC1's answer: coop_items.cpp:1 a thing by its id, here or gone for good; a local input that changes the world goes into the lockstep and
// every copy applies it on one frame. DC1 has no aquarium: what can be done to a fish is DC2's (userdata.hpp CFishAquarium, menuaqua.cpp).
// An act names its fish by its id in the aquarium's table (FishTable: sync-items fish.cpp), never by its place alone: in the frames an act
// is on its way another player's may have taken the fish or put one where it lay. It runs where the fish lies then, in the player's pass
// (its own bag in), by the game's own routines; a fish gone, a full tank, a full bag or a food used up, and it does nothing: the world's
// stands, on every copy alike, and the menu that made it shows the world's once it has run (view acts_view.cpp, own_aqua.cpp). So of two
// players who take one fish, or one free place, the first of the frame gets it.
// A roll (a fed fish's growth, a child) is made once: the act carries the state the menu's generator had as its routine began, and the
// step runs the routine from that state and puts the world's back. No number of the world's stream is drawn by it.
#include <cstddef>
#include <cstring>

#include "coop/core/log_line.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/state/rand_streams.hpp"

namespace coop {
namespace {

// CONST: the code's own, set once at the copy's start (SetFishTable), the same on every copy of a build.
FishTable g_fish_table;

constexpr std::size_t kNameAt = sizeof(std::uint64_t); // (a name's bytes follow the id)
constexpr std::size_t kNameBytes = PlayerAct::kNoteBytes - kNameAt;
static_assert(sizeof(FishNote) <= PlayerAct::kNoteBytes && offsetof(FishNote, id) == 0, "a fish's note fits its act");

// The generator at the menu's state for one routine, the world's back after it.
struct Dice {
    std::uint32_t world = RandWorldState();
    explicit Dice(std::uint32_t menu) { RandSetWorldState(menu); }
    ~Dice() { RandSetWorldState(world); }
    Dice(const Dice &) = delete;
    Dice &operator=(const Dice &) = delete;
};

bool Electric(const CGameDataUsed &fish) { // (the menu takes none out nor moves it: AQUA_MES_ELECTRIC_STAYS)
    return (fish.data.fish.flags & BREEDFISH_FLAG_ELECTRIC) != 0;
}

void Leaves(CGameDataUsed *fish, int taker = 0) { // (as CAquaFish::Initialize empties its place)
    fish->Init();
    g_fish_table.left(fish, taker);
}

bool TakeOut(PlayerNo player, CGameDataUsed *fish) {
    CGameDataUsed *space = Electric(*fish) ? nullptr : GetUserDataMan()->SearchSpaceUsedDataPtr();
    if (space == nullptr) {
        return false;
    }
    space->CopyGameData(fish);
    Leaves(fish, player.number());
    return true;
}

bool Move(CGameDataUsed *fish, int tank) {
    CFishAquarium &aquarium = GetUserDataMan()->aquarium;
    if (tank < AQUARIUM_TANK_FIRST || tank > AQUARIUM_TANK_BREED || Electric(*fish)) {
        return false;
    }
    if (tank == AQUARIUM_TANK_BREED && (aquarium.CheckHaigouTankSex(fish) == 0 || fish->data.fish.breed_feeds_remaining > 0)) {
        return false; // (the menu's own two questions of that tank)
    }
    const int space = aquarium.SearchAqua1NotUsed(tank);
    if (space < 0) {
        return false;
    }
    aquarium.FishIntoAquarium(tank, space, fish);
    fish->Init();
    g_fish_table.moved(fish, &aquarium.GetAquariumFishTop(tank)[space]);
    return true;
}

} // namespace

void SetFishTable(const FishTable &table) {
    g_fish_table = table;
}

const FishTable &TheFishTable() {
    return g_fish_table;
}

std::uint32_t MenuDice() {
    return RandWorldState();
}

FishNote FishNoteOf(const PlayerAct &act) {
    FishNote note;
    std::memcpy(static_cast<void *>(&note), act.note.data(), sizeof note);
    return note;
}

PlayerAct FishAct(ActKind kind, const FishNote &note, int quantity) {
    PlayerAct act;
    act.kind = kind;
    act.quantity = quantity;
    std::memcpy(act.note.data(), &note, sizeof note);
    return act;
}

PlayerAct FishNameAct(std::uint64_t id, const char *name) {
    PlayerAct act;
    act.kind = ActKind::kFishNamed;
    std::memcpy(act.note.data(), &id, sizeof id);
    std::strncpy(reinterpret_cast<char *>(act.note.data()) + kNameAt, name, kNameBytes - 1); // (the last byte stays zero)
    return act;
}

void RunFishAct(PlayerNo player, const PlayerAct &act, void *item) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || g_fish_table.find == nullptr) {
        return;
    }
    bool done = false;
    if (act.kind == ActKind::kFishPut) {
        auto *const fish = static_cast<CGameDataUsed *>(item);
        done = fish != nullptr && fish->item_no > 0 && fish->used_type == USED_ITEM_TYPE_FISH && user->FishInAquarium(fish, 0) != 0; // (the game's own; new in the table at the next look)
    } else {
        const FishNote note = FishNoteOf(act);
        if (auto *const fish = static_cast<CGameDataUsed *>(g_fish_table.find(note.id)); fish != nullptr) {
            switch (act.kind) {
                case ActKind::kFishTaken: done = TakeOut(player, fish); break;
                case ActKind::kFishMoved: done = Move(fish, act.quantity); break;
                case ActKind::kFishFed:
                    if (user->GetNumSameItem(note.value) > 0) { // (the food still in its bag)
                        const Dice dice(note.dice);
                        user->DeleteItem(note.value, 1);
                        CoopGameAquaFishFed(fish, note.value);
                        g_fish_table.changed(fish);
                        done = true;
                    }
                    break;
                case ActKind::kFishTrained:
                    if (g_fish_table.time(fish, player.number()) && fish->data.fish.param[BREEDFISH_STAT_BATTLE] < 100) {
                        CoopGameAquaFishTrained(fish);
                        g_fish_table.changed(fish);
                    }
                    done = true;
                    break;
                case ActKind::kFishHp:
                    if (g_fish_table.time(fish, player.number())) { // (else its tank rests and fights in another player's open menu)
                        fish->AddFishHp(note.value);
                        g_fish_table.changed(fish);
                    }
                    done = true;
                    break;
                case ActKind::kFishDead:
                    Leaves(fish);
                    done = true;
                    break;
                case ActKind::kFishBred:
                    if (auto *const second = static_cast<CGameDataUsed *>(g_fish_table.find(note.second)); second != nullptr && second != fish) {
                        const Dice dice(note.dice);
                        CoopGameAquaFishBred(fish, second);
                        g_fish_table.changed(fish); // (the child is the first parent's entry: it lies in its place)
                        Leaves(second);
                        done = true;
                    }
                    break;
                case ActKind::kFishNamed: {
                    char name[kNameBytes] = {};
                    std::memcpy(name, act.note.data() + kNameAt, kNameBytes - 1);
                    fish->SetName(name); // (the game's own two lines: nameregi.cpp)
                    fish->rename_flag = 1;
                    g_fish_table.changed(fish);
                    done = true;
                    break;
                }
                default: break;
            }
        }
    }
    if (!done && act.kind != ActKind::kFishHp) { // (a health's change of a fish just gone says nothing)
        coop::LogLine("players: acts: player %d's aquarium act %d: not as its menu saw it: nothing, the world's stands\n", player.number(), static_cast<int>(act.kind));
    }
}

} // namespace coop
