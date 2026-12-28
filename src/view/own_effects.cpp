// own_effects.cpp: a player's own effects on this copy (view.hpp BeginOwnEffects; plan.md a11; design-principles A3, B1, B2;
// DCO2-NEW-coop-s7-own-menu-acts). Jep, 2026-12-11. Nothing here draws but a left fade (DrawLeftFade).
// A floor's effect scripts are the world's: the game's one manager (dng_main.cpp's FxScriptMan) keeps them in one list, which
// the world's step steps (DngStep) and its draw draws, the step on the world's random stream. A player's own menu makes and
// steps effects in that same manager on the copy that draws the menu alone: the item page's recovery sparkle on the menu's hero
// (menusys.cpp CMenuItemInfo::SetItemEffect, after an item used) and the item page's own step of the list (its frame, inside
// MenuMainKey: the menu's random scope). Made in the world's list, the sparkle was stepped by every world step on that copy
// alone, from the world's stream: the copies parted (part random) at the frame after the use. And the item page's step stepped
// the world's effects a second time on that copy.
// So inside a part of the player's own the manager holds the player's own list in place of the world's: its running effects
// (the list's head and tail, the owner slots, the one made last) and the memory they are made in, a heap of this copy's own.
// The game's routines run as they are, on the list swapped in (game-routines-first). What a part makes and steps is the
// player's own on this copy: never summed, never stepped or drawn by the world, stepped by the menu's frames in the menu's
// random scope and drawn by its draw; the world's list waits outside the part, untouched. The effects' definitions (the bases)
// stay the world's: a part reads them. At the end of a part whose player's menu is not open the game's AllClearEffSpt ends what
// its list still runs (the plain game plays a sparkle's last frames on the field after the menu's close; here it ends with the
// menu: the ledger's). The twin menu-acts-own: no list swapped in, the menu's effects in the world's (as before).
// The screen's fade likewise (BeginOwnFade; DCO2-NEW-coop-s7-own-fade; DC1 DCO-223, DCO-174, coop.hpp's own screen black): the
// game has one, the scene's (MainScene.fade, which the menu reaches as MenuMainScene->fade), and the world's step reads it (the
// town's door events wait on its end, editevent.cpp; the quick change's request reads its cross-fade). A player's own menu
// fades its pages in and out on it (FadeInMenu, FadeOutMenu, the pages' SceneFade command, the open's and exit's fades) and
// its frames step it, on the copy that draws the menu alone: the world's fade parted there. Inside a part of the player's own
// the scene holds the player's own fade in place of the world's (begun as a copy of the world's, as the game's menu finds
// it); the menu's own frame steps and draws it after the menu, at the menu's pace (menu.cpp), and the world's waits outside,
// stepped by the world's frames alone. It ends with the menu (CloseMenu): what the close sets going for the world (a hero
// change's cross-fade) the world's own run of it shows. A part with no menu open drops it at its end, unless that part set it
// going: a seated player's fixed camera change cross-fades a fade of its own, begun clear (camera.cpp CoopSeamFixCameraFade;
// DCO2-NEW-coop-s7-own-camera-fade). That fade is left running outside a menu, the player's until it ends (DC1 DCO-223,
// coop_town.cpp g_fade_left_owner): stepped once a world frame beside the world's and drawn over the drawn player's screen
// after it (StepLeftFades, DrawLeftFade; the town's EditLoop); a menu opened while it runs takes it on. The capture texture
// stays the scene's.
// The twin fade-world: no fade swapped in, the menu's fades the world's (as before).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <utility>

#include "coop/core/switches.hpp"
#include "coop/players/player_table.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop {

