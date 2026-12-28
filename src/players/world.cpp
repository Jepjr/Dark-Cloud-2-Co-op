// world.cpp: the floor's things that name a player (plan.md stage 6 tasks 6-7; design-principles A3, A5). Jep, 2026-12-08.
// Monsters, hits and pickups name "the player" by scene slot 0, by collision owner 0 and by the globals: here each names the
// player it means. A monster's target is the alias slot of the player the one rule chooses (target_rule.hpp); a member's prims
// and hit bits are its own around its pass (world.hpp); a pickup's game block runs with its taker in the globals. Every rule
// that runs is the game's own routine; with no member in the place (single player) nothing here changes anything.
#include "coop/players/world.hpp"

#include <array>
#include <cstdlib>
#include <cstring>
#include <string>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/finds.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/target_rule.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

// SHARED, lifetime: floor. Who takes each pickup of the floor (the game's PullItem table, by its index): set when the item
// starts to be collected by the member its block ran as, nobody again once the item is free or lies uncollected. The taker
// travels with the pickup (A5) and is used up when it is given. The same on every copy: set by the step from SHARED rows.
struct Takers {
    std::optional<PlayerNo> of[DNG_PULL_ITEM_NUM];
};
Takers g_takers;

// The checksum's per-player part "takes" (state\checksum.hpp): the pickups the player is the taker of, by the game's index.
void TakesPart(PlayerNo player, state::Fields &fields) {
    for (int index = 0; index < DNG_PULL_ITEM_NUM; ++index) {
        if (g_takers.of[index] == player) {
            fields.Field("pickup", &index, sizeof index);
        }
    }
}

// PER_ACTOR, lifetime: tick. The monster-target bits taken off the other members' prims for one member's monster-damage pass
// (HideForeignPrims), put back at its end: empty between passes.
struct HiddenPrims {
    bool  hidden[COLPRIM_MAX]{};
    u_int target[COLPRIM_MAX]{};
};
HiddenPrims g_hidden;

// The player's battle view (hit points, status) where the player's bytes of it are now (swap::ValueAt: the globals' while they
// hold its values, the kept bytes for the holder while another player's copy is in, as in a copy's view pass of another
// player, else its copy), for the game's own readers of it, which only read (nullptr: not bound).
CBattleCharaInfo *BattleViewOf(PlayerNo player) {
    return reinterpret_cast<CBattleCharaInfo *>(const_cast<unsigned char *>(swap::ValueAt(player, &BattleParamater)));
}

// A5, one function: whether a monster may go after the player. A member of the place whose body stands (hit points above 0:
// a player lying down is nobody's target, DC1 coop-downmenu). A player in a presentation of its own (DC1's chest opener) joins
// this function when the game has one per player.
bool CanBeGoneAfter(PlayerNo player) {
    if (BodyOf(player) == nullptr || FloorRow(player).broken != 0 || HeroSafe(player)) { // (a broken-down form: its hero may have life left)
        return false;
    }
    CBattleCharaInfo *view = BattleViewOf(player);
    return view != nullptr && view->GetNowHp_i() > 0;
}

float Distance(CCharacter2 *body, float *from) {
    sceVu0FVECTOR at;
    body->GetPosition(at);
    return mgDistVector(at, from);
}

// The member nearest a point, or nothing with no member.
std::optional<PlayerNo> NearestMember(float *point) {
    std::optional<PlayerNo> nearest;
    float                   best = 0.0f;
    for (PlayerNo player : AllPlayers()) {
        CActionChara *body = BodyOf(player);
        if (body == nullptr) {
            continue;
        }
        const float distance = Distance(body, point);
        if (!nearest || distance < best) {
            nearest = player;
            best = distance;
        }
    }
    return nearest;
}

// The game's block with the player in the game's globals: as they are for the player whose values they hold now, else
// exchanged in and out (the swap set's own exchange).
template <class Fn> void RunAs(PlayerNo player, Fn &&block) {
    if (swap::Live(player)) {
        block();
        return;
    }
    swap::Enter(player, false);
    block();
    swap::Leave(player, false);
}

bool OnFloor() {
    return CurrentPlace() == Place::kDungeon && Resident().has_value();
}

} // namespace

void PrimsEnter(PlayerNo player) {
    const std::optional<BodySlot> alias = AliasOf(player);
    if (!alias) {
        return;
    }
    const auto bit = static_cast<std::size_t>(alias->slot());
    for (CColPrim &prim : ColPrimMan.prim) {
        if (prim.active && prim.owner == alias->slot()) {
            prim.owner = 0;
        }
        prim.hit_characters.set(0, prim.hit_characters.test(bit));
    }
}

