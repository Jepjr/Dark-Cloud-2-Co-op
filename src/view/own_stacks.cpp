// own_stacks.cpp: the memory a player's own menu loads into on a floor (view.hpp OwnStacksIn; s10-menu-stack). Jep, 2026-12-26. Nothing here draws.
// The game gives the item page (menusys.cpp MenuItemInitCore) and Monica's form picker (menuchr.cpp CheckLoadBGMonster) all that the floor's stack 4 leaves, the scene's
// stack 5, as it gives it to a fishing: with one player no two of them ever run at once. Beside a player's own menu a friend may fish there, so the page began the
// fishing's memory anew under it, on the menu's copy alone. An own menu has a stack 4 and a 5 of its own, in the scene while its part runs, as each player's own event has
// (players event_slot.cpp); the game's AssignStack hands the one on from the other as ever. DC1 gave its floor menu a block of its own (DCO-165, coop_fullmenu.cpp).
#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

constexpr int kFirst = 4;                                // the scene's stack that hands its rest on to the next
constexpr int kOwnQuadwords = 4 * 1024 * 1024 / 16;    // a menu's, as an own event's room (event_rooms.hpp)

struct OwnStacks {
    mgCMemory rest, page;
    bool      made = false;
    int       most = 0; // (quadwords of it used at once, for the log)
};
// LOCAL, lifetime: process. Each player's own menu's two stacks on this copy: its block mapped as its first menu on a floor opens, and kept.
std::array<OwnStacks, kMaxPlayers> g_own_stacks;

struct SceneStacks {
    int                      row = 0;
    CScene                  *scene = nullptr;
    std::array<mgCMemory *, 2> stacks{};
    int                      last = 0;
};
// LOCAL, lifetime: tick (a part begins and ends in one frame). The scene's own two while a part's are in, and its number of the last one handed on.
std::optional<SceneStacks> g_scene_stacks;

} // namespace

void OwnStacksIn(PlayerNo player) {
    CScene *const scene = GetMainScene();
    if (g_scene_stacks || scene == nullptr || GetNowLoopNo() != LOOP_DUNGEON || scene->stack[kFirst] == nullptr || scene->stack[kFirst + 1] == nullptr ||
        SwitchOn(TestSwitch::kMenuStackPlace)) {
        return;
    }
    OwnStacks &own = g_own_stacks[static_cast<std::size_t>(player.row())];
    if (!own.made) {
        own.rest.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&own.rest, kOwnQuadwords * sizeof(u_long128))), kOwnQuadwords);
        own.made = true;
    }
    g_scene_stacks = SceneStacks{player.row(), scene, {scene->stack[kFirst], scene->stack[kFirst + 1]}, scene->stack_no};
    scene->stack[kFirst] = &own.rest;
    scene->stack[kFirst + 1] = &own.page;
}

void OwnStacksOut() {
    if (!g_scene_stacks) {
        return;
    }
    const SceneStacks was = *std::exchange(g_scene_stacks, std::nullopt);
    was.scene->stack[kFirst] = was.stacks[0];
    was.scene->stack[kFirst + 1] = was.stacks[1];
    was.scene->stack_no = was.last;
    OwnStacks &own = g_own_stacks[static_cast<std::size_t>(was.row)];
    const bool body = own.page.stack != nullptr && MainCharaReadStack.stack == own.page.stack; // (the page's own name for it, where it reads a hero's body: menusys.cpp)
    if (const int used = std::max(own.page.stGetUsed(), body ? MainCharaReadStack.stGetUsed() : 0); used > own.most) {
        own.most = used;
        LogLine("view: player %d's own menu loads %d of %d quadwords on a floor", was.row + 1, used, kOwnQuadwords);
    }
}

} // namespace coop
