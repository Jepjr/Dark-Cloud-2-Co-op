// passes.cpp: the three cuts' seams (plan.md stage 6 task 3; design-principles A3). Jep, 2026-12-08.
// Each seam is handed the game's own block, moved unchanged into a static function by a recipe (dng_main.cpp: MainKeyCore's
// script and pot pass, DngStep's body, status and battle-view passes, DngMainDraw's shadow, body and effect draws; editctrl.cpp:
// the town's walk, step, shadow and draw), and runs it for each member of the place, lowest first, by one rule: the resident in
// the game's own globals with its own pad and camera angle put in (swap::Hold) and its copy kept after (swap::Keep), each other
// member with its actor exchanged in and out (swap::Enter, Leave). With no member (single player) the block runs once and
// nothing else happens: the plain game. Nothing of a rule is copied here.
#include "coop/seam/coop_seam.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <utility>
#include <vector>

#include "coop/players/before_fight.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/entrance.hpp"
#include "coop/players/body_files.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/fisher_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/hero_effects.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/monster_near.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/players.hpp"
#include "coop/players/scene_place.hpp"
#include "coop/players/ship_battle.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/world.hpp"
#include "coop/state/own_textures.hpp"

namespace coop {
namespace {

// SHARED, lifetime: process (a count no session starts again: only differences are read, and what is summed
// is read from the place's start, PlaceSteps; sum: carried, every field put by the state set). The world's steps counted, one for
// each tick's input the step took: the first step pass after a tick's pad read counts it (a floor's key or step pass, the town's request, control or step: every one is the world's frame);
// whether one has since that read; the count the hero change's effect last stepped at. The same on every copy, as the world's
// steps are. Beside a member's own menu a copy runs frames of the menu's own pace and the world's
// frame once in each of its own (view\menu.cpp): a frame of the menu alone runs no step pass, so it counts nothing, and its
// pad read is no tick (pads.cpp TickStepped); the effect, which the frame loop runs once a frame, steps only when the world
// has stepped since it last did, and so does the kept target's give-back (frame_pass_at, CoopSeamFrameStepPass).
struct WorldSteps {
    unsigned long steps = 0;
    bool          stepped = false;
    unsigned long effect_at = 0;
    unsigned long frame_pass_at = 0;
    unsigned long place_at = 0; // the count at the place's start (PlaceSteps): the count itself is this process's own
};
WorldSteps g_world_steps;

// Whether the world has stepped since a frame loop's routine of the step last ran (at: the count it ran at, moved on here).
// The frame loop calls such a routine once a frame outside the mode's LoopMain; beside a member's own menu a frame may be
// the menu's alone, and the routine then waits for the world's next step, as every copy's world does.
bool WorldSteppedSince(unsigned long &at) {
    if (at == g_world_steps.steps) {
        return false;
    }
    at = g_world_steps.steps;
    return true;
}

constexpr long kPureEvery = 60; // a pure round trip every 60th step pass while checking

// LOCAL, lifetime: process. The round trip's switch (DC2_SWAP_CHECK=1: the players_swap_round_trip row), read once, and its
// step passes counted. A test's own: it watches the passes and decides nothing of them.
struct PassCheck {
    bool configured = false;
    bool on = false;
    long step_passes = 0;
};
PassCheck g_check;
// LOCAL, lifetime: process. The round trip's counts, this copy's test's own.
SwapStats g_stats;

// PER_ACTOR, lifetime: session. The routines' function statics made co-op's (stage5-review condition 2), each a field of the
// swap set like the game's own per-actor statics: DngStep's water ripple count (dng_main.cpp `int& water_cnt =
// CoopSeamWaterCnt();`) and IsEventRun's support-character count. The live value is the resident's between passes, the passing member's in its pass.
struct ActorStatics {
    int water_cnt = 0;
    int npc_heal_cnt = 0; // IsEventRun's count to the support character's next point (dng_main.cpp `int& npc_heal_cnt = CoopSeamNpcHealCnt();`)
};
ActorStatics g_statics;

// SHARED, lifetime: tick. The pass that runs now and its player (the same on every copy: the passes run alike); between
// passes nothing. A pass seam called inside a pass runs its block once, for this player. asked: what the place had asked
// as an own pass began (BeginOwnPass), for its end.
struct Passing {
    bool                    in_pass = false;
    std::optional<PlayerNo> player;
    Asked                   asked;
};
Passing g_passing;

// CONST: the view's exchange of a player's view statics around its step passes (SetPassStatics), the code's own, handed in at
// the copy's start (ViewStart) and the same on every copy of a build; nothing before it. What it moves is LOCAL (each copy's
// own view), and no step decides anything from it: it only keeps each player's view its own.
PassStatics g_pass_statics;

// LOCAL, lifetime: tick. The view pass that runs now (MemberViewEnter to Leave): its player, whether its values were
// exchanged in (not for the player the globals hold already), its write guard. A copy's own: which player it draws.
struct ViewPass {
    std::optional<PlayerNo>   player;
    bool                      exchanged = false;
    std::optional<ViewWrites> guard;
    bool                      left_out[kMaxPlayers]{}; // whose bodies its draw of them leaves out, by row (BodiesInView; none outside it)
    bool                      out = false; // ... and meanwhile its player is out: the globals hold the place's first, as outside a view pass
};
ViewPass g_view_pass;
// LOCAL, lifetime: process. The write guard's counts.
ViewGuardStats g_view_guard;

// One block as the player's pass.
template <class Fn> void Run(Fn &&block, std::optional<PlayerNo> player, bool draw = true) {
    const Asked before = player && !draw ? AskedNow() : Asked{};
    const bool  statics = player && !draw && g_pass_statics.in != nullptr; // (its own view statics: SetPassStatics)
    if (statics) {
        g_pass_statics.in(*player);
    }
    g_passing = Passing{true, player};
    if (player && !draw) {
        EventPassIn(*player); // (its own event's: event_slot.hpp)
        fisher::PassIn(*player);
        NearEnter(*player);   // (how near each monster is to it: monster_near.hpp)
        EffectsEnter(*player); // (whose the effects it makes are: hero_effects.hpp)
    }
    block(player);
    if (player && !draw) {
        EffectsLeave(*player);
        NearLeave();
        fisher::PassOut(*player);
        EventPassOut(*player);
    }
    g_passing = Passing{};
    if (statics) {
        g_pass_statics.out(*player);
    }
    if (player && !draw) {
        NoteAsked(*player, before); // what the pass asked (an event, a sub game) is the player's (taker.hpp)
    }
}

// The world's step begins, at its first pass or where the town's loop asks (CoopSeamTownStep): the world's frame takes the tick's
// input, one step counted.
void BeginWorldStep() {
    if (g_world_steps.stepped) {
        return;
    }
    g_world_steps.stepped = true;
    ++g_world_steps.steps;
    if (!g_passing.in_pass) {
        HeldFishingStep(); // (a fishing loaded for a state that no longer comes ends first)
        keys::Settle(); // the world's key items: what the last step found and spent, on every board (key_items.hpp)
        before::Step(); // a boss's fight: which of the story's flags are its marks (before_fight.hpp)
        ReadPlayedFilesAhead(PlaceSteps());
        ReadMenuPicturesAhead();
        RunWorldAsks(); // each member's asks of the world in its pass, first in the world's step (asks.cpp)
        WearRecords();  // ... and a body whose record they changed is loaded from it (worn.ipp)
    }
}

// The block for each member of the place, lowest first: the resident in the globals, each other member with its actor in. The
// block is handed the player it runs for (nothing: no member, the plain game). only: the members the caller picks (a copy's
// pass over its own things, EachMemberPass), nullptr: every member.
// world: a pass of the world's step (false: the frame loop's own, the hero change's effect, which runs in every frame).
template <class Fn>
void EachPlayer(Fn &&block, bool draw, const std::function<bool(PlayerNo)> *only = nullptr, bool world = true) {
    if (!draw && world) {
        BeginWorldStep();
    }
    if (!g_check.configured) {
        g_check.configured = true;
        const char *check = std::getenv("DC2_SWAP_CHECK");
        g_check.on = check != nullptr && std::strcmp(check, "1") == 0;
    }
    if (g_passing.in_pass) { // inside a pass: once, for its player, whose actor is in already
        const std::optional<PlayerNo> player = g_passing.player;
        if (!player || only == nullptr || (*only)(*player)) {
            block(player);
        }
        return;
    }
    if (!draw && Resident() && !ResidentHolds()) { // the resident changed with no hand-over (DC1's ROLES FAIL)
        ++g_stats.roles_faults;
    }
    if (!ResidentHolds()) {
        Run(block, std::optional<PlayerNo>());
        return;
    }
    if (!draw) {
        BuildPadImages();
        if (g_check.on && ++g_check.step_passes % kPureEvery == 0) {
            for (PlayerNo player : AllPlayers()) {
                if (InPlace(player)) {
                    ++g_stats.pure;
                    g_stats.pure_faults += swap::PureRoundTrip(player) ? 0 : 1;
                }
            }
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (!InPlace(player) || (only != nullptr && !(*only)(player))) {
            continue;
        }
        if (IsResident(player)) {
            swap::Hold(player, draw);
            if (!draw) {
                PrimsEnter(player);
            }
            Run(block, std::optional<PlayerNo>(player), draw);
            if (!draw) {
                PrimsLeave(player);
            }
            swap::Keep(player, draw);
            if (!draw) {
                PadAfterHolderPass();
            }
            continue;
        }
        const bool                 check = g_check.on && !draw;
        const int                  fields = swap::FieldCount();
        std::vector<unsigned char> before;
        if (check) {
            before = swap::Snapshot();
        }
        swap::Enter(player, draw);
        if (!draw) {
            PrimsEnter(player);
        }
        Run(block, std::optional<PlayerNo>(player), draw);
        if (!draw) {
            PrimsLeave(player);
        }
        swap::Leave(player, draw);
        ++g_stats.swaps;
        if (check && fields == swap::FieldCount()) { // (a field the pass itself registered is not in `before`)
            ++g_stats.checks;
            const std::vector<unsigned char> after = swap::Snapshot();
            if (after != before && ++g_stats.faults == 1) {
                g_stats.first_fault = swap::FirstDifferent(before, after);
            }
        }
    }
}

// An own event's script hides its player's body for its own close-up (a floor's chest, its clown, its mimic; the camp's talk; a Spheda shot that is
// in): set_character_active(0, 0), the "takes part" bit of the scene's first slot. The game has one screen and one player, so it is a rule of that
// screen alone: every other copy draws the player where they stand. The bit is the player's own (a line of the swap set) and stays as the script set it.
constexpr int kBody = 0; // the player's body in the scene (dng_main.cpp CheckDrawChara(0); editctrl.cpp)

bool HidByOwnEvent(PlayerNo player) {
    const CScene *const scene = PlaceScene();
    return scene != nullptr && EventStands(player) &&
           (scene->chara[kBody].status & (SCENE_DATA_ASSIGNED | SCENE_DATA_ACTIVE)) == SCENE_DATA_ASSIGNED;
}

// The block with that body taking part, where its own event hid it.
template <class Fn> void WithBodyIn(bool hid, Fn &&block) {
    if (!hid) {
        block();
        return;
    }
    CScene &scene = *PlaceScene();
    scene.SetActive(SCENE_DATA_CHARA, kBody);
    block();
    scene.ResetActive(SCENE_DATA_CHARA, kBody);
}

// A draw of the player's body, on a copy whose screen its event is or is not.
template <class Fn> void DrawBody(std::optional<PlayerNo> player, Fn &&draw) {
    if (player && (g_view_pass.left_out[player->row()] || AsideInScene(*player))) {
        return;
    }
    WithBodyIn(player && HidByOwnEvent(*player) && !EventOnScreen(*player), draw);
}

} // namespace

// The pass's line of the record registry: no pass runs for the player (a leave is between passes).
void ResetPassing(PlayerNo player) {
    if (g_passing.player == player) {
        g_passing = Passing{};
    }
}

// (A view pass is a draw's and ends inside it: none runs when the step resets a player's records, so the step writes the
// record whole and reads nothing of a copy's own.)
void ResetViewPass(PlayerNo) {
    g_view_pass.guard = std::nullopt;
    g_view_pass.player = std::nullopt;
    g_view_pass.out = false;
    g_view_pass.exchanged = false;
}

SwapStats GetSwapStats() {
    SwapStats stats = g_stats;
    stats.unlisted = swap::Unlisted();
    stats.fields = swap::FieldCount();
    return stats;
}

void EachMemberPass(const std::function<void(std::optional<PlayerNo>)> &block, const std::function<bool(PlayerNo)> &only, bool world_step) {
    EachPlayer(block, false, &only, world_step);
}

void EachMemberDraw(const std::function<void(std::optional<PlayerNo>)> &block, const std::function<bool(PlayerNo)> &only) {
    if (!g_view_pass.player || g_view_pass.out) {
        EachPlayer(block, true, &only);
        return;
    }
    // (a builder's screen is drawn whole in its view pass, CoopSeamTownEditDraw: an exchange inside that one would lose what it kept)
    for (PlayerNo player : AllPlayers()) {
        if (!InPlace(player) || !only(player)) {
            continue;
        }
        if (player == g_view_pass.player) {
            block(player);
        } else {
            BesideViewPass(player, block);
        }
    }
}

bool BeginOwnPass(PlayerNo player) {
    if (g_passing.in_pass || !ResidentHolds() || !InPlace(player)) {
        return false;
    }
    BuildPadImages();
    if (IsResident(player)) {
        swap::Hold(player, false);
    } else {
        swap::Enter(player, false);
    }
    PrimsEnter(player);
    if (g_pass_statics.in != nullptr) {
        g_pass_statics.in(player);
    }
    g_passing = Passing{true, player, AskedNow()};
    EventPassIn(player);
    fisher::PassIn(player);
    NearEnter(player);
    EffectsEnter(player);
    return true;
}

void EndOwnPass() {
    if (!g_passing.in_pass || !g_passing.player) {
        return;
    }
    const PlayerNo player = *g_passing.player;
    const Asked    asked = g_passing.asked;
    EffectsLeave(player);
    NearLeave();
    fisher::PassOut(player);
    EventPassOut(player);
    if (g_pass_statics.out != nullptr) {
        g_pass_statics.out(player);
    }
    PrimsLeave(player);
    if (IsResident(player)) {
        swap::Keep(player, false);
        PadAfterHolderPass();
    } else {
        swap::Leave(player, false);
    }
    g_passing = Passing{};
    NoteAsked(player, asked); // what the pass asked (a menu's close that starts fishing) is the player's
}

namespace {

// The texture blocks of the players' bodies that stand here.
std::vector<int> BodyBlocks() {
    std::vector<int> bodies;
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<MenuStorage> storage = BodyStorage(player)) {
            bodies.push_back(storage->texb);
        }
    }
    return bodies;
}

} // namespace