void PrimsLeave(PlayerNo player) {
    const std::optional<BodySlot> alias = AliasOf(player);
    if (!alias) {
        return;
    }
    const auto bit = static_cast<std::size_t>(alias->slot());
    for (CColPrim &prim : ColPrimMan.prim) {
        if (prim.active && prim.owner == 0) {
            prim.owner = alias->slot();
        }
        prim.hit_characters.set(bit, prim.hit_characters.test(0));
        prim.hit_characters.reset(0);
    }
}

void HideForeignPrims() {
    for (int i = 0; i < COLPRIM_MAX; ++i) {
        CColPrim &prim = ColPrimMan.prim[i];
        g_hidden.hidden[i] = prim.active && PlayerAtSlot(prim.owner).has_value();
        if (g_hidden.hidden[i]) {
            g_hidden.target[i] = prim.target;
            prim.target &= ~static_cast<u_int>(DAMAGE_TARGET_MONSTER);
        }
    }
}

void ShowForeignPrims() {
    for (int i = 0; i < COLPRIM_MAX; ++i) {
        if (g_hidden.hidden[i]) {
            ColPrimMan.prim[i].target = g_hidden.target[i];
            g_hidden.hidden[i] = false;
        }
    }
}

// The takers' and the hidden prims' lines of the record registry.
void ResetTakes(PlayerNo player) {
    for (std::optional<PlayerNo> &taker : g_takers.of) {
        if (taker == player) {
            taker.reset(); // (the pickup is nobody's again: its next block picks its taker)
        }
    }
}
void ResetHiddenPrims(PlayerNo) {
    g_hidden = HiddenPrims{}; // (empty between passes, and a leave is between passes)
}

void WorldStart() {
    state::AddPlayerPart("takes", TakesPart);
}

std::optional<PlayerVitals> VitalsOf(PlayerNo player) {
    CBattleCharaInfo *view = InPlace(player) ? BattleViewOf(player) : nullptr;
    const std::optional<PlayerBag> bag = BagOf(player, 0);
    if (view == nullptr || !bag) {
        return std::nullopt;
    }
    PlayerVitals vitals;
    vitals.hp = view->GetNowHp_i();
    vitals.hp_max = view->GetMaxHp_i();
    vitals.money = bag->gilda;
    return vitals;
}

namespace {

// Whether a frame lies in the tree under root (a followed frame's parent is not its tree's).
bool InTree(const mgCFrame *frame, const mgCFrame *root) {
    for (int steps = 0; frame != nullptr && steps < 512; ++steps) {
        if (frame == root) {
            return true;
        }
        if (frame->reference != 0) {
            return false;
        }
        frame = frame->parent;
    }
    return false;
}

bool BodyTreeSay(const char *when, const std::string &who, CCharacter2 *body, bool each) {
    const mgCFrame *root = body->GetFrame();
    int             frames = 0, out = 0, sets = 0, unposed = 0;
    std::string     fields;
    const auto      look = [&](const mgCFrame *frame, const char *name, int i) {
        if (frame == nullptr) {
            return;
        }
        frames++;
        if (!InTree(frame, root)) {
            out++;
            fields += (fields.empty() ? "" : ",") + std::string(name) + std::to_string(i);
        }
    };
    for (int i = 0; i < CHARA_ENTRY_FRAME_MAX; ++i) {
        look(body->entry_frame[i], "entry_frame", i);
    }
    for (int i = 0; i < CHARA_ENTRY_OBJECT_MAX; ++i) {
        look(body->entry_object[i].frame, "entry_object", i);
    }
    for (int i = 0; i < body->deform_frame_num && i < CHARA_DEFORM_FRAME_MAX; ++i) {
        look(body->deform_frame[i], "deform_frame", i);
    }
    unsigned stamp = 0;
    for (tagMOTION_TYPE &motion : body->motion) {
        if (motion.motion_list == nullptr) {
            continue;
        }
        sets++;
        std::memcpy(&stamp, motion.motion_list->unk_1C, sizeof stamp);
        unposed += character_motion::Actions(motion).empty() ? 1 : 0;
    }
    const bool wrong = root == nullptr || out > 0 || unposed > 0;
    if (each || wrong) {
        LogLine("players: body tree %s %s model=%d frames=%d out=%d%s%s sets=%d unposed=%d stamp=%u", when, who.c_str(), root != nullptr ? 1 : 0, frames,
                out, fields.empty() ? "" : " outside=", fields.c_str(), sets, unposed, stamp);
    }
    return wrong;
}

} // namespace

