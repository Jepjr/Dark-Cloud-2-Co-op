// ship_battle.cpp: who fights on which deck of the ship battle, and what its scripts are told (ship_battle.hpp). Jep, 2026-12-26.
// How far the fight has come is the floor's own monster state, the same on every copy: Gaspard's phase is his script's variable 0 (1 below 70 % of
// his life, 2 below 40 %: luau/dungeon/monster/gaspard_boss.luau:393), the flames' stage the monsters' shared variable 9 (1 after 10 beaten, 2
// after 20 more: evil_flame.luau:29). The plain game's one player is at Lin's deck exactly while the phase is ahead of the stage.
#include "coop/players/ship_battle.hpp"

#include <array>
#include <cstring>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/entrance.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop::ship_battle {
namespace {

constexpr int kGaspard = 510; // his monster number (the script's load_dungeon_monster)
constexpr int kFlame = 513;
constexpr int kFlames = 5;       // as many as Gaspard's script lights at 70 % (gaspard_boss.luau:404)
constexpr int kPhase = 0;        // his own variable
constexpr int kStage = 9;        // the flames' shared one, as their script numbers it
constexpr int kDeckChange = 510; // the event

struct Deck {
    float at[3];
};
// CONST. Where the script puts the one it moves there (d03b02.luau:4685 and :47); both face the same way (0).
constexpr Deck  kGaspards{{-2195.0f, 488.0f, -515.0f}};
constexpr Deck  kLins{{0.0f, 0.0f, 30.0f}};
constexpr float kBetween = -1100.0f; // x, halfway: neither deck is near it

// How long a player stands on the wrong deck before they are put on theirs: a fall is seen to its end first. None after a scene: it ends in black.
constexpr int kAstraySteps = 90;
// SHARED, lifetime: floor. The steps each player has been on the wrong deck. Written by the step alone, the same on every copy. sum: carried.
std::array<int, kMaxPlayers> g_astray{};

int &AstrayOf(PlayerNo player) {
    return g_astray[static_cast<std::size_t>(player.row())];
}

bool OnShip() {
    if (!SessionOpen() || CurrentPlace() != Place::kDungeon || SwitchOn(TestSwitch::kShipScriptHero)) {
        return false;
    }
    CScene *const     scene = PlaceScene();
    const char *const map = scene != nullptr ? scene->GetMapName(scene->active_map) : nullptr;
    return map != nullptr && std::strcmp(map, "d03b02") == 0; // (each language's script is the same map's)
}

template <class Fn> void EachMonster(Fn &&told) {
    for (int i = 0; ActiveMonster != nullptr && i < MONSTER_ACTIVE_MAX; ++i) {
        if (CActiveMonster *const monster = ActiveMonster->GetActiveMonster(i); monster != nullptr && monster->state != ACTIVE_MONSTER_NONE) {
            told(*monster);
        }
    }
}

const CActiveMonster *Gaspard() {
    const CActiveMonster *found = nullptr;
    EachMonster([&](CActiveMonster &monster) { found = monster.monster_id == kGaspard ? &monster : found; });
    return found;
}

// Whether the plain game's one player would be at Lin's deck now (else Gaspard's); nothing: no such fight here.
std::optional<bool> AtLins() {
    const CActiveMonster *const gaspard = OnShip() ? Gaspard() : nullptr;
    if (gaspard == nullptr) {
        return std::nullopt;
    }
    return gaspard->script_vars[kPhase].i > ActiveMonster->shared_script_vars[kStage - MONSTER_VAR_MAX].i;
}

// Whose deck event 510 leaves, by the hero the plain game's one player is there: Gaspard's is Monica's, Lin's is Max's. Nothing: 510 does not run.
std::optional<HeroId> DeckHero() {
    const std::optional<bool> lins = EventNumberNow() == kDeckChange ? AtLins() : std::nullopt;
    if (!lins) {
        return std::nullopt;
    }
    return HeroId(*lins ? HeroId::Kind::Monica : HeroId::Kind::Max);
}

// The one player here; nothing: several are.
std::optional<PlayerNo> Alone() {
    std::optional<PlayerNo> one;
    for (PlayerNo player : AllPlayers()) {
        if (!InPlace(player)) {
            continue;
        }
        if (one) {
            return std::nullopt;
        }
        one = player;
    }
    return one;
}

int Standing() {
    int standing = 0;
    for (PlayerNo player : AllPlayers()) {
        standing += InPlace(player) && !LiesDown(player) ? 1 : 0;
    }
    return standing;
}

bool GuardsLin(PlayerNo player) {
    return Standing() > 1 && !LiesDown(player) && roster::PersonOf(player) == HeroId(HeroId::Kind::Max);
}

bool IsAtLins(PlayerNo player) {
    alignas(16) float at[4]{};
    BodyOf(player)->GetPosition(at);
    return at[0] > kBetween;
}

// A deck change is asked for or about to begin (a player in the air is waited for: dng_main.cpp:2176): the script moves its player itself.
bool ChangeAsked() {
    bool asked = BattleAreaScene != nullptr && BattleAreaScene->script.event_no == kDeckChange;
    EachMonster([&](CActiveMonster &monster) { asked = asked || monster.event_no == kDeckChange; });
    return asked;
}

// Whether the player belongs on Lin's deck. One alone has the plain game's fight, and is moved by us only off a Lin's deck where nothing is asked
// of them: their friend left while the two fights were out of step, or the script kept no spot on Gaspard's deck to go back to.
bool BelongsAtLins(PlayerNo player) {
    if (Alone()) {
        return IsAtLins(player) && (AtLins().value_or(false) || ChangeAsked());
    }
    return GuardsLin(player);
}

void PutOnDeck(PlayerNo player, bool lins) {
    // (with a friend on that deck, beside them: who lies down is within reach, and who comes is there to help)
    alignas(16) float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const Deck       &deck = lins ? kLins : kGaspards;
    std::memcpy(at, deck.at, sizeof deck.at);
    for (PlayerNo there : AllPlayers()) {
        if (there != player && InPlace(there) && IsAtLins(there) == lins) {
            BodyOf(there)->GetPosition(at);
            break;
        }
    }
    alignas(16) float   spot[4] = {at[0], at[1], at[2], 1.0f};
    alignas(16) float   turn[4]{};
    CActionChara *const body = BodyOf(player);
    FreeSpotBeside(player, at, spot); // (none free: the spot itself)
    body->SetPosition(spot);
    body->SetRotation(turn);
    body->ResetDAPosition();
    CameraBehind(player, spot, turn[1]);
    LogLine("players: ship battle: player %d is put on %s deck, at %.1f %.1f %.1f\n", player.number(), lins ? "Lin's" : "Gaspard's", spot[0], spot[1], spot[2]);
}

int Flames() {
    int flames = 0;
    EachMonster([&](CActiveMonster &monster) { flames += monster.monster_id == kFlame ? 1 : 0; });
    return flames; // (a beaten one makes the next as it goes: evil_flame.luau:50)
}

// The flames Gaspard's script lights at 70 %, lit at once by the game's own routine: who guards Lin has a fight from the start. Far from every player they sleep.
void LightFlames() {
    const int base = ActiveMonster->SearchBaseIndex(kFlame);
    if (base < 0) {
        return; // (not loaded yet)
    }
    int made = 0;
    for (int i = Flames(); i < kFlames; ++i) {
        sceVu0FVECTOR at = {0.0f, -100.0f, 0.0f, 1.0f}; // (as gaspard_boss.luau:404; the flame's script then takes its own place)
        sceVu0FVECTOR turn = {0.0f, 0.0f, 0.0f, 1.0f};
        made += ActiveMonster->SetActiveMonster(base, at, turn, -1) != nullptr ? 1 : 0;
    }
    if (made != 0) {
        LogLine("players: ship battle: %d flames are lit at Lin's\n", made);
    }
}

// The checksum's per-player part "ship battle".
void AstrayPart(PlayerNo player, state::Fields &fields) {
    if (AstrayOf(player) != 0) {
        fields.Field("astray", &AstrayOf(player), sizeof(int));
    }
}

} // namespace