void BeginOwnTextures() {
    state::OwnTexturesIn(BodyBlocks());
}

void EndOwnTextures() {
    state::OwnTexturesOut(BodyBlocks());
}

void SetPassStatics(PassStatics exchange) {
    g_pass_statics = exchange;
}

void CameraBehind(PlayerNo player, const float *pos, float yaw) {
    if (g_pass_statics.behind != nullptr) {
        g_pass_statics.behind(player, pos, yaw);
    }
}

bool MemberViewEnter(PlayerNo player) {
    if (g_passing.in_pass || g_view_pass.player || !ResidentHolds() || !InPlace(player)) {
        return false; // (the plain game's own, or a pass runs already)
    }
    g_view_pass.exchanged = !swap::Holds(player); // (the globals hold the resident already)
    if (g_view_pass.exchanged) {
        swap::EnterView(player);
    }
    g_view_pass.player = player;
    g_view_pass.guard.emplace();
    fisher::ViewIn(player);
    NearEnter(player); // (the lock-on's mark, the life gauges, the map's monsters: by how near they are to it)
    return true;
}

void MemberViewLeave(PlayerNo player) {
    NearLeave();
    fisher::ViewOut();
    g_view_pass.guard.reset(); // the values back as the pass found them, before they go to the player's copy
    if (g_view_pass.exchanged) {
        swap::Leave(player, false);
    }
    g_view_pass.player.reset();
    g_view_pass.exchanged = false;
}