int BodyTreesSay(const char *when, bool each) {
    const char *rows = std::getenv("DC2_ROW_POSES"); // (a row's probe: every body's line)
    each = each || (rows != nullptr && std::strcmp(rows, "1") == 0);
    int bodies = 0, wrong = 0;
    for (PlayerNo player : AllPlayers()) {
        if (CActionChara *body = BodyOf(player); body != nullptr) {
            bodies++;
            wrong += BodyTreeSay(when, "p" + std::to_string(player.number()), body, each) ? 1 : 0;
        }
    }
    for (int i = 0; ActiveMonster != nullptr && i < MONSTER_ACTIVE_MAX; ++i) {
        if (CActiveMonster *monster = ActiveMonster->GetActiveMonster(i); monster != nullptr && monster->state != ACTIVE_MONSTER_NONE) {
            bodies++;
            wrong += BodyTreeSay(when, "m" + std::to_string(i), monster, each) ? 1 : 0;
        }
    }
    LogLine("players: body trees %s: %d bodies, %d with a pointer outside their model or a motion set no pose finds", when, bodies, wrong);
    return wrong;
}

} // namespace coop

using namespace coop;

// CMonsterMan::ThinkHost, for each live monster before it reads its target: the one place a monster's target is chosen.
void CoopSeamMonsterTarget(CActiveMonster *monster) {
    if (!OnFloor() || monster->target_no == -1) { // single player, or a monster the game gave no target
        return;
    }
    sceVu0FVECTOR at;
    monster->GetPosition(at);
    std::array<TargetCandidate, kMaxPlayers> players{};
    for (PlayerNo player : AllPlayers()) {
        TargetCandidate &one = players[static_cast<std::size_t>(player.row())];
        one.can = CanBeGoneAfter(player);
        one.distance = one.can ? Distance(BodyOf(player), at) : 0.0f;
    }
    const std::optional<PlayerNo> held = PlayerAtSlot(monster->target_no);
    std::optional<PlayerNo>       chosen = ChooseTarget(players, held);
    if (SwitchOn(TestSwitch::kTargetFirst)) { // the twin target-first: every monster goes after the place's resident
        chosen = ResidentPlayer();
    }
    if (!chosen) { // nobody can be gone after: the one it holds stays (the game's death runs), else the place's resident
        chosen = held ? held : ResidentPlayer();
    }
    const std::optional<BodySlot> alias = AliasOf(*chosen);
    CActionChara                 *body = BodyOf(*chosen);
    if (!alias || body == nullptr) {
        return;
    }
    monster->target_no = static_cast<s16>(alias->slot());
    // The game's navigation map is flooded from one player's cell (DngStep) and a monster off it sleeps (ThinkHost): for this
    // monster it is its target's, by the game's own flood at the game's own depth.
    sceVu0FVECTOR target_at;
    body->GetPosition(target_at);
    AutoMapGen.UpdateNaviMap(target_at, AutoMapGen.navi_depth);
}

// CMonsterMan::CollisionCheck, where it takes scene slot 0 as the body a monster is pushed off: the member nearest the monster.
void CoopSeamMonsterPushBody(CActiveMonster *monster, CActiveMonster **body) {
    if (!OnFloor()) {
        return;
    }
    sceVu0FVECTOR at;
    monster->GetPosition(at);
    if (const std::optional<PlayerNo> nearest = NearestMember(at)) {
        *body = static_cast<CActiveMonster *>(static_cast<CCharacter2 *>(BodyOf(*nearest)));
    }
}

