// entrance.cpp: everyone walks in on a floor come to together (entrance.hpp). Jep, 2026-12-20.
// DC1's way (coop_camera_arrival.ipp ArrivalTrail): the body the game's script moves leaves a trail, a sample a step (where it is, how it
// is turned, the motions it was given), and each further body plays that trail later. The motions go through the game's own routine
// (CEohMother::SetMotion), the pack a hero has for that entrance through the game's own loader. The trail and the walks are the step's:
// the same on every copy, and in the state a copy that comes in is given.
#include "coop/players/entrance.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <string_view>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/scene_ends.hpp"
#include "coop/players/story_place.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop::entrance {
namespace {

constexpr int   kGap = 24;      // the steps between two bodies' ways in (DC1's 0.4 s)
constexpr float kNear = 10.0f;  // no body comes nearer to another than this (DC1 kWalkHoldBack)
constexpr float kLast = 40.0f;  // this near the way's end a body walks to a spot of its own
constexpr float kPace = 1.2f;   // ... this far a step (the entrances' own last walks: 0.7 to 1.7)
constexpr int   kLongest = 90;  // the last walk's most steps
constexpr int   kSamples = 900;
constexpr int   kCalls = 64;
constexpr char  kStand[] = "\x97\xA7\x82\xBF"; // "stand" and "walk", every hero's own (as fish_body.cpp's)
constexpr char  kWalk[] = "\x95\xE0\x82\xAB";

struct Sample {
    float pos[3]{};
    float yaw = 0.0f;
    int   calls = 0; // the motion calls given by then
    int   foot = -1; // its footsteps' sound
};
struct Call {
    char  name[48]{};
    int   type = 0;
    float blend = -1.0f;
};
struct Pack {
    char path[96]{};
    char name[32]{};
};
enum class Phase : unsigned char { kNone, kOpens, kRuns, kOver }; // kOpens: the floor is loaded, its script has not moved the body yet

// SHARED, lifetime: floor. The floor's entrance: whose body its event moves, the trail that body leaves, the motion pack each hero has for
// it. Written by the step alone, the same on every copy. sum: carried.
struct Trail {
    std::optional<PlayerNo>            lead;
    Phase                              phase = Phase::kNone;
    bool                               cut = false;    // the event was skipped
    bool                               carried = true; // the body has only stood so far: what moves it carries it (the last dungeon's platform)
    int                                stack = -1;     // the event's memory the script loaded its body's pack into
    int                                samples = 0;
    int                                calls = 0;
    std::array<Sample, kSamples>       sample{};
    std::array<Call, kCalls>           call{};
    std::array<Pack, HeroId::kCount>   pack{};
};
Trail g_trail;

// A player's way in: where on the trail it is, and its last walk to a spot of its own.
struct Walk {
    bool  on = false;
    bool  last = false;   // on its last walk
    bool  stands = false; // it waits for the one ahead
    bool  packed = false; // its hero's pack is in its body
    int   turn = 0;       // its place in the order: 1 is the first after the body the script moves
    int   at = 0;         // its sample
    int   played = 0;     // the motion calls it was given
    int   steps = 0;      // of its last walk
    float off[2]{};       // how far beside its sample it goes
    float spot[3]{};
};
// SHARED, lifetime: floor. Each player's way in, by its row. Written by the step alone, the same on every copy. sum: carried.
std::array<Walk, kMaxPlayers> g_walks;

Walk &WalkOf(PlayerNo player) {
    return g_walks[static_cast<std::size_t>(player.row())];
}

const Sample &SampleAt(int at) {
    return g_trail.sample[static_cast<std::size_t>(std::clamp(at, 0, kSamples - 1))];
}

const Sample &Newest() {
    return SampleAt(g_trail.samples - 1);
}

bool AnyWalks() {
    return std::ranges::any_of(g_walks, &Walk::on);
}

bool EventRuns() {
    return DngStatus.mode == DNG_STATUS_EVENT || DngStatus.mode == DNG_STATUS_EVENT_MENU;
}

// The players for which `here` holds, in the entrance's order: Max, then Monica (plan.md 8), then the badges by their players' numbers.
template <class Fn> std::vector<PlayerNo> InOrder(Fn &&here) {
    std::vector<PlayerNo> order;
    for (const std::optional<HeroId> person : {Character::Max().Person(), Character::Monica().Person(), std::optional<HeroId>()}) {
        for (PlayerNo player : AllPlayers()) {
            if (here(player) && roster::In(player) && roster::PersonOf(player) == person) {
                order.push_back(player);
            }
        }
    }
    return order;
}

std::array<float, 3> PlaceOf(CCharacter2 *body) {
    alignas(16) float pos[4]{};
    body->GetPosition(pos);
    return {pos[0], pos[1], pos[2]};
}

float YawOf(CCharacter2 *body) {
    alignas(16) float rotation[4]{};
    body->GetRotation(rotation);
    return rotation[1];
}

void Put(CCharacter2 *body, float x, float y, float z, float yaw) {
    alignas(16) float pos[4] = {x, y, z, 1.0f};
    alignas(16) float turn[4] = {0.0f, yaw, 0.0f, 0.0f};
    body->SetPosition(pos);
    body->SetRotation(turn);
}

// A motion as the event's script gives one: the game's own routine, its first handle on this body for the call.
void Give(CCharacter2 *body, const Call &call) {
    CEoh      &handle = EventObjHandleMother.eoh[0];
    const CEoh kept = handle;
    char       name[sizeof call.name];
    std::copy(std::begin(call.name), std::end(call.name), name);
    handle.type = EOH_TYPE_CHARA;
    handle.chara = body;
    EventObjHandleMother.SetMotion(0, name, call.type, call.blend);
    handle = kept;
}

void Give(CCharacter2 *body, std::string_view motion) {
    Call call;
    motion.copy(call.name, sizeof call.name - 1);
    Give(body, call);
}

// Behind a body turned that way, its turn's steps of kNear.
void Behind(Walk &walk, float yaw) {
    walk.off[0] = -std::sin(yaw) * kNear * static_cast<float>(walk.turn);
    walk.off[1] = -std::cos(yaw) * kNear * static_cast<float>(walk.turn);
}

void PutAtSample(CCharacter2 *body, Walk &walk) {
    const Sample &sample = SampleAt(walk.at);
    Put(body, sample.pos[0] + walk.off[0], sample.pos[1], sample.pos[2] + walk.off[1], sample.yaw);
    body->sound_info.foot_sound_id = sample.foot;
    if (walk.stands && walk.played > 0) { // (on again after a wait: the motion it was in)
        Call again = g_trail.call[static_cast<std::size_t>(walk.played - 1)];
        again.blend = -1.0f;
        Give(body, again);
    }
    walk.stands = false;
    for (; walk.played < sample.calls; ++walk.played) {
        Give(body, g_trail.call[static_cast<std::size_t>(walk.played)]);
    }
}

// A walker is one no more, wherever it is: it stands, the entrance's motions out of its body.
void Rests(Walk &walk, CCharacter2 *body) {
    if (walk.packed) {
        body->DeleteExtMotion(); // (the event's memory it lies in is the next event's)
    }
    Give(body, kStand);
    body->sound_info.foot_sound_id = -1; // (as the entrance's script leaves its own body's)
    walk = Walk{};
}

void Ends(PlayerNo player, Walk &walk, CCharacter2 *body) {
    Rests(walk, body);
    LogLine("players: player %d has walked in", player.number());
}

// The bodies a walker keeps clear of: the one the script moves while it does, and everyone who walks in before it.
std::vector<CCharacter2 *> Ahead(const Walk &walk) {
    std::vector<CCharacter2 *> bodies;
    if (g_trail.lead && g_trail.phase == Phase::kRuns) {
        bodies.push_back(BodyOf(*g_trail.lead));
    }
    for (PlayerNo player : AllPlayers()) {
        if (const Walk &earlier = WalkOf(player); earlier.on && earlier.turn < walk.turn) {
            bodies.push_back(BodyOf(player));
        }
    }
    std::erase(bodies, nullptr);
    return bodies;
}

// The script's body was carried this step, standing (the platform): everyone rides with it.
bool Rides() {
    if (g_trail.phase != Phase::kRuns || !g_trail.carried || g_trail.samples < 2) {
        return false;
    }
    const Sample &now = Newest(), &before = SampleAt(g_trail.samples - 2);
    return std::hypot(now.pos[0] - before.pos[0], now.pos[2] - before.pos[2]) > 0.01f;
}

// One step along the trail: on once the body before it is far enough ahead, waiting while a step on would bring it too near. In the air it
// cannot wait, so it is put aside by as much as it must.
void Follow(Walk &walk, CCharacter2 *body) {
    const int newest = g_trail.samples - 1;
    if (Rides()) {
        walk.at = newest;
        Behind(walk, Newest().yaw);
        PutAtSample(body, walk);
        return;
    }
    if (walk.at >= newest || (g_trail.phase == Phase::kRuns && newest - walk.at < kGap * walk.turn)) {
        return;
    }
    const Sample &from = SampleAt(walk.at), &to = SampleAt(walk.at + 1);
    const float   moves = std::hypot(to.pos[0] - from.pos[0], to.pos[2] - from.pos[2]);
    const float   beside = std::hypot(walk.off[0], walk.off[1]);
    const float   keeps = beside > 0.0f ? std::max(0.0f, beside - 0.5f * moves) / beside : 0.0f; // (into the steps of the one ahead)
    float         off[2] = {walk.off[0] * keeps, walk.off[1] * keeps};
    const auto    here = PlaceOf(body);
    for (CCharacter2 *body_ahead : Ahead(walk)) {
        const auto  there = PlaceOf(body_ahead);
        const float dx = to.pos[0] + off[0] - there[0], dy = to.pos[1] - there[1], dz = to.pos[2] + off[1] - there[2];
        const float near = std::hypot(dx, dy, dz);
        if (near >= kNear || near >= std::hypot(here[0] - there[0], here[1] - there[1], here[2] - there[2])) {
            continue;
        }
        if (std::fabs(to.pos[1] - from.pos[1]) < 0.5f) {
            if (!walk.stands) {
                Give(body, kStand);
                walk.stands = true;
            }
            return;
        }
        const float flat = std::hypot(dx, dz), needs = std::sqrt(kNear * kNear - dy * dy);
        const float x = flat > 0.1f ? dx / flat : -std::sin(to.yaw), z = flat > 0.1f ? dz / flat : -std::cos(to.yaw);
        off[0] += x * (needs - flat);
        off[1] += z * (needs - flat);
    }
    ++walk.at;
    walk.off[0] = off[0];
    walk.off[1] = off[1];
    PutAtSample(body, walk);
}

// A spot of the walker's own: where it stands if that is clear of everyone and of the spots the others walk to, else a free one beside it.
std::array<float, 3> OwnSpot(PlayerNo player, CCharacter2 *body, float yaw) {
    const auto        here = PlaceOf(body);
    alignas(16) float spot[4] = {here[0], here[1], here[2], 1.0f};
    if (SpotIsHeld(player, here.data())) {
        FreeSpotBeside(player, here.data(), yaw, spot); // (none: it stays where it is)
    }
    return {spot[0], spot[1], spot[2]};
}

// The way's end is near: it walks to its own spot.
void LastWalk(PlayerNo player, Walk &walk, CCharacter2 *body) {
    const auto spot = OwnSpot(player, body, Newest().yaw);
    std::ranges::copy(spot, walk.spot);
    walk.last = true;
    walk.stands = false;
    Give(body, kWalk);
}

void StepLast(PlayerNo player, Walk &walk, CCharacter2 *body) {
    auto        here = PlaceOf(body);
    const float yaw = Newest().yaw;
    const float dx = walk.spot[0] - here[0], dz = walk.spot[2] - here[2], far = std::hypot(dx, dz);
    if (far <= kPace) {
        Put(body, walk.spot[0], walk.spot[1], walk.spot[2], yaw);
        Ends(player, walk, body);
        return;
    }
    if (++walk.steps > kLongest) { // (someone stands in its way: where it got to)
        Ends(player, walk, body);
        return;
    }
    here[0] += dx / far * kPace;
    here[1] += (walk.spot[1] - here[1]) * kPace / far;
    here[2] += dz / far * kPace;
    for (PlayerNo each : AllPlayers()) { // (round whoever stands in the way)
        CCharacter2 *const body_there = each != player ? BodyOf(each) : nullptr;
        if (body_there == nullptr) {
            continue;
        }
        const auto  there = PlaceOf(body_there);
        const float ox = here[0] - there[0], oz = here[2] - there[2], flat = std::hypot(ox, oz);
        if (flat > 0.1f && flat < kNear && std::fabs(here[1] - there[1]) < kNear) {
            here[0] = there[0] + ox / flat * kNear;
            here[2] = there[2] + oz / flat * kNear;
        }
    }
    const float left = far / kPace; // (the steps left: it turns to its way, and over the last ones as everyone stands)
    const float now = YawOf(body), wants = left < 8.0f ? yaw : std::atan2(dx, dz);
    Put(body, here[0], here[1], here[2], mgAngleLimit(now + mgAngleLimit(wants - now) / std::clamp(left, 1.0f, 4.0f)));
}

// The script moves its body for the first time: everyone else here walks in after it.
void Opens() {
    int turn = 0;
    g_trail.phase = Phase::kRuns;
    for (PlayerNo player : InOrder([](PlayerNo each) { return BodyOf(each) != nullptr; })) {
        if (player == *g_trail.lead) {
            continue;
        }
        WalkOf(player) = Walk{.on = true, .turn = ++turn};
        LogLine("players: player %d walks in, %d steps after player %d", player.number(), kGap * turn, g_trail.lead->number());
    }
}

// The script's body as this step has it; true: the walkers are put behind it, at the way's start and where a skip cut it.
bool Record(CCharacter2 *body) {
    const auto   here = PlaceOf(body);
    const Sample sample{{here[0], here[1], here[2]}, YawOf(body), g_trail.calls, body->sound_info.foot_sound_id};
    bool         anew = g_trail.samples == 0;
    if (!anew) {
        anew = PutThere(std::to_array(Newest().pos), here); // (the script moved it further than a step: its way was cut short, the skip)
        g_trail.cut = g_trail.cut || anew;
    }
    g_trail.samples = std::min(g_trail.samples + 1, kSamples); // (a full trail: its last sample goes with the body, which has long stood)
    g_trail.sample[static_cast<std::size_t>(g_trail.samples - 1)] = sample;
    return anew;
}

const Pack &PackOf(PlayerNo player) {
    const std::optional<Character> character = roster::CharacterOf(player); // (a badge's: its form's, which no entrance fills)
    return g_trail.pack[static_cast<std::size_t>(character ? character->OwnBody().chr_no() : 0)];
}

// Each walker's own pack for this entrance, in its pass, so it goes into its own body, into the memory the script has just filled.
void LoadPacks() {
    if (g_trail.stack < 0) {
        return;
    }
    EachMemberPass(
        [](std::optional<PlayerNo> player) {
            if (!player) {
                return;
            }
            Pack             pack = PackOf(*player); // (the loader takes a name it may write)
            const auto       read = dc2::event::ReadFile(pack.path);
            auto            *data = reinterpret_cast<unsigned int *>(read.Bytes().data());
            mgCMemory *const stack = EventScene->GetStack(g_trail.stack);
            const bool       loaded = data != nullptr && stack != nullptr && _LOAD_MOTION_sub(g_trail.stack, pack.name, 0, data) != 0;
            WalkOf(*player).packed = loaded;
            LogLine("players: the entrance's motions %s for player %d: %s, room left %d", pack.path, player->number(), loaded ? "loaded" : "not loaded",
                    stack != nullptr ? stack->stGetRest() : -1);
        },
        [](PlayerNo player) { return WalkOf(player).on && !WalkOf(player).packed && PackOf(player).path[0] != '\0'; });
    g_trail.stack = -1;
}

// The entrance's event is over: the one it moved has its control back, as alone. The others walk on to their spots.
void Over() {
    g_trail.phase = Phase::kOver;
    for (PlayerNo player : AllPlayers()) {
        Walk                &walk = WalkOf(player);
        CActionChara *const  body = walk.on ? BodyOf(player) : nullptr;
        if (body == nullptr) {
            continue;
        }
        if (walk.packed) { // (the next event takes the memory the pack lies in)
            body->DeleteExtMotion();
            walk.packed = false;
        }
        const bool cut = g_trail.cut;
        if (cut) { // (the skip: the entrance is over for everyone, each at its spot)
            LastWalk(player, walk, body);
            Put(body, walk.spot[0], walk.spot[1], walk.spot[2], Newest().yaw);
            body->ResetDAPosition();
            Ends(player, walk, body);
        }
        CameraBehind(player, PlaceOf(body).data(), YawOf(body));
    }
}

// The checksum's per-player part "walks in".
void WalkPart(PlayerNo player, state::Fields &fields) {
    const Walk &walk = WalkOf(player);
    const int   state[] = {walk.on, walk.last, walk.stands, walk.packed, walk.turn, walk.at, walk.played, walk.steps};
    const int   trail[] = {g_trail.lead == player ? 1 : 0, static_cast<int>(g_trail.phase), g_trail.samples, g_trail.calls};
    fields.Field("state", state, sizeof state);
    fields.Field("off", walk.off, sizeof walk.off);
    fields.Field("spot", walk.spot, sizeof walk.spot);
    fields.Field("trail", trail, sizeof trail);
}

// One walker's step.
void StepWalk(PlayerNo player, Walk &walk, CCharacter2 *body) {
    if (g_trail.samples == 0) { // (the way went with the player who led it: it stands where it got to, on a spot of its own: they walk nearer than they stand)
        const float yaw = YawOf(body);
        const auto  spot = OwnSpot(player, body, yaw);
        Put(body, spot[0], spot[1], spot[2], yaw);
        body->ResetDAPosition();
        Ends(player, walk, body);
        return;
    }
    if (walk.last) {
        StepLast(player, walk, body);
        return;
    }
    Follow(walk, body);
    if (g_trail.phase != Phase::kOver) {
        return;
    }
    const Sample &at = SampleAt(walk.at), &end = Newest();
    const bool    level = std::fabs(at.pos[1] - end.pos[1]) < 4.0f;
    if (walk.at >= g_trail.samples - 1 || (level && std::hypot(at.pos[0] - end.pos[0], at.pos[2] - end.pos[2]) <= kLast)) {
        LastWalk(player, walk, body);
    }
}

} // namespace

