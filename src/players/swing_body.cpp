// swing_body.cpp: see swing_body.hpp. The sums were tried on the disc's own models first: the left hand on the club in every stroke, the club where
// the lead's is, the ankles within 0.14. Jep, 2026-12-28.
#include "coop/players/swing_body.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/pose_sums.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/stand_in.hpp"

namespace coop {
namespace {

using namespace pose;

constexpr const char *kClubFrame = "ef00";             // charasetup.cpp SetupMints: what the lead's melee weapon hangs on
constexpr const char *kStand = "\x97\xA7\x82\xBF";     // (cp932, as the script names it)
constexpr const char *kStrokes = "\x83\x56\x83\x87\x83\x62\x83\x67"; // ... and what its three strokes' names end in
// The lead's left grip is within 5.2 of the club's hold in every stroke, and beyond 9.9 once it has let go (measured over its clips).
constexpr float kHeldWithin = 5.5f, kFreePast = 9.5f, kLetGo = 0.08f;
constexpr float kBlend = 0.1f;                       // (as fish_body.cpp's)
constexpr float kReach = 0.97f, kGiveMost = 4.0f, kGive = 0.15f; // the arm's reach that is used; how far the hips give way, at most and a step

struct Kit {
    mgCMemory memory; // the lead's
    StandIn   in;     // the lead
    Rig       from, to;
    int       club = -1;      // the lead's club frame
    Poses     led, own, pose; // Solve's scratch, each written whole before it is read
    bool      ready = false;
};
// SHARED, lifetime: process. The file and the body are the same on every copy of a place; the lead's motion begins anew at each shot.
std::unique_ptr<Kit> g_swing_kit[kMaxPlayers]; // by the shooter's row

struct Swing {
    bool                               asked = false; // this shot was looked at: by a lead or not
    bool                               runs = false, seated = false;
    CCharacter2                       *body = nullptr;
    mgCFrame                          *root = nullptr;
    Tree                               frames{}, lead_frames{};
    std::array<KeptFrame, kMostFrames> kept{};
    float                              share = 0.0f, hold = 0.0f, hips = 0.0f;
    V3                                 ankle[2], grip_want, club_want; // where this step wanted them, in the model (SwingNow)
};
// SHARED, lifetime: floor. By the shooter's row: the same on every copy of the place (its moves are the shot's script's, run in the shooter's
// pass). No state is taken while one runs (state_carry.cpp PlaceNow).
Swing g_swings[kMaxPlayers];

Swing &SwingOf(PlayerNo player) {
    return g_swings[player.row()];
}
std::unique_ptr<Kit> &KitOf(PlayerNo player) {
    return g_swing_kit[player.row()];
}

void Play(CCharacter2 &body, const char *motion) {
    char name[sizeof(CHRINFO_KEY_SET::name)];
    std::snprintf(name, sizeof name, "%s", motion);
    body.SetMotion(name, 0);
}

bool Stands(PlayerNo player) {
    const Swing &swing = SwingOf(player);
    return swing.runs && KitOf(player) != nullptr && KitOf(player)->ready && swing.body->CObjectFrame::frame == swing.root;
}

Kit *ReadyKit(PlayerNo player) {
    std::unique_ptr<Kit> &own = KitOf(player);
    const std::string     file = HeroModelFile(HeroId(HeroId::Kind::Max), false);
    if (own != nullptr && own->in.file == file) {
        return own->ready ? own.get() : nullptr;
    }
    if (file.empty()) {
        return nullptr;
    }
    if (own == nullptr) {
        own = std::make_unique<Kit>();
    }
    Kit &kit = *own;
    kit.ready = false;
    if (!LoadStandIn(kit.in, file, kit.memory)) {
        return nullptr;
    }
    const std::string why = ReadRig(kit.in.body->CObjectFrame::frame, kit.from);
    kit.club = Named(kit.from, kClubFrame);
    if (!why.empty() || kit.club < 0) {
        LogLine("players: the shooter's body: no lead from %s: %s", file.c_str(), why.empty() ? "no club frame" : why.c_str());
        return nullptr;
    }
    kit.ready = SeatStandIn(kit.in, kit.memory);
    return kit.ready ? &kit : nullptr;
}

// The body in the shooter's slot and the lead's frames, when that body has no hand for the lead's club. False: the game's own shot.
bool Bind(PlayerNo player) {
    CCharacter2 *const body = DngMainScene->GetCharacter(DngMainScene->player_chara);
    char               club[16];
    std::snprintf(club, sizeof club, "%s", kClubFrame);
    if (!roster::In(player) || body == nullptr || body->CObjectFrame::frame == nullptr || body->CObjectFrame::frame->SearchFrame(club) != nullptr) {
        return false;
    }
    auto        to = std::make_unique<Rig>();
    std::string why = ReadRig(body->CObjectFrame::frame, *to); // (first: a form with no such bones costs no load)
    why = why.empty() && (to->palm < 0 || to->tail < 0) ? "no palm or no hair root" : why;
    Kit *const kit = why.empty() ? ReadyKit(player) : nullptr;
    Swing     &swing = SwingOf(player);
    if (kit == nullptr || Frames(body->CObjectFrame::frame, -1, swing.frames, nullptr, 0) != to->count ||
        Frames(kit->in.body->CObjectFrame::frame, -1, swing.lead_frames, nullptr, 0) != kit->from.count) {
        LogLine("players: player %d has no swing: %s", player.number(), why.empty() ? "no lead, or its frames changed" : why.c_str());
        return false;
    }
    kit->to = *to;
    swing.kept = {};
    swing.body = body;
    swing.root = body->CObjectFrame::frame;
    swing.runs = true;
    return true;
}

// As a shot's script begins: the lead from the same beginning on every copy, whatever it last played.
void Begin(PlayerNo player) {
    if (!Bind(player)) {
        return;
    }
    const Kit   &kit = *KitOf(player);
    CCharacter2 &lead = *kit.in.body;
    for (int i = 0; i < kit.from.count; ++i) {
        sceVu0FMATRIX rest;
        ToMatrix(kit.from.rest[i], rest);
        FrameOf(SwingOf(player).lead_frames, i)->SetTransMatrix(rest);
    }
    lead.DeleteExtMotion();
    lead.step = lead.now_key != nullptr ? lead.now_key->step : 0.0f;
    lead.motion_status = CHARA_MOTION_STATUS_START;
    Play(*SwingOf(player).body, kStand);
    LogLine("players: player %d shoots in its own body, by the unseen lead", player.number());
}

void Solve(PlayerNo player) {
    Swing             &swing = SwingOf(player);
    Kit               &kit = *KitOf(player);
    const Rig         &from = kit.from, &to = kit.to;
    const CCharacter2 &lead = *kit.in.body;
    Poses             &led = kit.led, &own = kit.own, &pose = kit.pose;

    const bool plays = lead.now_key != nullptr && std::strcmp(lead.now_key->name, kStand) != 0;
    const bool cut = plays && swing.share <= 0.0f; // (the first of it: what eases is there at once, for nothing of it shows yet)
    swing.share = std::clamp(plays ? 1.0f : 0.0f, swing.share - kBlend, swing.share + kBlend);

    for (int i = 0; i < from.count; ++i) {
        const Pose local = LocalOf(FrameOf(swing.lead_frames, i), i == 0);
        led[static_cast<std::size_t>(i)] = i == 0 ? local : On(led[static_cast<std::size_t>(from.parent[i])], local);
    }
    for (int i = 0; i < to.count; ++i) {
        PutFrameBack(FrameOf(swing.frames, i), swing.kept[static_cast<std::size_t>(i)]);
        own[static_cast<std::size_t>(i)] = LocalOf(FrameOf(swing.frames, i), i == 0);
    }

    const float leg = Limb(to, kLUpleg) / Limb(from, kLUpleg);
    const auto  turn = [&](int role) { return led[static_cast<std::size_t>(from.of[role])].turn * Back(from.ref[role]) * to.ref[role]; };
    const auto  moved = [&](int role) { return At(to, to.stood, role) + (At(from, led, role) - At(from, from.stood, role)) * leg; };
    const auto  posed = [&](int role) -> const Pose & { return pose[static_cast<std::size_t>(to.of[role])]; };
    swing.ankle[0] = moved(kLFoot);
    swing.ankle[1] = moved(kRFoot);

    // the club turned as the lead's: by the right hand, which it hangs on
    const Pose &club = led[static_cast<std::size_t>(kit.club)];
    M3          held[kRoleCount];
    bool        holds[kRoleCount]{};
    held[kRHand] = club.turn * Back(Under(to.stood[to.of[kRHand]], to.stood[to.palm]).turn);
    holds[kRHand] = true;

    const auto leg_to = [&](const V3 &hip, int top, const V3 &want) {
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
    const auto share_of = [&](Part part) { return part == Part::kAbove || part == Part::kSwings ? 0.0f : swing.share; };
    const auto stand = [&](float hips) {
        holds[kLUpleg] = holds[kLLeg] = holds[kRUpleg] = holds[kRLeg] = false;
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
                here = Mix(here, On(posed(kFace), Under(to.stood[to.of[kFace]], to.stood[i])), share);
            }
            if (role < 0) {
                continue;
            }
            if (role == kCentre) {
                here.at = Mix(here.at, moved(kCentre) - V3{0.0f, hips, 0.0f}, share);
            }
            if (role == kLUpleg || role == kRUpleg) {
                leg_to(here.at, role, swing.ankle[role == kLUpleg ? 0 : 1]);
            }
            here.turn = Mix(parent.turn * clip.turn, holds[role] ? held[role] : turn(role), share);
        }
    };
    const auto arm_to = [&](int top, const V3 &by) { // both arm bones, bent so the wrist moves by that much
        const V3 wrist = posed(top + 2).at;
        M3       upper, lower;
        if (Bend(posed(top).at, posed(top + 1).at, wrist, wrist + by, upper, lower)) {
            held[top] = upper * posed(top).turn;
            held[top + 1] = lower * posed(top + 1).turn;
            holds[top] = holds[top + 1] = true;
        }
    };

