// link.cpp: the session's link on the game's frame (link.hpp). Jep, 2026-12-09.
#include "coop/core/zone.hpp"
#include "coop/link/link.hpp"
#include "coop/link/copies.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/leave_release.hpp"
#include "coop/link/log_link.hpp"
#include "coop/link/mod_acts.hpp"
#include "coop/link/outside_door.hpp"
#include "coop/link/steam_link.hpp"

#include <algorithm>
#include <bit>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <iterator>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <memory>
#include <optional>
#include <span>
#include <thread>
#include <utility>
#include <vector>

#include "coop/core/build_id.hpp"
#include "coop/core/crashed.hpp"
#include "coop/core/stands.hpp"
#include "coop/core/town_map.hpp"
#include "coop/players/back_to_build.hpp"
#include "coop/players/before_fight.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/body_files.hpp"
#include "coop/players/scene_place.hpp"
#include "coop/players/chase.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/ending_captions.hpp"
#include "coop/players/event_loads.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/records.hpp"
#include "coop/players/ridepod_voice.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/town_parts.hpp"
#include "coop/players/ground_carry.hpp"
#include "coop/players/trade.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/session/apart_steps.hpp"
#include "coop/session/arrivals.hpp"
#include "coop/session/frame_room.hpp"
#include "coop/session/command.hpp"
#include "coop/session/desync_files.hpp"
#include "coop/session/hello.hpp"
#include "coop/session/kept_looks.hpp"
#include "coop/session/kept_words.hpp"
#include "coop/session/members.hpp"
#include "coop/session/newcomers.hpp"
#include "coop/session/offer.hpp"
#include "coop/session/pace.hpp"
#include "coop/session/stands_on.hpp"
#include "coop/session/arrival_hold.hpp"
#include "coop/session/scene_goers.hpp"
#include "coop/session/who_serves.hpp"
#include "coop/split/local_play.hpp"
#include "coop/split/panes.hpp"
#include "coop/state/anchor.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/ending_save.hpp"
#include "coop/state/load_again.hpp"
#include "coop/state/own_textures.hpp"
#include "coop/state/own_words.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/state/script_files.hpp"
#include "coop/state/snapshot.hpp"
#include "coop/state/snapshot_pages.hpp"
#include "coop/state/state_carry.hpp"
#include "coop/state/step_time.hpp"
#include "coop/state/world_hold.hpp"
#include "coop/sync-items/things.hpp"
#include "coop/sync-story/story_ready.hpp"
#include "coop/sync-world/words.hpp"
#include "coop/link/local_players.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/room.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop::link {
namespace {

static_assert(session::kTradeSays == static_cast<int>(TradeSay::kCancel) + 1, "the lockstep's trade range is players' TradeSay");
static_assert(session::kLoadoutEntryBytes == PlayerLoadout::kEntryBytes, "the lockstep's loadout ask carries players' entry");
static_assert(session::kMaxRefreshes == PlayerAsks::kMaxRefreshes, "the lockstep's refresh count is players'");
static_assert(session::kActiveHeroes == PlayerAsks::kActiveHeroes, "the lockstep's close ask carries players' heroes");
static_assert(session::kActPlaceKinds == static_cast<int>(ActPlaceKind::kCount), "the lockstep's act places are players'");
static_assert(session::kActKinds == static_cast<int>(ActKind::kCount), "the lockstep's acts are players'");
static_assert(session::kActNoteFrom == static_cast<int>(ActKind::kFishPut) && session::kActNoteBytes == PlayerAct::kNoteBytes, "a fish's act's note is players'");
static_assert(session::kActIdea == static_cast<int>(ActKind::kIdea) && session::kActInvent == static_cast<int>(ActKind::kInvent) &&
                  session::kActMake == static_cast<int>(ActKind::kMake) && session::kActMaterials == static_cast<int>(std::tuple_size_v<decltype(MakeNote::material)>),
              "the inventions page's acts are players'");
static_assert(session::kFishingDng == PlayerFishing::kDng && session::kFishingTownExit == PlayerFishing::kTownExit &&
                  session::kFishingTownStart == PlayerFishing::kTownStart && session::kFishingPieces == PlayerFishing::kPieces,
              "a fishing ask's pieces are the players' own");
static_assert(session::kActSlots >= PlayerUserData::kPlaces, "an act's slot names any board place");

constexpr long long kFlushMs = 2000; // the longest a copy's end waits for the group to hold its last frames and totals, it theirs
// The leader keeps its area's anchor and log this many frames past the anchor's frame with every player in (s7-drop-hold): a copy
// that comes back meanwhile takes it at once, and its replay of them has room under its word's cap (kKept frames from its own
// first: at half again the group's pace). Past it, a full group keeps no frames (s8-join's review), and a copy that comes back
// waits for the leader's next area start (the arriver does all the waiting).
constexpr session::Tick kAnchorKeptFrames = session::kKept / 2;

// A state's pack or unpack on a thread of its own (DC1's SnapJob; s8-state-offer), which reads only what it holds. Let go, it is
// waited for (some 40 ms).
struct StateJob {
    std::optional<PlayerNo>    player;     // a pack's: the arriver it is for
    std::uint32_t              number = 0; // the offer's
    std::vector<unsigned char> in, beside, out;
    std::shared_ptr<const state::SetRead> read; // a taker's: what the put and the bodies' load ask of `out`, read on this thread (snapshot.hpp SetReadOf)
    std::shared_ptr<state::SnapshotPrep> zeros; // a taker's: this copy's memory looked through for the put (state_carry.hpp PutStateReady)
    std::shared_ptr<state::PicturesAhead> pictures; // a taker's: the giver's pictures it lacks, decoded while it plays on (own_textures.hpp)
    std::vector<std::string>   picture_models; // ... and the models that bring some of them, read before
    bool                       clock_given = false; // a taker's: the clock's wait before its put was given up (StateReturn)
    std::shared_ptr<void>      held; // a taker's: the giver's fishing, loaded here for this state (BodiesToLoad::held): the put is frames after the loads
    std::shared_ptr<const std::vector<unsigned char>> base; // the state given ahead (link_ahead.ipp): what a giver's list and pages are of, or what a set is told from
    bool                       ahead = false; // a giver's: of that state itself, no offer's
    std::vector<unsigned char> own, need, list; // by pages (link_pages.ipp): the taker's own set, the pages it needs, the giver's list
    std::size_t                pages = 0, needed = 0;
    enum class Step { kState, kList, kNeed, kPages, kSince } step = Step::kState; // a giver's: the whole set, its list, the pages; a taker's: the need, the set
    bool                       ok = false;
    std::optional<bool>        fits; // a taker's: whether what lies beside the set may go in, asked once (StateReturn runs each frame)
    double                     ms = 0;
    std::atomic<bool>          done{false};
    std::thread                thread;
    void Run(bool (*work)(StateJob &)) {
        thread = std::thread([this, work] {
            const auto began = std::chrono::steady_clock::now();
            ok = work(*this);
            ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
            done.store(true);
        });
    }
    ~StateJob() {
        if (thread.joinable()) {
            thread.join();
        }
    }
};

// States that did not go in at one arriver's copy: in which place, how often, when last looked at, what this copy had loaded then.
struct RefusedThere {
    state::StateTries tries;
    std::uint64_t taken = 0;  // what this copy had loaded at the last take for that arriver (link_state.ipp GivesNow)
    bool          taken_in_scene = false; // ... and whether a scene ran here at that take
    bool          in_scene = false;       // a state taken in the scene that runs here was refused
};

// A join's frame by its parts (link_frame_parts.ipp): the seam's steps, in order.
enum class FramePart : int { kTalk, kRoom, kSum, kBodies, kWords, kFeed, kOffers, kInput, kWait, kFollow, kSave, kAfter, kCount };
struct FrameParts {
    std::chrono::steady_clock::time_point began;  // the seam's start
    std::chrono::steady_clock::time_point mark;   // the last part's end
    double                                ms[static_cast<int>(FramePart::kCount)] = {};
    int                                   join_frames = 0; // frames left to time (a join under way, and some after)
    bool                                  timed = false;   // a seam ran since the link opened
};

// A long cut's way back to town (link_town.ipp): the cut judged already, by its first frame (-1: none); the frame it is asked from again; what it waits for.
struct TownWay {
    session::Tick judged = -1, next = 0, heard = -1;
    std::string   why;
};

// LOCAL, lifetime: link (from Open to Close). This copy's link: its Endpoint (the one sender, its reader thread), its group's
// lockstep, and the frame in the tick rows. A copy's own: nothing here is summed (the frames it carries are, as the step reads
// them).
struct Link {
    session::Newcomers                   newcomers;            // the friends who come into the session under way: how far each is (link_newcomer.ipp)
    int                                  join_town = -1;       // the town the last one taken starts in
    bool                                 no_save_said = false; // (its save not built yet: said once)
    long long                            replayed = 0;         // frames of a leader's log this copy was given since its link opened (Feed)
    FrameParts                           frame_parts;          // this frame's parts while a friend comes in (link_frame_parts.ipp)
    std::unique_ptr<transport::Endpoint> endpoint;
    std::unique_ptr<session::Ctl>        ctl; // the control words' channel on it (session ctl.hpp): one a link, read by its lockstep or its arrival
    // A desync's files (session desync_files.hpp): the link's, so a rejoin's new lockstep keeps its first; its writer thread
    // joined at Close. The frame's held bytes (state PartSumsHeld) are swapped into its ring each frame.
    std::unique_ptr<session::DesyncFiles> desync_files;
    std::vector<unsigned char>           held;
    std::unique_ptr<session::Lockstep>   lockstep; // (declared after the endpoint it sends through: destroyed first)
    Start                                start;
    std::optional<PlayerNo>              first;          // the session's lowest player: the group's first
    std::size_t                          parts = 0;      // the checksum's parts when the link opened
    bool                                 parts_said = false;
    bool                                 took_in = false; // the first player's copy sent its take-in with its first input
    std::optional<session::Due>          due;            // the frame in the tick rows, until the world steps it
    std::optional<session::Tick>         ran;            // the last frame summed, and its total
    std::uint64_t                        total = 0;
    std::unique_ptr<session::Load>       load;           // this copy's load until it is with the group again (its word)
    std::shared_ptr<session::LoadWord>   stand;          // the word for a stop of its game before its next frame (StandArmed)
    session::Tick                        word_frames = session::kKept; // the frames a load's word may give (a row's fewer: WordFramesForTest)
    int                                  loading = 0;    // in the game's load call: how deep (a load inside a load is one load)
    long long                            load_began_ms = 0;
    long long                            loads = 0;
    state::LoadRecordHeard               records[kMaxPlayers]; // each other copy's record over its loads, by its player (wire kLoadRecord)
    std::pair<std::uint32_t, std::uint32_t> floors_heard[kMaxPlayers]; // ... and the floor and load last told of each (SayFloorsHeard)
    // Its place to be loaded again by a refused state's record (link_again.ipp), and the HOLD (s9-same-floor, its cause open for s9-same-records): a
    // state no frame here can make fit (its bodies or own things are not on this copy) is not asked for again till this copy's place or where its
    // giver's player stands changes (link_state.ipp StateRefused, NeverHoldLook), or they met (HasMet). DC1 offers a refused state no more
    // (netplay_wire.cpp:2584 cx.s.refused).
    state::LoadAgain                     again;
    state::BackInside                    back_inside;    // ... asked for in a house: in again after it
    PlaceKey                             again_place;    // ... and the place that way out leads to
    std::uint32_t                        again_stands = 0; // ... where that state's giver stood as it was refused
    session::Tick                        again_next = 0; // ... the frame from which it is asked for again; 0: not asked yet
    std::string                          again_why;      // ... what it waits for, said last
    TownWay                              town_way;       // a long cut's way back to town (link_town.ipp)
    struct FloorBuilt {
        std::uint32_t floor = 0, build = 0; // (PlayerAway's)
    };
    std::optional<FloorBuilt>            dropped_on[kMaxPlayers]; // the floor each stood on with this group as its copy was named gone (link_newcomer.ipp FloorAgain)
    bool                                 back_there[kMaxPlayers] = {}; // ... and whether its seat's newest comer is that player again, by its lobby
    wire::PlayerSet                      beside;         // this copy's players came back to these on their floor, and have not met them yet (link_town.ipp)
    state::PlaceRecord                   place_record;   // the record this copy's load calls of one place count from (link_floor.ipp)
    std::pair<std::uint32_t, std::uint32_t> counted_from; // ... whose (the player's number) and which load's the last load call counted from; 0: its own history (OneBuild)
    long long                            load_ms = 0;
    long long                            rest_words = 0;
    bool                                 behind = false;
    session::Tick                        behind_from = 0;
    long long                            behind_began_ms = 0;
    bool                                 behind_slow = false; // ... said to run slowly
    session::ClockPhase                  phase;          // where this copy's frames start against the group's inputs (s7-pacing)
    long long                            moves = 0;      // ... and how often the rule moved its frame clock
    long long                            room_due = 0;   // room for a shrink to come: the move at the next frame's start (ms)
    // The one way in (s8-join). The leader's copy: its offers (served on the reader thread). An arriver's: its offer, its word
    // (its player at rest from its commanded frame, said by the reader thread), and its anchor
    // once taken, until its area's start begins its lockstep. (Declared after the endpoint: each ends before it.)
    std::unique_ptr<session::Offers>     offers;
    session::KnownPaces                  known_paces;  // what the link to each friend carried at the last fetch from them; LOCAL, the session's (before arrival: it outlives it)
    std::unique_ptr<session::Arrival>    arrival;
    std::shared_ptr<session::LoadWord>   word;
    std::shared_ptr<session::ArrivalWord> arrival_word; // its word from its head on, made by the reader thread (s7-drop-hold)
    std::optional<state::Anchor>         taken;
    wire::PlayerSet                      leader;         // an arriver's: the players of its leader's copy
    long long                            arrival_began_ms = 0;
    bool                                 frames_started = false; // an arriver's: the link's own start on the game's frame (StartFrames)
    bool                                 took[kMaxPlayers] = {}; // the players the link took into the Roster (it joins them to the place)
    long long                            anchors = 0;
    session::Tick                        anchor_from = -1;
    bool                                 anchor_left = false; // its anchor's place left by a way that starts no area (AnchorLeft), none made since
    bool                                 scene_anchor = false; // the scene that opened its anchor's area runs still, no movie in it so far (SceneTakes)
    // The scene that a jump, or a way within the town's mode, led to and that runs here (link_newcomer.ipp KeepScene): the state and the save of the frame
    // boundary before it began, and the frames since in the offers. None: no such scene, or it could not be kept.
    struct SceneKept {
        session::Tick             from = 0;   // the frame its state comes before
        std::uint64_t             place = 0;  // the town, as one who walks there names it with its ask: who comes stands there
        std::uint64_t             stood = 0;  // ... and as a group's standing names it
        int                       town = -1;  // its map number: a friend's game starts there by `save`
        state::Anchor             save;
        std::unique_ptr<StateJob> packing;    // (none once its bytes are the offers')
        bool                      closed = false; // nobody new comes into it: a movie played in it, or its frames are too many
    };
    std::optional<SceneKept>             scene_kept;
    bool                                 event_held = false;  // ... and the event it asked for starts a step later (CoopSeamTownEventStarts): asked again as the step is over
    bool                                 spot_held = false;   // ... a spot's, no jump's: its state is to be kept as a jump's (KeepScene)
    bool                                 town_loaded = false; // the step just run loaded a town's place (CoopSeamLoadTown)
    session::Tick                        offer_from = -1; // the newest offer's anchor frame (-1: its anchor to come)
    // The return (s7-drop-hold): a copy apart from its group's leader (cut off, or that leader dropped here) asks its
    // leader's copy for an offer at once, as an arriver, and plays on alone meanwhile; its offer whole, its mode ends (the seam
    // CoopSeamModeLeave) and its next one is the anchor's (CoopSeamModeNext): from there it arrives as any arriver.
    bool                                 rejoin = false;    // the arrival is a return: its old lockstep plays on until the mode change
    bool                                 mode_left = false; // its mode asked to end (once)
    long long                            rejoins = 0;
    // A return by the state (s8-state-offer, link_state.ipp). The leader's: the pack under way, whether an ask waits for its own
    // menu to shut, and whether its set cannot be given. The taker's: the unpack under way, its player that asks, and the place a state
    // did not go in at, and how often.
    std::unique_ptr<StateJob>            packing;
    struct Listed { // by pages: the set whose list an arriver was sent, kept for the pages it needs
        std::uint32_t              number = 0;
        std::vector<unsigned char> set;
    } listed[kMaxPlayers];
    struct Given { // the state given ahead to one on its way here (link_ahead.ipp), kept for its pages and for its offer
        std::uint32_t                                     number = 0;
        std::shared_ptr<const std::vector<unsigned char>> set;
        long long                                         ms = 0;
        bool                                              paged = false, used = false;
    } given[kMaxPlayers];
    struct Ahead { // ... and this copy's own, its player on its way: fetched, built, kept till it is with them
        std::unique_ptr<session::Arrival>                 arrival;
        std::unique_ptr<StateJob>                         job;
        std::shared_ptr<const std::vector<unsigned char>> set;
        std::uint32_t                                     number = 0;
        std::uint64_t                                     place = 0;
        std::optional<PlayerNo>                           of;
        long long                                         ms = 0;
    } ahead;
    std::shared_ptr<state::SnapshotPrep> ready; // ... and the next take being made ready (state\snapshot_prep.hpp)
    bool                                 state_off = false;
    std::unique_ptr<StateJob>            unpacking;
    std::unique_ptr<StateJob>            anchor_unpacking; // an arriver's anchor (link_anchor.ipp)
    std::optional<PlayerNo>              returning;
    session::SaidPlace                   said_before[kMaxPlayers]; // a cut copy's: the place each of its old group last said, from an earlier parting (link_town.ipp; 0: none)
    std::uint64_t                        refused_place = 0;
    session::SceneGoers                  goers; // who else took this copy's last way out, to a story scene: one starts it (scene_goers.hpp)
    std::optional<AskedEvent>            put_off; // ... and this copy's own start of it, held back
    session::ArrivalHold                 hold; // its screen black till the friends' world is in (arrival_hold.hpp)
    bool                                 hold_said = false; // ... as the log last said it
    int                                  refusals = 0;
    long long                            loaded_said_ms = 0; // when this copy last looked at what it has loaded, for its asks (SayLoaded)
    RefusedThere                         refused_there[kMaxPlayers]; // the leader's: by arriver (link_state.ipp StateMayFit)
    bool                                 scene = false; // a scene ran here at the last look (SceneLook: after each step, on every copy)
    wire::PlayerSet                      scene_with;    // who was in this group on the frame it began: their copies loaded what it loads
    BodiesToLoad                         bodies;        // the taker's: the changed bodies it loads before the put (BodiesLoading)
    std::vector<EventLoad>               events_ahead;  // the taker's: the characters of an own event it loads before the put, till the state is in or let go
    std::uint32_t                        bodies_of = 0; // the offer whose changed bodies were asked for here (link_state.ipp BodiesLoading)
    int                                  bodies_frames = 0;
    std::string                          bodies_never; // why no load here makes that offer's state fit (none: empty)
    bool                                 bodies_given = false; // the last frame gave up its wait for the clock, for a load in this one's step
    bool                                 bodies_go = false;    // ... so the next step loads one of them
    bool                                 bodies_wait = false; // ... and none can load here yet (BodiesWait)
    bool                                 unsummed = false;    // the giver's bodies loaded here in a group with others: its frames are not summed
    session::CutFrames                   cut; // whom this copy was cut from as its last lockstep ended, for the one it starts next (OldGroupOver, StartAtHead)
    std::uint32_t                        had_offer = 0; // the offer this copy last started from (0: none)
    int                                  test_rate_kbit = 0; // a test's slow uplink (LineForTest)
    int                                  test_lag_ms = 0; // a test's slow link one way (LagForTest): its sends that much later
    int                                  test_loss_pct = 0; // a test's bad link (Start::test_loss_pct)
    int                                  test_jitter_ms = 0;
    long long                            join_ms = -1;   // an arriver's offer whole, from its open (TakeOffer), and its asks then
    long long                            join_asks = 0;
    long long                            join_again = 0;
    // The world's words between groups apart (link_words.ipp, s9-world-words, s9-words-kept): the look at the record its finds
    // come from, and every word this copy keeps until each player has it in.
    struct Words {
        sync::ShadowPtr                 shadow;  // the record at the last look (none: every player together)
        std::vector<unsigned char>      behind;  // an arriver's: where its group's last look lay behind the record it took
        wire::PlayerSet                 to;      // the players apart, told now
        wire::PlayerSet                 tellers; // the players of the copies that told this one words: answered too
        bool                            last = false; // a return's last look at the slow numbers said
        session::KeptWords              kept;
        std::vector<session::WorldCommand> stood; // how the counts stood in the epoch this copy was cut off in, said by the group it was cut from (ThingSay::kStood): for its own input
        std::vector<session::WordsMark> in;      // went in, or told again with them in: to be said (kWorldHad)
        std::optional<std::uint64_t>    apart_given; // who is apart, as this copy's leading player last gave it (sync-items ApartToSay)
        int                             large_credit = 0; // bytes of a frame's message free for a large thing's parts, not used yet (LargeNow)
        // Each own player's own picture on its way in its input (OwnPicturesAsCommands; s9-photos-together): its head and parts, the next.
        struct OwnPicture {
            sync::ThingsSaid things;
            std::size_t      next = 0;
        };
        std::array<OwnPicture, kMaxPlayers> own_pictures{};
        std::uint64_t                   own_serials = 0; // own pictures told by this link (each head's id: unique beside its clock's)
        long long                       said = 0;
        long long                       put = 0;
        long long                       looks = 0; // the compares of this parting, and what they cost
        double                          look_us = 0.0;
        double                          look_us_most = 0.0;
        // While nobody is apart, and for a cut to come (link_cut.ipp, s9-drop-kept): the look nothing is said of, what the last frames' looks
        // found, the step they are of; once cut off, the frames its old group may lack of it.
        struct Look {
            sync::Changed     changed;
            sync::ThingsSaid  things;
            std::uint32_t     epoch = 0; // the group's stream as it was found, and each player's last number before it
            WordsHad::Numbers before{};
            WordsHad::Numbers large_before{}; // ... and in the stream beside it (WordsHad::LargeEpoch)
        };
        sync::ShadowPtr                            beside;
        session::KeptLooks<Look>                   kept_looks;
        struct Maybe { // a change that adds up, of a step its old group may have taken too
            session::Tick             step = 0;
            WorldWord                 word;
            std::optional<WorldThing> thing;
        };
        std::vector<Maybe>                         aside;
        long long                                  beside_looks = 0;
        double                                     beside_us = 0.0;
        double                                     beside_us_most = 0.0;
    } words;
    bool                                 words_wait = false; // a test's: what this copy keeps it does not give (WordsWaitForTest)
    wire::PlayerSet                      words_held;         // ... and whose words it gives no more (one past where it stands came)
    std::vector<std::uint32_t>           floor_words_wait;   // a test's: the floors another's word of standing on is not given before this copy stands there (FloorWordsWaitForTest)
    bool                                 went[kMaxPlayers] = {}; // each player this copy's group and it parted from by a door, until it is back
    session::GroupStandings              standings; // where every group stands and which takes in which (session who_serves.hpp); LOCAL, the session's
    long long                            standing_ms = 0; // when this copy last said its own
    std::string                          judged; // what it last judged by them, for the log
    std::string                          reached; // ... and over what link each of the others is reached (link_pages.ipp SayReached)
    session::Comings                     comings; // whom this copy, the leader's, takes in, and whether they went on meanwhile (link_meet.ipp)
    // The meeting this copy's ask is for (link_meet.ipp, s9-meet; however the two came apart: s14-who-serves): the player asked, its arrival there
    // and this copy's map as it began.
    struct Meeting {
        PlayerNo      asked;
        std::uint32_t number = 0;
        std::uint32_t map = 0;
        long long     began_ms = 0;
    };
    std::optional<Meeting>               meeting;
    // A way out (link_leave.ipp, s9-floors-apart): between two places, so this copy's group stands nowhere; its arrival is numbered already
    // for the load to come; the way waits for a meeting (said once); who went by a question and still stands in its event here.
    bool                                 between = false;
    bool                                 numbered = false;
    const char                          *passed_over[kMaxPlayers] = {}; // why each one's ask was passed over last (PassedOver: the log's alone)
    std::string                          meet_declined;                 // why this copy's group meets nobody now, said as it changes (MeetDeclined: the log's alone)
    std::array<std::optional<KeptForm>, kMaxPlayers> forms{}; // the forms this copy's players were in as a state's bodies load here (FormsBack)
    std::array<std::optional<PlayerAct>, kMaxPlayers> editors{}; // their Georama editors, open as a state or a load took them to their friends (EditorsBack)
    bool                                 built = false; // a floor was built in the event that runs: its monsters' load is no arrival (link_floor.ipp)
    bool                                 way_waits = false;
    session::StandsOn                    stands; // (StepOutOrStand; given to a copy that comes back: BesideState)
    // A question across places whose other copy is quiet: since when this copy asks whether it is there (0: it is heard), and when last.
    struct QuietLink {
        long long     since_ms = 0;
        long long     probed_ms = 0;
        std::uint32_t nonce = 0;
    };
    QuietLink                            trade_quiet[kMaxPlayers]; // by this copy's player
    QuietLink                            event_quiet[kMaxPlayers]; // by the silent player: an own event of theirs waits (EventsOfSilent)
    QuietLink                            talk_quiet[kMaxPlayers];  // ... a half-done talk elsewhere, by its player (TalkOfSilent), and whose was let go
    wire::PlayerSet                      talk_let_go;
    bool                                 left_said[kMaxPlayers] = {}; // ... and quit there: named left by this copy, the leader's (LeftElsewhere)
    bool                                 doors_for_all = false; // a test's (DoorsForAllForTest)
    bool                                 return_waits = false; // a test's: no return yet (ReturnWaitsForTest)
    bool                                 frame_waited = false; // this frame came after the clock's wait (CoopSeamFramePads; the put's line)
    bool                                 offer_waits = false;  // a test's: no state taken for anyone yet (OfferWaitsForTest)
    bool                                 offer_waited = false; // ... and one was asked for meanwhile, said once
    std::optional<PlayerNo>              held_parts; // a test's: the player held for such a cut counts as parted (HeldPartsForTest)
    std::optional<PlayerNo>              held_was;   // ... as the last frame had it (FollowApart)
};
using Newcomer = session::Coming;
Link g_link;

// LOCAL, lifetime: process. A row's own act in the step a way out was asked (OnLeaveForTest); none in a player's copy.
void (*g_on_leave)() = nullptr;
// LOCAL, lifetime: process. ... as a floor's own load begins (OnFloorLoadForTest).
void (*g_on_floor_load)() = nullptr;

// LOCAL, lifetime: process. The row listening for the lockstep's verdicts (SetTold: its own log; none in a player's copy, whose
// verdicts go to the game's log: SayVerdict below, core log_line.hpp LogTold), and whether the exit handler
// that says a linked copy's Leave at the process's end is set (once: a handler cannot be taken back; it does nothing unlinked).
std::function<void(const std::string &)> g_told;
void (*g_pads_watch)() = nullptr; // LOCAL, lifetime: process. A moment's row's look before the link's work of a frame (SetPadsWatch).
bool                                     g_exit_set = false; // LOCAL, lifetime: process (above)
// LOCAL, lifetime: process. The last arrival given up (TakeOffer: why, and its milliseconds from the open), for a row's line.
std::optional<GiveUp> g_gave_up;
// LOCAL, lifetime: link (set for the one Close a DropForTest makes). That close says nothing (no give-up, no Leave, no flush): a
// crashed process's end.
bool g_unsaid = false;
long long                                g_desync_slow_ms = 0; // LOCAL, lifetime: process. A test's slow desync file writes

// What this copy's Leave says as its player quits: the host's ends the session for every player, for the game is the host's save (Jep, 12-28);
// anybody else's is that player's alone. The host is the session's first player: whose lobby it was (lobby_talk.cpp Begin).
session::LeaveWhy QuitWhy() {
    return g_link.first && g_link.start.own.Has(*g_link.first) ? session::LeaveWhy::kEnded : session::LeaveWhy::kLeft;
}

// The process ends (std::exit: a closed window, the run's last frame, a row's end): the link's Leave before the game's own
// teardown handlers, which main set before any link opened, so they run after this one. A closed window is a quit as Quit Game is
// (DC1's DCO-149 let the others play on: Jep's rule of 12-28 is in its place). The host's game that ends by an error of its own is over for all too.
void CloseAtExit() {
    if (g_link.lockstep) {
        const bool              quits = WindowClosed();
        const session::LeaveWhy ending = LeaveAtExit(); // (first: a seat's game that closes for an ending is told to close too)
        Close(quits ? "its window was closed" : "the process ends", true, ending == session::LeaveWhy::kLeft ? QuitWhy() : ending);
    }
}

// The world's frame rate as it runs (view WorldFrameRate: a menu's own pace aside), a part of the frame's sum: the frame unit
// follows mgFrameRate, so two copies whose world runs at another rate differ here first.
void RatePart(state::Fields &fields) {
    const int rate = WorldFrameRate();
    fields.Field("world frame rate", &rate, sizeof rate);
}

// The world's values of the game's statics an own part keeps for itself (view OwnStaticsWorld: the menu's refresh count), a
// part of the frame's sum: SHARED, carried by the anchor (TakeRows), so summed (B1; s7-drop-hold's review, root E).
void OwnStaticsPart(state::Fields &fields) {
    const std::vector<unsigned char> statics = OwnStaticsWorld();
    fields.Field("own statics' world values", statics.data(), statics.size());
    const std::vector<unsigned char> had = sync::Had().Bytes(); // (the world's words had: SHARED, carried by the anchor too)
    fields.Field("world words had", had.data(), had.size());
    const std::vector<unsigned char> away = sync::AwayBytes(); // (where those apart stand: the same)
    fields.Field("players apart", away.data(), away.size());
    const std::vector<unsigned char> things = sync::ThingsBytes(); // (the towns' things and their ids: the same)
    fields.Field("towns' things", things.data(), things.size());
    const std::vector<unsigned char> story = sync::StoryBytes(); // (the question a story scene asks everyone: the same)
    fields.Field("story question", story.data(), story.size());
}

// LOCAL, lifetime: process. A test copy's line (LineForTest); none in a player's copy.
TestLine g_test_line{};

// What this copy's sends go through now: a test's bad link and rate (none in a player's copy).
transport::LinkShape ShapeNow(const Link &l) {
    transport::LinkShape shape;
    shape.delay_ms = l.test_lag_ms;
    shape.loss_pct = l.test_loss_pct;
    shape.jitter_ms = l.test_jitter_ms;
    shape.rate_kbit = l.test_rate_kbit;
    shape.loss_mille = g_test_line.loss_mille;
    return shape;
}

#include "coop/link/link_tick.ipp"

#include "coop/link/link_meet.ipp"

#include "coop/link/link_words.ipp"
#include "coop/link/link_cut.ipp"
#include "coop/link/link_leave.ipp"

#include "coop/link/link_floor.ipp"

#include "coop/link/link_anchor.ipp"
#include "coop/link/link_rows.ipp"
#include "coop/link/link_loads.ipp"

namespace {
#include "coop/link/link_pages.ipp"
#include "coop/link/link_state.ipp"
#include "coop/link/link_ahead.ipp"
#include "coop/link/link_again.ipp"
#include "coop/link/link_newcomer.ipp"
#include "coop/link/link_town.ipp"
#include "coop/link/link_frame_parts.ipp"
} // namespace

#include "coop/link/link_api.ipp"

} // namespace coop::link

using namespace coop;

#include "coop/link/link_seams.ipp"
