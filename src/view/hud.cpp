// hud.cpp: the HUD this copy draws is its view's player's (plan.md stage 6 task 8; design-principles B2). Jep, 2026-12-08.
// Nothing is drawn here and no HUD rule is here: the game's own HUD block runs, with the actor of the player this copy draws
// in the game's globals (players: MemberViewEnter), so the status board, the gauges, the minimap's centre, the notices and
// the camera item's screen are that player's. Outside it the globals hold the place's first player, as the frame left them.
#include <chrono>
#include <cstdio>

#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: tick. The player whose actor the town's HUD part holds in between its start and its end (nothing outside it).
struct TownHud {
    std::optional<PlayerNo> in;
    std::optional<PlayerNo> floor_setup; // the same for the floor's render setup (CoopSeamViewDngProjection)
};
TownHud g_town_hud;

// What the HUD block showed, as the globals held it while it ran: the rows' numbers (PlayerHud).
void Shown(PlayerNo view) {
    PlayerHud        &hud = OwnRow(view).hud;
    CUserDataManager *user = GetUserDataMan();
    CBattleCharaInfo *info = GetBattleCharaInfo();
    ++hud.draws;
    hud.hero = user != nullptr ? user->active_chr_no : -1;
    hud.hp = info != nullptr ? info->GetNowHp_i() : 0;
    hud.hp_max = info != nullptr ? info->GetMaxHp_i() : 0;
    hud.bar = CurrentPlace() == Place::kDungeon && BattleAreaScene != nullptr && BattleAreaScene->statusbar_show != 0;
    const MESSAGE_TASK *line = MsgTaskMan.top;
    std::snprintf(hud.notice, sizeof hud.notice, "%s", line != nullptr && line->count > 0 && line->message != nullptr ? line->message : "");
}

// The status board's item and weapon panels draw two staging images (TEX_DummyIcon1, 2; dng_status.cpp) that the game fills
// for one hero (CopyActiveIconTexture: at the floor's start, a hero change, a menu's close, a scene's cast), so every copy's
// panels showed the hero filled last. The HUD is the view's player's: when the images hold another hero, the game's own fill
// runs for the view's hero (ui::StatusIcons) before the block draws them.
// LOCAL, lifetime: process. A refill for this hero that found no icon sheets: not tried again before the next fill.
int g_icons_tried = -1;

void ViewIcons() {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    const int hero = user->active_chr_no;
    const int held = ui::StatusIconsHero();
    if (held == hero || g_icons_tried == hero) {
        return;
    }
    const auto start = std::chrono::steady_clock::now();
    ui::StatusIcons(hero);
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    const bool filled = ui::StatusIconsHero() == hero;
    g_icons_tried = filled ? -1 : hero;
    coop::LogLine("view: status icons for hero %d (held %d) %s, %.2f ms\n", hero, held,
                  filled ? "filled" : "not filled: no sheets", took.count());
}

} // namespace

void ResetTownHud(PlayerNo player) {
    if (g_town_hud.in == player) {
        g_town_hud.in.reset();
    }
    if (g_town_hud.floor_setup == player) {
        g_town_hud.floor_setup.reset();
    }
}

} // namespace coop

using namespace coop;

void CoopSeamActiveIconsCopied(mgCTexture **textures, int chara_no) {
    if (ui::StatusIconsCopied(textures, chara_no)) {
        g_icons_tried = -1;
    }
}

void CoopSeamViewHudDraw(void (*draw)(mgCTextureManager *, SV_CONFIG_OPTION *), mgCTextureManager *tex_man, SV_CONFIG_OPTION *config) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view) { // the plain game
        draw(tex_man, config);
        return;
    }
    const ui::ArrivalBlackOver black; // (a floor's: over its fade and its HUD)
    LockOnsBegin();
    const bool in = MemberViewEnter(*view);
    if (in) {
        ViewIcons();
    }
    {
        // Under its own menu a player's board is hidden on its screen alone, as the game hides it (DC1 DCO-368: the HUD goes away
        // under its own player's menu and no other's): for this draw, from the frame that opens the menu. The world's bar stays.
        const WorldStatusBar world;
        if (MenuOwner() == view && CurrentPlace() == Place::kDungeon) {
            BattleAreaScene->SetStatusBarNow(0);
        }
        draw(tex_man, config);
        Shown(*view);
    }
    if (in) {
        MemberViewLeave(*view);
    }
}

void CoopSeamViewDngProjection(int start) {
    if (start != 0) {
        const std::optional<PlayerNo> view = ViewPlayer();
        g_town_hud.floor_setup = view && MemberViewEnter(*view) ? view : std::nullopt;
    } else if (g_town_hud.floor_setup) {
        MemberViewLeave(*g_town_hud.floor_setup);
        g_town_hud.floor_setup.reset();
    }
}

void CoopSeamViewTownHud(int start) {
    if (start != 0) {
        const std::optional<PlayerNo> view = ViewPlayer();
        g_town_hud.in = view && MemberViewEnter(*view) ? view : std::nullopt;
    } else if (g_town_hud.in) {
        MemberViewLeave(*g_town_hud.in);
        g_town_hud.in.reset();
    }
}

// sgDrawSubGameSystem (the fishing's line gauge, its hit and catch banners), first: the sub game's screen is its taker's, drawn
// on the copies that draw that player (s9-fishing-own); a copy that draws another player draws its own town HUD there (the
// HUD's view pass reads no sub game for it: players taker.cpp CoopSeamSubGameOf). The plain game:
// on every copy.
int CoopSeamSubGameSystemApart() {
    const std::optional<PlayerNo> fisher = FisherIn() ? FisherIn() : SubGameTakerNow(); // (else a race's)
    const std::optional<PlayerNo> view = ViewPlayer();
    return OwnFishing() && fisher && view && *view != *fisher ? 1 : 0;
}

// LOCAL, lifetime: tick. A fisher's own draw runs: it is not asked for once more.
static bool g_fisher_draws = false;

// sgDrawSubGameChara, sgDrawSubGameSystem (subgame.cpp), first: once for each fisher, its fishing in (players fisher_slot.cpp).
int CoopSeamSubGameDraw(int (*draw)()) {
    if (g_fisher_draws) {
        return 0;
    }
    g_fisher_draws = true;
    const bool drawn = ForEachFisher([&] { draw(); });
    g_fisher_draws = false;
    return drawn ? 1 : 0;
}
