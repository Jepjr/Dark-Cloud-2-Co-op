// fish_body.cpp: see fish_body.hpp. The sums are debug\notes\mockups\make\fishrig.py's, as the design measured them. Jep, 2026-12-19.
#include "coop/players/fish_body.hpp"
#include "coop/players/fisher_slot.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/chase.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/pose_sums.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/stand_in.hpp"
#include "coop/players/swing_body.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

using namespace pose;

// The motions the fisher walks and runs by in its own clips, and those the sub game plays before its rod is out (fishing.cpp, cp932).
constexpr const char *kWalk = "\x82\xC2\x82\xE8\x8A\xC6\x8E\x9D\x82\xBF\x95\xE0\x82\xAB";
constexpr const char *kRun = "\x82\xC2\x82\xE8\x8A\xC6\x8E\x9D\x82\xBF\x91\x96\x82\xE8";
constexpr const char *kRummage = "\x82\xB2\x82\xBB\x82\xB2\x82\xBB";
constexpr const char *kStand = "\x97\xA7\x82\xBF";
constexpr const char *kOwnWalk = "\x95\xE0\x82\xAB";
constexpr const char *kOwnRun = "\x91\x96\x82\xE8";

// The lead's right grip is within 8.1 of the rod's hold in every two-handed move, and beyond 11.8 once it has let go (measured over all 21
// clips): held whole inside the first, not at all past the second, and never let go faster than kLetGo a step.
constexpr float kHeldWithin = 8.5f, kFreePast = 11.5f, kLetGo = 0.08f;
constexpr float kBlend = 0.1f; // (the pose's weights while the lead's own motion blends: CCharacter2::NormalDrive's first)

// SHARED, lifetime: floor. By the row of who fishes by it: the lead's body, its motions and its texture table, from the fishing's start to its end.
// sum: none: carried: the fishing's own words name them (the hero that fishes, its hand, the rod's hold).
mgCMemory g_lead_arenas[kMaxPlayers];

// The lead's model as this copy loaded it into that arena at the fishing's start, or for a state with the fishing in it. The fisher's rest is read
// from its own body at each fishing.
struct Kit {
    StandIn in; // the lead
    Rig     from, to;
    Poses   led, own, pose; // Solve's scratch, each written whole before it is read
    bool    ready = false;
};
// SHARED, lifetime: process. Read from the file and the body, the same on every copy of a place (one disc: a PAL and a USA copy never share a session);
// what moves of the lead lies in its arena.
std::unique_ptr<Kit> g_kit[kMaxPlayers]; // by the row of who fishes by it

// Who fishes by the lead, and the step's own weights: the same on every copy of the place (its moves are the game's fishing's, run in the
// fisher's pass). It goes with a state: what it points to lies in the bodies' memory and the lead's.
struct FishBody {
    std::optional<PlayerNo>            player;
    CCharacter2                       *body = nullptr;
    mgCFrame                          *root = nullptr;
    Tree                               frames{}, lead_frames{};
    std::array<KeptFrame, kMostFrames> kept{};
    KeptFrame                          rod, held;
    bool                               seated = false;
    float                              full = 0.0f, arms = 0.0f, hold = 0.0f;
    const CHRINFO_KEY_SET             *last = nullptr;
    V3                                 ankle[2], grip_want; // where this step wanted them, in the model (FishBodyNow)
    float                              lead_fingers = 0.0f;
};
// SHARED, lifetime: floor. By the fisher's row (above).
FishBody g_fish_body[kMaxPlayers];
// SHARED, lifetime: tick. One of the sub game's routines runs already, in a fisher's pass (CoopSeamSubGameBody).
bool g_fish_routing = false;

FishBody &BodyFor(PlayerNo player) {
    return g_fish_body[player.row()];
}
std::unique_ptr<Kit> &KitOf(PlayerNo player) {
    return g_kit[player.row()];
}

// ---- the kit ----
bool Lives(const Kit &kit) { // (its memory may have been let go, or another copy's state be in)
    return kit.ready && kit.in.seat.Resource().Get() == kit.in.body;
}

