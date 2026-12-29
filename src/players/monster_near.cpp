// monster_near.cpp: each player's own distance to each monster (monster_near.hpp; design-principles A3). Jep, 2026-12-23.
// Every number here is the game's own: its block of ThinkHost measures a monster against a body (MonsterTargetDistance, handed in by
// the seam), its PriorityLevelCheck ranks the monsters. Dark Cloud Co-op measures from whoever asks (its coop_target.cpp
// _GET_DISTANCE); here the game keeps the number, so the number is the asking player's while that player asks.
#include "coop/players/monster_near.hpp"

#include <array>
#include <cstdint>
#include <utility>

#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/ship_battle.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

using Rank = decltype(CActiveMonster::priority);

// One monster as the last think found it. made: which one was measured (Near::made; 0: none). The players' numbers stand only
// while that one is in the slot: a monster put in its place since holds the game's, for everyone.
struct NearRow {
    std::uint32_t made = 0;
    float         of[kMaxPlayers]{};
    Rank          rank[kMaxPlayers]{};
};

// SHARED, lifetime: floor (sum: carried, every field put by the state set). By the game's monster index: written once a world step
// (measured at the first monster that thinks, or after the think if none did, ranked after the last), read by the passes from there to the next step's. here: the
// players it was written for. next: where the next monster to think is looked for (they think in the order of their index).
// made: the number of the monster in each slot, its own for as long as it is there; last: the last one given. Never summed: copies
// that met at a floor's door may count from different ones, and only whether a number is still the same is asked.
struct Near {
    std::uint32_t last = 0;
    std::uint32_t made[MONSTER_ACTIVE_MAX]{};
    unsigned long step = ~0ul;
    int           next = 0;
    bool          here[kMaxPlayers]{};
    NearRow       row[MONSTER_ACTIVE_MAX];
};
Near g_near;

// PER_ACTOR, lifetime: tick. The monsters' own numbers while a player's are in, and which monsters they are: empty between
// passes and draws.
struct NearHeld {
    struct One {
        int           index = 0;
        std::uint32_t made = 0;
        float         own = 0.0f;
        Rank          own_rank = 0;
    };
    int depth = 0;
    int count = 0;
    One one[MONSTER_ACTIVE_MAX];
};
NearHeld g_near_held;

// Whether the slot still holds the monster its row was measured for.
bool Stands(int index) {
    return g_near.row[index].made != 0 && g_near.row[index].made == g_near.made[index];
}

using Measure = void (*)(CActiveMonster *, CActionChara *, float *, float *);

bool OnFloor() {
    return CurrentPlace() == Place::kDungeon && ResidentPlayer().has_value() && ActiveMonster != nullptr;
}

void Flood(CActionChara *body) {
    sceVu0FVECTOR at;
    body->GetPosition(at);
    AutoMapGen.UpdateNaviMap(at, AutoMapGen.navi_depth);
}

bool Carried(const CActiveMonster *monster) {
    return monster->catch_state == ACTION_CATCH_HELD;
}

// How far a carried monster is: its place is told from its carrier's hand (ThinkHost), so where it is in the world is its frame's.
float CarriedDistance(CActiveMonster *monster, CActionChara *body) {
    sceVu0FVECTOR body_at, monster_at;
    body->GetPosition(body_at);
    monster->CObjectFrame::frame->GetWorldPosition0(monster_at);
    return mgDistVector(body_at, monster_at);
}