namespace {

// A player's own heap for its effects: the size of the floor's own effect memory (dng_main.cpp: 40000 quadwords) is the
// world's for all its effects; a menu's are a few at a time.
constexpr int kHeapQuadwords = 8000;

// The manager's list: what a part swaps (CEffectScriptMan's slot, now, head, tail and work_memory).
struct EffectList {
    _EFF_SCRIPT *slot[EFF_SPT_OWNER_MAX][EFF_SPT_OWNER_SLOT_MAX]{};
    _EFF_SCRIPT *now = nullptr;
    _EFF_SCRIPT *head = nullptr;
    _EFF_SCRIPT *tail = nullptr;
    mgCMemory   *work_memory = nullptr;
};

void Exchange(CEffectScriptMan &manager, EffectList &list) {
    EffectList held;
    std::memcpy(held.slot, manager.slot, sizeof held.slot);
    held.now = manager.now;
    held.head = manager.head;
    held.tail = manager.tail;
    held.work_memory = manager.work_memory;
    std::memcpy(manager.slot, list.slot, sizeof manager.slot);
    manager.now = list.now;
    manager.head = list.head;
    manager.tail = list.tail;
    manager.work_memory = list.work_memory;
    list = held;
}

// A player's heap on this copy: its buffer binds the game's memory object once (mgCMemory::SetHeapMem maps a root of its own
// for it); a place's start or a leave marks it to be bound again, empty.
struct OwnHeap {
    std::unique_ptr<u_long128[]> buffer;
    mgCMemory                    memory;
    bool                         bound = false;
};
// LOCAL, lifetime: process. Each player's heap (OwnHeap above).
struct OwnHeaps {
    OwnHeap rows[kMaxPlayers];
};
OwnHeaps g_heaps;

// LOCAL, lifetime: floor (the world's manager is the floor's: a place's start drops what a list held, as the game's own
// Initialize drops the effects of a manager it resets). Each player's own list on this copy, while it waits outside its parts.
struct OwnEffects {
    EffectList rows[kMaxPlayers];
};
OwnEffects g_own_effects;

// LOCAL, lifetime: tick (a part begins and ends inside one frame). The part whose list is in the manager now.
struct EffectsPart {
    std::optional<PlayerNo> player;
    CEffectScriptMan       *manager = nullptr;
};
EffectsPart g_effects_part;

CEffectScriptMan *FloorManager() {
    return PortLoopNo == LOOP_DUNGEON && FxScriptMan != nullptr && FxScriptMan->work_memory != nullptr ? FxScriptMan : nullptr;
}

mgCMemory *HeapOf(PlayerNo player) {
    OwnHeap &heap = g_heaps.rows[player.row()];
    if (!heap.buffer) {
        heap.buffer = std::make_unique<u_long128[]>(kHeapQuadwords);
        std::snprintf(heap.memory.name, sizeof heap.memory.name, "own effects %d", player.number());
    }
    if (!heap.bound) {
        heap.memory.SetHeapMem(heap.buffer.get(), kHeapQuadwords);
        heap.bound = true;
    }
    return &heap.memory;
}

} // namespace

void BeginOwnEffects(PlayerNo player) {
    CEffectScriptMan *manager = FloorManager();
    if (g_effects_part.player || manager == nullptr || SwitchOn(TestSwitch::kMenuActsOwn)) {
        return;
    }
    EffectList &list = g_own_effects.rows[player.row()];
    if (list.work_memory == nullptr) {
        list = EffectList{};
        list.work_memory = HeapOf(player);
    }
    Exchange(*manager, list); // the player's list in; the world's waits in its place
    g_effects_part = EffectsPart{player, manager};
}

void EndOwnEffects() {
    if (!g_effects_part.player) {
        return;
    }
    const PlayerNo    player = *g_effects_part.player;
    CEffectScriptMan &manager = *g_effects_part.manager;
    if (!OwnRow(player).menu.open && manager.head != nullptr) {
        manager.AllClearEffSpt(); // the game's own end of a list's effects: its menu is shut
    }
    Exchange(manager, g_own_effects.rows[player.row()]); // the world's list back; the player's waits
    g_effects_part = EffectsPart{};
}

// The record registry's line for g_own_effects (start.cpp): at a place's start the world's manager is another (the game's
// Initialize dropped the effects of the old one), at a leave the player's effects go with it: its list is emptied and its heap
// bound again, empty, at its next part.
void ResetOwnEffects(PlayerNo player) {
    g_own_effects.rows[player.row()] = EffectList{};
    g_heaps.rows[player.row()].bound = false;
}

// The record registry's line for g_effects_part (start.cpp): a part begins and ends in one frame.
void ResetEffectsPart(PlayerNo player) {
    if (g_effects_part.player == player) {
        g_effects_part = EffectsPart{};
    }
}

namespace {

// LOCAL, lifetime: floor (a place's start ends every player's fade). Each player's own screen fade on this copy, while it
// waits outside its parts, and whether it runs (begun: taken from the world's at its first part since it ended).
struct OwnFades {
    CFadeInOut rows[kMaxPlayers];
    bool       begun[kMaxPlayers] = {};
    bool       left[kMaxPlayers] = {};  // running outside a menu, as a part with no menu open left it (StepLeftFades)
    int        moved[kMaxPlayers] = {}; // the parts since it began that faded or stepped it (a row reads it: SeeFades)
    int        drawn[kMaxPlayers] = {}; // the frames DrawLeftFade drew it on this copy's screen (a row reads it: SeeFades)
};
OwnFades g_own_fades;

// LOCAL, lifetime: tick (a part begins and ends inside one frame). The part whose fade is in the scene now.
struct FadePart {
    std::optional<PlayerNo> player;
    CScene                 *scene = nullptr;
    CFadeInOut              before; // the player's fade as the part took it in
};
FadePart g_fade_part;

} // namespace

OwnFadeSwap BeginOwnFade(PlayerNo player, OwnFadeFrom from) {
    CScene *scene = GetMainScene();
    if (g_fade_part.player || scene == nullptr || SwitchOn(TestSwitch::kFadeWorld)) {
        return OwnFadeSwap{}; // (a fade already in: an enclosing part's, which its own End puts back)
    }
    CFadeInOut &own = g_own_fades.rows[player.row()];
    if (!g_own_fades.begun[player.row()]) {
        // A menu begins on the screen as the world's fade leaves it, as the game's menu does (its fade-in ended); a camera's
        // cross-fade on a clear fade of its own, over the screen the world's shows.
        own = from == OwnFadeFrom::kWorld ? scene->fade : CFadeInOut{};
        g_own_fades.begun[player.row()] = true;
    }
    own.cross_texture = scene->fade.cross_texture; // (the scene's one capture texture, set at the place's start)
    std::swap(scene->fade, own);                   // the player's fade in; the world's waits in its place
    g_fade_part = FadePart{player, scene, scene->fade};
    return OwnFadeSwap{player};
}