std::optional<PlayerNo> Begins(int stage, int floor) {
    g_trail = Trail{};
    g_walks = {};
    const bool                  starts = !Resident(); // (the floor's bodies may not stand here yet: bodies.cpp PlaysHere)
    const std::vector<PlayerNo> order =
        InOrder([&](PlayerNo player) { return starts ? roster::In(player) && !SessionRow(player).away.away : InPlace(player); });
    if (order.size() < 2) {
        return std::nullopt;
    }
    g_trail.lead = order.front();
    g_trail.phase = Phase::kOpens;
    for (const HeroId hero : {HeroId(HeroId::Kind::Max), HeroId(HeroId::Kind::Monica)}) {
        const EntranceMotions motions = EntranceMotionsOf(stage, floor, hero);
        Pack                 &pack = g_trail.pack[static_cast<std::size_t>(hero.chr_no())];
        if (motions.path.size() < sizeof pack.path && motions.name.size() < sizeof pack.name) {
            std::ranges::copy(motions.path, pack.path);
            std::ranges::copy(motions.name, pack.name);
        }
    }
    LogLine("players: floor %d of dungeon %d opens with its entrance: player %d first, %d in all", floor, stage, order.front().number(),
            static_cast<int>(order.size()));
    return order.front();
}

void Step() {
    if (g_trail.phase == Phase::kNone && !AnyWalks()) {
        return;
    }
    CCharacter2 *const lead = g_trail.lead ? BodyOf(*g_trail.lead) : nullptr;
    const bool         runs = EventRuns() && lead != nullptr;
    if (g_trail.phase == Phase::kOpens) {
        if (!runs) {
            g_trail = Trail{}; // (it ended before it moved anyone)
            return;
        }
        if (g_trail.calls == 0) {
            return;
        }
        Opens();
    }
    // (a skipped scene may put its player inside only as it ends: the others go there with it, or they stay outside the floor)
    const bool ends = g_trail.phase == Phase::kRuns && !runs;
    if (g_trail.phase == Phase::kRuns &&
        (runs || (lead != nullptr && g_trail.samples > 0 && WalkersPutThere(g_trail.cut, std::to_array(Newest().pos), PlaceOf(lead))))) {
        const bool anew = Record(lead);
        if (runs) {
            LoadPacks();
        }
        for (PlayerNo player : AllPlayers()) {
            Walk               &walk = WalkOf(player);
            CActionChara *const body = walk.on ? BodyOf(player) : nullptr;
            if (anew && body != nullptr) {
                walk.at = g_trail.samples - 1;
                walk.played = std::max(0, g_trail.calls - 1);
                Behind(walk, Newest().yaw);
                PutAtSample(body, walk);
                body->ResetDAPosition();
            }
        }
    }
    if (ends) {
        Over();
    }
    for (int turn = 1; turn <= kMaxPlayers; ++turn) { // (each keeps clear of those before it, where they are by now)
        for (PlayerNo player : AllPlayers()) {
            Walk               &walk = WalkOf(player);
            CActionChara *const body = walk.on && walk.turn == turn ? BodyOf(player) : nullptr;
            if (body != nullptr) {
                StepWalk(player, walk, body);
            }
        }
    }
    if (g_trail.phase == Phase::kOver && !AnyWalks()) {
        g_trail = Trail{};
    }
}