    const V3    on_club = Turned(Back(club.turn), (At(from, led, kLOya1) + At(from, led, kLHito1) + At(from, led, kLNaka1)) * (1.0f / 3.0f) - club.at);
    const float holding = plays ? std::clamp((kFreePast - Length(on_club)) / (kFreePast - kHeldWithin), 0.0f, 1.0f) : 0.0f;
    swing.hold = cut ? holding : std::clamp(holding, swing.hold - kLetGo, swing.hold + kLetGo);

    // the hips give way by what the right arm is short of the club's place; in a stroke, over in a few steps, they rise no more while the club is held
    stand(0.0f);
    const auto  club_off = [&] { return club.at - pose[static_cast<std::size_t>(to.palm)].at; };
    const V3    down = posed(kRArm).at - (posed(kRHand).at + club_off());
    const float arm = kReach * (Length(posed(kRFarm).at - posed(kRArm).at) + Length(posed(kRHand).at - posed(kRFarm).at));
    const float flat = arm * arm - down.x * down.x - down.z * down.z;
    const float lack = std::clamp(down.y - std::sqrt(std::max(0.0f, flat)), 0.0f, kGiveMost);
    const bool  strikes = plays && std::strstr(lead.now_key->name, kStrokes) != nullptr;
    const float hips = holding <= 0.0f ? 0.0f : strikes ? std::max(lack, swing.hips) : lack;
    swing.hips = cut ? hips : std::clamp(hips, swing.hips - kGive, swing.hips + kGive);
    stand(swing.hips);