void LetGo(PlayerNo player) {
    if (Kit *const kit = KitOf(player).get(); kit != nullptr) {
        kit->ready = false;
        kit->in.seat.Initialize();
        kit->in.body = nullptr;
    }
    g_lead_arenas[player.row()].stSetBuffer(nullptr, 0);
}

Kit *ReadyKit(PlayerNo player) {
    std::unique_ptr<Kit> &own = KitOf(player);
    const std::string lead_file = HeroModelFile(HeroId(HeroId::Kind::Max), CurrentPlace() == Place::kTown);
    if (own != nullptr && own->in.file == lead_file && Lives(*own)) {
        return own.get();
    }
    if (lead_file.empty()) {
        return nullptr;
    }
    const auto began = std::chrono::steady_clock::now(); // (for the line below alone)
    if (own == nullptr) {
        own = std::make_unique<Kit>();
    }
    Kit       &kit = *own;
    mgCMemory &memory = g_lead_arenas[player.row()];
    kit.ready = false;
    if (!LoadStandIn(kit.in, lead_file, memory)) {
        return nullptr;
    }
    std::string why = ReadRig(kit.in.body->CObjectFrame::frame, kit.from);
    why = why.empty() && (kit.from.rod < 0 || kit.from.held < 0) ? "no rod frame or no catch frame" : why;
    if (!why.empty()) {
        LogLine("players: the fisher's body: no lead from %s: %s", lead_file.c_str(), why.c_str());
        return nullptr;
    }
    kit.ready = SeatStandIn(kit.in, memory);
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - began;
    LogLine("players: the fisher's body: the lead %s loaded in %.1f ms: %d frames, %d quadwords", lead_file.c_str(), took.count(), kit.from.count,
            memory.stGetUsed());
    return kit.ready ? &kit : nullptr;
}

// ---- the frames ----
void Write(mgCFrame *frame, const Pose &local, KeptFrame &kept) {
    sceVu0FMATRIX matrix;
    ToMatrix(local, matrix);
    WriteFrame(frame, matrix, kept);
}

// The motion is that one, or c01_fishing's own copy of it ("ex" before its name).
bool Is(const CHRINFO_KEY_SET *key, const char *name) {
    return key != nullptr && std::strcmp(key->name + (std::strncmp(key->name, "ex", 2) == 0 ? 2 : 0), name) == 0;
}

// The body still is the one the fishing began on (a costume's change or a reload makes another: the routines bind it anew).
bool Stands(PlayerNo player) {
    const FishBody &fish = BodyFor(player);
    return fish.player && KitOf(player) != nullptr && KitOf(player)->ready && fish.body->CObjectFrame::frame == fish.root;
}