// Every monster measured for every player here by the game's own lines, and the monsters' own numbers left as they were. One with
// nobody to go after keeps the number it has, for everyone; a carried one is MeasureCarried's.
void MeasureAll(Measure measure) {
    std::array<CActiveMonster *, MONSTER_ACTIVE_MAX> monsters{};
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *monster = ActiveMonster->GetActiveMonster(i);
        monsters[i] = monster != nullptr && monster->state != ACTIVE_MONSTER_NONE ? monster : nullptr;
        g_near.row[i].made = monsters[i] != nullptr ? g_near.made[i] : 0;
    }
    for (PlayerNo player : AllPlayers()) {
        CActionChara *body = BodyOf(player);
        g_near.here[player.row()] = body != nullptr;
        if (body == nullptr) {
            continue;
        }
        Flood(body);
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            CActiveMonster *monster = monsters[i];
            if (monster == nullptr || Carried(monster)) {
                continue;
            }
            NearRow    &row = g_near.row[i];
            const float own = monster->target_dist;
            if (monster->target_no != -1) {
                sceVu0FVECTOR body_at, monster_at;
                measure(monster, body, body_at, monster_at);
            }
            row.of[player.row()] = std::exchange(monster->target_dist, own);
        }
    }
}

// A monster somebody carries does not think, and the game's number for it stands still as it was at the lift, to the player it went
// after: that need not be its carrier. So it is as near to each player as it is carried, whoever it went after, and every step, also
// one in which no monster thinks.
void MeasureCarried() {
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *monster = ActiveMonster->GetActiveMonster(i);
        if (monster == nullptr || monster->state == ACTIVE_MONSTER_NONE || !Carried(monster)) {
            continue;
        }
        g_near.row[i].made = g_near.made[i];
        for (PlayerNo player : AllPlayers()) {
            if (CActionChara *body = BodyOf(player); body != nullptr) {
                g_near.row[i].of[player.row()] = CarriedDistance(monster, body);
            }
        }
    }
}

// Every monster ranked for every player by the game's own routine, once the last has thought and the game has ranked them: one that
// fell in this step is out of the ranks, as it is out of the game's.
void RankAll() {
    struct Own {
        CActiveMonster *monster = nullptr;
        float           dist = 0.0f;
        Rank            rank = 0;
    };
    std::array<Own, MONSTER_ACTIVE_MAX> own{};
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        if (CActiveMonster *monster = ActiveMonster->GetActiveMonster(i); monster != nullptr) { // (the ranking writes every slot's)
            own[i] = {monster, monster->target_dist, monster->priority};
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (!g_near.here[player.row()]) {
            continue;
        }
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            if (own[i].monster != nullptr && Stands(i)) {
                own[i].monster->target_dist = g_near.row[i].of[player.row()];
            }
        }
        ActiveMonster->PriorityLevelCheck();
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            if (own[i].monster != nullptr) {
                g_near.row[i].rank[player.row()] = own[i].monster->priority;
                own[i].monster->target_dist = own[i].dist;
            }
        }
    }
    const bool by_deck = ship_battle::RanksByDeck();
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        if (own[i].monster != nullptr) {
            // (the game's one list, or in the ship battle the rank among those near the player it goes after: ship_battle.hpp)
            const std::optional<PlayerNo> player = by_deck ? PlayerAtSlot(own[i].monster->target_no) : std::nullopt;
            own[i].monster->priority = player && g_near.here[player->row()] ? g_near.row[i].rank[player->row()] : own[i].rank;
        }
    }
}

int IndexOf(const CActiveMonster *monster) {
    for (int step = 0; step < MONSTER_ACTIVE_MAX; ++step) {
        const int i = (g_near.next + step) % MONSTER_ACTIVE_MAX;
        if (ActiveMonster->GetActiveMonster(i) == monster) {
            g_near.next = (i + 1) % MONSTER_ACTIVE_MAX;
            return i;
        }
    }
    return -1;
}

// The checksum's per-player part "near": what the player's next pass reads.
void NearPart(PlayerNo player, state::Fields &fields) {
    for (int i = 0; g_near.here[player.row()] && i < MONSTER_ACTIVE_MAX; ++i) {
        const NearRow &row = g_near.row[i];
        if (Stands(i)) {
            fields.Field("index", &i, sizeof i);
            fields.Field("of", &row.of[player.row()], sizeof row.of[player.row()]);
            fields.Field("rank", &row.rank[player.row()], sizeof row.rank[player.row()]);
        }
    }
}

} // namespace

