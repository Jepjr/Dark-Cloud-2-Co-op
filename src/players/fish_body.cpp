// fish_body.cpp: see fish_body.hpp. The sums are debug\notes\mockups\make\fishrig.py's, as the design measured them. Jep, 2026-12-19.
#include "coop/players/fish_body.hpp"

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

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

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

V3    operator+(const V3 &a, const V3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3    operator-(const V3 &a, const V3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3    operator*(const V3 &a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(const V3 &a, const V3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3    Cross(const V3 &a, const V3 &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float Length(const V3 &a) { return std::sqrt(Dot(a, a)); }
V3    Unit(const V3 &a) {
    const float length = Length(a);
    return length > 1.0e-8f ? a * (1.0f / length) : V3{1.0f, 0.0f, 0.0f};
}
V3 Turned(const M3 &m, const V3 &v) { return m.axis[0] * v.x + m.axis[1] * v.y + m.axis[2] * v.z; }
M3 operator*(const M3 &a, const M3 &b) { return {{Turned(a, b.axis[0]), Turned(a, b.axis[1]), Turned(a, b.axis[2])}}; }
M3 Back(const M3 &m) { // (a turn's inverse)
    return {{{m.axis[0].x, m.axis[1].x, m.axis[2].x}, {m.axis[0].y, m.axis[1].y, m.axis[2].y}, {m.axis[0].z, m.axis[1].z, m.axis[2].z}}};
}
M3 Square(const V3 &x, const V3 &y) { // the turn nearest two axes
    const V3 first = Unit(x);
    const V3 second = Unit(y - first * Dot(first, y));
    return {{first, second, Cross(first, second)}};
}
M3 Mix(const M3 &a, const M3 &b, float t) {
    if (t <= 0.0f || t >= 1.0f) {
        return t <= 0.0f ? a : b;
    }
    return Square(a.axis[0] * (1.0f - t) + b.axis[0] * t, a.axis[1] * (1.0f - t) + b.axis[1] * t);
}
V3   Mix(const V3 &a, const V3 &b, float t) { return a * (1.0f - t) + b * t; }
Pose Mix(const Pose &a, const Pose &b, float t) { return {Mix(a.turn, b.turn, t), Mix(a.at, b.at, t)}; }
Pose On(const Pose &parent, const Pose &local) { return {parent.turn * local.turn, Turned(parent.turn, local.at) + parent.at}; }
Pose Under(const Pose &parent, const Pose &world) { // the local pose that stands there under that parent
    const M3 back = Back(parent.turn);
    return {back * world.turn, Turned(back, world.at - parent.at)};
}
M3 Between(const V3 &from, const V3 &to) { // the shortest turn of one direction onto another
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
float SoftReach(float reach, float most) {
    const float eased = most * 0.975f, soft = most * 0.025f - 0.01f;
    if (reach <= eased) {
        return reach;
    }
    const float t = (reach - eased) / soft;
    return eased + soft * t / (1.0f + t);
}
// Two bones from `root` bent so their end stands at `want`, the joint on the side it has. False: the joint has no side.
bool Bend(const V3 &root, const V3 &joint, const V3 &end, const V3 &want, M3 &upper, M3 &lower) {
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

Pose PoseOf(const float (*m)[4]) {
    return {Square({m[0][0], m[0][1], m[0][2]}, {m[1][0], m[1][1], m[1][2]}), {m[3][0], m[3][1], m[3][2]}};
}
Pose AsIs(const float (*m)[4]) { // (its axes as they are: a frame between two keys is not quite square)
    return {{{{m[0][0], m[0][1], m[0][2]}, {m[1][0], m[1][1], m[1][2]}, {m[2][0], m[2][1], m[2][2]}}}, {m[3][0], m[3][1], m[3][2]}};
}
Pose UnderAsIs(const Pose &parent, const Pose &world) { // Under, for a parent not quite square
    const V3   *a = parent.turn.axis;
    const V3    yz = Cross(a[1], a[2]), zx = Cross(a[2], a[0]), xy = Cross(a[0], a[1]);
    const float whole = Dot(a[0], yz), by = std::fabs(whole) > 1.0e-8f ? 1.0f / whole : 0.0f;
    const M3    back = Back({{yz * by, zx * by, xy * by}});
    return {back * world.turn, Turned(back, world.at - parent.at)};
}
void ToMatrix(const Pose &pose, float (*m)[4]) {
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
constexpr V3   kLeft{1.0f, 0.0f, 0.0f}, kRight{-1.0f, 0.0f, 0.0f}, kDown{0.0f, -1.0f, 0.0f};
constexpr Role kRoles[] = {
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

constexpr int         kMostFrames = 256;
constexpr const char *kRodFrame = "gun_hand";    // fishing.cpp: the frame the rod follows
constexpr const char *kCatchFrame = "item";      // ... and the one the line's end is held at
constexpr const char *kPalmFrame = "sword_hand"; // what the fisher's own right hand holds at, mirrored for the left
constexpr const char *kTailFrame = "face_dammy"; // the long hair's root, beside the head in the tree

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

// What a frame held before co-op wrote it, and what co-op wrote: a frame its clip does not move is put back before the next pose.
struct Kept {
    bool          on = false;
    int           use_srt = 0;
    sceVu0FMATRIX was{};
    sceVu0FMATRIX wrote{};
};
using Tree = std::array<mgCFrame *, kMostFrames>;
using Poses = std::array<Pose, kMostFrames>;

// The lead's model, loaded once for the model file named and kept: its own arena and texture table, nothing of the place's. The fisher's rest
// is read from its own body at each fishing. Its motion begins anew at each fishing (Begin), so what the step reads of it is the step's.
struct Kit {
    mgCMemory                     memory;
    mgCTextureManager             pictures;
    std::shared_ptr<CActionChara> lead;
    CSceneCharacter               seat; // the slot's entry while the lead stands in it
    std::string                   lead_file;
    Rig                           from, to;
    Poses                         led, own, pose; // Solve's scratch, each written whole before it is read
    bool                          ready = false;
};
// SHARED, lifetime: process. The file and the body are the same on every copy of a place (one disc: a PAL and a USA copy never share a session); the
// lead's motion, the one part that moves, begins anew at each fishing.
std::unique_ptr<Kit> g_kit;

// Who fishes by the lead, and the step's own weights: the same on every copy of the place (its moves are the game's fishing's, run in the
// fisher's pass). No state is taken while a sub game runs (state_carry.cpp's "a sub game").
struct FishBody {
    std::optional<PlayerNo>       player;
    CCharacter2                  *body = nullptr;
    mgCFrame                     *root = nullptr;
    Tree                          frames{}, lead_frames{};
    std::array<Kept, kMostFrames> kept{};
    Kept                          rod, held;
    bool                          seated = false, routing = false;
    float                         full = 0.0f, arms = 0.0f, hold = 0.0f;
    const CHRINFO_KEY_SET        *last = nullptr;
    V3                            ankle[2], grip_want; // where this step wanted them, in the model (FishBodyNow)
    float                         lead_fingers = 0.0f;
};
// SHARED, lifetime: floor. The one sub game's fisher (above).
FishBody g_fish_body;

int Frames(mgCFrame *frame, int parent, Tree &out, Rig *rig, int count) {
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

mgCFrame *FrameOf(const Tree &tree, int at) {
    return tree[static_cast<std::size_t>(at)];
}

Pose LocalOf(mgCFrame *frame, bool root) { // (the root's own place in the world is the character's, not the model's)
    sceVu0FMATRIX matrix;
    if (root) {
        std::memcpy(matrix, frame->trans_matrix, sizeof matrix);
    } else {
        frame->GetLocalMatrix(matrix);
    }
    return PoseOf(matrix);
}

int Named(const Rig &rig, const char *name) {
    for (int i = 0; i < rig.count; ++i) {
        if (std::strcmp(rig.name[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

// The model as it was loaded, its roles found by name: its root keeps every frame's place then (mg_frame.hpp init_matrix), whatever has posed
// it since. An empty answer, or what it lacks.
std::string ReadRig(mgCFrame *root, Rig &rig) {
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
float Limb(const Rig &rig, int top) { // a leg's length, from its top
    return Length(At(rig, rig.stood, top + 1) - At(rig, rig.stood, top)) + Length(At(rig, rig.stood, top + 2) - At(rig, rig.stood, top + 1));
}
template <class World> V3 Grip(const Rig &rig, const World &world) { // the right hand's hold: the three fingers' roots
    return (At(rig, world, kROya1) + At(rig, world, kRHito1) + At(rig, world, kRNaka1)) * (1.0f / 3.0f);
}
template <class World> V3 Tips(const Rig &rig, const World &world) {
    return (At(rig, world, kROya2) + At(rig, world, kRHito2) + At(rig, world, kRNaka2)) * (1.0f / 3.0f);
}
float HandSize(const Rig &rig) {
    return Length(At(rig, rig.stood, kRHito2) - At(rig, rig.stood, kRHand));
}
V3 LeftPalm(const Rig &rig) { // the rod's hold in the left hand's own frame: the right hand's own hold, mirrored across the body
    const V3 palm = rig.stood[rig.palm].at - At(rig, rig.stood, kRHand);
    return Turned(Back(rig.stood[rig.of[kLHand]].turn), {-palm.x, palm.y, palm.z});
}

// ---- the kit ----
bool LoadModel(Kit &kit, const std::string &file) { // (over whatever the arena held)
    kit.seat.Initialize();
    kit.lead.reset();
    kit.memory.stReset();
    kit.pictures.SetTableBuffer(128, 2, &kit.memory);
    kit.pictures.Initialize(0, -1);
    kit.lead = std::make_shared<CActionChara>();
    kit.lead->Initialize(&kit.memory);
    const model_assets::CharacterLoadOptions options{.model_memory = &kit.memory, .motion_memory = &kit.memory, .image_memory = &kit.memory,
                                                     .textures = &kit.pictures, .parent = nullptr, .texture_block = 0, .outline = false};
    std::string error;
    if (!model_assets::LoadCharacter(*kit.lead, file, "info", options, error) || kit.lead->CObjectFrame::frame == nullptr) {
        LogLine("players: the fisher's body: %s does not load: %s", file.c_str(), error.c_str());
        return false;
    }
    return true;
}

std::string ModelFile(HeroId hero) {
    const bool town = CurrentPlace() == Place::kTown;
    const auto model = MainCharaModelName(hero.chr_no(), town ? 1 : 0);
    return model && !model->empty() ? dc2::character::ModelAssetPath(town ? "chara" : "mainchr", *model, false) : std::string{};
}

Kit *ReadyKit() {
    constexpr int     kQuadwords = 600000;
    const std::string lead_file = ModelFile(HeroId(HeroId::Kind::Max));
    if (g_kit != nullptr && g_kit->lead_file == lead_file) {
        return g_kit->ready ? g_kit.get() : nullptr;
    }
    if (lead_file.empty()) {
        return nullptr;
    }
    const auto began = std::chrono::steady_clock::now(); // (for the line below alone)
    if (g_kit == nullptr) {
        g_kit = std::make_unique<Kit>();
        g_kit->memory.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&g_kit->memory, kQuadwords * sizeof(u_long128))), kQuadwords);
    }
    Kit &kit = *g_kit;
    kit.ready = false;
    kit.lead_file = lead_file;
    if (!LoadModel(kit, lead_file)) {
        return nullptr;
    }
    std::string why = ReadRig(kit.lead->CObjectFrame::frame, kit.from);
    why = why.empty() && (kit.from.rod < 0 || kit.from.held < 0) ? "no rod frame or no catch frame" : why;
    if (!why.empty()) {
        LogLine("players: the fisher's body: no lead from %s: %s", lead_file.c_str(), why.c_str());
        return nullptr;
    }
    kit.ready = kit.seat.AssignData(dc2::scene::CharacterResource::FromOwned(kit.lead), "") != 0;
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - began;
    LogLine("players: the fisher's body: the lead %s loaded in %.1f ms: %d frames, %d quadwords", lead_file.c_str(), took.count(), kit.from.count,
            kit.memory.stGetUsed());
    return kit.ready ? &kit : nullptr;
}

// ---- the frames ----
void Write(mgCFrame *frame, const Pose &local, Kept &kept) {
    if (!kept.on) {
        kept.on = true;
        kept.use_srt = frame->use_srt;
        std::memcpy(kept.was, frame->trans_matrix, sizeof kept.was);
    }
    ToMatrix(local, kept.wrote);
    frame->use_srt = 0; // (the pose is whole: its scale is one)
    frame->SetTransMatrix(kept.wrote);
}

void PutBack(mgCFrame *frame, Kept &kept) {
    if (!kept.on) {
        return;
    }
    kept.on = false;
    frame->use_srt = kept.use_srt;
    if (std::memcmp(frame->trans_matrix, kept.wrote, sizeof kept.wrote) == 0) { // (else its clip has posed it since)
        frame->SetTransMatrix(kept.was);
    }
    frame->changed = 1;
}

// The motion is that one, or c01_fishing's own copy of it ("ex" before its name).
bool Is(const CHRINFO_KEY_SET *key, const char *name) {
    return key != nullptr && std::strcmp(key->name + (std::strncmp(key->name, "ex", 2) == 0 ? 2 : 0), name) == 0;
}

// Where one stands and how it moves, to the other: the sub game's routines move the lead in the fisher's place.
void SamePlace(CCharacter2 &from, CCharacter2 &to) {
    std::memcpy(to.position, from.position, sizeof to.position);
    std::memcpy(to.rotation, from.rotation, sizeof to.rotation);
    std::memcpy(to.scale, from.scale, sizeof to.scale);
    std::memcpy(to.velocity, from.velocity, sizeof to.velocity);
    to.move_accel = from.move_accel;
    to.sound_info = from.sound_info;
}

// The body still is the one the fishing began on (a costume's change or a reload makes another: the routines bind it anew).
bool Stands() {
    return g_fish_body.player && g_kit != nullptr && g_kit->ready && g_fish_body.body->CObjectFrame::frame == g_fish_body.root;
}

void Solve(bool stepped) {
    FishBody          &fish = g_fish_body;
    Kit               &kit = *g_kit;
    const Rig         &from = kit.from, &to = kit.to;
    const CCharacter2 &lead = *kit.lead;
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
    PutBack(FrameOf(fish.lead_frames, from.rod), fish.rod);
    PutBack(FrameOf(fish.lead_frames, from.held), fish.held);
    for (int i = 0; i < from.count; ++i) {
        const Pose local = LocalOf(FrameOf(fish.lead_frames, i), i == 0);
        led[static_cast<std::size_t>(i)] = i == 0 ? local : On(led[static_cast<std::size_t>(from.parent[i])], local);
    }
    for (int i = 0; i < to.count; ++i) {
        PutBack(FrameOf(fish.frames, i), fish.kept[static_cast<std::size_t>(i)]);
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
void OwnMotion() {
    CCharacter2 &body = *g_fish_body.body, &lead = *g_kit->lead;
    const bool   walks = Is(lead.next_key, kWalk);
    Play(body, walks ? kOwnWalk : Is(lead.next_key, kRun) ? kOwnRun : kStand);
    if (walks) {
        body.SetStep(lead.GetStep()); // (the town's own walk sets either hero's step by the stick alike)
    }
}

void End() {
    FishBody &fish = g_fish_body;
    if (Stands()) {
        for (int i = 0; i < g_kit->to.count; ++i) {
            PutBack(FrameOf(fish.frames, i), fish.kept[static_cast<std::size_t>(i)]);
        }
        Play(*fish.body, kStand); // (as sgExitFishing leaves the one it ran on)
        LogLine("players: player %d's fishing in its own body ends", fish.player->number());
    }
    const bool routing = fish.routing;
    fish = FishBody{};
    fish.routing = routing;
}

// The body in the fisher's slot and the lead's frames, when the body has no hand for the rod. False: the game's own fishing.
bool Bind(PlayerNo player) {
    CScene *const scene = PlaceScene();
    CCharacter2  *body = scene != nullptr ? scene->GetCharacter(scene->player_chara) : nullptr;
    char          rod_frame[16];
    std::snprintf(rod_frame, sizeof rod_frame, "%s", kRodFrame);
    if (SwitchOn(TestSwitch::kFishbodyNone) || !roster::In(player) || body == nullptr || body->CObjectFrame::frame == nullptr ||
        body->CObjectFrame::frame->SearchFrame(rod_frame) != nullptr) {
        return false;
    }
    Kit *const kit = ReadyKit();
    if (kit == nullptr) {
        return false;
    }
    FishBody   &fish = g_fish_body;
    std::string why = ReadRig(body->CObjectFrame::frame, kit->to);
    why = why.empty() && (kit->to.palm < 0 || kit->to.tail < 0) ? "no palm or no hair root" : why;
    why = why.empty() && (Frames(body->CObjectFrame::frame, -1, fish.frames, nullptr, 0) != kit->to.count ||
                          Frames(kit->lead->CObjectFrame::frame, -1, fish.lead_frames, nullptr, 0) != kit->from.count)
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
    End();
    if (!Bind(player)) {
        return;
    }
    CCharacter2 &lead = *g_kit->lead;
    for (int i = 0; i < g_kit->from.count; ++i) {
        sceVu0FMATRIX rest;
        ToMatrix(g_kit->from.rest[i], rest);
        FrameOf(g_fish_body.lead_frames, i)->SetTransMatrix(rest);
    }
    lead.DeleteExtMotion(); // (and its first motion from its first frame)
    lead.step = lead.now_key != nullptr ? lead.now_key->step : 0.0f;
    lead.motion_status = CHARA_MOTION_STATUS_START;
    LogLine("players: player %d fishes in its own body, by the unseen lead", player.number());
}

// The slot's entry and the lead's, the one for the other; what is the slot's (its status, type, name, texture blocks) stays the slot's.
void Exchange(CSceneCharacter &slot, CSceneCharacter &seat) {
    alignas(CSceneCharacter) unsigned char aside[sizeof(CSceneCharacter)]; // (moved as plain bytes, as bodies.cpp LoadBody moves them)
    std::memcpy(aside, static_cast<void *>(&slot), sizeof slot);
    std::memcpy(static_cast<void *>(&slot), static_cast<void *>(&seat), sizeof slot);
    std::memcpy(static_cast<void *>(&seat), aside, sizeof slot);
    std::swap(slot.status, seat.status);
    std::swap(slot.type, seat.type);
    std::swap(slot.name, seat.name);
    std::swap(slot.tex_block, seat.tex_block);
    std::swap(slot.tex_block_num, seat.tex_block_num);
    std::swap(slot.texb, seat.texb);
    std::swap(slot.chara_no, seat.chara_no);
}

CSceneCharacter *FisherSlot() {
    CScene *const scene = PlaceScene();
    return scene != nullptr && scene->GetCharacter(scene->player_chara) != nullptr ? &scene->chara[scene->player_chara] : nullptr;
}

} // namespace

FisherBodyIn::FisherBodyIn() {
    CSceneCharacter *const slot = FisherSlot();
    if (!Stands() || g_fish_body.seated || slot == nullptr || slot->Resource().Get() != g_fish_body.body) {
        return;
    }
    in_ = g_fish_body.seated = true;
    SamePlace(*g_fish_body.body, *g_kit->lead);
    g_kit->lead->UpdatePosition();
    Exchange(*slot, g_kit->seat);
}

FisherBodyIn::~FisherBodyIn() {
    if (!in_) {
        return;
    }
    Exchange(PlaceScene()->chara[PlaceScene()->player_chara], g_kit->seat);
    g_fish_body.seated = false;
    SamePlace(*g_kit->lead, *g_fish_body.body);
    OwnMotion();
    if (SubGameRunning() == 0) {
        End();
    }
}

bool FishesByLead() {
    return g_fish_body.player.has_value();
}

void ResetFishBody(PlayerNo player) {
    if (g_fish_body.player == player) {
        g_fish_body = FishBody{}; // (its body goes with it, or with the place: nothing of it is put back)
    }
}

std::optional<FishBodySays> FishBodyNow() {
    FishBody &fish = g_fish_body;
    if (!Stands() || fish.arms <= 0.0f) {
        return std::nullopt;
    }
    const Rig &to = g_kit->to, &from = g_kit->from;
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
    if (const CHRINFO_KEY_SET *const key = g_kit->lead->now_key; key != nullptr) {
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
    GetHariPos(hook, before);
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

// CCharacter2::Step (character.cpp), as its motion has posed it and before its hair and cloth step: the fisher's body takes the lead's pose.
void CoopSeamCharaPosed(CCharacter2 *character) {
    if (g_fish_body.player && character == g_fish_body.body && Stands() && !g_fish_body.seated) {
        SamePlace(*character, *g_kit->lead);
        g_kit->lead->UpdatePosition();
        g_kit->lead->NormalDrive();
        Solve(true);
    }
}

// The sub game's routines of subgame.cpp but its loop (CoopSeamSubGameLoop), first: each in the fisher's pass with the lead in its slot.
// sgLoopSubGame2 ran outside every pass: the string went to the hand of whoever's body the scene held, the resident's, not the fisher's.
// type: the sub game as one starts, -1 for the loop's second half, 0 for the rest.
int CoopSeamSubGameBody(int (*once)(int, SubGameInfo *), int type, SubGameInfo *info, int *answer) {
    const bool starts = type == SUBGAME_FISHING, second = type < 0;
    if (g_fish_body.routing || !(starts || (second && SubGameRunning() != 0) || g_fish_body.player)) {
        return 0;
    }
    const std::optional<PlayerNo> fisher = InPass() ? PassingPlayer() : SubGameTakerNow();
    const bool                    pass = !InPass();
    if (!fisher || (pass && (!InPlace(*fisher) || !BeginOwnPass(*fisher)))) {
        return 0;
    }
    g_fish_body.routing = true;
    if (starts) {
        Begin(*fisher);
    } else if (g_fish_body.player == fisher && !Stands() && !Bind(*fisher)) {
        End();
    }
    {
        const FisherBodyIn in;
        if (second && g_fish_body.seated && g_kit->lead->now_key != g_fish_body.last) {
            Solve(false); // (InitCasting steps the hero itself: its frames are the clip's again)
            g_fish_body.body->StepDA(1); // (... and the hair with them)
        }
        const int got = once(type, info);
        if (answer != nullptr) {
            *answer = got;
        }
    }
    g_fish_body.routing = false;
    if (pass) {
        EndOwnPass();
    }
    return 1;
}
