// town.cpp: a badge in a town. It leaves a dungeon as itself and walks the town in its own body; to the town's scripts, which know Max and Monica
// alone, it answers with the number of the hero the game would have made of it. A scene that moves that hero's body gets that hero, and the badge is
// back when the town is the player's again. Jep, 2026-12-29.
#include <memory>
#include <optional>
#include <span>

#include "actionchara.hpp"
#include "charasetup.hpp"
#include "editctrl.hpp"
#include "mainloop.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "mods/monster-badges/badges_log.hpp"
#include "mods/monster-badges/hooks.hpp"
#include "platform/game_loop_state.hpp"
#include "scene.hpp"
#include "userdata.hpp"

namespace {

bool g_leaves_as_badge = false; // from before the game's own change at a dungeon's end to after it

// Where the town keeps the body that walks it (EditInit's own arguments of its load).
struct TownBody {
    mgCMemory *memory = nullptr;
    mgCMemory *stacks = nullptr;
    int        textures = 0;
};
TownBody g_body;

// The hero a scene put in a badge's place, and the body it was done to: another body that is that hero is somebody else's.
struct SceneHero {
    int                hero = 0;
    const CCharacter2 *body = nullptr;
};
std::optional<SceneHero> g_scene_hero;

bool InTown() {
    return PortLoopNo == LOOP_EDIT;
}

// Who the game makes of a badge at a dungeon's end: Monica, or Max while she is not in the party.
int HeroOf(CUserDataManager &user) {
    return (user.GetNowPartyMember() & (1 << USER_CHARA_MONICA)) != 0 ? USER_CHARA_MONICA : USER_CHARA_MAX;
}

bool Changed(CScene *scene) {
    return g_scene_hero && scene != nullptr && scene->GetCharacter(0) == g_scene_hero->body;
}

// The town's body made anew as that character, where it stands: the town's own load (editloop.cpp EditInit).
bool BecomeInTown(CScene &scene, CUserDataManager &user, int character) {
    constexpr std::size_t kReadQuadwords = 260000; // (a file at a time is read there)
    auto *const           body = static_cast<CActionChara *>(scene.GetCharacter(0));
    if (body == nullptr || g_body.memory == nullptr || body->texture_block != g_body.textures) { // (another body than the one the town loaded)
        return false;
    }
    sceVu0FVECTOR at;
    sceVu0FVECTOR turned;
    body->GetPosition(at);
    body->GetRotation(turned);
    const int                          shown = body->CCharacter2::GetShow();
    const std::unique_ptr<u_long128[]> read(new u_long128[kReadQuadwords]);
    dc2::character::PrepareUnitReload(scene);
    mgTexManager.DeleteBlock(g_body.textures);
    user.SetActiveChrNo(character);
    const bool loaded = SetupMainUnit(std::span<u8>(reinterpret_cast<u8 *>(read.get()), kReadQuadwords * sizeof(u_long128)), g_body.memory, g_body.stacks,
                                      g_body.textures, &scene, &user, character, 1) != 0;
    body->SetPosition(at);
    body->SetRotation(turned);
    body->Show(shown, 1);
    body->UpdatePosition();
    body->ResetDAPosition();
    badges::Log("mods: monster-badges: town: character %d walks here now (%s)", character, loaded ? "loaded" : "NOT loaded");
    return loaded;
}

} // namespace

// The game lets nobody become a monster in a town (userdata.cpp SetEnvUserDataMan): with badges that walk there it may be done there as on a floor.
void HookBadgesTownAllows(CUserDataManager *user) {
    user->EnableCharaChange(USER_CHARA_MONSTER);
}

// Before (1) and after (0) the game's own change of a badge into Monica.
void HookBadgesLeaveDungeon(CUserDataManager *user, int before) {
    if (before != 0) {
        g_leaves_as_badge = user->active_chr_no == USER_CHARA_MONSTER;
    } else if (g_leaves_as_badge) {
        g_leaves_as_badge = false;
        user->SetActiveChrNo(USER_CHARA_MONSTER);
    }
}

void HookBadgesTownBegins(mgCMemory *memory, mgCMemory *stacks, int textures) {
    g_body = {memory, stacks, textures};
    if (CUserDataManager *const user = GetUserDataMan(); user != nullptr) { // (a debug start gives Max more life by no fruit)
        HookBadgesGrow(user);
    }
}

// A town's scripts ask who is played: to let them through, for whose line is said, and for whose motions a scene takes.
// (The game's line after this reads who is played and nothing else.)
void HookBadgesTownHero(CUserDataManager **user) {
    static CUserDataManager hero;
    if (InTown() && (*user)->active_chr_no == USER_CHARA_MONSTER) {
        hero.active_chr_no = static_cast<decltype(hero.active_chr_no)>(HeroOf(**user));
        *user = &hero;
    }
}

// A scene is about to load a hero's motions into the body that is played: they fit no monster.
void HookBadgesSceneHero(CScene *scene, int chara_no) {
    CUserDataManager *const user = GetUserDataMan();
    if (chara_no != 0 || !InTown() || scene == nullptr || user == nullptr || user->active_chr_no != USER_CHARA_MONSTER) {
        return;
    }
    const int hero = HeroOf(*user);
    if (BecomeInTown(*scene, *user, hero)) {
        g_scene_hero = SceneHero{hero, scene->GetCharacter(0)};
    }
}

// The town is the player's: the scene is over. (A scene that made somebody else the one who plays has its way.)
void HookBadgesTownPlays(CScene *scene, CUserDataManager *user) {
    if (!Changed(scene) || user == nullptr) {
        return;
    }
    if (user->active_chr_no == g_scene_hero->hero && BecomeInTown(*scene, *user, USER_CHARA_MONSTER)) {
        EditControlStatusInit(scene);
    }
    g_scene_hero.reset();
}

// The scene led out of the town: the next place loads who plays.
void HookBadgesTownEnds(CScene *scene, CUserDataManager *user) {
    if (Changed(scene) && user != nullptr && user->active_chr_no == g_scene_hero->hero) {
        user->SetActiveChrNo(USER_CHARA_MONSTER);
    }
    g_scene_hero.reset();
}
