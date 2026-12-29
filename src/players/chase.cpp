// chase.cpp: see chase.hpp. Jep, 2026-12-27.
#include "coop/players/chase.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/stand_in.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

constexpr int kBombChara = 0x43;                      // (pbuggy.cpp BUGGY_CHARA_BOMB)
constexpr unsigned int kBombReloads = 1, kBombCarried = 4;     // (BUGGY_BOMB_RELOAD_START, BUGGY_BOMB_CARRIED)

// SHARED, lifetime: floor. Who has the bomb, from the press of the lift to the end of the throw: the game asks for the bomb at the press and
// takes it fifteen frames later, one player's thought. No state is taken meanwhile (ChaseBombBusy).
std::optional<PlayerNo> g_bomb_taker;

// The chase's motions come in its pack (sg/pb/pb.pak mints_bomb), which goes onto Max's town body alone, and only onto the one its start ran as. Every
// hero's floor body has the same moves (cp932; upstream's gameplay/character_clips.json, mainchr c01_base and c02_base): the lift, the hold and
// the carry under the chase's names, the throw, the walk and the run under their own.
struct Same {
    const char *chase, *own;
};
constexpr Same kSame[] = {
    {"\x94\x9a\x92\x65\x93\x8a\x82\xb0", "\x93\x8a\x82\xb0"},                         // the bomb's throw: the throw
    {"\x83o\x83g\x83\x8b\x95\xe0\x82\xab", "\x95\xe0\x82\xab"},                       // the walk
    {"\x83o\x83g\x83\x8b\x91\x96\x82\xe8", "\x91\x96\x82\xe8"},                       // the run
};
constexpr const char *kReady = "\x83o\x83g\x83\x8b\x97\xa7\x82\xbf"; // (sgInitBuggy's stand)
constexpr const char *kLift = "\x8e\x9d\x82\xbf\x8f\xe3\x82\xb0";
constexpr const char *kHold = "\x8e\x9d\x82\xbf\x8f\xe3\x82\xb0\x92\xe2\x8e~";
constexpr const char *kCarry = "\x8e\x9d\x82\xbf\x8f\xe3\x82\xb0\x95\xe0\x82\xab";
constexpr const char *kStand = "\x97\xa7\x82\xbf"; // (every body's)
constexpr const char *kBombHand = "nage";         // (BombControl: the frame the bomb hangs on)

// A player whose own body has no throw plays by a stand-in: the hero's own floor body, never drawn, in the player's slot while the chase's routines
// run on it (ChaseBodyIn); in the body's own step its bones take the stand-in's pose (ChasePosed), before the hair and the cloth step.
struct Bone {
    mgCFrame *from = nullptr, *to = nullptr;
    KeptFrame kept;
};
struct ChaseBody {
    mgCMemory                    memory; // the stand-in's
    StandIn                      in;
    std::vector<CHRINFO_KEY_SET> motions; // the stand-in's own, with the chase's names at the end
    std::vector<Bone>            bones;
    CActionChara                *body = nullptr; // whose pose it is; nullptr: the player plays by its own body
    mgCFrame                    *root = nullptr;
    bool                         seated = false;
};
// SHARED, lifetime: floor. By player: made anew from the disc's file at each chase's start, so it begins alike on every copy; its arena is kept.
std::array<std::unique_ptr<ChaseBody>, kMaxPlayers> g_chase_bodies;
// SHARED, lifetime: floor. This chase's start has set everyone.
bool g_chase_set = false;

ChaseBody *Stands(PlayerNo player) { // (a body loaded anew since has other bones)
    ChaseBody *const by = g_chase_bodies[static_cast<std::size_t>(player.row())].get();
    return by != nullptr && by->body != nullptr && by->body == BodyOf(player) && by->body->CObjectFrame::frame == by->root ? by : nullptr;
}

void Play(CCharacter2 &body, const char *motion, int how) {
    char name[sizeof(CHRINFO_KEY_SET::name)];
    std::snprintf(name, sizeof name, "%s", motion);
    body.SetMotion(name, how);
}

const CHRINFO_KEY_SET *Motion(CActionChara &body, const char *motion) {
    char name[sizeof(CHRINFO_KEY_SET::name)];
    std::snprintf(name, sizeof name, "%s", motion);
    int                          list = 0;
    const CHRINFO_KEY_SET *const key = body.GetKeyListPtr(name, &list);
    return list == 0 ? key : nullptr;
}

bool Is(const CHRINFO_KEY_SET &key, const char *motion) {
    return std::strcmp(key.name, motion) == 0;
}

bool AnyMotion(CActionChara &body, const char *motion) { // (in any of its lists: the pack is a further one)
    char name[sizeof(CHRINFO_KEY_SET::name)];
    std::snprintf(name, sizeof name, "%s", motion);
    int list = 0;
    return body.GetKeyListPtr(name, &list) != nullptr;
}