std::optional<PlayerNo> ViewPassPlayer() {
    return g_view_pass.player;
}

bool BesideViewPass(PlayerNo player, const std::function<void(PlayerNo)> &block) {
    if (g_passing.in_pass || player == g_view_pass.player || !ResidentHolds() || !InPlace(player)) {
        return false;
    }
    // (the outer pass's member out, its values as they are now: its own guard judges them when it ends)
    const std::optional<PlayerNo> outer = g_view_pass.exchanged && !g_view_pass.out ? g_view_pass.player : std::nullopt;
    if (outer) {
        swap::Leave(*outer, false);
    }
    const bool exchanged = !swap::Holds(player);
    if (exchanged) {
        swap::EnterView(player);
    }
    {
        const ViewWrites guard;
        fisher::With(player, [&] { block(player); });
    }
    if (exchanged) {
        swap::Leave(player, false);
    }
    if (outer) {
        swap::EnterView(*outer);
    }
    return true;
}

void BodiesInView(const bool (&shown)[kMaxPlayers], const std::function<void()> &draw) {
    if (g_passing.in_pass || !g_view_pass.player || !ResidentHolds()) {
        return;
    }
    // (the member out, its values as they are now, as BesideViewPass: its own guard judges them when it ends)
    const std::optional<PlayerNo> outer = g_view_pass.exchanged ? g_view_pass.player : std::nullopt;
    if (outer) {
        swap::Leave(*outer, false);
    }
    for (const PlayerNo player : AllPlayers()) {
        g_view_pass.left_out[player.row()] = !shown[player.row()];
    }
    fisher::ViewOut(); // (a walker's screen draws the bodies with nobody's fishing in)
    g_view_pass.out = true;
    draw();
    g_view_pass.out = false;
    fisher::ViewIn(*g_view_pass.player);
    std::ranges::fill(g_view_pass.left_out, false);
    if (outer) {
        swap::EnterView(*outer);
    }
}

