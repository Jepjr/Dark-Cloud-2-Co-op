// photo.cpp: the camera item's shot (design-principles C4: a photo is its taker's event; s6-review R1a). Jep, 2026-12-08.
// The game finishes a shot inside its draw: DrawTakePhoto moves the shutter on to the store and the store on to the
// after-shot, fills the album's free place from the drawn frame, and the HUD block after it finds the idea in the frame and
// counts the shot. A copy draws one player, so those writes happened only where the taker was drawn. Here the game's own
// lines, moved unchanged into functions by the recipes, are split by who may run them:
//   the state (the shutter's and the store's end, the album's place, the shutter count): the taker's pass, on every copy, on
//     the same tick (CoopSeamPhotoStep, from the game's LoopTakePhoto);
//   the shot's content (the pixels, the picture record as the game's blocks fill it from the drawn frame): the draw of the
//     copy that shows the taker, into a record of co-op's (CoopSeamPhotoPicture), handed to the step with the taker's next
//     pad read (HandShot), as its camera's angle is. A seat this copy does not draw hands an empty shot. Over a link the shot goes
//     in the taker's input (s9-photos-together: player_table.hpp PlayerPictures): its record as one command, which ends the store on
//     every copy on one frame, and its picture as a large thing beside play, in every copy's album on the frame its last part is in.
// What a player's own menu does to the album is its input as its shot is, run by every copy's step on one tick (pictures.cpp).
// A villager in the middle of the photo's view poses for it (the game's ExModeVillager, which the draw ran: DCO2-NEW-coop-s9-one-copy-
// faults): which one is the draw's to find, handed with the pad read too (PlayerInput.pose); the pose and the turn to the camera are
// the step's, on every copy (CoopSeamVillagerPoses, CoopSeamVillagerCamera). Several players with one villager in view: it poses for
// them all and looks at the nearest camera (the first of two as near), as the game's view takes the nearest villager.
// Nothing of a photo rule is here: this file only says where the game's lines write and when they run.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <type_traits>

#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

static_assert(sizeof(USER_PICTURE_INFO) == PlayerShot::kRecordBytes, "PlayerShot's record is the game's picture record");
static_assert(SCENE_TALK_SLOT_END <= 64, "a villager's slot goes in session's kPoseSlots");
static_assert(sizeof(CInventUserData::photo_work[0]) == PlayerShot::kPixelBytes, "a picture's pixels");

// LOCAL, lifetime: session. The picture record the game's draw fills for the player this copy draws (its pixels: that
// player's PlayerOwnRow.shot, which it lives beside), from the store's draw until the player's next pad read.
struct ShotRecords {
    USER_PICTURE_INFO record[kMaxPlayers]{};
};
ShotRecords g_shots;

// Whether the draw writes the photo's state itself: the plain game (no player in the place), and the twin photo-in-draw.
bool DrawWrites() {
    return !Resident() || SwitchOn(TestSwitch::kPhotoInDraw);
}

// A value of the game's as the player holds it now (swap::ValueAt); the game's own when the swap set has no such field.
template <class T> T ValueOf(PlayerNo player, const T &global) {
    const unsigned char *held = swap::ValueAt(player, &global);
    const unsigned char *at = held != nullptr ? held : reinterpret_cast<const unsigned char *>(&global);
    T                    value{};
    std::memcpy(&value, at, sizeof value);
    return value;
}

} // namespace

std::optional<PlayerPhoto> PhotoOf(PlayerNo player) {
    if (BodyOf(player) == nullptr) {
        return std::nullopt;
    }
    return PlayerPhoto{static_cast<int>(ValueOf(player, TakePhotoMode)), ValueOf(player, ShutterAnmCnt), ValueOf(player, ShowTakePhotoCnt)};
}

void ResetShot(PlayerNo player) {
    g_shots.record[player.row()] = {};
}

bool PicturesUntold() {
    return SwitchOn(TestSwitch::kPhotosTogetherUntold);
}

void HandShot(PlayerNo player) {
    PlayerOwnRow &own = OwnRow(player);
    if (!own.seat || DrawWrites() || BodyOf(player) == nullptr) {
        own.shot = {};
        own.shot_sent = false;
        return;
    }
    const bool store = ValueOf(player, TakePhotoMode) == TAKE_PHOTO_STORE;
    const bool linked = LockstepInputsOn() && !PicturesUntold();
    own.shot_sent = own.shot_sent && store && linked;
    if (own.shot_sent || (!linked && KeptShot(player).made)) { // (its store has not taken the last one yet)
        own.shot = {};
        return;
    }
    PlayerShot shot = own.shot;
    own.shot = {};
    if (shot.made) {
        USER_PICTURE_INFO record = g_shots.record[player.row()];
        record.image = nullptr; // (an address of this process: the pixels travel beside the record)
        std::memcpy(shot.record.data(), &record, sizeof record);
    } else if (store) {
        shot.made = true; // this copy did not draw the player's store: the shutter closes on nothing
    } else {
        return;
    }
    if (linked) {
        own.pictures.shot = shot;
        own.shot_sent = true;
    } else {
        KeptShot(player) = shot;
    }
    if (shot.picture) {
        own.pictures.asks.push_back({PictureAsk{}, {shot}});
        if (PicturesUntold()) {
            HandPictures(player, own.pictures); // (the twin: its own copy's step alone; unlinked the read does it)
        }
    }
}

} // namespace coop