void Solve(PlayerNo player, bool stepped) {
    FishBody          &fish = BodyFor(player);
    Kit               &kit = *KitOf(player);
    const Rig         &from = kit.from, &to = kit.to;
    const CCharacter2 &lead = *kit.in.body;
    Poses             &led = kit.led, &own = kit.own, &pose = kit.pose;

    // how much of the pose is the lead's, eased as the lead's own motion is
    const bool rod_out = lead.now_key != nullptr && !Is(lead.now_key, kStand) && !Is(lead.now_key, kRummage);
    const bool walks = Is(lead.now_key, kWalk) || Is(lead.now_key, kRun);
    const bool blends = lead.posed_key != lead.now_key;
    const bool cut = lead.now_key != fish.last && !blends; // (a motion begun with no blend: so does the pose)
    if (stepped) {
        const auto ease = [&](float &weight, float want) { weight = cut ? want : std::clamp(want, weight - kBlend, weight + kBlend); };
        ease(fish.arms, rod_out ? 1.0f : 0.0f);
        ease(fish.full, rod_out && !walks ? 1.0f : 0.0f);
    }

    // the lead's pose and the fisher's own clip's, without what this wrote in them last
    PutFrameBack(FrameOf(fish.lead_frames, from.rod), fish.rod);
    PutFrameBack(FrameOf(fish.lead_frames, from.held), fish.held);
    for (int i = 0; i < from.count; ++i) {
        const Pose local = LocalOf(FrameOf(fish.lead_frames, i), i == 0);
        led[static_cast<std::size_t>(i)] = i == 0 ? local : On(led[static_cast<std::size_t>(from.parent[i])], local);
    }
    for (int i = 0; i < to.count; ++i) {
        PutFrameBack(FrameOf(fish.frames, i), fish.kept[static_cast<std::size_t>(i)]);
        own[static_cast<std::size_t>(i)] = LocalOf(FrameOf(fish.frames, i), i == 0);
    }

    const float leg = Limb(to, kLUpleg) / Limb(from, kLUpleg);
    const auto  lead_turn = [&](int role) -> const M3 & { return led[static_cast<std::size_t>(from.of[role])].turn; };
    const auto  turn = [&](int role) { return lead_turn(role) * Back(from.ref[role]) * to.ref[role]; };
    const auto  moved = [&](int role) { return At(to, to.stood, role) + (At(from, led, role) - At(from, from.stood, role)) * leg; };
    fish.ankle[0] = moved(kLFoot);
    fish.ankle[1] = moved(kRFoot);

    M3         held[kRoleCount];
    bool       holds[kRoleCount]{};
    const auto leg_to = [&](const V3 &hip, int top, const V3 &want) { // both leg bones, the knee bent so the ankle stands there
        const auto bone = [&](int role) {
            return Turned(turn(role), Turned(Back(to.stood[to.of[role]].turn), At(to, to.stood, role + 1) - At(to, to.stood, role)));
        };
        const V3 knee = hip + bone(top);
        M3       upper, lower;
        if (Bend(hip, knee, knee + bone(top + 1), want, upper, lower)) {
            held[top] = upper * turn(top);
            held[top + 1] = lower * turn(top + 1);
            holds[top] = holds[top + 1] = true;
        }
    };
    const auto share_of = [&](Part part) {
        return part == Part::kAbove || part == Part::kSwings ? 0.0f : part == Part::kArm ? fish.arms : fish.full;
    };
    const auto stand = [&] {
        M3 chest; // from where the lead's chest has it to the fisher's own: the arms go with the chest
        for (int i = 0; i < to.count; ++i) {
            Pose       &here = pose[static_cast<std::size_t>(i)];
            const Pose &clip = own[static_cast<std::size_t>(i)];
            const float share = share_of(to.part[i]);
            const int   role = to.role[i];
            if (i == 0) {
                here = clip;
                continue;
            }
            const Pose &parent = pose[static_cast<std::size_t>(to.parent[i])];
            here = On(parent, Mix(clip, to.rest[i], share));
            if (i == to.tail) { // (beside the head in the tree, and one with it)
                here = Mix(here, On(pose[static_cast<std::size_t>(to.of[kFace])], Under(to.stood[to.of[kFace]], to.stood[i])), share);
            }
            if (role < 0) {
                continue;
            }
            if (role == kCentre) {
                here.at = Mix(here.at, moved(kCentre), share);
            }
            if ((role == kLUpleg || role == kRUpleg) && !holds[role]) {
                leg_to(here.at, role, fish.ankle[role == kLUpleg ? 0 : 1]);
            }
            const M3 wanted = holds[role] ? held[role] : to.part[i] == Part::kArm ? chest * turn(role) : turn(role);
            here.turn = Mix(parent.turn * clip.turn, wanted, share);
            if (role == kSpine) {
                chest = here.turn * Back(turn(kSpine));
            }
        }
    };
    stand();

    // the rod, rigid in the left palm
    const Pose &left = pose[static_cast<std::size_t>(to.of[kLHand])];
    const Pose &lead_rod = led[static_cast<std::size_t>(from.rod)];
    const Pose  rod{left.turn * Back(to.ref[kLHand]) * from.ref[kLHand] * Back(lead_turn(kLHand)) * lead_rod.turn, left.at + Turned(left.turn, LeftPalm(to))};

    // the right hand at the lead's place on the rod while the lead holds it (DC1's ReachArm)
    const V3    on_rod = Turned(Back(lead_rod.turn), Grip(from, led) - lead_rod.at);
    const float holding = std::clamp((kFreePast - Length(on_rod)) / (kFreePast - kHeldWithin), 0.0f, 1.0f);
    if (stepped) {
        fish.hold = cut ? holding : std::clamp(holding, fish.hold - kLetGo, fish.hold + kLetGo);
    }
    fish.grip_want = rod.at + Turned(rod.turn, on_rod);
    if (const float pull = fish.hold * fish.arms; pull > 0.0f) {
        const V3 wrist = At(to, pose, kRHand);
        M3       upper, lower;
        if (Bend(At(to, pose, kRArm), At(to, pose, kRFarm), wrist, wrist + (fish.grip_want - Grip(to, pose)) * pull, upper, lower)) {
            held[kRArm] = upper * pose[static_cast<std::size_t>(to.of[kRArm])].turn;
            held[kRFarm] = lower * pose[static_cast<std::size_t>(to.of[kRFarm])].turn;
            holds[kRArm] = holds[kRFarm] = true;
            stand();
        }
    }

    for (int i = 1; i < to.count; ++i) {
        if (share_of(to.part[i]) > 0.0f) {
            Write(FrameOf(fish.frames, i), Under(pose[static_cast<std::size_t>(to.parent[i])], pose[static_cast<std::size_t>(i)]),
                  fish.kept[static_cast<std::size_t>(i)]);
        }
    }
    // the string's end, the fish's mouth: as far out of the fisher's fingertips as it is out of the lead's, by the hand's own turn, so as much
    // of the string is seen (a point by the hand's own frame lies inside a smaller hand: the owner, decision 148)
    const Pose &right = pose[static_cast<std::size_t>(to.of[kRHand])], &its = led[static_cast<std::size_t>(from.of[kRHand])];
    const V3    out = led[static_cast<std::size_t>(from.held)].at - Tips(from, led);
    const V3    end = Tips(to, pose) + Turned(right.turn * Back(to.ref[kRHand]) * from.ref[kRHand] * Back(its.turn), out);
    fish.lead_fingers = Length(out);
    if (fish.arms > 0.0f) {
        const auto parent_of = [&](int frame) { // where the lead's own frames carry it, as they are and not squared
            Pose at;
            for (int i = from.parent[frame]; i >= 0; i = from.parent[i]) {
                sceVu0FMATRIX matrix;
                if (i == 0) {
                    std::memcpy(matrix, FrameOf(fish.lead_frames, i)->trans_matrix, sizeof matrix);
                } else {
                    FrameOf(fish.lead_frames, i)->GetLocalMatrix(matrix);
                }
                at = On(AsIs(matrix), at);
            }
            return at;
        };
        Write(FrameOf(fish.lead_frames, from.rod), UnderAsIs(parent_of(from.rod), rod), fish.rod);
        Write(FrameOf(fish.lead_frames, from.held), UnderAsIs(parent_of(from.held), {its.turn, end}), fish.held);
    }
    fish.last = lead.now_key;
}