// The chase's names for the stand-in's own throw, walk and run.
bool NameMotions(ChaseBody &by) {
    CActionChara &body = *by.in.body;
    by.motions.clear();
    for (int i = 0; body.key_list[0] != nullptr && i < body.key_num[0] && body.key_list[0][i].name[0] != 0; ++i) {
        by.motions.push_back(body.key_list[0][i]);
    }
    for (const Same &same : kSame) {
        const CHRINFO_KEY_SET *const key = Motion(body, same.own);
        if (key == nullptr) {
            return false;
        }
        CHRINFO_KEY_SET as = *key;
        std::snprintf(as.name, sizeof as.name, "%s", same.chase);
        by.motions.push_back(as);
    }
    by.motions.push_back(CHRINFO_KEY_SET{}); // (the empty entry that ends a list)
    // the body's first motion was begun from the list as loaded: the same one in this
    const auto moved = [&](CHRINFO_KEY_SET *&key) { key = key != nullptr ? by.motions.data() + (key - body.key_list[0]) : nullptr; };
    moved(body.now_key);
    moved(body.next_key);
    moved(body.posed_key);
    body.key_list[0] = by.motions.data();
    body.key_num[0] = static_cast<int>(by.motions.size());
    return Motion(body, kReady) != nullptr && Motion(body, kLift) != nullptr && Motion(body, kHold) != nullptr && Motion(body, kCarry) != nullptr;
}

int NumberIn(mgCFrame *root, const mgCFrame *frame) {
    for (int i = 0; i < root->frame_num; ++i) {
        if (root->GetFrame(i) == frame) {
            return i;
        }
    }
    return -1;
}

// Each bone of the body with the stand-in's of the same name under a parent of the same name, but the root (the character's own place) and what the
// body's cloth swings. Both are one hero's models: `off` is the furthest a bone's length differs as loaded, `turned` the least two axes agree (1: alike).
void PairBones(ChaseBody &by, float &off, float &turned) {
    CActionChara   &body = *by.body;
    mgCFrame *const to = body.CObjectFrame::frame, *const from = by.in.body->CObjectFrame::frame;
    by.bones.clear();
    off = 0.0f;
    turned = 1.0f;
    const auto swings = [&](const mgCFrame *frame) {
        for (int i = 0; body.dynamic_anime != nullptr && i < body.dynamic_anime_num; ++i) {
            for (int j = 0; j < body.dynamic_anime[i].frame_num; ++j) {
                if (body.dynamic_anime[i].GetFrame(j) == frame) {
                    return true;
                }
            }
        }
        return false;
    };
    const auto length = [](const float (*a)[4], const float (*b)[4]) {
        return std::sqrt((a[3][0] - b[3][0]) * (a[3][0] - b[3][0]) + (a[3][1] - b[3][1]) * (a[3][1] - b[3][1]) + (a[3][2] - b[3][2]) * (a[3][2] - b[3][2]));
    };
    for (int i = 0; i < to->frame_num; ++i) {
        mgCFrame *const mine = to->GetFrame(i);
        if (mine == nullptr || mine == to || mine->name == nullptr || mine->name[0] == 0 || mine->parent == nullptr || swings(mine)) {
            continue;
        }
        mgCFrame *const its = from->SearchFrame(mine->name);
        if (its == nullptr || its == from || its->parent == nullptr || its->parent->name == nullptr || mine->parent->name == nullptr ||
            (mine->parent != to && std::strcmp(its->parent->name, mine->parent->name) != 0)) {
            continue;
        }
        by.bones.push_back(Bone{its, mine, {}});
        const int n = NumberIn(from, its), up = NumberIn(from, its->parent), my_up = NumberIn(to, mine->parent);
        if (from->init_matrix == nullptr || to->init_matrix == nullptr || n < 0 || up < 0 || my_up < 0) {
            continue;
        }
        const float(*a)[4] = to->init_matrix[i], (*b)[4] = from->init_matrix[n];
        off = std::max(off, std::fabs(length(a, to->init_matrix[my_up]) - length(b, from->init_matrix[up])));
        for (int axis = 0; axis < 3; ++axis) {
            turned = std::min(turned, a[axis][0] * b[axis][0] + a[axis][1] * b[axis][1] + a[axis][2] * b[axis][2]);
        }
    }
}

// The body is its own again.
void StandsNoMore(PlayerNo player) {
    ChaseBody *const by = g_chase_bodies[static_cast<std::size_t>(player.row())].get();
    if (by == nullptr) {
        return;
    }
    if (Stands(player) != nullptr) {
        for (Bone &bone : by->bones) {
            PutFrameBack(bone.to, bone.kept);
        }
        Play(*by->body, kStand, 0);
    }
    by->bones.clear();
    by->body = nullptr;
    by->seated = false;
}