void NearEnter(PlayerNo player) {
    if (g_near_held.depth++ > 0) {
        return;
    }
    g_near_held.count = 0;
    if (!OnFloor() || !g_near.here[player.row()]) {
        return;
    }
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        const NearRow &row = g_near.row[i];
        CActiveMonster *monster = Stands(i) ? ActiveMonster->GetActiveMonster(i) : nullptr;
        if (monster == nullptr) {
            continue;
        }
        g_near_held.one[g_near_held.count++] = {i, row.made, monster->target_dist, monster->priority};
        monster->target_dist = row.of[player.row()];
        monster->priority = row.rank[player.row()];
    }
}

void NearLeave() {
    if (g_near_held.depth == 0 || --g_near_held.depth > 0) {
        return;
    }
    for (int k = 0; k < g_near_held.count; ++k) {
        const NearHeld::One &one = g_near_held.one[k];
        CActiveMonster      *monster = ActiveMonster != nullptr ? ActiveMonster->GetActiveMonster(one.index) : nullptr;
        if (monster != nullptr && g_near.made[one.index] == one.made) { // (else the pass made another monster there)
            monster->target_dist = one.own;
            monster->priority = one.own_rank;
        }
    }
    g_near_held.count = 0;
}

void ResetNear(PlayerNo player) {
    g_near.here[player.row()] = false;
    g_near.step = ~0ul;
    g_near.next = 0;
}

void ResetNearHeld() {
    g_near_held = NearHeld{}; // (empty between passes, and a leave is between passes)
}

void NearStart() {
    state::AddPlayerPart("near", NearPart);
}

} // namespace coop

using namespace coop;

// CMonsterMan::SetActiveMonster, the one way a monster comes into a slot: this one has a number of its own.
void CoopSeamMonsterMade(int slot) {
    g_near.made[slot] = ++g_near.last;
}

// CMonsterMan::ThinkHost's measure of a monster against the player it goes after (the game's block, moved unchanged). At the step's
// first, every monster is measured for every player; then this one's own, which the monster's think reads, as the game has it.
void CoopSeamMonsterNear(void (*measure)(CActiveMonster *, CActionChara *, float *, float *), CActiveMonster *monster, CActionChara *target,
                         float *target_pos, float *own_pos) {
    if (!OnFloor()) {
        measure(monster, target, target_pos, own_pos);
        return;
    }
    if (g_near.step != PlaceSteps()) {
        g_near.step = PlaceSteps();
        g_near.next = 0;
        MeasureAll(measure);
        Flood(target); // (the navigation map is this monster's target's again: CoopSeamMonsterTarget)
    }
    measure(monster, target, target_pos, own_pos);
    if (const int index = IndexOf(monster); index >= 0) {
        // (one made since the step's first monster thought was measured for nobody: it holds the game's for everyone till the next step)
        if (const std::optional<PlayerNo> player = PlayerAtSlot(monster->target_no); player && g_near.here[player->row()] && Stands(index)) {
            g_near.row[index].of[player->row()] = monster->target_dist;
        }
    }
}

// CMonsterMan::ThinkHost's end, after the game ranked the monsters by their own numbers: every monster measured if none thought in
// this step (the last one left is carried, or all stand still), the carried ones measured, then each player's ranks by its own.
void CoopSeamMonstersRanked(void (*measure)(CActiveMonster *, CActionChara *, float *, float *)) {
    if (OnFloor()) {
        if (g_near.step != PlaceSteps()) {
            g_near.step = PlaceSteps();
            MeasureAll(measure);
        }
        MeasureCarried();
        RankAll();
    }
}

// BattleAreaBGMCtrl's battle stance (the game's lines, moved unchanged): each member stands ready by the monster nearest to it; the
// game's lines name scene slot 0's body alone. The music, below them, stays the place's.
void CoopSeamBattleStance(void (*stance)(CActionChara *, float), CActionChara *player, float distance) {
    if (!OnFloor()) {
        stance(player, distance);
        return;
    }
    EachMemberPass([&](std::optional<PlayerNo>) { stance(PassBody(), ActiveMonster->IsBattleStyleDist()); }, [](PlayerNo) { return true; });
}