ViewWrites::ViewWrites() : fields_(swap::ValueFieldCount()), before_(swap::ValueSnapshot()) {
    swap::OwnViewBegins();
}

ViewWrites::~ViewWrites() {
    swap::OwnViewEnds();
    ++g_view_guard.runs;
    const char *first = swap::PutValues(before_);
    if (*first || fields_ != swap::ValueFieldCount()) {
        if (++g_view_guard.faults == 1) {
            g_view_guard.first = *first ? first : "a field registered inside the guard";
        }
    }
}

ViewGuardStats GetViewGuardStats() {
    return g_view_guard;
}

bool InPass() {
    return g_passing.in_pass;
}

std::optional<PlayerNo> PassingPlayer() {
    return g_passing.player;
}

// A swap field's value as the player holds it now (swap::ValueAt; nothing: unbound).
template <class T> std::optional<T> HeldValue(PlayerNo player, const T &global) {
    const unsigned char *at = swap::ValueAt(player, &global);
    if (at == nullptr) {
        return std::nullopt;
    }
    T                    value{};
    std::memcpy(&value, at, sizeof value);
    return value;
}

bool InEyeView(PlayerNo player) {
    if (CurrentPlace() == Place::kTown) {
        const auto mode = HeldValue(player, PortEditViewMode);
        return mode && *mode == EDIT_VIEW_MODE_EYE;
    }
    const auto eye_view = HeldValue(player, DngStatus.eye_view);
    return eye_view && *eye_view != 0;
}