void Step() {
    if (!ResidentHolds() || InPass() || !OnShip()) {
        return;
    }
    if (DngStatus.mode == DNG_STATUS_EVENT || DngStatus.mode == DNG_STATUS_EVENT_MENU) {
        g_astray.fill(kAstraySteps); // (its last tick is black: nobody is seen to go)
        return;
    }
    const CActiveMonster *const gaspard = Gaspard();
    if (gaspard == nullptr || gaspard->state != ACTIVE_MONSTER_LIVE || DefeatRuns()) {
        return; // (won, or lost: everyone stays where they are)
    }
    bool guarded = false;
    for (PlayerNo player : AllPlayers()) {
        if (!InPlace(player)) {
            continue;
        }
        const bool lins = BelongsAtLins(player);
        if (IsAtLins(player) == lins) {
            AstrayOf(player) = 0;
        } else if (!entrance::WalksOn(player) && !HasEvent(player) && ++AstrayOf(player) > kAstraySteps) {
            PutOnDeck(player, lins);
            AstrayOf(player) = 0;
        }
        guarded = guarded || (GuardsLin(player) && IsAtLins(player));
    }
    if (guarded && !SwitchOn(TestSwitch::kShipFlamesLate)) {
        LightFlames();
    }
}

bool KeepsHero() {
    const std::optional<HeroId> leaving = DeckHero();
    if (!leaving) {
        return false;
    }
    // (alone and the hero of the deck left: the plain game's fight. Alone and the other one, whose friend is gone: they go on as who they are.)
    const std::optional<PlayerNo> alone = Alone();
    return !alone || roster::PersonOf(*alone) != leaving;
}

