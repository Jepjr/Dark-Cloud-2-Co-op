// pose_sums.hpp: one hero's pose on another's body (fish_body.cpp's sums, moved here unchanged; swing_body.cpp uses them too). Internal to those two.
// DC1's answer: src/coop/coop_fishbody.cpp:1. The sums are debug\notes\mockups\make\fishrig.py's, as the design measured them. Jep, 2026-12-28.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#include "coop/players/game_api.hpp"

namespace coop::pose {

// ---- sums ----
struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
struct M3 { // the turned axes
    V3 axis[3]{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
};
struct Pose {
    M3 turn;
    V3 at;
};

inline V3    operator+(const V3 &a, const V3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3    operator-(const V3 &a, const V3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3    operator*(const V3 &a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(const V3 &a, const V3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3    Cross(const V3 &a, const V3 &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Length(const V3 &a) { return std::sqrt(Dot(a, a)); }
inline V3    Unit(const V3 &a) {
    const float length = Length(a);
    return length > 1.0e-8f ? a * (1.0f / length) : V3{1.0f, 0.0f, 0.0f};
}
inline V3 Turned(const M3 &m, const V3 &v) { return m.axis[0] * v.x + m.axis[1] * v.y + m.axis[2] * v.z; }
inline M3 operator*(const M3 &a, const M3 &b) { return {{Turned(a, b.axis[0]), Turned(a, b.axis[1]), Turned(a, b.axis[2])}}; }
inline M3 Back(const M3 &m) { // (a turn's inverse)
    return {{{m.axis[0].x, m.axis[1].x, m.axis[2].x}, {m.axis[0].y, m.axis[1].y, m.axis[2].y}, {m.axis[0].z, m.axis[1].z, m.axis[2].z}}};
}
inline M3 Square(const V3 &x, const V3 &y) { // the turn nearest two axes
    const V3 first = Unit(x);
    const V3 second = Unit(y - first * Dot(first, y));
    return {{first, second, Cross(first, second)}};
}
inline M3 Mix(const M3 &a, const M3 &b, float t) {
    if (t <= 0.0f || t >= 1.0f) {
        return t <= 0.0f ? a : b;
    }
    return Square(a.axis[0] * (1.0f - t) + b.axis[0] * t, a.axis[1] * (1.0f - t) + b.axis[1] * t);
}
inline V3   Mix(const V3 &a, const V3 &b, float t) { return a * (1.0f - t) + b * t; }
inline Pose Mix(const Pose &a, const Pose &b, float t) { return {Mix(a.turn, b.turn, t), Mix(a.at, b.at, t)}; }
inline Pose On(const Pose &parent, const Pose &local) { return {parent.turn * local.turn, Turned(parent.turn, local.at) + parent.at}; }
inline Pose Under(const Pose &parent, const Pose &world) { // the local pose that stands there under that parent
    const M3 back = Back(parent.turn);
    return {back * world.turn, Turned(back, world.at - parent.at)};
}
inline M3 Between(const V3 &from, const V3 &to) { // the shortest turn of one direction onto another
    const V3    a = Unit(from), b = Unit(to), v = Cross(a, b);
    const float c = Dot(a, b);
    if (c < -0.9999f) {
        return {}; // (straight back: no one turn; no bone of a clip comes near it)
    }
    const float k = 1.0f / (1.0f + c);
    return {{{v.x * v.x * k + c, v.x * v.y * k + v.z, v.x * v.z * k - v.y},
             {v.x * v.y * k - v.z, v.y * v.y * k + c, v.y * v.z * k + v.x},
             {v.x * v.z * k + v.y, v.y * v.z * k - v.x, v.z * v.z * k + c}}};
}
// DC1's SoftReach: the last of a limb's length is eased into, so a knee or an elbow never snaps straight.
inline float SoftReach(float reach, float most) {
    const float eased = most * 0.975f, soft = most * 0.025f - 0.01f;
    if (reach <= eased) {
        return reach;
    }
    const float t = (reach - eased) / soft;
    return eased + soft * t / (1.0f + t);
}
// Two bones from `root` bent so their end stands at `want`, the joint on the side it has. False: the joint has no side.
inline bool Bend(const V3 &root, const V3 &joint, const V3 &end, const V3 &want, M3 &upper, M3 &lower) {
    const float a = Length(joint - root), b = Length(end - joint);
    const V3    to = want - root;
    const float reach = SoftReach(std::max(Length(to), std::fabs(a - b) + 0.01f), a + b);
    const V3    along = Unit(to), off = joint - root;
    const V3    side = off - along * Dot(off, along);
    if (Length(side) < 1.0e-4f) {
        return false;
    }
    const float x = (a * a - b * b + reach * reach) / (2.0f * reach);
    const V3    bent = along * x + Unit(side) * std::sqrt(std::max(0.0f, a * a - x * x));
    upper = Between(off, bent);
    lower = Between(Turned(upper, end - joint), along * reach - bent) * upper;
    return true;
}

inline Pose PoseOf(const float (*m)[4]) {
    return {Square({m[0][0], m[0][1], m[0][2]}, {m[1][0], m[1][1], m[1][2]}), {m[3][0], m[3][1], m[3][2]}};
}
inline Pose AsIs(const float (*m)[4]) { // (its axes as they are: a frame between two keys is not quite square)
    return {{{{m[0][0], m[0][1], m[0][2]}, {m[1][0], m[1][1], m[1][2]}, {m[2][0], m[2][1], m[2][2]}}}, {m[3][0], m[3][1], m[3][2]}};
}
inline Pose UnderAsIs(const Pose &parent, const Pose &world) { // Under, for a parent not quite square
    const V3   *a = parent.turn.axis;
    const V3    yz = Cross(a[1], a[2]), zx = Cross(a[2], a[0]), xy = Cross(a[0], a[1]);
    const float whole = Dot(a[0], yz), by = std::fabs(whole) > 1.0e-8f ? 1.0f / whole : 0.0f;
    const M3    back = Back({{yz * by, zx * by, xy * by}});
    return {back * world.turn, Turned(back, world.at - parent.at)};
}
inline void ToMatrix(const Pose &pose, float (*m)[4]) {
    const V3 rows[4] = {pose.turn.axis[0], pose.turn.axis[1], pose.turn.axis[2], pose.at};
    for (int i = 0; i < 4; ++i) {
        m[i][0] = rows[i].x;
        m[i][1] = rows[i].y;
        m[i][2] = rows[i].z;
        m[i][3] = i == 3 ? 1.0f : 0.0f;
    }
}

// ---- the roles: a bone of one name in both models ----
// The frames above the centre, the body, what hangs on the shoulders, the long hair's own root, and its links (the game's cloth swings them).
enum class Part : unsigned char { kAbove, kBody, kArm, kHair, kSwings };
struct Role {
    const char *name;
    const char *tip = nullptr; // an arm's or a leg's next joint ...
    V3          way{};         // ... and the direction the reference turns it onto
};
inline constexpr V3   kLeft{1.0f, 0.0f, 0.0f}, kRight{-1.0f, 0.0f, 0.0f}, kDown{0.0f, -1.0f, 0.0f};
inline constexpr Role kRoles[] = {
    {"chara"}, {"hip"}, {"spine"}, {"neck"}, {"face"},
    {"L_sdr"}, {"L_arm", "L_farm", kLeft}, {"L_farm", "L_hand", kLeft}, {"L_hand"},
    {"R_sdr"}, {"R_arm", "R_farm", kRight}, {"R_farm", "R_hand", kRight}, {"R_hand"},
    {"L_upleg", "L_leg", kDown}, {"L_leg", "L_foot", kDown}, {"L_foot"}, {"L_toe"},
    {"R_upleg", "R_leg", kDown}, {"R_leg", "R_foot", kDown}, {"R_foot"}, {"R_toe"},
    {"L_oya1"}, {"L_oya2"}, {"L_hito1"}, {"L_hito2"}, {"L_naka1"}, {"L_naka2"},
    {"R_oya1"}, {"R_oya2"}, {"R_hito1"}, {"R_hito2"}, {"R_naka1"}, {"R_naka2"},
};
enum RoleNo { kCentre, kHip, kSpine, kNeck, kFace, kLSdr, kLArm, kLFarm, kLHand, kRSdr, kRArm, kRFarm, kRHand, kLUpleg, kLLeg, kLFoot, kLToe,
              kRUpleg, kRLeg, kRFoot, kRToe, kLOya1, kLOya2, kLHito1, kLHito2, kLNaka1, kLNaka2, kROya1, kROya2, kRHito1, kRHito2, kRNaka1, kRNaka2, kRoleCount };
static_assert(std::size(kRoles) == kRoleCount, "a number for every role");

inline constexpr int         kMostFrames = 256;
inline constexpr const char *kRodFrame = "gun_hand";    // fishing.cpp: the frame the rod follows
inline constexpr const char *kCatchFrame = "item";      // ... and the one the line's end is held at
inline constexpr const char *kPalmFrame = "sword_hand"; // what the fisher's own right hand holds at, mirrored for the left
inline constexpr const char *kTailFrame = "face_dammy"; // the long hair's root, beside the head in the tree

// A model's frames from the root down, a parent before its children, as loaded.
struct Rig {
    int  count = 0;
    int  parent[kMostFrames]{};
    int  role[kMostFrames]{};
    Part part[kMostFrames]{};
    Pose rest[kMostFrames];  // each in its parent
    Pose stood[kMostFrames]; // each in the model
    char name[kMostFrames][16]{};
    int  of[kRoleCount]{};
    M3   ref[kRoleCount];    // each role's turn in the agreed reference
    int  rod = -1, held = -1, palm = -1, tail = -1;
};

using Tree = std::array<mgCFrame *, kMostFrames>;
using Poses = std::array<Pose, kMostFrames>;

inline int Frames(mgCFrame *frame, int parent, Tree &out, Rig *rig, int count) {
    if (frame == nullptr || count < 0) {
        return count;
    }
    if (count >= kMostFrames) {
        return -1;
    }
    const int at = count++;
    out[static_cast<std::size_t>(at)] = frame;
    if (rig != nullptr) {
        rig->parent[at] = parent;
        std::snprintf(rig->name[at], sizeof rig->name[at], "%s", frame->name != nullptr ? frame->name : "");
    }
    for (mgCFrame *child = frame->child; child != nullptr; child = child->brother) {
        count = Frames(child, at, out, rig, count);
    }
    return count;
}

inline mgCFrame *FrameOf(const Tree &tree, int at) {
    return tree[static_cast<std::size_t>(at)];
}

inline Pose LocalOf(mgCFrame *frame, bool root) { // (the root's own place in the world is the character's, not the model's)
    sceVu0FMATRIX matrix;
    if (root) {
        std::memcpy(matrix, frame->trans_matrix, sizeof matrix);
    } else {
        frame->GetLocalMatrix(matrix);
    }
    return PoseOf(matrix);
}

inline int Named(const Rig &rig, const char *name) {
    for (int i = 0; i < rig.count; ++i) {
        if (std::strcmp(rig.name[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

// The model as it was loaded, its roles found by name: its root keeps every frame's place then (mg_frame.hpp init_matrix), whatever has posed
// it since. An empty answer, or what it lacks.
inline std::string ReadRig(mgCFrame *root, Rig &rig) {
    Tree frames{};
    rig = Rig{};
    rig.count = Frames(root, -1, frames, &rig, 0);
    if (rig.count <= 0) {
        return "a model of more than 256 frames";
    }
    for (int i = 0; i < rig.count; ++i) {
        int id = 0; // (its number in the model: a cloth's frames are out of the tree)
        while (id < root->frame_num && root->GetFrame(id) != FrameOf(frames, i)) {
            ++id;
        }
        if (id >= root->frame_num || root->init_matrix == nullptr) {
            return "a frame with no place as loaded";
        }
        rig.stood[i] = PoseOf(root->init_matrix[id]);
        rig.rest[i] = i == 0 ? rig.stood[i] : Under(rig.stood[rig.parent[i]], rig.stood[i]);
        rig.role[i] = -1;
    }
    for (int r = 0; r < kRoleCount; ++r) {
        rig.of[r] = Named(rig, kRoles[r].name);
        if (rig.of[r] < 0) {
            return std::string("no bone ") + kRoles[r].name;
        }
        rig.role[rig.of[r]] = r;
    }
    for (int r = 0; r < kRoleCount; ++r) {
        const Pose &bone = rig.stood[rig.of[r]];
        rig.ref[r] = kRoles[r].tip == nullptr ? bone.turn : Between(rig.stood[Named(rig, kRoles[r].tip)].at - bone.at, kRoles[r].way) * bone.turn;
    }
    rig.rod = Named(rig, kRodFrame);
    rig.held = Named(rig, kCatchFrame);
    rig.palm = Named(rig, kPalmFrame);
    rig.tail = Named(rig, kTailFrame);
    for (int i = 0; i < rig.count; ++i) {
        const Part up = rig.parent[i] >= 0 ? rig.part[rig.parent[i]] : Part::kAbove;
        rig.part[i] = i == rig.of[kCentre] ? Part::kBody : i == rig.of[kLSdr] || i == rig.of[kRSdr] ? Part::kArm
                      : i == rig.tail ? Part::kHair : up == Part::kHair ? Part::kSwings : up;
    }
    return {};
}

template <class World> const V3 &At(const Rig &rig, const World &world, int role) {
    return world[static_cast<std::size_t>(rig.of[role])].at;
}
inline float Limb(const Rig &rig, int top) { // a leg's length, from its top
    return Length(At(rig, rig.stood, top + 1) - At(rig, rig.stood, top)) + Length(At(rig, rig.stood, top + 2) - At(rig, rig.stood, top + 1));
}
template <class World> V3 Grip(const Rig &rig, const World &world) { // the right hand's hold: the three fingers' roots
    return (At(rig, world, kROya1) + At(rig, world, kRHito1) + At(rig, world, kRNaka1)) * (1.0f / 3.0f);
}
template <class World> V3 Tips(const Rig &rig, const World &world) {
    return (At(rig, world, kROya2) + At(rig, world, kRHito2) + At(rig, world, kRNaka2)) * (1.0f / 3.0f);
}
inline float HandSize(const Rig &rig) {
    return Length(At(rig, rig.stood, kRHito2) - At(rig, rig.stood, kRHand));
}
inline V3 LeftPalm(const Rig &rig) { // the rod's hold in the left hand's own frame: the right hand's own hold, mirrored across the body
    const V3 palm = rig.stood[rig.palm].at - At(rig, rig.stood, kRHand);
    return Turned(Back(rig.stood[rig.of[kLHand]].turn), {-palm.x, palm.y, palm.z});
}

} // namespace coop::pose