void Play(CCharacter2 &body, const char *motion) {
    char name[sizeof(CHRINFO_KEY_SET::name)];
    std::snprintf(name, sizeof name, "%s", motion);
    body.SetMotion(name, 0);
}

// The fisher's own clip under the pose: its walk and run with the lead's, its stand for everything else.
void OwnMotion(PlayerNo player) {
    CCharacter2 &body = *BodyFor(player).body, &lead = *KitOf(player)->in.body;
    const bool   walks = Is(lead.next_key, kWalk);
    Play(body, walks ? kOwnWalk : Is(lead.next_key, kRun) ? kOwnRun : kStand);
    if (walks) {
        body.SetStep(lead.GetStep()); // (the town's own walk sets either hero's step by the stick alike)
    }
}

void End(PlayerNo player) {
    FishBody &fish = BodyFor(player);
    if (Stands(player)) {
        for (int i = 0; i < KitOf(player)->to.count; ++i) {
            PutFrameBack(FrameOf(fish.frames, i), fish.kept[static_cast<std::size_t>(i)]);
        }
        Play(*fish.body, kStand); // (as sgExitFishing leaves the one it ran on)
        LogLine("players: player %d's fishing in its own body ends", fish.player->number());
    }
    fish = FishBody{};
    LetGo(player);
}