void EndOwnFade(OwnFadeSwap swap) {
    if (!swap.player) {
        return; // its Begin swapped nothing: whatever is in is an enclosing part's
    }
    if (g_fade_part.player != swap.player) {
        coop::LogLine("own fade: REFUSED: the end of player %d's fade swap, and %s\n", swap.player->number(),
                      g_fade_part.player ? "another player's is in" : "no swap is in");
        return;
    }
    const PlayerNo player = *g_fade_part.player;
    std::swap(g_fade_part.scene->fade, g_own_fades.rows[player.row()]); // the world's fade back; the player's waits
    const CFadeInOut &own = g_own_fades.rows[player.row()], &before = g_fade_part.before;
    const bool        moved = own.mode != before.mode || own.alpha != before.alpha || own.end != before.end || own.speed != before.speed;
    if (moved) {
        ++g_own_fades.moved[player.row()];
    }
    g_fade_part = FadePart{};
    if (OwnRow(player).menu.open) {
        g_own_fades.left[player.row()] = false; // (its menu steps and draws it)
    } else if (own.mode != FADE_MODE_NONE && (moved || g_own_fades.left[player.row()])) {
        g_own_fades.left[player.row()] = true; // what a part with no menu open set going runs on, the player's (DC1 DCO-223)
    } else {
        ResetOwnFade(player); // (a part with no menu open that set nothing going, or what it set going has ended)
    }
}

// The fades parts left running outside a menu, stepped once a world frame where the world's is (the town's EditLoop, after
// the scene fade's FadeStep, on the world's pace), each on its own object: the game's FadeStep as it is. One that has ended
// (mode none: a fade-in's alpha at 0) is cleared. A player whose menu is open has its fade stepped by the menu's frames.
void StepLeftFades() {
    for (PlayerNo player : AllPlayers()) {
        if (!g_own_fades.left[player.row()] || OwnRow(player).menu.open) {
            continue;
        }
        CFadeInOut &own = g_own_fades.rows[player.row()];
        own.FadeStep();
        if (own.mode == FADE_MODE_NONE) {
            ResetOwnFade(player);
        }
    }
}

// The drawn player's left fade, over the screen after the world's fade (the game's Draw as it is, on its own object: its
// capture texture is the scene's). A copy draws one player's screen; with 2+2 the split's own view places it.
void DrawLeftFade(PlayerNo player) {
    if (g_own_fades.left[player.row()] && !OwnRow(player).menu.open) {
        CFadeInOut &own = g_own_fades.rows[player.row()];
        if (own.alpha > 0.0f) { // (what the game's Draw draws: nothing at alpha 0)
            ++g_own_fades.drawn[player.row()];
        }
        own.Draw();
    }
}

// The record registry's line for g_own_fades (start.cpp), and a menu's close (menu.cpp CloseMenu, outside every part): the
// player's own fade ends; its next part takes the world's again.
void ResetOwnFade(PlayerNo player) {
    if (!OwnRow(player).menu.open) {
        EndWayPrice(player); // (a menu's way out is paid after the fade its YES began: the menu ended, whoever ended it)
    }
    g_own_fades.rows[player.row()] = CFadeInOut{};
    g_own_fades.begun[player.row()] = false;
    g_own_fades.left[player.row()] = false;
    g_own_fades.moved[player.row()] = 0;
    g_own_fades.drawn[player.row()] = 0;
}

FadesSeen SeeFades(PlayerNo player) {
    FadesSeen seen;
    if (const CScene *scene = GetMainScene(); scene != nullptr) {
        const CFadeInOut &world = g_fade_part.player ? g_own_fades.rows[g_fade_part.player->row()] : scene->fade;
        seen.world_mode = world.mode;
        seen.world_end = world.end;
    }
    seen.own = g_own_fades.begun[player.row()];
    seen.moved = g_own_fades.moved[player.row()];
    const CFadeInOut &own = g_fade_part.player == player ? GetMainScene()->fade : g_own_fades.rows[player.row()];
    seen.own_mode = seen.own ? own.mode : 0;
    seen.own_alpha = seen.own ? own.alpha : 0.0f;
    seen.left = g_own_fades.left[player.row()];
    seen.drawn = g_own_fades.drawn[player.row()];
    return seen;
}

// The record registry's line for g_fade_part (start.cpp): a part begins and ends in one frame.
void ResetFadePart(PlayerNo player) {
    if (g_fade_part.player == player) {
        g_fade_part = FadePart{};
    }
}

} // namespace coop