using namespace coop;

int CoopSeamPhotoInDraw() {
    return DrawWrites() ? 1 : 0;
}

int CoopSeamPhotoTook() {
    return DrawWrites() || InPass() ? 1 : 0;
}

USER_PICTURE_INFO *CoopSeamPhotoPicture(USER_PICTURE_INFO *picture) {
    const std::optional<PlayerNo> view = ViewPassPlayer();
    if (DrawWrites() || !view) {
        return picture;
    }
    PlayerShot        &shot = OwnRow(*view).shot;
    USER_PICTURE_INFO &record = g_shots.record[view->row()];
    if (OwnRow(*view).shot_sent) { // (this store's shot is on its way: its draw makes none again while the store waits for it)
        return nullptr;
    }
    if (!shot.made) { // the store's draw: a new shot (the HUD's block after it asks again, for the same record)
        shot = {};
        shot.made = true;
        shot.picture = picture != nullptr;
        record = picture != nullptr ? *picture : USER_PICTURE_INFO{}; // (the place as the album holds it: the blocks fill the rest)
        record.image = reinterpret_cast<char *>(shot.pixels.data());
    }
    return shot.picture ? &record : nullptr;
}

void CoopSeamPhotoStep(void (*shutter_done)(), void (*store_done)(), CInventUserData *user) {
    const std::optional<PlayerNo> player = PassingPlayer();
    if (DrawWrites() || !InPass() || !player) {
        return;
    }
    if (TakePhotoMode == TAKE_PHOTO_SHUTTER) { // the tick after the shutter: the copy that draws the taker took its frame
        shutter_done();
        return;
    }
    PlayerShotWord &shot = KeptShot(*player);
    if (TakePhotoMode != TAKE_PHOTO_STORE || !shot.made) { // (a store waits for its taker's shot)
        return;
    }
    USER_PICTURE_INFO record{};
    std::memcpy(static_cast<void *>(&record), shot.record.data(), sizeof record);
    store_done();
    if (shot.picture && user != nullptr) { // (the picture itself goes into the album by RunPictures)
        SetTookPhotoData(&record);
    }
    shot = {};
}

void CoopSeamVillagerPose(void (*game)(int), int slot) {
    const std::optional<PlayerNo> view = ViewPassPlayer();
    if (!view || SwitchOn(TestSwitch::kVillagerPoseOwn)) { // the plain game, or the twin: the draw's own line
        game(slot);
        return;
    }
    OwnRow(*view).pose = slot;
}

void CoopSeamVillagerPoses(CScene *scene) {
    for (PlayerNo player : AllPlayers()) {
        if (const int slot = TickRow(player).pad.pose; slot >= 0 && InPlace(player)) {
            scene->ExModeVillager(slot);
        }
    }
}

// Beside the photo's: every villager's step, for every player. One the game's call holds already is not taken again (its stay is counted up), so each is
// let go once.
void CoopSeamVillagersStay(CScene *scene, int (&stay)[32]) {
    if (SwitchOn(TestSwitch::kVillagersStayOne)) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        CActionChara *const body = InPlace(player) ? BodyOf(player) : nullptr;
        if (body == nullptr) {
            continue;
        }
        float near[4]{};
        int   held[32]{};
        body->GetPosition(near);
        near[3] = 30.0f; // (EditLoop's own reach)
        scene->StayNearVillager(near, held);
        for (int i = 0; i < scene->villager_mngr.data_num; ++i) { // (the rest of stay the game leaves unset)
            stay[i] |= held[i];
        }
    }
}

void CoopSeamVillagerCamera(float *direction, const float *pos, int slot) {
    float nearest = -1.0f;
    for (PlayerNo player : AllPlayers()) {
        const PlayerInput &input = TickRow(player).pad;
        if (input.pose != slot || !InPlace(player)) {
            continue;
        }
        const float to[3] = {pos[0] - input.eye.pos[0], pos[1] - input.eye.pos[1], pos[2] - input.eye.pos[2]};
        const float away = to[0] * to[0] + to[1] * to[1] + to[2] * to[2];
        if (nearest < 0.0f || away < nearest) {
            nearest = away;
            std::memcpy(direction, to, sizeof to);
        }
    }
}