bool WalksOn(PlayerNo player) {
    return WalkOf(player).on && !EventRuns();
}

void ComesIn(PlayerNo player) {
    CActionChara *const body = BodyOf(player);
    if (g_trail.phase != Phase::kOver || body == nullptr || !AnyWalks()) {
        return;
    }
    int turn = 0;
    for (const Walk &walk : g_walks) {
        turn = walk.on ? std::max(turn, walk.turn) : turn;
    }
    if (turn >= kMaxPlayers) {
        return;
    }
    Walk &walk = WalkOf(player);
    walk = Walk{.on = true, .turn = turn + 1};
    PutAtSample(body, walk);
    body->ResetDAPosition();
    LogLine("players: player %d comes in while others walk in: it walks in too", player.number());
}

ControlWaits::ControlWaits(std::optional<PlayerNo> player) {
    set_ = player && WalksOn(*player) && BattleAreaScene != nullptr && (BattleAreaScene->pause_flag & DNG_PAUSE_PLAYER_CONTROL) == 0;
    if (set_) {
        BattleAreaScene->pause_flag |= DNG_PAUSE_PLAYER_CONTROL;
    }
}

ControlWaits::~ControlWaits() {
    if (set_) {
        BattleAreaScene->pause_flag &= ~DNG_PAUSE_PLAYER_CONTROL;
    }
}