// A body with the pack plays by itself, as the game has it; any other by its stand-in.
void BodyForChase(PlayerNo player, CActionChara &body, bool stands = true) { // (stands: as the chase starts; else the body moves on as it does)
    StandsNoMore(player);
    const std::optional<HeroId> hero = HeroId::FromChrNo(BodyChrOf(player));
    if (!hero || (hero->chr_no() == USER_CHARA_MAX && AnyMotion(body, kSame[0].chase))) {
        return;
    }
    const auto                  began = std::chrono::steady_clock::now(); // (for the line below alone)
    std::unique_ptr<ChaseBody> &by = g_chase_bodies[static_cast<std::size_t>(player.row())];
    if (by == nullptr) {
        by = std::make_unique<ChaseBody>();
    }
    const std::string file = HeroModelFile(*hero, false);
    char              hand[8];
    std::snprintf(hand, sizeof hand, "%s", kBombHand);
    if (body.CObjectFrame::frame == nullptr || file.empty() || !LoadStandIn(by->in, file, by->memory) || !NameMotions(*by) || !SeatStandIn(by->in, by->memory) ||
        by->in.body->CObjectFrame::frame->SearchFrame(hand) == nullptr) {
        LogLine("players: chase: FAULT: player %d has no body for it: %s lacks a motion or the hand\n", player.number(), file.c_str());
        return;
    }
    by->body = &body;
    by->root = body.CObjectFrame::frame;
    float off = 0.0f, turned = 0.0f;
    PairBones(*by, off, turned);
    if (stands) {
        Play(body, kStand, 0);
    }
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - began;
    LogLine("players: chase: player %d plays it by its own floor body %s, loaded in %.1f ms: %d bones of %d, off %.3f, axes %.4f\n", player.number(), file.c_str(),
            took.count(), static_cast<int>(by->bones.size()), by->root->frame_num, off, turned);
}

// As sgInitBuggy sets the one player its start ran as.
void SetForChase(PlayerNo player) {
    CActionChara *const body = BodyOf(player);
    if (body == nullptr) {
        return;
    }
    BodyForChase(player, *body);
    ChaseBody *const by = Stands(player);
    Play(by != nullptr ? *by->in.body : *body, kReady, CHARA_MOTION_RESTART);
    body->SetPosition(0.0f, 134.0f, -340.0f);
    body->SetRotation(0.0f, 0.0f, 0.0f);
}

bool ChaseRuns() {
    return SubGameRunning() != 0 && GetSubGameNo() == SUBGAME_BUGGY;
}

} // namespace

bool ChaseForAll() {
    return InPass() || ResidentHolds(); // (in a pass the globals are that player's, not the resident's)
}

void ChaseControlled(PlayerNo player, int status) {
    if (status != 0 && !g_bomb_taker) {
        g_bomb_taker = player;
        LogLine("players: chase: player %d has the bomb\n", player.number());
    } else if (status == 0 && g_bomb_taker == player) {
        g_bomb_taker.reset();
    }
}

CActionChara *ChaseMover(PlayerNo player) {
    ChaseBody *const by = Stands(player);
    return by != nullptr ? by->in.body : BodyOf(player);
}

ChaseBodyIn::ChaseBodyIn(PlayerNo player) : player_(player) {
    ChaseBody *const by = Stands(player);
    CScene *const    scene = PlaceScene();
    if (by == nullptr || by->seated || scene == nullptr || scene->GetCharacter(scene->player_chara) != by->body) {
        return;
    }
    in_ = by->seated = true;
    SamePlace(*by->body, *by->in.body);
    by->in.body->UpdatePosition();
    ExchangeSlot(scene->chara[scene->player_chara], by->in.seat);
}

ChaseBodyIn::~ChaseBodyIn() {
    if (!in_) {
        return;
    }
    ChaseBody &by = *g_chase_bodies[static_cast<std::size_t>(player_.row())];
    ExchangeSlot(PlaceScene()->chara[PlaceScene()->player_chara], by.in.seat);
    by.seated = false;
    SamePlace(*by.in.body, *by.body);
}

void ChasePosed(CCharacter2 *character) {
    for (PlayerNo player : AllPlayers()) {
        ChaseBody *const by = Stands(player);
        if (by == nullptr || by->body != character || by->seated) {
            continue;
        }
        SamePlace(*by->body, *by->in.body);
        by->in.body->UpdatePosition();
        if (const CHRINFO_KEY_SET *const key = by->in.body->now_key; key != nullptr && (Is(*key, kSame[1].chase) || Is(*key, kSame[2].chase))) {
            by->in.body->SePlay(); // (its steps, as Step plays them; the floor's lift and throw name sounds of a floor's bank)
            by->body->sound_info = by->in.body->sound_info;
        }
        by->in.body->NormalDrive();
        for (Bone &bone : by->bones) {
            sceVu0FMATRIX local;
            bone.from->GetLocalMatrix(local);
            WriteFrame(bone.to, local, bone.kept);
        }
    }
}

