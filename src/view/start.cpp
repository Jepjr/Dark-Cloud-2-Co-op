// start.cpp: view's lines of the record registry (players\records.hpp), after players' own. Jep, 2026-12-08.
// statelint holds every static of view that names a player to a line here.
#include <iterator>

#include "coop/players/georama_own.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/records.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

constexpr PlayerRecord kViewRecords[] = {
    {"g_menu", Lifetime::kFloor, ResetOwnMenu, "this copy's one menu and pause: the leave ends a leaver's, never another player's", LeaveOwnMenu, nullptr, OwnMenuPut},
    {"g_parts_shown", Lifetime::kFloor, ResetPartsShown},
    {"g_town_hud", Lifetime::kTick, ResetTownHud},
    {"g_boxes", Lifetime::kSession, ResetTradeBox},
    {"g_ready_boxes", Lifetime::kSession, ResetReadyBox},
    {"g_along_boxes", Lifetime::kFloor, ResetAlongBox},
    {"g_items", Lifetime::kSession, ResetItemsBetween, nullptr, nullptr, nullptr, ItemsBetweenPut},
    {"g_down_boxes", Lifetime::kFloor, ResetDownBox},
    {"g_calls_heard", Lifetime::kSession, ResetCallsHeard},
    {"g_own_part", Lifetime::kTick, ResetOwnPart},
    {"g_own_reads", Lifetime::kSession, ResetOwnReads},
    {"g_views", Lifetime::kSession, ResetActsView, nullptr, nullptr, nullptr, ActsViewPut},
    {"g_view_part", Lifetime::kTick, ResetViewPart},
    {"g_menu_places", Lifetime::kSession, ResetMenuPlaces},
    {"g_own_aqua", Lifetime::kSession, ResetOwnAqua},
    {"g_own_rod", Lifetime::kSession, ResetOwnRod},
    {"g_own_invent", Lifetime::kSession, ResetOwnInvent},
    {"g_own_shop", Lifetime::kSession, OwnShopOpens},
    {"g_own_house", Lifetime::kSession, ResetOwnHouse},
    {"g_menu_swap", Lifetime::kTick, ResetMenuSwap},
    {"g_own_effects", Lifetime::kFloor, ResetOwnEffects},
    {"g_effects_part", Lifetime::kTick, ResetEffectsPart},
    {"g_own_music", Lifetime::kFloor, ResetOwnMusic},
    {"g_music_part", Lifetime::kTick, ResetMusicPart},
    {"g_sound_part", Lifetime::kTick, ResetSoundPart},
    {"g_way_price", Lifetime::kFloor, EndWayPrice},
    {"g_own_fades", Lifetime::kFloor, ResetOwnFade},
    {"g_fade_part", Lifetime::kTick, ResetFadePart},
};
constexpr WholeRecord kViewWhole[] = {
    {"g_rod_page", Lifetime::kSession, ResetRodPage},
    {"g_item_page", Lifetime::kSession, ResetItemPage},
    {"g_shot_draw", Lifetime::kTick, ResetShotDraw},
    {"g_save_here", Lifetime::kFloor, ResetSaveHere},
    {"g_own_list_pick", Lifetime::kFloor, OwnListOver},
};

} // namespace

void PlayInLanguage(int language) {
    if (language != LanguageCode) {
        LanguageChange(language, read_buffer);
    }
}

void PumpAtBoot() {
    ClockPump(); // (main.cpp PumpHost: the events, the end; split_view.cpp TickPumped: the split window's word)
}

void ViewStart() {
    AddPlayerRecords(kViewRecords, static_cast<int>(std::size(kViewRecords)));
    AddWholeRecords(kViewWhole, static_cast<int>(std::size(kViewWhole)));
    SetPassStatics(PassStatics{ViewStaticsIn, ViewStaticsOut, ViewCameraBehind}); // (every step pass of a player with its own view statics in)
    SetBuilderLooks(BuilderLooks{BuilderLooksIn, BuilderLooksOut});
    SetFloorLeft(EndOwnMenuWithFloor);
    SetWayFades(WayFades);
    SetDefeatWord([] { ShowNotice("Defeated: back in town with half your gilda."); }); // (seen in the town, once its HUD is up)
    OwnMenuStart();
    CoopSettingsStart();
}

} // namespace coop