// The body in the fisher's slot and the lead's frames, when the body has no hand for the rod. False: the game's own fishing.
bool Bind(PlayerNo player) {
    CScene *const scene = PlaceScene();
    CCharacter2  *body = scene != nullptr ? scene->GetCharacter(scene->player_chara) : nullptr;
    char          rod_frame[16];
    std::snprintf(rod_frame, sizeof rod_frame, "%s", kRodFrame);
    if (!roster::In(player) || body == nullptr || body->CObjectFrame::frame == nullptr ||
        body->CObjectFrame::frame->SearchFrame(rod_frame) != nullptr) {
        return false;
    }
    Kit *const kit = ReadyKit(player);
    if (kit == nullptr) {
        return false;
    }
    FishBody   &fish = BodyFor(player);
    std::string why = ReadRig(body->CObjectFrame::frame, kit->to);
    why = why.empty() && (kit->to.palm < 0 || kit->to.tail < 0) ? "no palm or no hair root" : why;
    why = why.empty() && (Frames(body->CObjectFrame::frame, -1, fish.frames, nullptr, 0) != kit->to.count ||
                          Frames(kit->in.body->CObjectFrame::frame, -1, fish.lead_frames, nullptr, 0) != kit->from.count)
              ? "its frames changed"
              : why;
    if (!why.empty()) {
        LogLine("players: player %d has no fishing body: %s", player.number(), why.c_str());
        return false;
    }
    LogLine("players: player %d's body read for the fishing: %d frames, all %d roles, leg %.3f, hand %.3f", player.number(), kit->to.count,
            static_cast<int>(kRoleCount), Limb(kit->to, kLUpleg) / Limb(kit->from, kLUpleg), HandSize(kit->to) / HandSize(kit->from));
    fish.kept = {};
    fish.player = player;
    fish.body = body;
    fish.root = body->CObjectFrame::frame;
    return true;
}

// As a fishing starts in the player's pass: the lead from the same beginning on every copy, whatever it last played.
void Begin(PlayerNo player) {
    End(player);
    if (!Bind(player)) {
        return;
    }
    const Kit   &kit = *KitOf(player);
    CCharacter2 &lead = *kit.in.body;
    for (int i = 0; i < kit.from.count; ++i) {
        sceVu0FMATRIX rest;
        ToMatrix(kit.from.rest[i], rest);
        FrameOf(BodyFor(player).lead_frames, i)->SetTransMatrix(rest);
    }
    lead.DeleteExtMotion(); // (and its first motion from its first frame)
    lead.step = lead.now_key != nullptr ? lead.now_key->step : 0.0f;
    lead.motion_status = CHARA_MOTION_STATUS_START;
    LogLine("players: player %d fishes in its own body, by the unseen lead", player.number());
}

CSceneCharacter *FisherSlot() {
    CScene *const scene = PlaceScene();
    return scene != nullptr && scene->GetCharacter(scene->player_chara) != nullptr ? &scene->chara[scene->player_chara] : nullptr;
}

} // namespace

FisherBodyIn::FisherBodyIn() {
    CSceneCharacter *const        slot = FisherSlot();
    const std::optional<PlayerNo> player = InPass() ? PassingPlayer() : std::nullopt;
    if (!player || !Stands(*player) || BodyFor(*player).seated || slot == nullptr || slot->Resource().Get() != BodyFor(*player).body) {
        return;
    }
    in_ = player;
    BodyFor(*player).seated = true;
    StandIn &lead = KitOf(*player)->in;
    SamePlace(*BodyFor(*player).body, *lead.body);
    lead.body->UpdatePosition();
    ExchangeSlot(*slot, lead.seat);
}