bool ChaseBombBusy() {
    return g_bomb_taker.has_value();
}

void ChasePut(PlayerNo player) {
    if (ChaseBody *const by = g_chase_bodies[static_cast<std::size_t>(player.row())].get(); by != nullptr) { // (the old world's bones are gone: nothing is put back)
        by->bones.clear();
        by->body = nullptr;
        by->seated = false;
    }
    if (CActionChara *const body = ChaseRuns() && InPlace(player) ? BodyOf(player) : nullptr; body != nullptr) {
        BodyForChase(player, *body, false);
    }
}

void ChaseJoined(PlayerNo player) {
    if (!ChaseRuns()) {
        return;
    }
    SetForChase(player);
    for (PlayerNo each : AllPlayers()) {
        if (ChaseBody *const by = Stands(each); by != nullptr && each != g_bomb_taker) {
            Play(*by->in.body, kReady, CHARA_MOTION_RESTART);
        }
    }
    LogLine("players: chase: player %d is back in it\n", player.number());
}

void ResetChase(PlayerNo player) {
    StandsNoMore(player);
    g_chase_set = false;
    if (g_bomb_taker == player) {
        g_bomb_taker.reset();
    }
}

} // namespace coop

using namespace coop;

// sgLoopBuggy, first. As the chase starts (its first words up): every member's bomb state is the start's own, which the game sets for the
// one player its start ran as; a chase lost with the bomb in hand and tried again would leave the others holding none.
void CoopSeamChaseStatus(int *status, int words) {
    CoopSeamActorStatic(status, static_cast<int>(sizeof *status), "CharaStatus");
    if (words == 0) {
        g_chase_set = false; // (the next start's words are another chase's)
    }
    if (!ChaseForAll() || InPass() || words == 0 || g_chase_set) {
        return;
    }
    g_chase_set = true;
    g_bomb_taker.reset();
    EachMemberPass(
        [status](std::optional<PlayerNo> player) {
            *status = 0;
            if (player) {
                SetForChase(*player);
            }
        },
        [](PlayerNo) { return true; });
}

// sgExitBuggy, first: every body is its own again.
void CoopSeamChaseOver() {
    for (PlayerNo player : AllPlayers()) {
        StandsNoMore(player);
    }
    g_chase_set = false;
    g_bomb_taker.reset();
}

// sgLoopBuggy, the first words' close (the game's block, moved unchanged into a function): once for each member with its pad, so any
// player's button closes them (closed, the block does the same again for another who pressed on that tick).
void CoopSeamChaseWords(void (*close)(CScene *, CPadControl *, ClsMes *&), CScene *scene, CPadControl *pad, ClsMes *&message) {
    if (!ChaseForAll() || InPass()) {
        close(scene, pad, message);
        return;
    }
    EachMemberPass([&](std::optional<PlayerNo>) { close(scene, pad, message); }, [](PlayerNo) { return true; });
}

// TakeBombCheck, first: the bomb is another player's from that player's press on.
int CoopSeamChaseBombTaken() {
    const std::optional<PlayerNo> as = ChaseForAll() && InPass() ? PassingPlayer() : std::nullopt;
    if (!as || !g_bomb_taker || *g_bomb_taker == *as) {
        return 0;
    }
    LogLine("players: chase: player %d presses lift: player %d has the bomb\n", as->number(), g_bomb_taker->number()); // (once a press)
    return 1;
}

// BombControl, first: the bomb's tick, once, as the player who has it (it hangs in "the player's" hand); nobody's: the game's own lines. One who
// left with it in hand: the game's own reload brings the next, and it hangs on nothing meanwhile.
int CoopSeamChaseBomb(void (*step)(CScene *), CScene *scene, unsigned int *bomb) {
    if (!ChaseForAll() || InPass()) {
        return 0;
    }
    if (g_bomb_taker && !InPlace(*g_bomb_taker)) {
        LogLine("players: chase: player %d left with the bomb\n", g_bomb_taker->number());
        g_bomb_taker.reset();
    }
    if (!g_bomb_taker && *bomb == kBombCarried) {
        if (CCharacter2 *const body = scene->GetCharacter(kBombChara); body != nullptr && body->CObjectFrame::frame != nullptr) {
            body->CObjectFrame::frame->DeleteReference();
        }
        *bomb = kBombReloads;
    }
    if (!g_bomb_taker || !BeginOwnPass(*g_bomb_taker)) {
        return 0;
    }
    {
        const ChaseBodyIn in(*g_bomb_taker);
        step(scene);
    }
    EndOwnPass();
    return 1;
}