    if (const float pull = swing.hold * swing.share; pull > 0.0f) {
        arm_to(kRArm, club_off() * pull);
        stand(swing.hips);
        const Pose &hers = pose[static_cast<std::size_t>(to.palm)];
        swing.grip_want = hers.at + Turned(hers.turn, on_club);
        arm_to(kLArm, (swing.grip_want - (posed(kLOya1).at + posed(kLHito1).at + posed(kLNaka1).at) * (1.0f / 3.0f)) * pull);
        stand(swing.hips);
    }
    swing.club_want = club.at;

    for (int i = 1; i < to.count; ++i) {
        if (share_of(to.part[i]) > 0.0f) {
            sceVu0FMATRIX matrix;
            ToMatrix(Under(pose[static_cast<std::size_t>(to.parent[i])], pose[static_cast<std::size_t>(i)]), matrix);
            WriteFrame(FrameOf(swing.frames, i), matrix, swing.kept[static_cast<std::size_t>(i)]);
        }
    }
}

} // namespace

ShooterBodyIn::ShooterBodyIn(PlayerNo player) {
    if (!Shoots(player) || DngMainScene == nullptr) {
        return;
    }
    Swing &swing = SwingOf(player);
    if (!swing.asked) {
        swing.asked = true;
        Begin(player);
    } else if (swing.runs && !Stands(player) && !Bind(player)) { // (its body was made anew)
        SwingOver(player);
    }
    CSceneCharacter &slot = DngMainScene->chara[DngMainScene->player_chara];
    if (!Stands(player) || swing.seated || slot.Resource().Get() != swing.body) {
        return;
    }
    in_ = player;
    swing.seated = true;
    StandIn &lead = KitOf(player)->in;
    SamePlace(*swing.body, *lead.body);
    lead.body->UpdatePosition();
    ExchangeSlot(slot, lead.seat);
}