void ResetTrail(PlayerNo player) {
    if (!g_trail.lead || g_trail.lead == player) {
        g_trail = Trail{};
    }
}

std::optional<std::array<float, 3>> HeadsFor(PlayerNo player) {
    const Walk &walk = WalkOf(player);
    return walk.on && walk.last ? std::optional(std::array<float, 3>{walk.spot[0], walk.spot[1], walk.spot[2]}) : std::nullopt;
}

void GoesOut(PlayerNo player) {
    if (CActionChara *const body = BodyOf(player); WalkOf(player).on && body != nullptr) {
        Rests(WalkOf(player), body);
    }
    WalkOf(player) = Walk{};
}

void ResetWalk(PlayerNo player) {
    WalkOf(player) = Walk{};
}

void Start() {
    state::AddPlayerPart("walks in", WalkPart);
}

} // namespace coop::entrance

using namespace coop;

// CEohMother::SetMotion (event_func.cpp), first line: a script gives a body a motion. The ones the entrance's own body gets are its trail's.
void CoopSeamEventMotion(int slot, const char *name, int type, float blend) {
    auto &trail = entrance::g_trail;
    if ((trail.phase != entrance::Phase::kOpens && trail.phase != entrance::Phase::kRuns) || !trail.lead || name == nullptr || slot < 0 ||
        slot >= EOH_NUM || trail.calls >= entrance::kCalls) {
        return;
    }
    const CEoh &handle = EventObjHandleMother.eoh[slot];
    if (handle.type != EOH_TYPE_CHARA || handle.chara == nullptr || handle.chara != BodyOf(*trail.lead)) {
        return;
    }
    const std::string_view motion(name);
    entrance::Call        &call = trail.call[static_cast<std::size_t>(trail.calls)];
    if (motion.size() >= sizeof call.name) {
        return;
    }
    call = entrance::Call{};
    motion.copy(call.name, motion.size());
    call.type = type;
    call.blend = blend;
    ++trail.calls;
    trail.carried = trail.carried && motion.ends_with(entrance::kStand);
}

// _LOAD_MOTION_sub (event_func.cpp), first line: the script loads motions into a scene's body. Into the player's (slot 0) as an entrance
// opens: everyone who walks in after it needs its own hero's (LoadPacks, at the next step of the bodies, outside this pass).
void CoopSeamEventMotionPack(int stack_no, int chara_no) {
    auto &trail = entrance::g_trail;
    if (chara_no == 0 && trail.lead && PassingPlayer() == trail.lead &&
        (trail.phase == entrance::Phase::kOpens || (trail.phase == entrance::Phase::kRuns && trail.samples > 0))) {
        trail.stack = stack_no;
    }
}