bool Opens() {
    if (!OnShip() || SwitchOn(TestSwitch::kShipChangeShut)) {
        return false;
    }
    if (const std::optional<PlayerNo> alone = Alone()) {
        const std::optional<bool> lins = AtLins();
        if (!lins || roster::PersonOf(*alone) == HeroId(*lins ? HeroId::Kind::Max : HeroId::Kind::Monica)) {
            return false; // (the script's own case)
        }
    }
    return true;
}

bool RanksByDeck() {
    return OnShip() && !SwitchOn(TestSwitch::kShipOneRank);
}

void ResetAstray(PlayerNo player) {
    AstrayOf(player) = 0;
}

void Start() {
    state::AddPlayerPart("ship battle", AstrayPart);
}

} // namespace coop::ship_battle

using namespace coop;

void CoopSeamDeckHero(int *chara_no) {
    if (const std::optional<HeroId> leaving = ship_battle::DeckHero()) {
        LogLine("players: ship battle: event 510 leaves hero %d's deck (it runs for hero %d)\n", leaving->chr_no(), *chara_no);
        *chara_no = leaving->chr_no();
    }
}

bool CoopSeamDeckHeroKept() {
    return ship_battle::KeepsHero();
}

// A monster's script asks for event 510. With several players here nobody changes decks. One alone goes only if the fight has moved to the other deck:
// a friend who left may have taken the flames' stage past Gaspard's phase. (He asks before he sets his new phase: gaspard_boss.luau:396.)
bool CoopSeamMonsterAsksEvent(const CActiveMonster *monster, int event) {
    if (event != ship_battle::kDeckChange || !ship_battle::OnShip()) {
        return false;
    }
    const CActiveMonster *const   gaspard = ship_battle::Gaspard();
    const std::optional<PlayerNo> alone = ship_battle::Alone();
    if (gaspard == nullptr) {
        return false;
    }
    const int  phase = gaspard->script_vars[ship_battle::kPhase].i + (monster == gaspard ? 1 : 0);
    const bool lins = phase > ActiveMonster->shared_script_vars[ship_battle::kStage - MONSTER_VAR_MAX].i;
    if (alone && ship_battle::IsAtLins(*alone) != lins) {
        return false;
    }
    LogLine("players: ship battle: monster %d asks for the other deck: nobody goes\n", monster->monster_id);
    return true;
}

// Gaspard's script lights five flames at 70 %. There are eight places for them, and one that finds none dies and is made again, for ever.
bool CoopSeamMonsterMakes(const CActiveMonster *monster, int made) {
    return monster != nullptr && monster->monster_id == ship_battle::kGaspard && made == ship_battle::kFlame && ship_battle::OnShip() &&
           ship_battle::Flames() >= ship_battle::kFlames;
}

// Gaspard's script ends the lock-on on him for the deck change and gives it back 60 frames later (gaspard_boss.luau:411-422). Where nobody changes decks he
// is still being fought: a hit in that time ends the wait, and the lock-on would stay off until his next phase, or for good.
bool CoopSeamMonsterAttrib(const CActiveMonster *monster, int mask, int on) {
    return on != 0 && mask == MONSTER_ATTRIB_NO_LOCK_ON && monster->monster_id == ship_battle::kGaspard && ship_battle::OnShip() && !ship_battle::Alone() &&
           !SwitchOn(TestSwitch::kShipLockLost);
}