ShooterBodyIn::~ShooterBodyIn() {
    if (!in_) {
        return;
    }
    Swing   &swing = SwingOf(*in_);
    StandIn &lead = KitOf(*in_)->in;
    ExchangeSlot(DngMainScene->chara[DngMainScene->player_chara], lead.seat);
    swing.seated = false;
    SamePlace(*lead.body, *swing.body);
}

bool SwingsByLead(PlayerNo player) {
    return SwingOf(player).runs;
}

bool AnySwingByLead() {
    return std::ranges::any_of(g_swings, &Swing::runs);
}

void SwingPosed(CCharacter2 *character) {
    for (const PlayerNo player : AllPlayers()) {
        if (const Swing &swing = SwingOf(player); swing.runs && character == swing.body && !swing.seated && Stands(player)) {
            CCharacter2 &lead = *KitOf(player)->in.body;
            SamePlace(*character, lead);
            lead.UpdatePosition();
            lead.NormalDrive();
            Solve(player);
        }
    }
}

void SwingOver(PlayerNo player) {
    Swing &swing = SwingOf(player);
    if (swing.runs && KitOf(player) != nullptr && KitOf(player)->ready) {
        KitOf(player)->in.body->DeleteExtMotion(); // (its clips lie in the event's memory)
    }
    if (Stands(player)) {
        for (int i = 0; i < KitOf(player)->to.count; ++i) {
            PutFrameBack(FrameOf(swing.frames, i), swing.kept[static_cast<std::size_t>(i)]);
        }
        Play(*swing.body, kStand);
        LogLine("players: player %d's shot in its own body ends", player.number());
    }
    swing = Swing{};
}

void ResetSwing(PlayerNo player) {
    SwingOf(player) = Swing{}; // (its body goes with it, or with the place: nothing of it is put back)
}

std::optional<SwingSays> SwingNow(PlayerNo player) {
    if (!Stands(player)) {
        return std::nullopt;
    }
    const Swing &swing = SwingOf(player);
    const Rig   &to = KitOf(player)->to;
    const auto   drawn = [&](int frame) {
        sceVu0FMATRIX matrix;
        FrameOf(swing.frames, frame)->GetLWMatrix(matrix);
        return PoseOf(matrix);
    };
    const Pose root = drawn(0);
    const auto placed = [&](const V3 &in_model) { return On(root, Under(to.stood[0], {{}, in_model})).at; };
    const auto at = [&](int role) { return drawn(to.of[role]).at; };
    SwingSays  says;
    const CHRINFO_KEY_SET *const key = KitOf(player)->in.body->now_key;
    says.shot = key != nullptr && std::strstr(key->name, kStrokes) != nullptr;
    says.share = swing.share;
    says.hold = swing.hold;
    says.left = Length(placed(swing.grip_want) - (at(kLOya1) + at(kLHito1) + at(kLNaka1)) * (1.0f / 3.0f));
    says.club = Length(placed(swing.club_want) - drawn(to.palm).at);
    says.ankles = std::max(Length(placed(swing.ankle[0]) - at(kLFoot)), Length(placed(swing.ankle[1]) - at(kRFoot)));
    says.hips = swing.hips;
    return says;
}

} // namespace coop