FisherBodyIn::~FisherBodyIn() {
    if (!in_) {
        return;
    }
    StandIn &lead = KitOf(*in_)->in;
    ExchangeSlot(PlaceScene()->chara[PlaceScene()->player_chara], lead.seat);
    BodyFor(*in_).seated = false;
    SamePlace(*lead.body, *BodyFor(*in_).body);
    OwnMotion(*in_);
    if (SubGameRunning() == 0) {
        End(*in_);
    }
}

const mgCMemory *LeadArena(PlayerNo player) {
    return BodyFor(player).player ? &g_lead_arenas[player.row()] : nullptr;
}

void ResetFishBody(PlayerNo player) {
    BodyFor(player) = FishBody{}; // (its body goes with it, or with the place: nothing of it is put back)
    LetGo(player);
}

std::optional<FishBodySays> FishBodyNow() {
    std::optional<PlayerNo> who; // (the lowest)
    for (const PlayerNo player : AllPlayers()) {
        if (!who && Stands(player) && BodyFor(player).arms > 0.0f) {
            who = player;
        }
    }
    if (!who) {
        return std::nullopt;
    }
    FishBody  &fish = BodyFor(*who);
    Kit       &kit = *KitOf(*who);
    const Rig &to = kit.to, &from = kit.from;
    const auto drawn = [](mgCFrame *frame) {
        sceVu0FMATRIX matrix;
        frame->GetLWMatrix(matrix);
        return PoseOf(matrix);
    };
    Poses      world; // the fisher's frames where they are drawn
    for (int i = 0; i < to.count; ++i) {
        world[static_cast<std::size_t>(i)] = drawn(FrameOf(fish.frames, i));
    }
    const auto  placed = [&](const V3 &in_model) { return On(world[0], Under(to.stood[0], {{}, in_model})).at; };
    const Pose &left = world[static_cast<std::size_t>(to.of[kLHand])], &face = world[static_cast<std::size_t>(to.of[kFace])];
    const V3    end = drawn(FrameOf(fish.lead_frames, from.held)).at;
    FishBodySays says;
    says.player = fish.player->number();
    if (const CHRINFO_KEY_SET *const key = kit.in.body->now_key; key != nullptr) {
        for (std::size_t i = 0; key->name[i] != 0 && 2 * i + 2 < sizeof says.motion; ++i) {
            std::snprintf(says.motion + 2 * i, 3, "%02x", static_cast<unsigned char>(key->name[i]));
        }
    }
    says.full = fish.full;
    says.rod = Length(drawn(FrameOf(fish.lead_frames, from.rod)).at - (left.at + Turned(left.turn, LeftPalm(to))));
    says.hold = fish.hold * fish.arms;
    says.reach = Length(placed(fish.grip_want) - Grip(to, world));
    says.fingers = Length(end - Tips(to, world));
    says.lead = fish.lead_fingers;
    float hook[4]{}, before[4]{};
    fisher::With(*fish.player, [&] { GetHariPos(hook, before); });
    says.fish = Length(V3{hook[0], hook[1], hook[2]} - end);
    says.ankles = std::max(Length(placed(fish.ankle[0]) - At(to, world, kLFoot)), Length(placed(fish.ankle[1]) - At(to, world, kRFoot)));
    for (int side = 0; side < 2; ++side) {
        const V3 wanted = placed(fish.ankle[side]), stands = At(to, world, side == 0 ? kLFoot : kRFoot);
        says.foot_wanted[side][0] = wanted.x;
        says.foot_wanted[side][1] = wanted.z;
        says.foot_stands[side][0] = stands.x;
        says.foot_stands[side][1] = stands.z;
    }
    // the long hair is the body's first cloth: its links, which it takes out of the tree and stands in the world (dynamicanime.cpp dynFRAME_POSE)
    CDynamicAnime *const hair = fish.body->dynamic_anime_num > 0 ? fish.body->dynamic_anime : nullptr;
    for (int i = 0, links = 0; hair != nullptr && i < hair->frame_num; ++i) {
        const DA_FRAME_POSE *const link = hair->pGetFramePose(i);
        if (hair->GetFrame(i) == nullptr || link->type != DA_FRAME_POSE_BONE) {
            continue;
        }
        float a[4]{}, b[4]{}; // (a link stands between its first two points: FramePose)
        hair->GetInitVertex(link->vertex_id[0], a);
        hair->GetInitVertex(link->vertex_id[1], b);
        const V3    rest = (V3{a[0], a[1], a[2]} + V3{b[0], b[1], b[2]}) * 0.5f;
        const float off = Length(drawn(hair->GetFrame(i)).at - On(face, Under(to.stood[to.of[kFace]], {{}, rest})).at);
        (links++ == 0 ? says.tail : says.tail_end) = off;
    }
    return says;
}

} // namespace coop