// DngStep, a pickup's step and take (the game's block, moved unchanged): once a tick, as the pickup's taker; one nobody has
// taken runs as the member nearest it (the one the game's own range test can pass for), who becomes its taker when the block
// starts collecting it.
void CoopSeamPickupPass(void (*pass)(int, float *), int index, float *player_at) {
    if (!OnFloor() || index < 0 || index >= DNG_PULL_ITEM_NUM) {
        pass(index, player_at);
        return;
    }
    CPullItem               &item = PullItem[index];
    std::optional<PlayerNo> &taker = g_takers.of[index];
    if (item.state == PULL_ITEM_STATE_FREE) {
        taker.reset();
        pass(index, player_at);
        return;
    }
    if (taker && BodyOf(*taker) == nullptr) { // its taker left the place: the pickup is nobody's again
        taker.reset();
    }
    std::optional<PlayerNo> runner = taker ? taker : NearestMember(item.pos);
    if (SwitchOn(TestSwitch::kTakerResident)) { // the twin taker-resident: every pickup is the place's resident's
        runner = ResidentPlayer();
    }
    if (!runner) {
        pass(index, player_at);
        return;
    }
    sceVu0FVECTOR at;
    BodyOf(*runner)->GetPosition(at);
    const int was = item.state;
    const int item_no = item.item_no;
    RunAs(*runner, [&] { pass(index, at); });
    // (the block gave it: an item put in the bag frees its pickup, a floor's key stands got; one with no place lands again)
    const bool given = was == PULL_ITEM_STATE_COLLECT && ((item.type == PULL_ITEM_ITEM || item.type == PULL_ITEM_ITEM2) ? item.state == PULL_ITEM_STATE_FREE
                                                                                                                         : item.type == PULL_ITEM_GATE_KEY && item.state == PULL_ITEM_STATE_GOT);
    if (given) {
        finds::Found(*runner, item_no); // (s9-notices-apart: one the others hear of is said to those apart)
    }
    const bool collecting = item.state == PULL_ITEM_STATE_COLLECT || item.state == PULL_ITEM_STATE_GOT;
    taker = collecting ? runner : std::nullopt;
}

// The finds the others hear of (finds.hpp; s9-notices-apart), here with the pickups that make most of them.
namespace coop::finds {
namespace {

// SHARED, lifetime: floor. What each player found since the last look: the same on every copy of the group (set by the frame's play
// alone), emptied by the look that takes it (sync-world Changes, from link CoopSeamFramePads after the game's loop). Begun anew by
// nothing in the frame: neither the tick (it begins at the pad read, pads.cpp CoopSeamPadRead, before the play) nor the world's step
// (dng_main.cpp's event mode runs RunMainEvent, where a chest's script gives its item, before DngStep's passes).
struct FoundSinceLook {
    Finds of[kMaxPlayers];
};
FoundSinceLook g_found;

} // namespace

// DC1's table (coop_message.cpp AudienceOfKind, Jep's 11-18 calls), by DC2's kinds (gamedata.hpp ITEM_DATA_*): a weapon (DC1 Weapon) and a
// story item (DC1 KeyItem, StoryItem) every player's, but one spent in numbers; a floor's own key (DC1 FloorItem: the map, the crystal, the keys; DC2's floors have
// only their keys) its floor's; the rest its finder's. DC2 has no Atla.
Audience AudienceOf(int item_no) {
    if (item_no <= 0) {
        return Audience::kFinder;
    }
    switch (GetItemDataType(item_no)) {
        case ITEM_DATA_MAX_MELEE:
        case ITEM_DATA_MAX_GUN:
        case ITEM_DATA_MONICA_MELEE:
        case ITEM_DATA_MONICA_MAGIC: return Audience::kEveryone;
        case ITEM_DATA_KEY_ITEM: { // (one the world has many of, the Treasure Chest Keys and the Crunchy Bread, is spent as a potion is: its finder's)
            const CDataCommon *common = GetCommonItemData(item_no);
            return common != nullptr && common->max_num > 1 ? Audience::kFinder : Audience::kEveryone;
        }
        case ITEM_DATA_DUNGEON_KEY: return Audience::kFloor;
        default: return Audience::kFinder;
    }
}

void Found(PlayerNo player, int item_no) {
    if (AudienceOf(item_no) == Audience::kFinder) {
        return;
    }
    if (SwitchOn(TestSwitch::kNoticeUnsent)) { // the twin notice-unsent: never said, as before
        coop::LogLine("players: player %d found item %d: not said (the twin notice-unsent)\n", player.number(), item_no);
        return;
    }
    Finds &finds = g_found.of[player.row()];
    if (finds.count < kFindsATick) {
        finds.items[finds.count++] = static_cast<std::int16_t>(item_no);
    }
}

Finds TakeFinds(PlayerNo player) {
    Finds taken = g_found.of[player.row()];
    g_found.of[player.row()] = {};
    return taken;
}

void ResetFinds(PlayerNo player) {
    g_found.of[player.row()] = {};
}

} // namespace coop::finds

// A script's gift (a chest's, a story's): the player whose bag the record holds takes it (in an event, its taker's, run with its globals).
// One that finds no place stands in the bag's overflow places all the same (userdata.cpp GetItem: GetOverItem), so it is a find too.
void CoopSeamScriptGift(int item_no, int count) {
    if (const std::optional<coop::PlayerNo> player = coop::BagInGame(); player && count > 0) {
        coop::finds::Found(*player, item_no);
    }
}