std::optional<float> EyePitch(PlayerNo player) {
    if (!InEyeView(player)) {
        return std::nullopt;
    }
    return CurrentPlace() == Place::kTown ? HeldValue(player, PortEditEyeTilt) : HeldValue(player, viewAngleV__2);
}

CActionChara *PassBody() {
    return MainChara__2;
}

unsigned long WorldSteps() {
    return g_world_steps.steps;
}

unsigned long PlaceSteps() {
    return g_world_steps.steps - g_world_steps.place_at;
}

void StartPlaceSteps() {
    g_world_steps.place_at = g_world_steps.steps;
}

bool TickStepped() {
    return g_world_steps.stepped;
}

void TickRead() {
    g_world_steps.stepped = false;
}

} // namespace coop

using coop::EachPlayer;

void coop::ResetActorStatics() {
    g_statics = ActorStatics{};
}

int &CoopSeamWaterCnt() {
    int &count = coop::g_statics.water_cnt;
    if (coop::SessionOpen() && !coop::swap::Has(&count)) {
        coop::swap::Bind(&count, sizeof count, "water_cnt");
    }
    return count;
}

int &CoopSeamNpcHealCnt() {
    int &count = coop::g_statics.npc_heal_cnt;
    if (coop::SessionOpen() && !coop::swap::Has(&count)) {
        coop::swap::Bind(&count, sizeof count, "npc_heal_cnt");
    }
    return count;
}