using namespace coop;

// CCharacter2::Step (character.cpp), as its motion has posed it and before its hair and cloth step: the fisher's body takes the lead's pose, and in the buggy
// chase a player's its stand-in's.
void CoopSeamCharaPosed(CCharacter2 *character) {
    ChasePosed(character);
    SwingPosed(character);
    for (const PlayerNo player : AllPlayers()) {
        if (const FishBody &fish = BodyFor(player); fish.player && character == fish.body && Stands(player) && !fish.seated && !fisher::Held(player)) {
            CCharacter2 &lead = *KitOf(player)->in.body;
            SamePlace(*character, lead);
            lead.UpdatePosition();
            lead.NormalDrive();
            Solve(player, true);
        }
    }
}

// The sub game's routines of subgame.cpp but its loop (CoopSeamSubGameLoop), first: each in the fisher's pass with the lead in its slot.
// sgLoopSubGame2 ran outside every pass: the string went to the hand of whoever's body the scene held, the resident's, not the fisher's.
// type: the sub game as one starts, -1 for the loop's second half, 0 for the rest.
// In a pass: its player's. Outside every pass (the second half, a place's end): once for each fisher, lowest first.
int CoopSeamSubGameBody(int (*once)(int, SubGameInfo *), int type, SubGameInfo *info, int *answer) {
    const bool starts = type == SUBGAME_FISHING, second = type < 0;
    if (g_fish_routing) {
        return 0;
    }
    const auto run = [&](PlayerNo player) {
        g_fish_routing = true;
        if (starts) {
            fisher::Begins();
            Begin(player);
        } else if (BodyFor(player).player && !Stands(player) && !Bind(player)) {
            End(player);
        }
        {
            const FisherBodyIn in;
            const FishBody    &fish = BodyFor(player);
            if (second && fish.seated && KitOf(player)->in.body->now_key != fish.last) {
                Solve(player, false); // (InitCasting steps the hero itself: its frames are the clip's again)
                fish.body->StepDA(1); // (... and the hair with them)
            }
            int got = 0;
            if (starts) { // (the fishing takes its first block from the scene: each row its own five)
                SubGameInfo own = *info;
                fisher::StartsWith(own);
                words::FishingStartsAnew();
                const int past = fisher::BlocksPast();
                own.scene->tex_block_base += past;
                own.scene->tex_block_count -= past;
                got = once(type, &own);
                own.scene->tex_block_base -= past;
                own.scene->tex_block_count += past;
            } else {
                got = once(type, info);
            }
            if (answer != nullptr) {
                *answer = got;
            }
        }
        if (second) {
            StepCatchWindow(); // (EditStep stepped the place's just before this)
        }
        g_fish_routing = false;
    };
    if (InPass()) {
        const std::optional<PlayerNo> player = PassingPlayer();
        if (!player || !(starts || fisher::Fishes(*player))) {
            return 0;
        }
        run(*player);
        return 1;
    }
    const std::vector<PlayerNo> fishers = Fishers();
    if (starts || fishers.empty()) {
        return 0;
    }
    for (const PlayerNo player : fishers) {
        if (BeginOwnPass(player)) {
            run(player);
            EndOwnPass();
        }
    }
    return 1;
}
