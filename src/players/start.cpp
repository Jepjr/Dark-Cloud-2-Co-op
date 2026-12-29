// start.cpp: players' lines of the record registry (records.hpp), in their one order. Jep, 2026-12-08.
// The order is the leave's: what a member holds in the world goes first (its body's prims, the globals, its alias), while its
// rows still say where it is; then its takes, its pass, its swap copies, its rows. statelint holds every static of players that
// names a player to a line here.
#include <iterator>

#include "coop/core/may_play.hpp"
#include "coop/players/acts.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/before_fight.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/chest_event.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/entrance.hpp"
#include "coop/players/course_loads.hpp"
#include "coop/players/event_loads.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/fisher_slot.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/finds.hpp"
#include "coop/players/chase.hpp"
#include "coop/players/fish_body.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/own_life.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/records.hpp"
#include "coop/players/ridepod_voice.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/scene_place.hpp"
#include "coop/players/shop_acts.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/monster_near.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/swing_body.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/town_parts.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/ship_battle.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/support.hpp"
#include "coop/players/trade.hpp"
#include "coop/players/transitions.hpp"
#include "coop/players/trade_gear.hpp"
#include "coop/players/world.hpp"

namespace coop {
namespace {

constexpr PlayerRecord kPlayersRecords[] = {
    {"g_place_animes", Lifetime::kFloor, ResetPlaceAnimes},
    {"g_builder_views", Lifetime::kFloor, ResetBuilderView, nullptr, LeaveEditor}, // (first: its editor is the swap set's, its town the place's)
    {"g_place", Lifetime::kFloor, ResetBody, nullptr, LeaveBody},
    {"g_takers", Lifetime::kFloor, ResetTakes},
    {"g_near", Lifetime::kFloor, ResetNear},
    {"g_event_takers", Lifetime::kFloor, ResetEventTakers},
    {"g_refused", Lifetime::kSession, shop::ResetRefused},
    {"g_event_slots", Lifetime::kFloor, ResetEventSlot}, // (a leaver's own event is called off with its body: LeaveBody)
    {"g_event_rooms", Lifetime::kFloor, ResetEventRoom},
    {"g_fisher_slots", Lifetime::kFloor, fisher::Reset}, // (a leaver's fishing ends with its body: rod.cpp Leaves)
    {"g_fisher_arenas", Lifetime::kFloor, fisher::ResetArenas},
    {"g_own_parts", Lifetime::kFloor, ResetTownPart},
    {"g_event_reads", Lifetime::kFloor, DropEventReads, nullptr, nullptr, nullptr, DropEventReads},
    {"g_event_loads", Lifetime::kFloor, ResetEventLoads},
    {"g_trail", Lifetime::kFloor, entrance::ResetTrail},
    {"g_walks", Lifetime::kFloor, entrance::ResetWalk},
    {"g_stood", Lifetime::kFloor, scene_place::ResetStood},
    {"g_astray", Lifetime::kFloor, ship_battle::ResetAstray},
    {"g_downs", Lifetime::kFloor, ResetDown},
    {"g_balls", Lifetime::kFloor, ResetBall, "a ball lies where its player left it: who comes back to the floor plays on from there (one who quit does not: shot.cpp CourseSettles)"},
    {"g_chest_openings", Lifetime::kFloor, ResetChestOpenings},
    {"g_save_screen", Lifetime::kFloor, ResetSaveScreen, "the game's screen is open on every copy: a leaver's closes at its next step (view menu.cpp CoopSeamSaveScreenKey)"},
    {"g_fish_body", Lifetime::kFloor, ResetFishBody},
    {"g_swings", Lifetime::kFloor, ResetSwing},
    {"g_lead_arenas", Lifetime::kFloor, ResetFishBody},
    {"g_bomb_taker", Lifetime::kFloor, ResetChase},
    {"g_chase_bodies", Lifetime::kFloor, ResetChase, nullptr, nullptr, nullptr, ChasePut},
    {"g_chase_set", Lifetime::kFloor, ResetChase},
    {"g_leave", Lifetime::kFloor, ResetLeave},
    {"g_hidden", Lifetime::kTick, ResetHiddenPrims},
    {"g_passing", Lifetime::kTick, ResetPassing},
    {"g_view_pass", Lifetime::kTick, ResetViewPass},
    {"g_swap", Lifetime::kSession, swap::ResetPlayer},
    {"g_own_writes", Lifetime::kSession, swap::ResetOwnWrites},
    {"g_floor_rows", Lifetime::kFloor, ResetFloorRow},
    {"g_tick_rows", Lifetime::kTick, ResetTickRow},
    {"g_own_rows", Lifetime::kSession, ResetOwnRow},
    {"g_shots", Lifetime::kSession, ResetShot},
    {"g_kept_pictures", Lifetime::kSession, ResetKeptPictures},
    {"g_own_floor_rows", Lifetime::kFloor, ResetOwnFloorRow},
    {"g_session_rows.away", Lifetime::kSession, ResetSessionAway},
    {"g_session_rows.user", Lifetime::kSession, ResetUserData,
     "the bag is its profile's, saved with the save (bags.hpp): an item is not lost with a link; it goes with the session", nullptr, NewBag},
    {"g_swap.saved", Lifetime::kSession, swap::ResetSavedMods, "another mod's values kept with the save are the profile's, with its bag (mod_saved.hpp)"},
    {"g_roster", Lifetime::kSession, roster::ResetRow, "the membership row is what the leave writes (gone, said it quit)"},
    {"g_trade", Lifetime::kSession, trade::ResetPlayer},
    {"g_words", Lifetime::kSession, story_call::ResetPlayer},
    {"g_held_starts", Lifetime::kSession, story_call::BeginsOver},
    {"g_cancelled", Lifetime::kTick, story_call::ResetCancelled},
    {"g_between", Lifetime::kSession, between::ResetPlayer, "an item on its way from or to one who left lands or goes back all the same: none is lost with a link (a quit: between::Step)"},
    {"g_kept", Lifetime::kSession, ResetKeptAsks},
    {"g_table_leader", Lifetime::kSession, ResetTableLeader},
    {"g_link_group", Lifetime::kSession, ResetLinkGroup},
    {"g_said", Lifetime::kSession, mods::ResetSaid},
    {"g_bracket", Lifetime::kTick, loan::ResetBracket},
    {"g_visit", Lifetime::kTick, ResetBagVisit},
    {"g_found", Lifetime::kFloor, finds::ResetFinds},
    {"g_ridepod_turn", Lifetime::kTick, ResetRidepodTurn},
    {"g_ridepod_streams", Lifetime::kFloor, ResetRidepodStream},
    {"g_support", Lifetime::kTick, support::ResetSupport},
    {"g_script", Lifetime::kTick, support::ResetScript},
};

constexpr WholeRecord kPlayersWhole[] = {
    {"g_leave_event", Lifetime::kFloor, ResetEventNumber},
    {"g_town_rooms", Lifetime::kFloor, ResetTownRooms},
    {"g_fisher_rooms", Lifetime::kFloor, fisher::ResetRooms},
    {"g_room_read", Lifetime::kFloor, ResetRoomRead},
    {"g_room_in", Lifetime::kTick, ResetRoomIn},
    {"g_arrival", Lifetime::kFloor, ResetArrival},
    {"g_building", Lifetime::kFloor, ResetBuilding}, // (body_build.ipp)
    {"g_plain_arrival", Lifetime::kFloor, ResetPlainArrival},
    {"g_talk_picks", Lifetime::kFloor, support::ResetTalkPick},
    {"g_defeat", Lifetime::kFloor, ResetDefeat}, // (one reset for the two)
    {"g_defeat_end", Lifetime::kFloor, ResetDefeat},
    {"g_text", Lifetime::kFloor, ResetTextWindows}, // (one reset for the three: the windows' words, their serials, this copy's side)
    {"g_ids", Lifetime::kFloor, ResetTextWindows},
    {"g_own", Lifetime::kFloor, ResetTextWindows, ForgetTextWords},
    {"g_course", Lifetime::kFloor, ResetCourse},
    {"g_course_loads", Lifetime::kFloor, ResetCourseLoads},
    {"g_ball_in", Lifetime::kTick, ResetBallIn},
    {"g_near_held", Lifetime::kTick, ResetNearHeld},
    {"g_event_in", Lifetime::kTick, ResetEventIn},
    {"g_fisher_in", Lifetime::kTick, fisher::ResetIn},
    {"g_window_shown", Lifetime::kTick, fisher::ResetWindowShown},
    {"g_statics", Lifetime::kSession, ResetActorStatics}, // (the live values; each player's are its swap copies, g_swap's)
    {"g_builder", Lifetime::kFloor, ResetBuilder}, // (the live value; each player's is its swap copy, g_swap's)
    {"g_loans", Lifetime::kSession, loan::ResetLoans},
    {"g_session_options", Lifetime::kSession, ResetSessionReads}, // (one reset for what the pad read keeps of a session)
    {"g_time_asked", Lifetime::kSession, ResetSessionReads},
    {"g_open_tick", Lifetime::kSession, ResetSessionReads},
    {"g_need_asked", Lifetime::kSession, story_call::ResetNeeds},
    {"g_rooms", Lifetime::kSession, mods::ResetSession}, // (every value a mod registered, lent memory or its own: state mod_door.hpp)
    {"other mods' values of a place", Lifetime::kFloor, mods::ResetPlace},
    {"g_picks", Lifetime::kSession, seal::ResetPick},
    {"g_scene", Lifetime::kFloor, scene_place::ResetScene},
    {"g_way_in", Lifetime::kFloor, scene_place::ResetWayIn},
    {"g_gear_held", Lifetime::kTick, gear::Reset},
};

} // namespace

void PlayersStart() {
    AddPlayerRecords(kPlayersRecords, static_cast<int>(std::size(kPlayersRecords)));
    AddWholeRecords(kPlayersWhole, static_cast<int>(std::size(kPlayersWhole)));
    WorldStart();
    NearStart();
    TakerStart();
    entrance::Start();
    scene_place::Start();
    ship_battle::Start();
    ShotStart();
    EventSlotStart();
    fisher::Start();
    DownsStart();
    GameAnswersMayPlay(life::GameLets);
    GameAnswersMonster(life::MonsterNow);
    roster::GameSaysWhose(life::MonsterOf);
    trade::Start();
    between::Start();
    loan::Start();
    keys::Start();
    before::Start();
    swap::Start();
    ActsStart();
    TextWindowsStart();
    support::TalkPickStart();
    SessionSettingsStart();
    TownPartsStart();
    WornStart();
}

} // namespace coop