void CoopSeamPlayerPass(void (*pass)(), int draw) {
    EachPlayer(
        [&](std::optional<coop::PlayerNo> player) {
            if (player && draw == 0) {
                coop::SafePass(*player, pass);
            } else if (draw != 0) {
                coop::DrawBody(player, pass);
            } else {
                pass();
            }
        },
        draw != 0);
}

// MainKeyCore's map reveal (the game's block, moved unchanged): the floor's map is revealed where each member stands.
void CoopSeamPlayerMapPass(void (*pass)()) {
    EachPlayer([&](std::optional<coop::PlayerNo>) { pass(); }, false);
}

void CoopSeamPlayerBodyPass(void (*pass)(float, float *), float power, float *wind) {
    if (coop::ResidentHolds()) {
        coop::entrance::Step(); // (who walks in on this floor, before the bodies' own step)
    }
    coop::scene_place::Step();
    coop::ship_battle::Step(); // (after it: a scene that fetched everyone to one deck)
    EachPlayer(
        [&](std::optional<coop::PlayerNo> player) {
            // (a chest's script stops the step of the body it hid; the others see that body, and it breathes. The same on every copy.)
            const bool stopped = player && coop::HidByOwnEvent(*player) && (BattleAreaScene->pause_flag & DNG_PAUSE_PLAYER_STEP) != 0;
            if (stopped) {
                BattleAreaScene->pause_flag &= ~DNG_PAUSE_PLAYER_STEP;
            }
            pass(power, wind);
            if (stopped) {
                BattleAreaScene->pause_flag |= DNG_PAUSE_PLAYER_STEP;
            }
        },
        false);
}

// DngStep, the monsters' check of the hits on them (the game's block, moved unchanged): once for each member, with that member
// in the globals (its hero's bonuses, its drain, its bag) and only its own prims able to hit a monster. With no member, once.
void CoopSeamMonsterDamagePass(void (*pass)()) {
    if (!coop::Resident()) {
        pass();
        return;
    }
    EachPlayer(
        [&](std::optional<coop::PlayerNo>) {
            coop::HideForeignPrims();
            pass();
            coop::ShowForeignPrims();
        },
        false);
}

void CoopSeamPlayerDraw(void (*draw)(mgCTextureManager *), mgCTextureManager *tex_man) {
    EachPlayer([&](std::optional<coop::PlayerNo> player) { coop::DrawBody(player, [&] { draw(tex_man); }); }, true);
}

// A body's texture animations step as its block is selected to draw it (mg_texture.cpp ReloadTexture): the town's draw selects the
// block its scene slot names (scenevillager.cpp DrawChara), the floor's a literal 16, the block of the game's own body. So here the
// floor's takes the slot's too: in a player's pass slot 0 is that player's body. Single player and the game's own body: the game's line.
void CoopSeamPlayerTextures(void (*draw)(mgCTextureManager *), mgCTextureManager *tex_man) {
    CScene *const scene = coop::ResidentPlayer() ? coop::PlaceScene() : nullptr;
    const int     own = scene != nullptr ? scene->GetCharaTexb(0) : 0;
    if (own <= 0 || own == coop::kDngGameTexb) {
        draw(tex_man);
        return;
    }
    tex_man->ReloadTexture(own, static_cast<sceVif1Packet *>(nullptr));
}

void CoopSeamPlayerShadow(void (*draw)(float (&)[4], float (&)[4], float (&)[4]), float (&dir)[4], float (&pos)[4], float (&normal)[4]) {
    EachPlayer([&](std::optional<coop::PlayerNo> player) { coop::DrawBody(player, [&] { draw(dir, pos, normal); }); }, true);
}

// The frame loop's hero-change effect (menuchr.cpp's PortStepQuickChangeEffect body, called by the game once a frame): once for
// each member, its body in slot 0 and its effect state in, so each change flashes and sparkles on its own player's body.
// The effect is a rule of the world's step, not a picture only: its frames gate the next quick change (ChangeSetUnit, and the
// town's pad read: PortQuickChangeCoolingDown), its values are lines of the swap set (summed), and its stars draw the world's
// numbers (fRand). So it steps when the world steps, on every copy alike: in each frame the world stepped in, and in no other.
// The game ties it to its one menu instead (no step while MenuPosData is set; one step a loop frame), which is the world's
// rhythm when a menu holds the world. Beside a member's own menu the world goes on, at its own pace among the menu's frames
// (view\menu.cpp), so in a place with members the step asks the world's frame and is handed no menu, as the world's frame
// beside a menu is handed the world's mode.
void CoopSeamQuickChangeEffect(void (*step)()) {
    if (!coop::ResidentPlayer()) { // (no member: the plain game)
        EachPlayer([&](std::optional<coop::PlayerNo>) { step(); }, false, nullptr, false);
        return;
    }
    if (!coop::WorldSteppedSince(coop::g_world_steps.effect_at)) {
        return; // a frame of a menu's own pace: the world has not stepped since
    }
    CMenuPosDataManage *const menu = MenuPosData;
    MenuPosData = nullptr;
    EachPlayer([&](std::optional<coop::PlayerNo>) { step(); }, false, nullptr, false);
    MenuPosData = menu;
}

// The kept target's give-back (quick_loadout.cpp KeptTargetBack, the frame loop's after the pad read): a rule of the world's
// step (it writes the member's body's lock-on and its own kept target, lines of the swap set), so it runs in each member's
// pass once for each world step, on every copy alike, and is no step itself: a step pass there, after the read, counted a
// step each frame, so beside a member's own menu every pad read began a tick and the world's steps were counted by this
// copy's frames (s8-menu-pace-red).
void CoopSeamFrameStepPass(void (*pass)()) {
    if (!coop::ResidentPlayer()) { // no member: the plain game, once a frame
        EachPlayer([&](std::optional<coop::PlayerNo>) { pass(); }, false, nullptr, false);
        return;
    }
    if (!coop::WorldSteppedSince(coop::g_world_steps.frame_pass_at)) {
        return; // a frame of a menu's own pace: the world has not stepped since
    }
    EachPlayer([&](std::optional<coop::PlayerNo>) { pass(); }, false, nullptr, false);
}

void CoopSeamTownCharaPass(void (*pass)(CScene *, CPadControl *), CScene *scene, CPadControl *pad) {
    EachPlayer(
        [&](std::optional<coop::PlayerNo> player) {
            coop::PressAlone(player, *scene, [&] {
                const bool asked = scene->event_run != 0;
                pass(scene, pad);
                if (player && !asked && (coop::BeginBox(*player) || coop::BeginSpot(*player))) {
                    coop::TalkBegins(*player);
                } else if (!asked) {
                    coop::TalkAsked(player); // (a press at a save point: editctrl.cpp CheckMapEvent)
                }
            });
        },
        false);
}

void CoopSeamTownScenePass(void (*pass)(CScene *), CScene *scene, int draw) {
    if (draw == 0) {
        coop::scene_place::Step();
    }
    EachPlayer(
        [&](std::optional<coop::PlayerNo> player) {
            if (draw != 0) {
                coop::DrawBody(player, [&] { pass(scene); });
            } else {
                coop::WithBodyIn(player && coop::HidByOwnEvent(*player), [&] { pass(scene); }); // (the town steps no body that takes no part)
            }
        },
        draw != 0);
}

// A draw for each player here from inside the HUD's draw, where the globals hold the player this copy draws (view hud.cpp): that one as it is, each
// other beside it. (Never EachPlayer: a second exchange inside the view's loses what the first kept, and the step goes on with another's body.)
static void EachBesideView(const std::function<void(coop::PlayerNo)> &draw) {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (coop::AsideInScene(player)) {
            continue;
        }
        if (player == coop::ViewPassPlayer()) {
            draw(player);
        } else {
            coop::BesideViewPass(player, draw);
        }
    }
}

// DngHudDraw, the "!" of who stands at something to press (the game's draw of its one mark): over each player's own head, on every screen (DC1
// coop_interact_marks.ipp CoopDrawBodyMarks), asked by that player's own check. place: the game's own lines that put it over "the player".
void CoopSeamFloorMarks(void (*place)(), void (*draw)()) {
    if (coop::PlainGame()) { // (placed by the step, as ever)
        draw();
        return;
    }
    EachBesideView([&](coop::PlayerNo) {
        place();
        draw();
    });
}

// DngHudDraw, the marks of the scene's own slots (a fisher's "!" at a bite is its slot's): the game's routine for the scene with the player this
// copy draws, then for each other's body, the scene's slots drawn already left out.
void CoopSeamFloorSlotMarks(void (*draw)()) {
    draw();
    if (coop::PlainGame()) {
        return;
    }
    EachBesideView([&](coop::PlayerNo player) {
        if (player == coop::ViewPassPlayer()) {
            return;
        }
        CScene          &scene = *DngMainScene;
        std::vector<int> drawn;
        for (int slot = 0; slot < SCENE_CHARA_SLOT_NUM; ++slot) {
            if (slot != scene.player_chara && (scene.chara[slot].status & SCENE_CHARA_EXCLAMATION) != 0) {
                drawn.push_back(slot);
                scene.chara[slot].status &= ~SCENE_CHARA_EXCLAMATION;
            }
        }
        draw();
        for (const int slot : drawn) {
            scene.chara[slot].status |= SCENE_CHARA_EXCLAMATION;
        }
    });
}

// EditLoop's walk, before it asks whether a sub game runs: the step's asks are run first, so a fishing that a menu's close asked for
// has its first tick in the frame that starts it, as it has in single player. In the first pass, after that question, they were a
// frame late for it.
void CoopSeamTownStep() {
    if (coop::ResidentHolds() && !coop::InPass()) {
        coop::ArrivalStep(); // (never while an event has the town: the first step here after the arrival's is its end)
    }
    coop::BeginWorldStep();
}
